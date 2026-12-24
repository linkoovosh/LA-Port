"""Combine aligned garment meshes before the shared retarget and texture bake."""
import copy
from dataclasses import dataclass,replace
from pathlib import Path
from types import SimpleNamespace
from tools.custom_rig import coordinates
from gta6imp import bodyfit
import numpy as np
from tools.skinning import Surface
from tools.custom_rig import adapt, require, pick
from tools.local_gltf import assembled
from tools import wholechar as W


def material(doc,buf,other,raw,idx):
    # Copy only the base colour dependencies used by the native atlas.
    src=pick(other['materials'],idx)
    pbr=copy.deepcopy(src['pbrMetallicRoughness'])
    result={'name':src['name'],'pbrMetallicRoughness':pbr}
    info=pbr.get('baseColorTexture')
    if info:
        tex=pick(other['textures'],info['index']).copy()
        img=pick(other['images'],tex['source']).copy()
        view=pick(other['bufferViews'],img['bufferView']).copy()
        start=view.get('byteOffset',0)
        size=view['byteLength']
        require(len(buf)+size<=128<<20,'Combined textures exceed input budget')
        view['byteOffset']=len(buf)
        buf.extend(raw[start:start+size])
        buf.extend(bytes(-len(buf)%4))
        doc['buffers'][0]['byteLength']=len(buf)
        img['bufferView']=len(doc['bufferViews'])
        doc['bufferViews'].append(view)
        tex['source']=len(doc.setdefault('images',[]))
        doc['images'].append(img)
        if 'sampler' in tex:
            sampler=pick(other['samplers'],tex['sampler'])
            tex['sampler']=len(doc.setdefault('samplers',[]))
            doc['samplers'].append(sampler.copy())
        info['index']=len(doc.setdefault('textures',[]))
        doc['textures'].append(tex)
    doc['materials'].append(result)
    return len(doc['materials'])-1


@dataclass(frozen=True)
class Layer:
    path:Path
    mode:str='aligned'
    joint:int=-1
    virtual:int=0
    geometry:int=0
    texture:Path=None


def options(garments,native,accessories,textures,anchors=()):
    result=[]
    for item in native:
        spec,sep,name=item.partition('=')
        size,comma,number=spec.partition(',')
        require(sep and comma and name and size.isdecimal() and number.isdecimal(),
                'Use --fit-native VIRTUAL,GEOMETRY=FILE.zdd')
        require(0<int(size)<=64<<20 and 0<=int(number)<256,'Invalid geometry or virtual size')
        result.append(Layer(Path(name),'native',virtual=int(size),geometry=int(number)))
    for item in textures:
        idx,sep,name=item.partition('=')
        require(sep and name and idx.isdecimal() and int(idx)<len(result),'Unknown native layer')
        i=int(idx)
        require(result[i].texture is None,'Duplicate native texture')
        result[i]=replace(result[i],texture=Path(name))
    for item in anchors:
        idx,sep,joint=item.partition('=')
        require(sep and idx.isdecimal() and int(idx)<len(result) and joint in W.NAMES,
                'Expected --native-anchor INDEX=JOINT using '+', '.join(W.NAMES))
        i=int(idx)
        require(result[i].joint==-1,'Duplicate native attachment')
        result[i]=replace(result[i],joint=W.NAMES.index(joint))
    result.extend(Layer(p,'fit') for p in garments)
    for item in accessories:
        joint,sep,name=item.partition('=')
        require(sep and name and joint in W.NAMES,'Expected JOINT=PIECE.glb using '+', '.join(W.NAMES))
        result.append(Layer(Path(name),'rigid',joint=W.NAMES.index(joint)))
    return result


def decoded(layer,path,reference):
    """Read one local geometry. Do not discover, extract or export game archives."""
    import hashlib,io
    from PIL import Image
    require(path.suffix.lower()=='.zdd' and layer.virtual<path.stat().st_size<=64<<20,
            'Expected a decoded ZDD and its matching virtual size')
    data=path.read_bytes()
    dr=W.W.Drawable(data,layer.virtual,path.stem)
    require(layer.geometry<len(dr.geos),'Unknown geometry on this item')
    g=dr.geometry(layer.geometry)
    p=np.asarray(g['pos'],float)
    tri=np.asarray(g['tris'],int)
    require(0<len(p)<=196605 and p.shape==(len(p),3) and np.isfinite(p).all() and np.max(abs(p))<5 and
            0<len(tri)<=65535 and tri.shape==(len(tri),3) and tri.min()>=0 and tri.max()<len(p),
            'Invalid local garment geometry')
    pbr={'baseColorFactor':[.5,.5,.5,1.]}
    doc={'asset':{},'materials':[{'name':path.stem,'pbrMetallicRoughness':pbr}]}
    raw=b''
    uv=np.zeros((len(p),2))
    if layer.texture:
        require(layer.texture.stat().st_size<=32<<20,'Texture size exceeds 32 MiB')
        raw=layer.texture.read_bytes()
        with Image.open(io.BytesIO(raw)) as im:
            require(im.format=='PNG' and max(im.size)<=4096,'Use a PNG up to 4096 pixels per side')
            im.verify()
        uv=np.asarray(g.get('uv0'),float)
        require(uv.shape==(len(p),2) and np.isfinite(uv).all(),'Item needs valid UV0 for a texture')
        doc.update(textures=[dict(source=0)],images=[dict(bufferView=0,mimeType='image/png')],
                   bufferViews=[dict(buffer=0,byteLength=len(raw))])
        pbr.clear()
        pbr.update(baseColorTexture=dict(index=0))
    pivots=W.target_joints(W.A.load_rig(reference.resolve(),'fr1'))
    return doc,raw,pivots,[(p,tri,uv,None,0)],[None],hashlib.sha256(data).hexdigest()


def warp(source,target):
    # The shoulders, hips and head set the common frame. Extra depth anchors
    # keep front and back distinct even with a perfectly planar T-pose rig.
    require(source.shape==target.shape==(len(W.NAMES),3),'Incomplete garment skeleton')
    def anchors(p):
        depth=np.linalg.norm(p[4]-p[0])*.24
        return np.vstack([p,p[2]+np.array([[0.,depth,0.],[0.,-depth,0.]])])
    a,b=anchors(source),anchors(target)
    return W.RBFInterpolator(a,b,kernel='thin_plate_spline',smoothing=1e-9)


def clear_body(point,tri,body,height):
    # Avoid chasing the back side of disconnected hair or open sheets.
    # Limit displacement to a small fraction of height. Flag large residuals.
    ids=bodyfit.weld_ids(point)
    adjusted,moved=bodyfit.push_out_body(point,tri,body,ids,clear=.003*height,hard=.0015*height,rounds=4)
    delta=adjusted-point
    limit=.045*height
    v=point+delta*np.minimum(1.,limit/np.maximum(1e-12,np.linalg.norm(delta,axis=1)))[:,None]
    remain=int((body.all.closest(v)[2]<-1e-5).sum())
    print('Fit moved',moved,'unique positions,',remain,'vertices still inside by normal estimate')
    return v


def dress(paths,doc,data,pivots,attrs,paint,axes,overrides,reference=None,groups=None,normals=None):
    require(0<len(paths)<=8,'Expected one to eight clothing layers')
    buf=bytearray(data)
    # Later layers always sample the original body, never an earlier garment.
    body=axes(np.vstack([a[0] for a in attrs]))
    height=np.ptp(body[:,2])
    require(height>.1 and np.isfinite(body).all(),'Invalid base geometry')
    offs=np.cumsum([0]+[len(a[0]) for a in attrs[:-1]])
    surface=Surface(body,np.vstack([a[1]+i for i,a in zip(offs,attrs,strict=True)]),np.vstack([a[3] for a in attrs]))
    count=sum(len(a[1]) for a in attrs)
    vertices=len(body)
    layers=[]
    # Undo the model's unit and orientation transform when inserting new
    # vertices. The usual shared model pass then transforms everything once.
    inverse=np.linalg.inv(axes(pivots[0]+np.eye(3)))
    target=axes(pivots)
    for number,item in enumerate(paths,1):
        spec=item if isinstance(item,Layer) else Layer(item)
        path=spec.path.resolve(strict=True)
        convert=None
        if spec.mode=='native':
            obj,raw,rig,parts,tints,fingerprint=decoded(spec,path,reference)
            transform=lambda x:x
            if spec.joint>=0:
                convert=lambda q:q-rig[spec.joint]+target[spec.joint]
            else:convert=warp(rig,target)
        else:
            with assembled(path) as src:
                obj,raw,rig,parts,tints,_=adapt(src,W.NAMES,overrides,static=None,garment=True,normals=normals)
                fingerprint=W.sha(src)
            transform=axes
            if spec.mode=='rigid':
                require(rig is None,'Use a static accessory with its origin at the attachment point')
            elif spec.mode=='fit' and rig is not None:
                transform=coordinates(rig)
                convert=warp(transform(rig),target)
            elif rig is not None:
                require(np.max(np.linalg.norm(axes(rig)-target,axis=1))<.02*height,
                        'Use --fit-clothing to retarget a different bind skeleton')
        require(len(attrs)+len(parts)<=256,'Too many combined primitives')
        remap={}
        for (pos,tri,uv,authored,index),colour in zip(parts,tints,strict=True):
            count+=len(tri)
            vertices+=len(pos)
            require(count<=65535 and vertices<=196605,'Combined clothing and body exceed the mesh budget')
            if spec.mode=='rigid':
                require(np.max(np.linalg.norm(axes(pos)-axes(np.zeros(3)),axis=1))<.45*height,
                        'Accessory is too large or its origin is too far from the joint')
                pos=pos+pivots[spec.joint]
                skin=np.zeros((len(pos),len(W.NAMES)))
                skin[:,spec.joint]=1.
            else:
                q=transform(pos)
                if convert is not None:q=convert(q)
                if spec.mode in ('fit','native'):
                    require(np.isfinite(q).all() and np.max(abs(q))<5,'Garment retarget failed')
                    pos=q@inverse+pivots[0]
                if spec.joint>=0:
                    require(np.max(np.linalg.norm(q-target[spec.joint],axis=1))<.45*height,
                            'Native accessory is too far from the selected joint')
                    skin=np.zeros((len(q),len(W.NAMES)))
                    skin[:,spec.joint]=1.
                else:
                    fitted=surface.bind(q)
                    skin=authored if authored is not None else fitted
            if index not in remap:
                remap[index]=material(doc,buf,obj,raw,index)
            attrs.append((pos,tri,uv,skin,remap[index]))
            if spec.mode=='native' and normals is not None:normals.append(np.zeros_like(pos))
            if groups is not None:groups.append(number)
            paint.append(colour)
        layers.append(dict(name=path.name,mode=spec.mode,joint=spec.joint,sha256=fingerprint,credit=obj['asset'].get('copyright','')))
    return bytes(buf),layers


class Crossings:
    """Count intersecting triangle pairs after retargeting. Use tight boxes
    to avoid quadratic allocation on meshes with very long thin triangles."""
    def __init__(self,body):
        from scipy.spatial import cKDTree
        self.tri=body
        self.lo=body.min(1)
        self.hi=body.max(1)
        mid=(self.lo+self.hi)/2
        # Keep large outliers (hair, fabric strips) out of short-range queries.
        spans=(self.hi-mid).max(1)
        bins=np.floor(np.log2(np.maximum(1e-6,spans)))
        self.groups=[]
        for group in np.unique(bins):
            ids=np.flatnonzero(bins==group)
            self.groups.append((cKDTree(mid[ids]),ids,spans[ids].max()))

    def pairs(self,tri):
        lo,hi=tri.min(1),tri.max(1)
        mid=(lo+hi)/2
        radius=(hi-mid).max(1)
        for tree,ids,bound in self.groups:
            for i,j in self._candidates(tree,ids,mid,radius+bound):
                good=np.all((hi[i]>=self.lo[j])&(lo[i]<=self.hi[j]),axis=1)
                i,j=i[good],j[good]
                for k in range(0,len(i),8192):
                    a,b=tri[i[k:k+8192]],self.tri[j[k:k+8192]]
                    overlap=bodyfit._face_hit(a,b)|bodyfit._face_hit(b,a)
                    if overlap.any():
                        yield i[k:k+8192][overlap],j[k:k+8192][overlap]

    @staticmethod
    def _candidates(tree,ids,mid,r):
        step=max(1,min(256,400000//len(ids)))
        for start in range(0,len(mid),step):
            rows=slice(start,start+step)
            found=tree.query_ball_point(mid[rows],r[rows]+1e-8,p=np.inf)
            i=np.repeat(np.arange(start,min(start+step,len(mid))),list(map(len,found)))
            if len(i):yield i,ids[np.concatenate(found).astype(int)]

    def count(self,tri):
        return sum(len(i) for i,_ in self.pairs(tri))


def refine_fit(test,body,tri,v,height,best,chosen):
    """Improve contact with a bounded transform of the garment alone.
    Reject proposals that reduce intersections by burying more vertices.
    Positive axis scales preserve winding, seams and attachment topology.
    """
    start=chosen
    center=(start.max(0)+start.min(0))/2
    def inside(q):
        distance=body.all.closest(q)[2]
        return (int((distance<-.00001).sum()),float(np.minimum(distance,0).sum()))
    minimum,depth=inside(chosen)
    spec=np.array([1.,1.,1.,0.,0.,0.])
    for level in range(3):
        for axis in (1,0,2,4,5,3):
            if not best:return best,chosen
            delta=(.06 if axis<3 else height*.004)/(2**level)
            origin=spec[axis]
            for amount in (-3,-2,-1,1,2,3,4):
                proposal=spec.copy()
                proposal[axis]=origin+amount*delta
                if min(proposal[:3])<.95 or max(proposal[:3])>1.25:continue
                if np.linalg.norm(proposal[3:])>.02*height:continue
                q=(start-center)*proposal[:3]+center+proposal[3:]
                if np.max(np.linalg.norm(q-v,axis=1))>.045*height:continue
                n=test.count(q[tri])
                if n>=best:continue
                count,total=inside(q)
                if count>minimum or total<depth:continue
                spec=proposal
                best,chosen=n,q
                minimum,depth=count,total
    return best,chosen


def settle(obj,p,*,refine=False):
    # Evaluate the actual fitted skeleton. Never move the model to fit a garment.
    faces=obj.inv[obj.faces]
    group=obj.layer[faces[:,0]]
    surface=faces[group==0]
    height=np.ptp(p[obj.layer==0,2])
    require(len(surface)>0 and height>0,'Missing model surface')
    for i,item in enumerate(obj.credit['clothes'],1):
        full=faces[group==i]
        require(len(full),'Garment contains no usable triangles')
        if item['mode'] in ('fit','native') and item['joint']<0:
            ids,local=np.unique(full,return_inverse=True)
            tri=local.reshape(-1,3)
            v=p[ids]
            body=SimpleNamespace(all=bodyfit.Surface(p,surface))
            test=Crossings(p[surface])
            before=test.count(v[tri])
            best,chosen=before,v
            if before:
                # Try a smooth global fit first. A local push can follow an
                # inward normal on open clothing or on existing hair.
                center=(v.max(0)+v.min(0))/2
                for scale in (1.05,1.10,1.16,1.22):
                    proposal=(v-center)*[scale,scale,1.]+center
                    if np.max(np.linalg.norm(proposal-v,axis=1))>.045*height:break
                    n=test.count(proposal[tri])
                    if n<best:best,chosen=n,proposal
                    if not best:break
                if best:
                    proposal=clear_body(chosen,tri,body,height)
                    n=test.count(proposal[tri])
                    if n<best:best,chosen=n,proposal
            if refine and best:
                best,chosen=refine_fit(test,body,tri,v,height,best,chosen)
            p[ids]=chosen
            item.update(crossings_before=before,crossings_after=best)
            print('Layer',i,'triangle pair crossings after retarget',before,'to',best)
            if best:print('Check the fit visually. Some geometry still intersects.')
        surface=np.vstack((surface,full))
