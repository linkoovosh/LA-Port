"""Write newly named additem parts and verify each on disk.
GUESS for 1.0.2.1: sorted u32 tables referenced by the model's joint count
are joint identifiers, addressable by the vertex joint lanes. They agree
across body sections, unlike the local lane numbers. Animation unverified.
"""
import hashlib
import json
import re
import struct
import numpy as np
from scipy.spatial import cKDTree
from . import cleanvest as CV, convert as C, drawable as D, writer as W
from .name64 import name64


# Catalog records present both in the local streamed kit index and the owner's
# wardrobe dump. One base state each, except for the 4-state outer vest.
# These select layer rules and materials, not skeletons or per-asset offsets.
DONORS = {
 'specssquare':(('4dc56ee4','005_regular_ws00'),('0b54bd31','001_regular_ws00')),
 'hatbucket':(('0f101adb','000_regular_ws00'),('e0015283','000_regular_ws00')),
 'shoesflipflops':(('8b7838ce','006_low_fh'),('158174ae','007_low_fh')),
 'shortsjeans':(('76cfa829','000_slim_lw_mid'),('e2955ec1','018_slim_hw_high')),
 'backpacktank':(('23a7d962','000_regular_ws00'),('a31df94a','000_regular_ws00')),
 'tanktopcasual':(('4336a5cf','001_regular_un'),('28948af1','023_disheveled_un')),
 'gilethivis':(('d8e81250','000_regular'),('a788022a','000_regular')),
}
# One non-cloth layout with sorted 72-entry tables in all four detail levels,
# no GM_* garment simulation nodes, no secondary cloth joint stream.
CARRIER='giletlifevest_mr1_000_regular_c_full_ws20'


def donor(g,sex):
    host={'head':'hatbucket','glasses':'specssquare','feet':'shoesflipflops',
          'accessory':'backpacktank','lower':'shortsjeans','full':'tanktopcasual',
          'upper':'tanktopcasual'}[g.kind]
    if g.notes.get('flat') or g.notes.get('open_back'):
        host='gilethivis'
    kit,suffix=DONORS[host][int(sex=='fr1')]
    base='_'.join((host,sex,suffix))
    parts=['c_full','c_alt_00','o_full','o_alt_00'] if host=='gilethivis' else ['full']
    return kit,{base+'_'+p:['%016x'%name64(base+'_'+p)] for p in parts}


def palettes(dr):
    s=dr.r.sys
    sizes=[W.u16(s,r['record']+36) for r in dr.geos]
    rows=[]
    for off in range(4,len(s)-28,8):
        n=W.u16(s,off)
        if n not in sizes or W.u32(s,off-4)!=0x10001 or W.u16(s,off+2)!=1:
            continue
        a=dr.r.sys_off(W.u64(s,off+20))
        if a is None or a+4*n>len(s) or any(dr.r.sys_off(W.u64(s,off+k)) is None for k in (4,12)):
            continue
        table=np.frombuffer(s,'<u4',n,a)
        if np.all(table[1:]>table[:-1]):
            rows.append(table)
    if [len(a) for a in rows]!=sizes:
        raise ValueError('unknown joint table layout in '+dr.name)
    return rows


def native_weights(d):
    geo=d.geometry(0)
    palette,=palettes(d)
    cols=[]
    for slot in [6,7]:
        if slot not in geo['raw']:
            continue
        idx,_=C._joint_ids(geo,slot+2)
        wt=np.frombuffer(geo['raw'][slot][1],'u1').reshape(idx.shape)
        if idx[wt>0].max()>=len(palette):
            raise ValueError('invalid body skin')
        cols.append((palette[np.where(wt>0,idx,0)],wt))
    joints,weights=map(np.hstack,zip(*cols))
    if not np.all(weights.sum(1)==255):
        raise ValueError('body weights do not sum to 255')
    return joints,weights


def skinning(g,b):
    """Weight the nearby native body nodes, fair on welded garment topology.
    Build one palette shared by all LODs, and project to 8 or 4 lanes."""
    J,Wt=map(np.vstack,zip(*(native_weights(d) for d in b.parts)))
    which={'head':[2],'glasses':[2],'accessory':[0],'feet':[1],
           'upper':[0,1],'lower':[0,1],'full':[0,1]}[g.kind]
    valid=np.isin(b.part,which)
    if g.kind=='accessory':
        valid &= b.grp!=0x3b
    if g.kind in ('head','glasses'):
        # Rigid accessories should not move with eyebrows, eyelids or the jaw.
        rear=valid&(b.V[:,2]>b.V[:,2].max()-.075)&(b.V[:,1]>0)
        bone=np.unique(J[rear])
        mass=np.bincount(np.searchsorted(bone,J[rear]).ravel(),Wt[rear].ravel())
        hashes=np.array([bone[mass.argmax()]])
        field=np.ones((len(g.P),1))
    else:
        tree=cKDTree(b.V[valid])
        dist,idx=tree.query(g.P,k=16)
        idx=np.flatnonzero(valid)[idx]
        q=J[idx]
        hashes,local=np.unique(q,return_inverse=True)
        a=np.exp(-(dist**2-dist[:,:1]**2)/(.018**2*2))
        a/=a.sum(1,keepdims=True)
        field=np.zeros((len(g.P),len(hashes)))
        np.add.at(field,(np.arange(len(g.P))[:,None,None],local.reshape(q.shape)),a[:,:,None]*Wt[idx]/255.)
        # Track peak as well as aggregate weight, so a small cuff retains its bones.
        score=field.max(0)+field.mean(0)*20
        pick=np.sort(np.argsort(-score)[:72])
        hashes,field=hashes[pick],field[:,pick]
        if field.sum(1).min()<.25:
            raise ValueError('72 joints cannot carry this garment')
        field=CV._solver(g.P,g.edges,.012)(field)
    # Fill unused table positions only with entries from the selected rig.
    pad=np.setdiff1d(np.unique(J),hashes)[:72-len(hashes)]
    table=np.sort(np.r_[hashes,pad])
    if len(table)!=72:
        raise ValueError('incomplete rig')
    field/=field.sum(1,keepdims=True)
    rows={}
    for k in (4,8):
        ids=np.argsort(-field,axis=1,kind='stable')[:,:k]
        top=np.take_along_axis(field,ids,1).clip(min=0)
        q=top*(255/top.sum(1,keepdims=True))
        w=np.floor(q).astype(int)
        w+=np.argsort(np.argsort(w-q,axis=1),axis=1)<255-w.sum(1,keepdims=True)
        rank=np.argsort(-w,axis=1,kind='stable')
        ids=np.searchsorted(table,hashes[np.take_along_axis(ids,rank,1)])
        w=np.take_along_axis(w,rank,1)
        pad=((0,0),(0,k-w.shape[1]))
        rows[k]=(np.pad(ids,pad,mode='edge').astype('u1'),np.pad(w,pad).astype('u1'))
    return table,rows


def joaat(s):
    h=0
    for c in s.lower().encode():
        h=((h+c)*1025)&0xffffffff
        h^=h>>6
    h=h*9&0xffffffff
    return ((h^(h>>11))*32769)&0xffffffff


def encode(g,b):
    table,rows=skinning(g,b)
    ref=b.load(CARRIER+'+hi').geometry(0)
    sample,uv=CV.swatch(ref,g.U)
    # Two-sided headroom for float32 decode followed by re-encode. On
    # small accessories a world-space ulp can exceed one 24-bit step.
    box=np.stack((g.P.min(0)-1.e-5,g.P.max(0)+1.e-5))
    base,step=D.fit_quantiser(D.model_to_slots(box,1))
    posq=D.encode_positions(D.model_to_slots(g.P,1),base,step)
    slots,_=D.decode_positions(bytes(128)+posq.tobytes(),dict(nv=len(posq),base=base,step=step))
    quant=D.slots_to_model(slots,1).astype(np.float32).astype(float)
    ids,tri,N,tan=CV.frames(quant[g.ids],g.F,uv)
    indices=g.ids[ids]
    pos=quant[indices]
    if max(len(pos),len(tri))>65535:
        raise ValueError('u16 limit after frame splits')
    blobs={}
    for suffix in ('+hi','','+lo'):
        dr=b.load(CARRIER+suffix)
        if len(dr.geos)!=(2 if not suffix else 1):
            raise ValueError('unknown carrier LOD layout')
        for gi,(r,pal) in enumerate(zip(dr.geos,palettes(dr))):
            pal[:]=table
            geo=dr.geometry(gi)
            if geo['header']['mode']!=1 or geo['raw'][8][0]!=0x25:
                raise ValueError('unexpected geometry format')
            j,w=rows[8 if 7 in geo['raw'] else 4]
            attrs={}
            for slot,(fmt,data) in geo['raw'].items():
                if slot in (6,7,8,9):
                    a=(w if slot<=7 else j)[indices,4*(slot%2):4*(slot%2)+4]
                elif slot==2:
                    a=D.octa_encode(N,np.frombuffer(ref['raw'][2][1],'<u4')[sample])
                elif slot in (11,19):
                    a=tan
                elif slot==3 and fmt==0x28:
                    a=np.rint(uv[ids]*8192).clip(-32768,32767).astype('<i2')
                elif slot==17:
                    # GUESS. Preserve opaque LOD-specific auxiliary words.
                    near=cKDTree(geo['pos']).query(quant)[1]
                    a=np.frombuffer(data,'u1').reshape(geo['nv'],-1)[near[indices]]
                else:
                    if ref['raw'][slot][0]!=fmt:
                        raise ValueError('material layout mismatch')
                    a=np.repeat(np.frombuffer(ref['raw'][slot][1],'u1').reshape(ref['nv'],-1)[sample:sample+1],
                                len(pos),axis=0)
                attrs[slot]=a.tobytes()
            vb=W.encode_blob(dr.buf_bytes(r['vb']),len(pos),attrs,posq[indices],base,step)
            ib,info=W.build_ib(dr.buf_bytes(r['ib']),tri,pos)
            if info['nremap']>65535:
                raise ValueError('u16 meshlet remap overflow')
            dr.set_geometry(gi,vb,ib,info,len(pos),pos=pos)
        raw,v,_=dr.write()
        blobs[suffix]=(raw,v)
    return blobs,indices,tri,table,rows


def write(folder,g,b,name,label):
    kit,parts=donor(g,b.sex)
    tag=b.sex[0]
    garment='modmee_imp_'+name+'_'+tag
    manifest={}
    files=folder/('additem-'+name)
    files.mkdir()
    src=folder/'stream'
    src.mkdir()
    spec=dict(name=name,label=label,items=[dict(tag=tag,sex=1 if tag=='m' else 2,
                                              donor=kit,src=str(src.resolve()),parts=parts)])
    (folder/'kit.json').write_text(json.dumps(spec,indent=2))
    plan=['item '+tag,'label '+label,'kit %08x %s'%(joaat(garment),garment),'donor '+kit,
          'sex '+str(spec['items'][0]['sex'])]
    blobs,indices,tri,table,rows=encode(g,b)
    for part,old in parts.items():
        token=re.search(r'_((?:[co]_)?(?:full|alt_\d+))$',part)[1]
        dest=garment+'_'+token
        for suffix,(raw,v) in blobs.items():
            source=part+suffix
            stem=dest+suffix
            # Raw triples and kit.json are also usable with the existing mkaddon.py.
            source_data=CV.rename(raw,v,CARRIER,part)
            (src/(source+'.zdd')).write_bytes(W.loose_file(source_data,v))
            data=W.loose_file(CV.rename(source_data,v,part,dest),v)
            (files/(stem+'.zdd')).write_bytes(data)
            plan.append('file %s.zdd %d'%(stem,len(data)))
            manifest[stem]=dict(sha256=hashlib.sha256(data).hexdigest(),bytes=len(data),
                                header=data[:16].hex(),src=source+'.zdd')
        plan.append('map %s %s %016x'%(old[0],dest,name64(dest)))
    plan.append('end')
    (files/'additem.txt').write_text('\n'.join(plan)+'\n',encoding='ascii',newline='\n')
    (files/'manifest.txt').write_text(json.dumps(manifest,indent=1))
    return files,indices,tri,table,rows
