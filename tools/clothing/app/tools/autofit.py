"""Offline additem converter. Run with python -I. New or empty output only."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import traceback

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
os.environ.setdefault('OPENBLAS_NUM_THREADS','1')

import numpy as np
from scipy.spatial import cKDTree
from gta6imp import autofit as A, autokit as K, bodyfit as B, fitpreview, writer as W
from tools.check_cleanvest import check_geo


def audit(kit,indices,tri,expected,weights,g):
    """Re-read EACH renamed part. Verify meshlets, winding, positions, joint
    tables, influence order/sums, seam continuity and exact index round trip."""
    if not __debug__:
        raise ValueError('cannot disable audit with -O')
    man=json.loads((kit/'manifest.txt').read_text())
    assert set(man)=={f.stem for f in kit.glob('*.zdd')}
    plan=(kit/'additem.txt').read_text().splitlines()
    bases={row.split()[2] for row in plan if row.startswith('map ')}
    assert bases and set(man)=={b+s for b in bases for s in ('+hi','','+lo')}
    geo_count=mesh_count=seams=flips=0
    qerr=0.
    packed=None
    for name,rec in man.items():
        data=(kit/(name+'.zdd')).read_bytes()
        assert len(data)==rec['bytes'] and hashlib.sha256(data).hexdigest()==rec['sha256']
        assert f'file {name}.zdd {len(data)}' in plan
        v,p=(W.u32(data,k)&0x7ffffff0 for k in (8,12))
        assert 16+v+p==len(data) and data[:16]==W.rsc8_header(v,p)
        dr=W.Drawable(data[16:],v,name)
        assert len(dr.geos)==(1 if '+' in name else 2)
        for i,pal in enumerate(K.palettes(dr)):
            assert np.array_equal(pal,expected),'palette table changed'
            geo=dr.geometry(i)
            assert geo['nv']==len(indices) and np.array_equal(geo['tris'],tri),'index round trip'
            assert np.array_equal(indices[tri],g.T),'split lost a face'
            k=8 if 7 in geo['raw'] else 4
            for offset,arr in zip((8,6),weights[k]):
                raw=np.hstack([np.frombuffer(geo['raw'][offset+j][1],'u1').reshape(-1,4)
                                                         for j in range(k//4)])
                assert np.array_equal(raw,arr[indices]),'skin row changed'
            flips+=W.count_flipped(geo)
            s,m=check_geo(dr,i,dict(import_v=len(indices)),len(tri))
            seams+=s
            mesh_count+=m
            geo_count+=1
            err=A.norm(geo['pos']-g.P[indices])
            qerr=max(qerr,float(err.max()))
            decoded=np.empty_like(g.P)
            decoded[indices]=geo['pos']
            assert np.array_equal(decoded[indices],geo['pos']),'split positions diverged'
            if packed is None:
                packed=decoded
            assert np.array_equal(packed,decoded),'LOD position mismatch'
    return packed,dict(files=len(man),lods=geo_count,meshlets=mesh_count,seam_copies=seams,
                       opposed=flips,q_um=round(qerr*1e6,3),palette=len(expected),
                       active_joints=len(np.unique(weights[8][0][weights[8][1]>0])))


def holes(t):
    """Boundary component lengths under exact positional weld. Openings in
    the original and deliberate buried cuts are reported separately."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    ed,count=np.unique(np.sort(t[:,[0,1,1,2,2,0]].reshape(-1,2),axis=1),
                       axis=0,return_counts=True)
    edges=ed[count==1]
    if not len(edges):
        return 0,0,0
    keys,ids=np.unique(edges,return_inverse=True)
    i,j=ids.reshape(-1,2).T
    graph=coo_matrix((np.ones(len(i)),(i,j)),shape=(len(keys),)*2)
    n,lab=connected_components(graph,directed=False)
    return int(n),len(edges),int((np.bincount(lab)<=5).sum())


def coverage(g,body,p):
    """GUESS: minimum occlusion masks, not access to live outfit culling.
    Test normal rays on the skin expected to be absent, including sides.
    Sleeveless, flip-flop and non-culling accessory hosts avoid deleting
    upper arms, calves or faces when the import doesn't cover them.
    """
    x,y,z=body.V.T
    tor=np.isin(body.grp,B.TORSO_GROUPS)&(abs(x)<body.lm['shoulder_hw'])
    arm=body.grp==B.ARM_GROUP
    leg=body.grp==0x100
    head=body.grp==0x200
    neck=body.lm['neck_top']
    proxy=np.zeros(len(x),bool)
    if g.kind in ('upper','full'):
        proxy=tor&(z>.075)&(z<neck*.49)

        if g.notes.get('long'):
            # Long cuffs follow a completely different alignment. Include
            # upper/lower arm samples even though the tank host keeps skin.
            proxy|=(body.part==0)&(abs(x)>.25)&(abs(x)<(.39 if body.sex=='mr1' else .35))
    if g.kind in ('lower','full'):
        proxy|=leg&(z<-.04)&(z>-.165)
    if g.kind=='feet':
        proxy=leg&(z<z.min()+.024)&(body.VN[:,2]<-.35)
    if g.kind=='head':
        proxy=head&(z>z.max()-.025)
    def measure(zone):
        # Orthographic visibility, not nearest normals pointing at another
        # body surface, down an open hem, or through the crotch. Compare the
        # visible skin mask with the garment z-buffer in eight directions.
        expected=proxy&zone
        if not expected.any():
            return 0.,0,0
        if g.kind in ('feet','head'):
            ids=np.flatnonzero(expected)
            missed=(~B.ray_cover(body,p,g.T,reach=.16,idx=ids)[ids]).sum()
            return round(float(100*missed/len(ids)),3),int(missed),len(ids)
        tri=body.F[expected[body.F].all(1)]
        if not len(tri):
            raise ValueError('empty hide region')
        center=A.mid(body.V[expected])
        depth=fitpreview.render
        side=(.96,.43) if g.notes.get('long') and np.any(expected&~tor) else (.51,.30)
        size=tuple(round(s/.003) for s in side)
        seen=bad=0
        for theta in np.arange(8)*np.pi/4:
            c,s=np.cos(theta),np.sin(theta)
            rot=np.array([[c,s,0],[-s,c,0],[0,0,1]])
            def view(v,t):
                return depth([((v-center)@rot,t,None)],'front',0,side,size,True)
            # Ignore hidden internal skin. Test the nearest face on the
            # body in each direction, including coverage along both flanks.
            layer=view(body.V,tri)
            mask=np.isfinite(layer)&(layer>=view(body.V,body.F)-1.e-5)
            seen+=int(mask.sum())
            bad+=int((mask&(view(p,g.T)<layer)).sum())
        if not seen:
            raise ValueError('invisible hide region')
        return round(100*bad/seen,3),bad,seen
    torso,limb,crown=map(measure,(tor,leg|arm|((body.part==0)&~tor),head))
    # Attachment gate, each side must approach its intended body part.
    target={'head':head,'glasses':head,'feet':leg,'upper':tor,'full':tor,
            'lower':leg,'accessory':tor}[g.kind]
    anchors=[]
    for side in (-1,1):
        region=body.V[target&(x*side>0)]
        points=p[p[:,0]*side>0]
        if not len(points):
            raise ValueError('missing garment side')
        anchors.append(float(cKDTree(region).query(points)[0].min()))
    return dict(hide_samples=sum(x[2] for x in (torso,limb,crown)),missed=sum(x[1] for x in (torso,limb,crown)),
                torso_pct=torso[0],limb_pct=limb[0],head_pct=crown[0],anchor_mm=round(1000*max(anchors),2))


def failures(gates):
    limits={'opposed':0,'stretch':4.,'source_stretch':4.,'crossings':0,'q_um':20.,'new_seams':0,'new_pinholes':0,
            'torso_pct':2.,'limb_pct':2.,'head_pct':2.,'anchor_mm':30.,
            'collapsed':0}
    failed=[key for key,val in limits.items() if gates[key]>val]
    if gates['gap_mm']<2:
        failed.append('gap_mm')
    return failed


def run(path,sex,src,out):
    if not sys.flags.isolated or not __debug__:
        raise ValueError('run python -I without -O')
    if out.exists() and any(out.iterdir()):
        raise ValueError('output must be empty')
    out.mkdir(parents=True,exist_ok=True)
    result=dict(verdict='FAIL',source=path.name,sex=sex,name=None,kit=None,kind=None,gates={},failed=[])
    g=body=None
    try:
        model=A.load(path)
        body=A.load_rig(src,sex)
        g=A.garment(model,body)
        result['kind']=g.kind
        result['model']=model['meta']
        result['notes']=g.notes
        start=holes(g.T)
        rawname=re.sub('[^a-z0-9]+','_',path.stem.lower()).strip('_') or 'garment'
        key=hashlib.sha256(model['V'].tobytes()+model['F'].tobytes()).hexdigest()[:8]
        name='af_'+rawname[:11]+'_'+key
        result['name']=name
        label=rawname.replace('_',' ').title()[:35]+' (import)'
        p=A.fit(g,body,model)
        # Identify open-back panels by actual coverage, independently of names.
        if g.kind=='upper':
            x,y,z=body.V.T
            back=np.flatnonzero((body.grp==1)&(y>.05)&(abs(x)<.09)&(z>.14)&(z<.25))
            g.notes['open_back']=bool(len(back) and B.ray_cover(body,p,g.T,idx=back)[back].mean()<.4)
        if g.kind in ('upper','full','lower'):
            premask=coverage(g,body,p)
            gap=premask['limb_pct' if g.kind=='lower' else 'torso_pct']
            if gap>2:
                g.notes['unlined_miss_pct']=gap
                A.line_opening(g,body)
                p=g.P
        result['donor']=K.donor(g,sex)[0]
        expected=holes(g.T)
        kit,*pack=K.write(out,g,body,name,label)
        p,gates=audit(kit,*pack,g)
        result['gates']=gates
        gates.update(A.metrics(g,body,p))
        gates.update(coverage(g,body,p))
        _,ids=np.unique(p,axis=0,return_inverse=True)
        loops,edges,small=holes(ids[g.T])
        v=p[g.T]
        area=A.norm(np.cross(v[:,1]-v[:,0],v[:,2]-v[:,0]))
        allowed_cuts={'upper':4,'lower':3,'feet':2}.get(g.kind,0) if g.notes.get('trim') else 0
        allowances=allowed_cuts+(2 if g.notes.get('lining_faces') else 0)
        gates.update(boundary_loops=loops,source_loops=start[0],small_loops=small,
                     new_pinholes=max(0,small-start[2])+max(0,loops-start[0]-allowances),
                     new_seams=abs(edges-expected[1])+abs(loops-expected[0]),
                     collapsed=int((area<1.e-14).sum()))
        result['failed']=failures(gates)
        if not result['failed']:
            result.update(verdict='PASS',kit=kit.name)
        else:
            kit.rename(out/'rejected')
    except Exception as e:
        result['failed']=[type(e).__name__+' '+str(e)]
        (out/'error.txt').write_text(traceback.format_exc())
        for f in out.glob('additem-*'):
            f.rename(out/'rejected')
    if g is not None and hasattr(g,'P'):
        fitpreview.write_png(out/'preview.png',fitpreview.views(body,p,g.T,result['verdict']=='PASS'))
    (out/'result.json').write_text(json.dumps(result,indent=2,allow_nan=False))
    return result


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('model',type=Path)
    ap.add_argument('--sex',choices=('mr1','fr1'),required=True)
    ap.add_argument('--src',type=Path,default=ROOT/'work/fitsrc')
    ap.add_argument('--out',type=Path)
    a=ap.parse_args()
    dest=a.out or ROOT/'work/autofit'/(a.model.stem+'-'+a.sex)
    r=run(a.model,a.sex,a.src,dest)
    print(json.dumps(r))
    return 0 if r['verdict']=='PASS' else 1


if __name__=='__main__':
    sys.exit(main())
