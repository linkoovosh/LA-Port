"""Automatic rest-pose fitting. All anthropometric rules are GUESSes.
Use actual positions, not model labels or a per-asset adjustment table.
Input names provide class hints for ambiguous shapes like shorts vs a crop top.
"""
import json
from pathlib import Path
import re
import tempfile
from types import SimpleNamespace
import numpy as np
from scipy.spatial import cKDTree
from . import bodyfit as B, cleanvest as CV, convert as C, writer as W

HEADS = {'mr1':'player_story000_01_head_mr1_cau_000_m+hi',
         'fr1':'player_story000_00_head_fr1_lat_000_m+hi'}


def load_rig(src, sex):
    lookup = {}
    folders=[src,src/'bodysrc-fr1']
    if sex=='fr1' and not (src/(HEADS[sex]+'.zdd')).exists() and not (src/'bodysrc-fr1').exists():
        folders.append(src.parent/'bodysrc-fr1')
        if src==Path(__file__).resolve().parents[1]/'work/fitsrc':
            folders.append(Path(__file__).resolve().parents[2]/'import/work/bodysrc-fr1')
    for folder in folders:
        for toc in sorted(folder.glob('toc*.jsonl')):
            for line in toc.read_text(encoding='utf-8-sig').splitlines():
                if line.strip():
                    rec = json.loads(line)
                    name = rec['name']
                    path = folder/(name+'.zdd')
                    if path.is_file():
                        lookup[name] = path, rec['virtual']

    def read(name):
        if name not in lookup:
            raise ValueError('missing decoded donor or TOC entry '+name)
        return W.Drawable.load(*lookup[name], name)
    names = ['hand_'+sex+'_000_nude_cull+hi', 'feet_'+sex+'_000_nude_cull+hi', HEADS[sex]]
    parts = [read(n) for n in names]
    body = B.Body([(n,d.geometry(0)) for n,d in zip(names,parts)])
    body.parts = parts
    body.load = read
    body.sex = sex
    return body


def load(path):
    """Copy only geometry to a private directory. No material/texture resolvers
    for OBJ, no remote, escaping or symlink buffer URIs for glTF/GLB."""
    ext = path.suffix.lower()
    if ext not in ('.obj','.vrm','.gltf','.glb','.fbx') or path.stat().st_size > 96 << 20:
        raise ValueError('unsupported model or larger than 96 MiB')
    with tempfile.TemporaryDirectory(prefix='garment-') as tmp:
        target = Path(tmp)/('model'+ext)
        data = path.read_bytes()
        if ext == '.obj':
            data = b'\n'.join(l for l in data.splitlines() if l.split(None,1)[:1] in
                              ([b'v'],[b'vt'],[b'vn'],[b'f']))
        elif ext in ('.gltf','.glb','.vrm'):
            js = C.glb_json(path)
            size = len(data)
            for b in js.get('buffers',[]):
                uri = b.get('uri')
                if uri is None or uri.startswith('data:'):
                    continue
                if not re.fullmatch(r'[a-zA-Z0-9_ .-]+\.bin',uri):
                    raise ValueError('unsafe or unsupported buffer URI')
                buf = path.with_name(uri)
                size += buf.stat().st_size
                if buf.is_symlink() or not buf.is_file() or size > 128 << 20:
                    raise ValueError('invalid or oversized buffer')
                (Path(tmp)/uri).write_bytes(buf.read_bytes())
            if ext == '.gltf':
                js.pop('images',None)
                js.pop('textures',None)
                js['materials']=[{} for _ in js.get('materials',[])]
                data = json.dumps(js).encode()
            elif any('uri' in im and not im['uri'].startswith('data:') for im in js.get('images',[])):
                raise ValueError('GLB/VRM images must be embedded')
        target.write_bytes(data)
        m = C.load_model(str(target),work_dir=tmp)
    m['meta']['source'] = path.name
    f = m['F']
    if len(m['V'])>250000 or len(f)>120000 or not np.isfinite(m['V']).all():
        raise ValueError('invalid or excessive geometry')
    if f.min()<0 or f.max()>=len(m['V']):
        raise ValueError('bad index')
    return m


def unit(x):
    return np.clip(x,0.,1.)


def norm(x):
    return np.linalg.norm(x,axis=-1)


def span(x):
    return np.ptp(x,axis=0)


def mid(x):
    return (x.min(0)+x.max(0))*.5


def classify(v, filename, body):
    """GUESS. Try common units and root-relative bounds before aspect ratios.
    E.g. centred loose garment exports lose the height above the feet."""
    w,d,h=span(v)
    if min(w,d,h)<1.e-6*max(w,d,h):
        raise ValueError('flat image or empty mesh')
    z=mid(v)[2]
    gaps = np.min(abs(v[:,0]-mid(v)[0]))/w
    if gaps>.08 and h/w<1.1:
        return 'feet','separate shoes'
    if w/h<.93 and d/h<.31 and B.is_flat(v)[0]:
        return 'upper','flat layout'
    # Retained skeleton-relative coordinates (e.g. an OBJ wardrobe):
    # compare their height and extent to the requested wearer's part bounds.
    top=body.V[:,2].max()
    ankle=body.V[:,2].min()
    for scale in (1.,.1,.01,.001):
        a,b,c=w*scale,h*scale,z*scale
        if .11<a<.38 and top-.20<c<top+.24 and b<.45:
            return ('glasses' if h<.42*w else 'head'),'head bounds'
        if .15<a<.72 and ankle-.06<c<ankle+.35 and b<.55:
            return 'feet','ankle bounds'
        if .22<a<.78 and -.6<c<-.06:
            return 'lower','hip bounds'
        if .25<a<1.6 and .15<b<.76 and .12<c<body.lm['neck_top']+.1:
            return 'upper','torso bounds'
        if .25<a<.93 and .77<b<1.33 and .055<c and c-b*.5<-.12 and c+b*.5>.35:
            return 'full','torso and hip bounds'
    name=re.sub('[^a-z]','',filename.lower())
    for kind,pattern in [('accessory','backpack|rucksack|daypack'),('glasses','glasses|sunglass|eyewear|spectacle'),
                         ('head','hat|beanie|helmet|cap$'),('feet','shoe|boot|sneaker|slipper|sandal'),
                         ('lower','pants|trouser|shorts|jean|skirt|legging'),('full','dress|tunic|gown|jumpsuit'),
                         ('upper','top|shirt|jacket|hoodie|sweater|tank|camisole|vest|halter|blouse|coat')]:
        if re.search(pattern,name):
            return kind,'semantic hint + proportions'
    if h<.45*w and d>.6*w:
        return ('glasses' if h<.34*w else 'head'),'head aspect'
    if h>w*1.45:
        low=v[v[:,2]<v[:,2].min()+.2*h]
        return ('lower' if np.min(abs(low[:,0]-mid(v)[0]))>.025*w else 'full'),'hem split'
    if d>w and h>w:
        return 'accessory','depth'
    return 'upper','torso aspect'


def footwear(v, f):
    # Collections frequently contain multiple colourways arranged in a row.
    # Keep the first complete consecutive pair only for equal, separated pairs.
    x=np.sort(v[:,0])
    cuts=np.where(np.diff(x)>.065*span(x))[0]
    bins=np.searchsorted((x[cuts]+x[cuts+1])/2,v[:,0])
    n=len(cuts)+1
    if n==1:
        if span(v)[0]>.93*span(v)[1]:
            raise ValueError('ambiguous single shoe or touching pair')
        return v,f,0
    if n%2 or np.ptp(bins[f],axis=1).any():
        raise ValueError('ambiguous footwear components')
    if n>2:
        boxes=np.stack([span(v[bins==k]) for k in range(n)])
        if np.max(boxes/boxes.min(0))>1.15:
            raise ValueError('unequal pairs in shoe collection')
        f=f[(bins[f]<2).all(1)]
    return v,f,n//2


def garment(model, body):
    v=C.to_target_axes(model['V'])
    f=model['F']
    kind,via=classify(v,Path(model['meta']['source']).stem,body)
    if model['meta'].get('vrm') and span(v)[2]>1.25 and span(v)[0]>.8:
        raise ValueError('whole-avatar VRM requires clothing extraction before autofit')
    notes={'classification':via}
    if kind=='feet':
        v,f,notes['pairs']=footwear(v,f)
    mirror=kind=='feet' and notes['pairs']==0
    idx,f=np.unique(f,return_inverse=True)
    f=f.reshape(-1,3)
    v=v[idx]
    uv=model['UV'][idx] if model['UV'] is not None else v[:,[0,2]]
    v=v-mid(v)
    if mirror:
        v[:,0]+=span(v)[0]*.86
        f=np.vstack([f,f[:,::-1]+len(v)])
        v=np.vstack([v,v*[-1,1,1]])
        uv=np.vstack([uv,uv])
        idx=np.tile(idx,2)
        notes['mirrored']=True
    # Weld positions only, retain source UV splits until normals are rebuilt.
    ids=B.weld_ids(v,tol=span(v).max()*1.e-6)
    X=B.to_welded(v,ids,ids.max()+1)
    tri=X[ids[f]]
    ok=norm(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]))>span(v).max()**2*1e-11
    notes['degenerates']=int((~ok).sum())
    if not ok.any() or ok.mean()<.90:
        raise ValueError('too many degenerate faces')
    used,f=np.unique(f[ok],return_inverse=True)
    f=f.reshape(-1,3)
    idx2,ids=np.unique(ids[used],return_inverse=True)
    X=X[idx2]
    if len(f)>65535 or len(used)>65535:
        raise ValueError('mesh exceeds u16 budget')
    return SimpleNamespace(kind=kind,notes=notes,X=X,ids=ids,F=f,U=uv[used],T=ids[f],idx=idx[used])


def upper(v, body, full, tri):
    # GUESS. Normalise to torso length, then estimate actual torso width from
    # horizontal sections. Locate detached sleeve silhouettes on both sides.
    v=v/span(v)[2]
    x,y,z=v.T
    x=abs(x)
    t=z+.5
    neck=body.lm['neck_top']
    shoulder=body.lm['shoulder_hw']
    sw=body.lm['chest_hw']
    w=span(v)[0]
    # Infer front-to-back centre and garment width near the waist, excluding arms.
    band=(t>.44)&(t<.62) if full else (t>.12)&(t<.39)
    if not band.any():
        band=np.ones(len(x),bool)
    radius=np.percentile(x[band],98)
    gaps=np.diff(np.sort(x[band]))
    if len(gaps) and w>1.:
        a=np.sort(x[band])[:-1]
        candidates=(a>.14)&(a<.39)&(gaps>.05)
        if candidates.any():
            radius=a[np.argmax(gaps*candidates)]
    # Long sleeves hanging down, unlike raised A-pose sleeves, extend to hem.
    near=t<.105
    sx=np.sort(x[near])
    dd=np.diff(sx)
    gap=(sx[1:]>.265)&(dd>.042)&(sx[1:]-sx[0]>.20)
    hanging=not full and len(near.nonzero()[0])>.065*len(t) and w<1.1 and (gap.any() or sx.min()>.19) and w>.68
    if hanging:
        radius=max(.22,sx[np.argmax(dd*gap)]) if gap.any() else sx.min()*.86
    sleeves=not full and (w>radius*2.65 or hanging)
    hemt=t[x<radius*.75]
    low=np.percentile(hemt,1) if len(hemt) else 0.
    bodymask=(x<radius*1.03)&band
    if not bodymask.any():
        bodymask=band
    depth=np.ptp(y[bodymask])
    cy=mid(y[bodymask])
    # Scale along z by shoulder position. Preserve elevated collars and hoods.
    top=t[(x>radius*.56)&(x<radius*1.06)]
    peak=np.percentile(top,99.6) if len(top)>6 else 1.
    peak=max(.87 if not sleeves else .68,peak)
    ht=neck+.06 if not full else neck+.46
    zs=ht/max(.5,peak-low)
    if not full and w<.96 and not hanging and t[x<radius*.35].size and np.nanpercentile(t[x<radius*.35],99)<.89:
        zs=neck*.91/max(.65,peak-low)
    zz=(t-peak)*zs+neck-.015
    high=v[t>.88]
    strapless=not sleeves and not full and np.median(high[:,1]) < -.1
    if strapless:
        zz=neck-.15-(1-t)*.37
    elif not sleeves and not full and span(high)[0]<.65*w:
        # High narrow collar: do not stretch it over the chin.
        zz=neck+.014-(1-t)*(neck-.01)
    xs=(sw+.032)/max(radius,.08)
    xx=x*xs
    ys=(.285 if body.sex=='mr1' else .267)/max(depth,.12)
    yy=(y-cy)*ys+np.interp(zz,[-.3,.1,neck],[.015,-.012,.047] if body.sex=='mr1' else [0,-.022,.014])
    if strapless:
        yy-=.032
    if not full and not sleeves and not strapless and span(high)[0]<.65*w:
        c=unit((t-.61)/.24)
        xx*=1+.21*c
        yy=(1-c)*yy+c*((y-mid(high[:,1]))*ys+.033)
    if full:
        xx*=1+.16*unit(-zz/.18)
    long_sleeves=False
    if sleeves:
        # Bring each sleeve onto the wearer's actual arm axis. Blend the
        # shoulder transition; moving every far vertex independently tears cuffs.
        if hanging:
            # Anchor the cuffs via connected components below the armpit.
            # A raw x split also drags wide hems outward with the sleeves.
            from scipy.sparse import coo_matrix
            from scipy.sparse.csgraph import connected_components
            edges=B.welded_edges(tri,np.arange(len(v)))
            grid=np.linspace(.1,.84,12)
            cutoff=np.interp(t,[0,.26,.54,.89],[radius+.045,radius+.02,radius-.015,radius-.08])
            select=unit((x-cutoff+.024)/.048)
            for level in (.5,.44,.38,.32,.26):
                lower=edges[(t[edges]<level).all(1)]
                graph=coo_matrix((np.ones(len(lower)),lower.T),shape=(len(v),)*2)
                _,labels=connected_components(graph,directed=False)
                distal=(x>w*.395)&(t<.18)
                group=np.isin(labels,np.unique(labels[distal]))
                if group.any() and x[group].min()>radius*.7:
                    select[t<level]=group[t<level]
                    break
            limb=CV._solver(v,edges,.03)(select)*unit((.89-t)/.27)
            xc=np.interp(t,grid,[mid(x[(abs(t-z0)<.06)&(select>.6)])
                         if ((abs(t-z0)<.06)&(select>.6)).any() else w*.41 for z0 in grid])
            alpha=unit((peak-.13-t)/max(.5,peak-.175))
            long_sleeves=True
            arm_x=shoulder*.84+(.28 if body.sex=='mr1' else .25)*alpha
            xx=(1-limb)*xx+limb*(arm_x+(x-xc)*.66)
            zz=(1-limb)*zz+limb*(neck-.13-.82*(arm_x-.2)+(x-xc)*.67)
        else:
            limb=unit((xx-.14)/.12)
            outer=x>.91*x.max()
            arm_tip=np.median(t[outer])
            sz=.33 if arm_tip>.45 else .515
            a=unit((x-radius*.78)/max(.03,x.max()-radius*.78))
            xx=(1-limb)*xx+limb*(.148+a*(sz-.148))
            sleeve_mid=peak-.15+(arm_tip-peak+.15)*a
            offset=(t-sleeve_mid)*zs*.85
            if sz>.4:
                long_sleeves=True
                # A-pose. Use a similarity transform near the cuff: independent
                # x-slices collapse a tilted wrist opening to a knife edge.
                limb*=unit((x-radius)/.12)
                wrist=.49 if body.sex=='mr1' else .44
                s_arm=(wrist-.19)/(x.max()*.935-radius)
                ex=.19+(x-radius)*s_arm
                raised=t[x>.9*x.max()]
                tip=mid(raised)
                ez=neck-.13-.82*(wrist-.20)+(t-tip)*s_arm
                xx=xx*(1-limb)+ex*limb
                offset=ez-(neck-.093-.82*(xx-.16))
            zz=(1-limb)*zz+limb*(neck-.093-.82*(xx-.16)+offset)
        arms=body.V[body.grp==B.ARM_GROUP]
        ax=abs(arms[:,0])
        grid=np.arange(.18,.58,.025)
        centers=np.array([mid(arms[abs(ax-p)<.018,1]) if (abs(ax-p)<.018).any() else 0 for p in grid])

        # Recenter sleeve in depth using a smooth local profile.
        bins=np.linspace(.5*radius,x.max(),15)
        yc=np.array([mid(y[abs(x-p)<.038]) if (abs(x-p)<.038).any() else cy for p in bins])
        target_y=np.interp(xx,grid,centers)
        new_y=(y-np.interp(x,bins,yc))*min(ys,.79)+target_y
        if hanging:
            profile=np.linspace(.04,.78,16)
            arm_y=np.array([mid(y[(abs(t-i)<.05)&(select>.6)])
                            if ((abs(t-i)<.05)&(select>.6)).any() else cy for i in profile])
            new_y=(y-np.interp(t,profile,arm_y))*.87+np.interp(arm_x,grid,centers)
            # Raise the sleeve cap, preserve the hood above the collar.
            zz+=.048*unit((t-.63)/.14)*unit((.98-t)/.12)
        elif long_sleeves:
            far=unit((x-radius-.06)/(x.max()*.75-radius))
            cuff_y=mid(y[x>.89*x.max()])
            new_y=(1-far)*new_y+far*((y-cuff_y)*s_arm+np.interp(wrist,grid,centers))
        yy=(1-limb)*yy+limb*new_y
    return np.column_stack((xx*np.sign(v[:,0]),yy,zz)),dict(sleeves=bool(sleeves),hanging=bool(hanging),long=long_sleeves)


def place(g, body, model):
    X=g.X
    w,d,h=span(X)
    head=body.V[body.grp==0x200]
    top=head[:,2].max()
    neck=body.lm['neck_top']
    width=span(head)[0]
    feet=body.V[body.grp==0x100]
    bottom=feet[:,2].min()
    if g.kind in ('upper','full'):
        if g.kind=='upper' and B.is_flat(X)[0] and d/h<.31 and w/h<.93:
            ref=body.load('gilethivis_'+body.sex+'_000_regular_c_full+hi')
            folded,_,_,placed=C.prepare_body(model,ref,body,dict(layout='flat'))
            g.seed=B.to_welded(folded[g.idx],g.ids,len(X))
            g.notes['flat']=True
            return B.to_welded(placed[g.idx],g.ids,len(X))
        p,notes=upper(X,body,g.kind=='full',g.T)
        g.notes.update(notes)
        return p
    if g.kind=='glasses':
        return X*[width*.95/w,.161/d,min(.05/h,width/w)]+[0,head[:,1].min()+.086,top-.12]
    if g.kind=='head':
        # Use the crown rather than brim width. The seating line is above the ears.
        cap=X[X[:,2]>.02*h]
        scale=width*1.04/max(.55*w,span(cap)[0])
        return X*[scale,max(scale,.237/d),scale]+[0,mid(head)[1],top-.035]
    if g.kind=='accessory':
        # Dense packed side behind the back; the sparse shoulder loops face forward.
        p=X.copy()
        section=p[abs(p[:,2])<.04*h,1]
        ordered=np.sort(section)
        # A separated strap loop can point either way. Identify it by its
        # empty channel to the main compartment, not by vertex density.
        orient=np.median(section)<0
        if len(ordered)>1 and np.diff(ordered).max()>.035*d:
            k=np.diff(ordered).argmax()
            orient=k>len(ordered)/2
        if orient:
            p[:,:2]*=-1
        p*=np.array([.33/w,min(.36/d,.52/h),.53/h])
        # Seat the back cushion. Find an air channel between the bag and
        # the straps rather than placing the front of the loops behind the back.
        y=np.sort(p[abs(p[:,2])<.035,1])
        gap=np.diff(y)
        if len(gap) and gap.max()>.009 and gap.argmax()<.45*len(y):
            k=gap.argmax()
            fac=unit((y[k+1]-p[:,1])/gap[k])
            # Wide sleeping mats and pockets at the bottom of a rucksack
            # must stay behind the torso, even if deeper than the strap.
            support=unit((p[:,2]+.18)/.09)
            fac*=support
            if gap[k]<.08:
                # Use distance along the surface when a shallow strap is
                # joined near the back panel. A depth-only test can pull
                # both sides of that joint in opposite directions.
                from scipy.sparse import coo_matrix
                from scipy.sparse.csgraph import dijkstra
                edges=B.welded_edges(g.T,np.arange(len(p)))
                graph=coo_matrix((norm(p[edges[:,0]]-p[edges[:,1]]),edges.T),
                                 shape=(len(p),)*2).tocsr()
                roots=(fac>.94)&(abs(p[:,2])<.06)
                length=dijkstra(graph,directed=False,indices=np.flatnonzero(roots),min_only=True)
                # The top and bottom of the loop should wrap around the
                # shoulder and waist, while the back cushion stays in place.
                fac=unit(1-length/.205)
                p[:,2]+=np.where(p[:,2]>.07,.055,-.028)*np.sin(fac*np.pi)*unit(abs(p[:,2])/.13)
            p[:,1]+=.16-y[k+1]-fac*(.252-gap[k])
            low=p[:,2]<-.145
            p[low,1]+=np.maximum(0,.157-p[low,1])*unit((-.145-p[low,2])/.035)
            p[:,0]*=1+.22*fac
            # Fair the strap displacement over the original surface. A small
            # air gap by itself can otherwise produce nearly discontinuous edges.
            orig=X*[.33/w,min(.36/d,.52/h),.53/h]
            if orient:
                orig[:,:2]*=-1
            edges=B.welded_edges(g.T,np.arange(len(p)))
            p=orig+CV._solver(orig,edges,.023)(p-orig)
            return p+[0,0,neck-.224]
        # Without a clean air channel, use the back surface of the central bag
        # as the contact, excluding the waist roll from the depth estimate.
        center=p[(abs(p[:,2])<.16)&(abs(p[:,0])<.09),1]
        return p+[0,.155-np.percentile(center,4),neck-.24]
    if g.kind=='feet':
        p=X.copy()
        if (abs(X[:,0])<.02*w).any():
            # A single centred shoe becomes a pair in prepare().
            raise ValueError('shoe pair could not be separated')
        for sign in (-1,1):
            mask=sign*X[:,0]>0
            a=X[mask]
            a=a-mid(a)
            ref=feet[(feet[:,2]<bottom+.085)&(feet[:,0]*sign>0)]
            foot=span(ref); center=mid(ref)
            if mid(a[a[:,2]>.2*span(a)[2],1])<0:
                a[:,1]*=-1
                a[:,0]*=-1
            scale=(foot[1]+.036)/span(a)[1]
            a*=np.array([(foot[0]+.024)/span(a)[0],scale,scale])
            p[mask]=a+[center[0],center[1],bottom-.014-a[:,2].min()]
        return p
    short=h<1.45*w
    extent=.46 if short else .99
    z=(X[:,2]/h-.5)*extent+.105
    x=X[:,0]*.44/w
    y=X[:,1]*.32/d
    # Move the two legs independently below the crotch and follow the knee bend.
    if not short:
        u=unit((-z-.12)/.27)
        for sign in (-1,1):
            mask=sign*x>0
            zs=np.linspace(-.90,-.14,15)
            centers=[]
            for zi in zs:
                q=feet[(feet[:,0]*sign>0)&(abs(feet[:,2]-zi)<.04)]
                a=mask&(abs(z-zi)<.055)
                centers.append(mid(q[:,:2])-mid(np.column_stack((x[a],y[a]))) if a.any() and len(q) else [0,0])
            for k,r in enumerate((x,y)):
                r[mask]+=u[mask]*np.interp(z[mask],zs,np.array(centers)[:,k])
    return np.column_stack((x,y,z))


def samples(p,edges,t):
    # One row per vertex, midpoint and large triangle interior. Weight the
    # limiting sample for each corner, avoiding a valence-dependent step.
    rows=[np.arange(len(p))[:,None]]
    L=norm(p[edges[:,0]]-p[edges[:,1]])
    rows.append(edges[L>.009])
    long=edges[L>.032]
    rows.extend((long[:,[0,0,0,1]],long[:,[0,1,1,1]]))
    rows.append(t[np.max(span(p[t].transpose(1,0,2)),axis=1)>.013])
    return [r for r in rows if len(r)]


def limit_strain(p,source,edges,limit=3.35):
    """Limit extension from the original model, including the axis/pose
    warp. Simultaneous length constraints with bounded Jacobi steps. A
    small modelling edge must not become a stretched strap during seating.
    """
    i,j=edges.T
    rest=norm(source[i]-source[j])
    length=norm(p[i]-p[j])
    maximum=limit*np.median(length/np.maximum(rest,1.e-12))*rest
    active=length>maximum
    if not active.any():
        return
    for _ in range(160):
        a,b=i[active],j[active]
        step=(p[b]-p[a])*(.49*(1-maximum[active]/length[active]))[:,None]
        corr=np.zeros_like(p)
        np.add.at(corr,a,step)
        np.add.at(corr,b,-step)
        degree=np.bincount(np.r_[a,b],minlength=len(p))
        p+=corr/np.maximum(degree[:,None],1)
        length=norm(p[i]-p[j])
        active=length>maximum*1.001
        if not active.any():
            break


def fit(g,body,model):
    p=place(g,body,model)
    # Closed display models often seal sleeve/neck/ankle/waist openings.
    # Trim buried faces and the distal cuff cap of a closed hanging sleeve.
    # Count ALL cuts and check coverage separately after packing.
    edges,count=np.unique(np.sort(g.T[:,[0,1,1,2,2,0]].reshape(-1,2),axis=1),
                          axis=0,return_counts=True)
    if not g.notes.get('flat') and (count==2).all() and g.kind in ('feet','upper','lower'):
        sd=body.all.closest(p)[2]
        threshold=.017 if g.kind=='feet' else np.where(abs(p[:,0])>.39,.012,.036)
        if g.notes.get('long'):
            # Only allow openings at collar, hem and cuffs. Cutting through
            # a shoulder is a failed fit even when every remaining face clears.
            cut=(p[:,2]<.07)|(abs(p[:,0])>.39)|((p[:,2]>body.lm['neck_top']-.12)&(abs(p[:,0])<.095))
            keep=(~((sd < -threshold)&cut)[g.T]).all(1)
            if g.notes.get('hanging'):
                end=(g.X[:,2]-g.X[:,2].min())/span(g.X)[2]
                keep&=~((abs(p[:,0])>.36)&(end<.054))[g.T].any(1)
        else:
            keep=((sd+threshold)[g.T]>0).all(1)
        if not keep.all() and keep.mean()>.72:
            g.notes['trim']=int((~keep).sum())
            used,new=np.unique(g.F[keep],return_inverse=True)
            wi,ids=np.unique(g.ids[used],return_inverse=True)
            g.F=new.reshape(-1,3)
            g.U,g.ids,g.X=g.U[used],ids,g.X[wi]
            g.T=ids[g.F]
            p=p[wi]
    # Bring narrow open cuffs up to the wrist's cross section before
    # clearance projection. The displacement tapers towards the elbow.
    if g.notes.get('long') and not g.notes.get('hanging'):
        idx=np.unique(edges[count==1])
        for side in (-1,1):
            cuff=p[idx[p[idx,0]*side>.36]]
            if len(cuff)<6:
                continue
            center=cuff.mean(0)
            radius=np.median(norm(cuff-center))
            if .008<radius<.044:
                delta=p-center
                axis=np.linalg.svd(cuff-center,full_matrices=False)[2][-1]
                radial=delta-(delta@axis)[:,None]*axis
                fade=unit((.145-norm(delta))/.095)
                p+=radial*fade[:,None]*min(1.45,.046/radius-1)
    g.initial=p
    e=g.edges=B.welded_edges(g.T,np.arange(len(p)))
    initial=norm(p[e[:,0]]-p[e[:,1]])
    if initial.min()<1.e-9:
        raise ValueError('alignment collapsed an edge')
    p=p.copy()
    if g.kind in ('upper','full') and not g.notes.get('flat') and not g.notes.get('hanging'):
        # Avoid a floating bust or a hem flaring away from the back: pull
        # excessive air gaps inward on loose tops but preserve a flared skirt.
        q,_,sd,_,_=body.all.closest(p)
        band=unit((p[:,2]+.02)/.09)*unit((.23-abs(p[:,0]))/.08)
        pull=unit((sd-.031)/np.maximum(sd,1.e-8))*.72
        p+=CV._solver(p,e,.037)((q-p)*(band*pull)[:,None])
    if hasattr(g,'seed'):
        p+=CV._solver(p,e,.038)(g.seed-p)
    limit_strain(p,g.X,e)
    # Screened displacement solve over welded topology, relaxed in stages.
    # Concentrate projection work near active constraints.
    body.all.k=8
    for radius,iterations in ((.033,4),(.011,7),(.004,5)):
        if radius<.02:
            limit_strain(p,g.X,e)
        solve=CV._solver(g.initial,e,radius)
        rows=samples(p,e,g.T)
        for it in range(iterations):
            pos,neg=np.zeros_like(p),np.zeros_like(p)
            next_rows=[]
            for r in rows:
                test=p[r].mean(1)
                q,n,sd,_,_=body.all.closest(test)
                bad=sd<.0035
                if bad.any():
                    delta=(.0055-sd[bad,None])*n[bad]
                    for ids in r[bad].T:
                        np.maximum.at(pos,ids,delta)
                        np.minimum.at(neg,ids,delta)
                    next_rows.append(r[sd<.025])
            if not next_rows:
                break
            rows=next_rows
            move=solve(pos+neg)
            p+=move*1.12
    body.all.k=16
    g.P=p
    return p


def metrics(g,body,p):
    e=g.edges
    def lengths(v):
        return norm(v[e[:,0]]-v[e[:,1]])
    sd=body.all.closest(np.vstack([p[r].mean(1) for r in samples(p,e,g.T)]))[2]
    x=B.cross_faces(p[g.T],body.V[body.F])
    # Independently bound distortion since input, normalised only for
    # global scale. Include the fold and exclude any generated lining.
    cloth=e[(e<len(g.X)).all(1)]
    def garment_edges(v):
        return norm(v[cloth[:,0]]-v[cloth[:,1]])
    ratios=garment_edges(p)/np.maximum(garment_edges(g.X),1.e-12)
    return dict(source_stretch=round(float(ratios.max()/np.median(ratios)),4),
                stretch=round(float(np.max(lengths(p)/lengths(g.initial))),4),
                gap_mm=round(float(sd.min()*1000),3), crossings=len(x),
                median_mm=round(float(np.median(sd[:len(p)])*1000),2))


def line_opening(g,body):
    """Cover otherwise exposed *culled* zones with a fitted fabric lining.
    No donor mesh is pasted. Loft a smooth, continuous strip over the actual
    cross sections of the wearer. Keep sleeves, neck, legs and vents free.
    GUESS: matching swatch shares the same fabric in game. Never use this to
    mask an arm hole or a failed limb fit.
    """
    from scipy.ndimage import gaussian_filter1d
    lower=g.kind=='lower'
    neck=body.lm['neck_top']
    lo,hi=(-.181,.041) if lower else (.053,neck*.49+.024)
    level=np.linspace(lo,hi,20)
    theta=np.linspace(0,2*np.pi,64,endpoint=False)
    axes=np.column_stack([np.cos(theta),np.sin(theta)])
    # Intersect radial rays with the convex hull of a horizontal skin band.
    # Use a smoothed sequence of cross sections, then solve minimum clearance.
    from scipy.spatial import ConvexHull
    torso=np.isin(body.grp,B.TORSO_GROUPS)&(abs(body.V[:,0])<body.lm['shoulder_hw'])
    skin=body.V[body.grp==0x100 if lower else torso]
    radii=[]
    for z in level:
        band=skin[abs(skin[:,2]-z)<.019,:2]
        if len(band)<6:
            band=skin[np.argsort(abs(skin[:,2]-z))[:30],:2]
        eq=ConvexHull(band).equations
        radii.append(np.min(-eq[:,2]/np.maximum(axes@eq[:,:2].T,1.e-6),axis=1))
    radius=gaussian_filter1d(radii,1.2,axis=0)+.005
    pos=np.column_stack(((radius[:,:,None]*axes).reshape(-1,2),np.repeat(level,len(theta))))
    I=np.arange(len(pos)).reshape(len(level),-1)
    J=np.roll(I,-1,axis=1)
    tri=np.stack([I[:-1],J[:-1],I[1:],J[:-1],J[1:],I[1:]],-1).reshape(-1,3)
    fitted,_=CV.fair(pos,pos,tri,np.arange(len(pos)),body)
    g.notes['lining_faces']=len(tri)
    g.notes['lining_zone']='hip' if lower else 'chest'
    g.T=np.vstack([g.T,tri+len(g.P)])
    g.F=np.vstack([g.F,tri+len(g.ids)])
    g.ids=np.r_[g.ids,np.arange(len(pos))+len(g.P)]
    g.U=np.vstack([g.U,np.column_stack([np.tile(theta/(2*np.pi),len(level)),(pos[:,2]-lo)/(hi-lo)])])
    g.P=np.vstack([g.P,fitted])
    g.initial=np.vstack([g.initial,pos])
    g.edges=B.welded_edges(g.T,np.arange(len(g.P)))
