"""Private offline FR1 writer. One model per material per level, one drawable root."""
import struct
from . import writer as W, autokit as K, cleanvest as CV, wctexture as T

SYS,GFX=0x50000000,0x60000000

def need(condition,why):
    if not condition:
        raise ValueError(why)

def ptr(s,i):
    value=W.u64(s,i)-SYS
    need(0<=value<len(s),'invalid drawable pointer')
    return value

def writeptr(s,i,value):
    struct.pack_into('<Q',s,i,SYS+value)

def lods(s,root):
    return [ptr(s,root+o) for o in range(80,112,8) if W.u64(s,root+o)]

def array(s,at,values):
    # Grow the pointer array at the end, leaving all surviving offsets stable.
    s.extend(bytes(-len(s)%16))
    target=len(s)
    s.extend(struct.pack('<%dQ'%len(values),*(SYS+x for x in values)))
    struct.pack_into('<QHH',s,at,SYS+target,len(values),len(values))

def combine(template,parts,stem,keys,neutral):
    """Only called with the digest-checked carrier from load_rig. No address
    discovery in imported bytes: relocate the original resource's pointer sites."""
    base=template.r.sys
    size=len(base)
    need(1<=len(parts)==len(keys)<=14 and len(set(keys))==len(keys),'material count or key collision')
    need(size%16==0 and size*len(keys)<65536,'system page overflow')
    root=ptr(base,ptr(base,48))
    shader_list=ptr(base,root+16)+16
    shader=ptr(base,ptr(base,shader_list))
    levels=lods(base,root)
    need(len(levels)==len(template.geos) and W.u32(base,shader_list+8)==65537,'unexpected carrier')
    models=[]
    for level in levels:
        m=ptr(base,ptr(base,level))
        need(W.u32(base,level+8)==65537 and W.u32(base,m+16)==65537,'expected single geometry')
        need(W.u16(base,ptr(base,m+32))==0,'unexpected shader index')
        models.append(m)
    reloc=[j for j in range(0,size,8) if SYS<=W.u64(base,j)<SYS+size]
    need(len(reloc)==(61 if len(levels)==2 else 47),'unrecognised carrier pointer layout')
    system=bytearray()
    physical=bytearray()
    bounds=[]
    for i,((raw,v),key) in enumerate(zip(parts,keys,strict=True)):
        need(v==size,'layout changed')
        off=len(system)
        d=W.Drawable(raw,v)
        s=neutral(raw[:v])
        slot,tex=T.diffuse_slot(s)
        ref=ptr(s,tex+48)
        need(W.u64(s,ref+8)==0x614cf4e0a1a4fa8a,'wrong donor')
        struct.pack_into('<Q',s,ref+8,key)
        for model in models:
            struct.pack_into('<H',s,ptr(s,model+32),i)
        for j in reloc:
            need(W.u64(s,j)==W.u64(base,j),'pointer changed during encoding')
            writeptr(s,j,ptr(base,j)+off)
        for bi,b in enumerate(d.bufs):
            physical.extend(bytes(-len(physical)%16))
            struct.pack_into('<Q',s,b.struct_off+24,GFX+len(physical))
            physical.extend(d.buf_bytes(bi))
        for gi,g in enumerate(d.geos):
            geo=d.geometry(gi)
            vertices=geo['pos']
            bounds.append((vertices.min(0),vertices.max(0)))
            # Override donor garment tint and secondary coordinates, as in pack.kit.
            fields={1:'5b5b10ff',4:'63165f16',12:'101010c8',13:'7e000000',15:'a71db616'}
            start=W.u64(s,d.bufs[g['vb']].struct_off+24)-GFX
            for stream,offset,_ in geo['header']['sections']:
                if stream in fields:
                    payload=bytes.fromhex(fields[stream])*geo['nv']
                    physical[start+offset:start+offset+len(payload)]=payload
        if i:
            # Discard duplicate container headers, names and LOD lists. Their
            # models, shader parameter blocks and buffers remain independent.
            s[:64]=bytes(64)
            s[root:root+0xb0]=bytes(0xb0)
            s[shader_list:shader_list+16]=bytes(16)
            for level in levels:s[level:level+16]=bytes(16)
            struct.pack_into('<I',s,ptr(base,32),0)
            name=ptr(base,root+0xa8)
            s[name:name+4]=bytes(4)
            end=s.index(0,name+4)
            s[name:end]=bytes(end-name)
        system.extend(s)
    array(system,shader_list,[shader+i*size for i in range(len(keys))])
    for level,model in zip(levels,models,strict=True):
        array(system,level,[model+i*size for i in range(len(keys))])
    system.extend(bytes(-len(system)%16))
    physical.extend(bytes(-len(physical)%65536))
    need(len(system)<65536 and len(physical)<GFX-SYS,'drawable block budget')
    system[ptr(system,8)+9]=1
    import numpy as np
    lo=np.min([b[0] for b in bounds],0)+[0,0,1]
    hi=np.max([b[1] for b in bounds],0)+[0,0,1]
    struct.pack_into('<12f',system,root+32,*((lo+hi)/2),float(np.linalg.norm(hi-lo)/2+1e-4),*lo,0,*hi,0)
    v=len(system)
    return W.loose_file(CV.rename(bytes(system+physical),v,K.CARRIER,stem),v)


def inspect(data,keys):
    """Read back from dictionary -> LOD -> model -> geometry and shader -> texture."""
    v,p=[W.u32(data,i)&0x7ffffff0 for i in (8,12)]
    need(W.rsc8_header(v,p)==data[:16] and len(data)==16+v+p,'invalid resource')
    d=W.Drawable(data[16:],v)
    s=d.r.sys
    root=ptr(s,ptr(s,48))
    groups=lods(s,root)
    n=len(keys)
    shaders=ptr(s,root+16)+16
    need(W.u32(s,shaders+8)==65537*n and len(d.geos)==n*len(groups),'missing shader or geometry')
    by_rec={g['record']-8:k for k,g in enumerate(d.geos)}
    seen=set()
    refs=set()
    for i,key in enumerate(keys):
        shader=ptr(s,ptr(s,shaders)+8*i)
        need(s[shader+4:shader+8]==b'atem','material tag')
        table=ptr(s,shader+32)
        slots=[k for k in range(s[table+1]) if W.u32(s,table+8+k*8)==0xc8e8c282]
        need(len(slots)==1,'missing colour input')
        tex=ptr(s,ptr(s,shader+16)+8*slots[0])
        need(W.u64(s,ptr(s,tex+48)+8)==key,'wrong texture key')
        for t in (shader,tex,ptr(s,shader+16),ptr(s,ptr(s,shader+8))):
            need(t not in refs,'shared material storage')
            refs.add(t)
    for level in groups:
        need(W.u32(s,level+8)==65537*n,'material missing in level')
        row=[]
        for i in range(n):
            model=ptr(s,ptr(s,level)+8*i)
            need(W.u32(s,model+16)==65537 and W.u16(s,ptr(s,model+32))==i,'wrong shader mapping')
            gi=by_rec[ptr(s,ptr(s,model+8))]
            need(gi not in seen,'reused geometry')
            seen.add(gi)
            row.append(gi)
        yield d,row
    need(len(seen)==len(d.geos),'unreferenced geometry')
