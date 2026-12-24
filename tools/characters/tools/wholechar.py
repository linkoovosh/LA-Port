import argparse
import hashlib
import json
from pathlib import Path
import sys
from types import SimpleNamespace
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import numpy as np
from scipy.interpolate import RBFInterpolator
from gta6imp import autofit as A,autokit as K,cleanvest as CV,writer as W
from gta6imp.wctexture import SIZE,atlas_tile,write_diffuse,embed,extract
from tools import glbread,check_cleanvest as checks

PARTS=('head','upper','lower','hands','feet','hair')
NAMES=['Hips','Spine','Chest','Neck','Head']
NATIVE=['SKEL_Pelvis','BM_Spine0','BM_Spine5','BM_Neck1','BM_Head']
for src,dst in [(('UpperArm','LowerArm','Hand'),('BM_{}_UpperArm','BM_{}_Forearm','SKEL_{}_Hand')),
                (('UpperLeg','LowerLeg','Foot'),('BM_{}_Thigh','BM_{}_Calf','BM_{}_Foot'))]:
    for side in 'LR':
        NAMES.extend(n+'_'+side for n in src)
        NATIVE.extend(n.format(side) for n in dst)
SOURCES={}
def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def weld(v,f,weights,joints,maps,materials,ids,atlas,skipped,meta,groups=None):
    # Average weights over coincident source vertices before any cut.
    rows=np.round(v,6)
    if groups is not None:rows=np.column_stack((rows,groups))
    u,inv=np.unique(rows,axis=0,return_inverse=True)
    layer=u[:,3].astype(int) if groups is not None else None
    u=u[:,:3]
    inv=inv.ravel()
    rows=np.vstack(weights)
    w=np.zeros((len(u),rows.shape[1]))
    np.add.at(w,inv,rows)
    w/=w.sum(1,keepdims=True)
    nz=inv[f]
    good=np.all(np.diff(np.sort(nz,axis=1),axis=1)>0,axis=1)
    return SimpleNamespace(v=u,w=w,layer=layer,joints=joints,faces=f[good],inv=inv,
        uv=np.vstack(maps),materials=materials,mat=np.array(ids)[good],atlas=atlas,
        skipped=skipped+int((~good).sum()),credit=meta)


# GUESS: arms and legs sit on the game's own joints. Measured against its rest skeleton, not yet seen in the running
# game: pack.py sets this from --limbs-on-joints (modmee.ini character_limbs=1). False places them the way Modmee 0.41.2 did.
LIMBS_ON_JOINTS=True


def target_joints(b):
    is_m=b.sex=='mr1'
    bottom=b.V[:,2].min()
    neck=b.V[b.part==2,2].min()
    t=np.empty((len(NAMES),3),float)
    t[0]=[0,0,-.015 if is_m else -.055]
    t[1]=[0,.005,t[0,2]+.105]
    t[2]=[0,.01,neck-.224]
    t[3]=[0,0,neck-.022]
    t[4]=[0,-.015,neck+.075]
    for j,sg in enumerate([1,-1]):
        arm=np.array([[.18,.01,.435],[.379,.021,.265],[.533,-.11,.104]]
                     if is_m else [[.165,.002,.367],[.34,.002,.197],[.482,-.124,.038]])
        t[5+3*j:8+3*j]=arm*[sg,1,1]
        t[11+3*j:14+3*j]=np.array([[.094,0,t[0,2]-.035],[.125,-.014,-.487 if is_m else -.515],
                                  [.149,.03,bottom+.087]])*[sg,1,1]
    # The game turns arms and legs about its own joints (finished.REST). Trunk and head keep the model's shape.
    if LIMBS_ON_JOINTS:
        from tools import finished
        t[5:]=finished.rest(b.sex)[5:]
    return t


def retarget(obj,b):
    # A single displacement field for skin, fabric, soles, eyes and hair.
    # Match endpoints and joint centres in a common frame, not each part's box.
    bottom,top=b.V[:,2].min(),b.V[:,2].max()
    p=obj.joints
    z0,z1=obj.v[:,2].min(),obj.v[:,2].max()
    s=(top-bottom)/(z1-z0)
    def initial(v):return v*s+[0,0,bottom-s*z0]
    t=target_joints(b)
    anchors=np.array([[0,0,z1],[0,0,z0],[0,.13,p[2,2]],[0,-.13,p[2,2]]])
    far=initial(anchors)
    far[2:,2]=t[2,2]
    r=RBFInterpolator(np.vstack([p,anchors]),np.vstack([t,far])-initial(np.vstack([p,anchors])),
                      kernel='thin_plate_spline')
    out=initial(obj.v)+r(obj.v)
    out[:,2]+=bottom-out[:,2].min()
    return out,t


def weights(obj,b):
    # Check identifiers against this body's real palettes. The rigid pelvis
    # is in its bounds skeleton even though the skin mostly uses helpers.
    ids=getattr(obj,'bones',None)
    if ids is None:ids=np.array([K.joaat(n) for n in NATIVE],'<u4')
    palette=np.unique(np.concatenate([K.palettes(d)[0] for d in b.parts]))
    pelvis=np.uint32(0x8133de19)
    assert np.isin(ids[ids!=pelvis],palette).all() and pelvis in ids
    assert len(np.unique(ids))==len(ids)==obj.w.shape[1]<=72
    table=np.sort(np.r_[ids,np.setdiff1d(palette,ids)[:72-len(ids)]])
    assert len(np.unique(table))==72
    # Match all four LODs. Preserve up to four strongest authored weights.
    take=np.argsort(-obj.w,axis=1,kind='stable')[:,:4]
    q=np.take_along_axis(obj.w,take,axis=1)
    q*=255/q.sum(1,keepdims=True)
    w=np.floor(q).astype(int)
    w+=np.argsort(np.argsort(w-q,axis=1),axis=1)<255-w.sum(1,keepdims=True)
    rank=np.argsort(-w,axis=1,kind='stable')
    indices=np.searchsorted(table,ids[np.take_along_axis(take,rank,axis=1)]).astype('u1')
    w=np.take_along_axis(w,rank,axis=1).astype('u1')
    assert np.all(w.sum(1)==255)
    return table,{4:(indices,w),8:(np.pad(indices,((0,0),(0,4)),mode='edge'),np.pad(w,((0,0),(0,4))))}


def partition(obj):
    w=obj.w
    if getattr(obj,'main',None) is not None:
        # One column per game bone. A finger belongs to its hand, a collar bone to the chest.
        w=np.zeros((len(obj.w),len(NAMES)))
        np.add.at(w.T,obj.main,obj.w.T)
    lead=w[obj.inv[obj.faces]].mean(1).argmax(1)
    parts=np.array(['lower','upper','upper','head','head']+
                   ['upper','upper','hands']*2+['lower','lower','feet']*2)[lead]
    parts[np.char.startswith(obj.mat,'Hair_')]='hair'
    if getattr(obj,'custom',False):
        parts[np.char.startswith(np.char.lower(obj.mat),'hair')]='hair'
    else: assert set(parts)==set(PARTS)
    return parts


def surface_frames(obj,p,box):
    # Derive normals and tangents once, with faces on both sides of each cut.
    # Only genuine UV/normal splits and folded corners need distinct frames.
    used,tri=np.unique(obj.faces,return_inverse=True)
    quant=K.quantised_points(p,box)[1]
    groups=obj.normal_groups[used] if hasattr(obj,'normal_groups') else None
    ids,tri,n,tan=CV.frames(quant[obj.inv[used]],tri.reshape(-1,3),obj.uv[used],groups)
    return used[ids],tri,n,tan


def spatial_order(p,tri):
    # Morton order keeps adjacent faces in the same meshlet. Never change
    # winding, vertex numbering or material assignments.
    centre=p[tri].mean(1)
    xyz=np.rint((centre-centre.min(0))*(1023/np.maximum(np.ptp(centre,axis=0),1.e-9))).astype(np.uint32)
    code=np.zeros(len(tri),np.uint32)
    for bit in range(10):
        for axis in range(3):code|=((xyz[:,axis]>>bit)&1)<<(3*bit+axis)
    return np.argsort(code,kind='stable')


class MeshBudgetExceeded(ValueError):
    """Only native stream limits permit a retry using separate drawables."""


def meshlet_order(p,tri):
    if max(len(tri),len(p))>65535:raise MeshBudgetExceeded('too many triangles or split vertices for one drawable')
    if tri.size<=65535:return None
    def entries(f):return len(K.D.build_meshlets(f,max_verts=128,max_tris=128)[2])
    if entries(tri)<=65535:return None
    order=spatial_order(p,tri)
    if entries(tri[order])>65535:
        raise MeshBudgetExceeded('meshlet index budget exceeded after spatial ordering. Use --large.')
    return order


def segment_names(count):
    if type(count) is not int or not 1<=count<=16:
        raise ValueError('invalid number of offline segments')
    return tuple('segment%02d'%i for i in range(count))


def face_blocks(p,tri,frames):
    # Keep each native index stream within its own 16-bit limits. Only
    # the index streams are partitioned. Lighting and skin stay global.
    order=spatial_order(p,tri)
    def split(faces):
        if faces.size>65535:
            vertices,local=np.unique(frames[1][faces],return_inverse=True)
            if len(vertices)>65535 or len(K.D.build_meshlets(
                    local.reshape(-1,3),max_verts=128,max_tris=128)[2])>65535:
                mid=len(faces)//2
                yield from split(faces[:mid])
                yield from split(faces[mid:])
                return
        yield faces
    blocks=[b for i in range(0,len(order),43690) for b in split(order[i:i+43690])]
    assert np.array_equal(np.sort(np.concatenate(blocks)),np.arange(len(tri)))
    return blocks


def corner_records(pos,uv,bones,weights,tri):
    # One fixed-width record per oriented triangle, preserving multiplicity.
    a=np.empty(len(pos),dtype=[('p','<f4',3),('uv','<i2',2),('bones','<u4',4),('weights','u1',4)])
    a['p']=pos
    a['uv']=np.rint(uv*8192)
    a['bones']=bones
    a['weights']=weights
    return np.ascontiguousarray(a[tri]).view('V%d'%(3*a.itemsize)).reshape(-1)


def corner_digest(rows):
    return hashlib.sha256(np.sort(rows)).hexdigest()


def edit_regions(obj,positions,triangles,original_faces):
    """Map split, reordered render vertices to isolated editable surfaces."""
    tags=np.zeros(len(positions),dtype='u1')
    labels={'iris':9,'irises':9,'pupil':10,'pupils':10,'teeth':11,'tooth':11}
    if obj.layer is not None:
        for i,layer in enumerate(obj.credit['clothes'],1):
            if layer['joint']<0:
                tags[obj.layer[positions]==i]=i
    # Do not guess from colour, coordinates or a texture atlas. Require
    # separate materials and disjoint corners, including across UV seams.
    for label in np.unique(obj.mat):
        words=label.lower().replace('_',' ').replace('.',' ').replace('-',' ').split()
        words=[w for w in words if w not in ('left','right','l','r','upper','lower','modmee') and not w.isdecimal()]
        code=labels.get(' '.join(words))
        if not code:continue
        faces=obj.mat[original_faces]==label
        used=np.unique(triangles[faces])
        if obj.layer is not None:used=used[obj.layer[positions[used]]==0]
        if len(used) and not np.isin(used,triangles[~faces]).any():tags[used]=code
    return tags


def encode_part(obj,b,p,skin,box,selection,frames):
    used,tri=np.unique(obj.faces[selection],return_inverse=True)
    local,inv=np.unique(obj.inv[used],return_inverse=True)
    mesh=SimpleNamespace(P=p[local],U=obj.uv[used],F=tri.reshape(-1,3),ids=inv.ravel())
    source,indices,normals,tangents=frames
    if selection.dtype==bool and selection.all():
        selected=np.arange(len(source))
        indices_local=indices
    else:
        selected,indices_local=np.unique(indices[selection],return_inverse=True)
    ids=np.searchsorted(used,source[selected])
    assert np.array_equal(used[ids],source[selected])
    indices_local=indices_local.reshape(-1,3)
    order=meshlet_order(mesh.P[mesh.ids[ids]],indices_local)
    if order is not None:
        assert np.array_equal(np.sort(order),np.arange(len(mesh.F)))
        indices_local=indices_local[order]
        mesh.F=mesh.F[order]
    subset=(ids,indices_local,normals[selected],tangents[selected])
    rows={k:(j[local],w[local]) for k,(j,w) in skin[1].items()}
    blobs,ind,tri,table,rows=K.encode(mesh,b,rig=(skin[0],rows),atlas=True,box=box,frames=subset)
    return blobs,ind,tri,table,rows,mesh,local,order


def emit(obj,b,p,skin,box,out,stem,selection,frames):
    blobs,ind,tri,table,rows,mesh,local,order=encode_part(obj,b,p,skin,box,selection,frames)
    if stem.endswith('_whole') and getattr(obj,'custom',False):
        faces=np.flatnonzero(selection)
        obj.edit_regions=edit_regions(obj,local[ind],tri,faces if order is None else faces[order])
    blocks=(out/'diffuse.bc1.s4k').read_bytes()
    files={}; lods=0
    for suffix,(raw,v) in blobs.items():
        n=stem+suffix
        file=out/(n+'.zdd')
        raw,v=embed(raw,v,blocks,'wc_diffuse_'+obj.credit['sha256'][:12])
        data=W.loose_file(CV.rename(raw,v,K.CARRIER,stem),v)
        file.write_bytes(data)
        data=file.read_bytes()
        a,c=[W.u32(data,k)&0x7ffffff0 for k in (8,12)]
        assert v==a and v+c+16==len(data) and W.rsc8_header(a,c)==data[:16]
        dr=W.Drawable(data[16:],v,n)
        assert extract(dr)==blocks
        count=0
        assert len(dr.geos)==(1 if suffix else 2)
        # From about 15 m on the game draws each mesh squeezed into its tilted box.
        far=W.tilted_boxes(dr.r.sys,dr.geos)
        assert len(far) in (0,len(dr.geos)),'far-away boxes missing'     # 0: the donor piece has none to begin with
        for i,o in far.items():
            box=np.frombuffer(bytes(dr.r.sys[o:o+80]),'<f4').reshape(5,4)
            q=dr.geometry(i)['pos']@box[2:,:3].T
            assert np.abs(q.min(0)-box[0,:3]).max()<1e-4 and np.abs(q.max(0)-box[1,:3]).max()<1e-4
        # A group of triangles outside its own sphere, or with a facing that is not its own, can vanish.
        for i in range(len(dr.geos)):
            g=dr.geometry(i)
            groups=g['meshlets']
            sphere=np.array([[k&0xFFF,k>>12&0xFFF,z&0xFFF] for *_,k,z in groups['desc']])
            radius=np.array([a>>16 for a,*_ in groups['desc']],'<u2').view('<f2').astype(float)
            own=np.asarray(groups['tris']).astype(np.int64)>>21
            far=np.linalg.norm(g['pos'][g['tris']]-((sphere-2047.5)/16)[own][:,None],axis=2).max(1)
            assert all(z>>12==0 for *_,z in groups['desc']) and (far<=radius[own]).all(),'a group of triangles lies outside its own sphere'
        for i,pal in enumerate(K.palettes(dr)):
            g=dr.geometry(i)
            assert np.array_equal(pal,table) and np.array_equal(g['tris'],tri)
            err=np.linalg.norm(g['pos']-mesh.P[ind],axis=1).max()*1e6
            assert err<20,err
            assert np.array_equal(ind[tri],mesh.ids[mesh.F])
            assert np.max(abs(g['uv0'][tri]-mesh.U[mesh.F]))<.000062
            e=g['pos'][tri[:,1:]]-g['pos'][tri[:,:1]]
            assert np.min(np.linalg.norm(np.cross(e[:,0],e[:,1]),axis=1))>1e-12
            k=8 if 7 in g['raw'] else 4
            for slot,expected in zip((8,6),rows[k]):
                arr=np.hstack([np.frombuffer(g['raw'][slot+j][1],'u1').reshape(-1,4) for j in range(k//4)])
                assert np.array_equal(arr,expected[ind])
            _,nm=checks.check_geo(dr,i,dict(import_v=len(ind)),len(tri))
            count+=nm
            lods+=1
        files[n]=dict(sha256=sha(file),bytes=len(data),joaat_at=K.base_offset(data,n),meshlets=count,
                      nv=len(ind),triangles=len(tri),levels=len(dr.geos),error_um=round(float(err),4))
        if order is not None:files[n]['order']='morton'
    assert lods==4
    return files


def build(path,sex,src,out,*,prepared=None):
    if not __debug__:raise ValueError('checks required')
    assert prepared is not None
    obj=prepared
    if obj.credit['sha256']!=sha(path): raise ValueError('input changed during conversion')
    b=A.load_rig(src.resolve(),sex)
    if getattr(obj,'finished',None) is not None:
        from tools import finished
        p,t=finished.place(obj,b)
    else:p,t=retarget(obj,b)
    if getattr(obj,'layer',None) is not None:
        from tools.layers import settle
        settle(obj,p)
    from tools.skinning import check
    obj.w,stats=check(p,obj.inv[obj.faces],obj.w,getattr(obj,'smooth_weights',False))
    obj.credit['weights']=stats
    print('Skinning:',stats['vertices'],'positions,',stats['rigid'],'rigid,',stats['reduced_to_four'],
          'with more than four influences, sharp short edges',stats['sharp_before'],'to',stats['sharp_after'],
          'changed vertices',stats['changed'])
    skin=weights(obj,b)
    segmented=getattr(obj,'segmented',False)
    target=out/(path.stem+'-'+sex)
    target.mkdir(parents=True)
    (target/'credit.json').write_text(json.dumps(obj.credit,indent=2))
    spec=dict(status='OFFLINE ONLY',model=path.name,sex=sex,materials=obj.materials,skipped=obj.skipped,
              input_triangles=len(obj.faces)+obj.skipped,triangles=len(obj.faces),
              mapping={k:dict(target=n,hash='%08x'%K.joaat(n),pivot=v.round(6).tolist())
                       for k,n,v in zip(NAMES,NATIVE,t)},parts={},textures=write_diffuse(obj.atlas,target))
    spec['textures']['binding']='GUESS W4 embedded. Offline only'
    if getattr(obj,'bones',None) is not None:spec['bones']=['%08x'%h for h in obj.bones]
    box=np.stack((p.min(0)-1e-5,p.max(0)+1e-5))
    frames=surface_frames(obj,p,box)
    spec['shared_frames']=True
    files={}
    if segmented:
        blocks=face_blocks(p[obj.inv],obj.faces,frames)
        groups=zip(segment_names(len(blocks)),blocks)
        spec['segments']=len(blocks)
        j,w=skin[1][4]
        spec['corners_sha256']=corner_digest(corner_records(
            K.quantised_points(p,box)[1][obj.inv],obj.uv,skin[0][j[obj.inv]],w[obj.inv],obj.faces))
    else:
        parts=partition(obj)
        groups=[(part,parts==part) for part in PARTS]+[('whole',np.ones(len(parts),bool))]
    for part,m in groups:
        count=int(m.sum()) if m.dtype==bool else len(m)
        if count==0 and prepared is not None:continue
        stem='modmee_imp_wc_'+obj.credit['sha256'][:8]+'_'+sex+'_'+part
        files.update(emit(obj,b,p,skin,box,target,stem,m,frames))
        spec['parts'][part]=dict(stem=stem,triangles=count)
    levels=sum(r['levels'] for r in files.values())
    assert len(files)==3*len(spec['parts']) and levels==4*len(spec['parts'])
    spec['hashes']={f.name:sha(f) for f in target.iterdir() if f.suffix!='.zdd'}
    (target/'manifest.txt').write_text(json.dumps(files,indent=1))
    (target/'offline.json').write_text(json.dumps(spec,indent=2))
    print(target,len(obj.faces),'triangles,',levels,'decoded levels',flush=True)
    return target
