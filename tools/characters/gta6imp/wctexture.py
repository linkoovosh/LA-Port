"""Diffuse atlas and BC1 texture payloads. No asset registration or TXD header.
The SW_4KB_S address order follows the local SixNG gfx10.rs decoder.
Only 2048-square 2D opaque atlases with all mips are supported.
"""
import io
import struct
import numpy as np
from PIL import Image

SIZE=2048
TILE=SIZE//4
PAD=8


def linear(x):
    return np.where(x<=.04045,x/12.92,((x+.055)/1.055)**2.4)


def srgb(x):
    x=x.clip(0,1)
    y=np.where(x<=.0031308,12.92*x,1.055*x**(1/2.4)-.055)
    return np.rint(255*y).astype('u1')


def sample_axis(lo,span,n,size,wrap,nearest):
    # Pixel centres in the destination match the UV remap, including
    # constant coordinates. Filter across repeat seams in linear light.
    from scipy.sparse import csr_matrix
    footprint=span*n/(size-1)
    taps=1 if nearest else min(16,max(1,int(np.ceil(footprint))))
    x=lo*n+np.arange(size)[:,None]*footprint
    x=x+((np.arange(taps)+.5)/taps-.5)*footprint
    if nearest:
        ix=np.floor(x).astype(int)
        weights=np.ones_like(x)
    else:
        left=np.floor(x-.5).astype(int)
        frac=x-.5-left
        ix=np.hstack((left,left+1))
        weights=np.hstack((1-frac,frac))/taps
    if wrap==10497:ix%=n
    elif wrap==33648:
        ix%=2*n
        ix=np.minimum(ix,2*n-1-ix)
    elif wrap==33071:ix=ix.clip(0,n-1)
    else:raise ValueError('unsupported sampler')
    rows=np.repeat(np.arange(size),ix.shape[1])
    return csr_matrix((weights.astype('f').ravel(),(rows,ix.ravel())),shape=(size,n))


def atlas_tile(dest, js, buf, material, uv, vertex_tint=None,region=None):
    """Bake repeats over each primitive's full UV rectangle. Keep seams split."""
    m=js['materials'][material]
    p=m['pbrMetallicRoughness']
    factor=np.array(p.get('baseColorFactor',[1,1,1,1]))
    if m.get('alphaMode','OPAQUE')!='OPAQUE':
        raise ValueError('atlas requires opaque materials')
    x,y,side=region or (material%4*TILE,material//4*TILE,TILE)
    if side not in (SIZE,TILE*2,TILE,TILE//2) or min(x,y)<0 or max(x,y)+side>SIZE or x%side or y%side:
        raise ValueError('invalid atlas region')
    if 'baseColorTexture' in p:
        texture=js['textures'][p['baseColorTexture']['index']]
        sampler=js['samplers'][texture['sampler']] if 'sampler' in texture else {}
        view=js['bufferViews'][js['images'][texture['source']]['bufferView']]
        start=view.get('byteOffset',0)
        img=Image.open(io.BytesIO(buf[start:start+view['byteLength']])).convert('RGB')
        lo,span=uv.min(0),np.ptp(uv,axis=0)
        # A constant texture coordinate samples one column or row of texels.
        t=np.divide(uv-lo,span,out=np.full(uv.shape,.5),where=span>0)
        # Resample full periods, preserving the material factor in linear light.
        padded=side-PAD*2
        shrinking=max(span*img.size)>padded
        nearest=sampler.get('minFilter' if shrinking else 'magFilter') in (9728,9984,9986)
        sx,sy=[sample_axis(lo[i],span[i],n,padded,sampler.get(key,10497),nearest)
               for i,(n,key) in enumerate(zip(img.size,('wrapS','wrapT')))]
        lin=np.empty((padded,padded,3),'f')
        lut=linear(np.arange(256,dtype='f')/255)
        pixels=np.asarray(img)
        # Only decode the rows actually used by this tile.
        rows=np.unique(sy.indices)
        reduced=sy[:,rows]
        for channel in range(3):
            filtered=np.empty((len(rows),padded),'f')
            for start in range(0,len(rows),256):
                block=rows[start:start+256]
                filtered[start:start+256]=(sx@lut[pixels[block,:,channel]].T).T
            lin[:,:,channel]=(reduced@filtered)*factor[channel]
        if vertex_tint is not None:
            lin*=vertex_tint(t)
    else:
        lin=np.broadcast_to(factor[:3],(side-2*PAD,side-2*PAD,3))
        t=np.full_like(uv,.5)
    dest[y:y+side,x:x+side]=np.pad(srgb(lin),((PAD,PAD),(PAD,PAD),(0,0)),mode='edge')
    return (t*(side-2*PAD-1)+PAD+.5+[x,y])/SIZE


def indices(i):
    """BC1 32 x 16 blocks/tile. Mip 5 starts the packed tail for this size."""
    w=max(1,512>>i)
    y,x=np.indices((w,w))
    if i>=5:
        # Tail origins (elements), gfx10::new_with_block_dim, bpe=8.
        ox,oy=[(16,0),(8,8),(0,12),(0,8),(8,4),(8,0),(0,4)][i-5]
        x,y=x+ox,y+oy
        off=0
    else:
        off=512+sum((512>>k)**2 for k in range(i+1,5))
    inside=sum(((axis>>n)&1)<<bit for bit,(axis,n) in enumerate(
        [(x,0),(y,0),(y,1),(x,1),(x,2),(y,2),(x,3),(y,3),(x,4)]))
    return off+512*((y//16)*max(1,w//32)+(x//32))+inside


def write_diffuse(rgb,dest):
    """Write PNG, complete linear DDS and tiled blocks. Re-read every mip."""
    assert rgb.shape==(SIZE,SIZE,3)
    im=Image.fromarray(rgb)
    im.save(dest/'diffuse.png')
    stream=bytearray()
    occupied=np.zeros(512+sum((512>>k)**2 for k in range(5)),bool)
    packed=np.zeros(len(occupied),'<u8')
    offsets=[]
    for i in range(12):
        s=SIZE>>i
        small=im.resize((s,s),Image.Resampling.LANCZOS) if i else im
        if s<4:
            small=Image.fromarray(np.pad(np.asarray(small),((0,4-s),(0,4-s),(0,0)),mode='edge'))
        f=io.BytesIO()
        small.save(f,format='DDS',pixel_format='DXT1')
        raw=f.getvalue()
        assert raw[:4]==b'DDS ' and raw[84:88]==b'DXT1'
        if not i:
            stream+=raw[:128]
            struct.pack_into('<I',stream,8,0xa1007)
            struct.pack_into('<I',stream,20,len(raw)-128)
            struct.pack_into('<I',stream,28,12)
            struct.pack_into('<I',stream,108,0x401008)
        p=indices(i).ravel()
        assert not occupied[p].any() and len(np.unique(p))==len(p)
        occupied[p]=True
        packed[p]=np.frombuffer(raw[128:],'<u8')
        offsets.append((len(stream),len(raw)-128))
        stream+=raw[128:]
    (dest/'diffuse.dds').write_bytes(stream)
    (dest/'diffuse.bc1.s4k').write_bytes(packed.tobytes())
    data=(dest/'diffuse.dds').read_bytes()
    tiled=np.fromfile(dest/'diffuse.bc1.s4k','<u8')
    for i,(start,n) in enumerate(offsets):
        assert tiled[indices(i)].tobytes()==data[start:start+n]
    decoded=np.asarray(Image.open(dest/'diffuse.dds').convert('RGB'))
    psnr=10*np.log10(255**2/np.mean((decoded.astype(float)-rgb)**2))
    # Catches a broken file. A busy pattern (knit, glitter, camouflage) loses fine colour in BC1, that is no reason to refuse it.
    assert psnr>12,'the texture did not survive its compression'
    if psnr<30:print('Fine colour detail of this texture is softened (%.0f dB).'%psnr)
    return dict(layout='BC1 SW_4KB_S',width=SIZE,height=SIZE,mips=12,bytes=tiled.nbytes,
                psnr_db=round(float(psnr),2),binding='UNBOUND')


def diffuse_slot(sys):
    """Locate the carrier's unique diffusetex (SixNG drawable.rs, export.rs)."""
    import re
    slots=[]
    def ptr(at):
        off=struct.unpack_from('<Q',sys,at)[0]-0x50000000
        if not 0<=off<len(sys):
            raise ValueError('invalid material pointer')
        return off
    for marker in re.finditer(b'atem',sys):
        sh=marker.start()-4
        if struct.unpack_from('<I',sys,sh)[0] not in (0x7574b09b,0x76c45dd8):
            continue
        pt=ptr(sh+32)
        tx=ptr(sh+16)
        for i in range(sys[pt+1]):
            if struct.unpack_from('<I',sys,pt+8+8*i)[0]==0xc8e8c282:
                slots.append(tx+8*i)
    if len(slots)!=1:raise ValueError('ambiguous diffuse map')
    return slots[0],ptr(slots[0])


def embed(raw,v,blocks,label):
    """GUESS W4. Offline prototype only. Use a direct embedded texture, not
    the default external reference. Runtime allocation fields remain unproven.
    Keep both virtual and physical regions within one block per region.
    """
    from . import writer as W
    sys=bytearray(raw[:v])
    gfx=bytearray(raw[v:])
    assert len(blocks)==2797568
    slot,tex=diffuse_slot(sys)
    key=W.u64(sys,tex+0x30)-0x50000000
    if W.u64(sys,key+8)!=0x614cf4e0a1a4fa8a or W.u32(sys,key+16)!=6:
        raise ValueError('unexpected carrier diffuse texture')
    start=W.align(len(gfx),0x10000)
    gfx+=bytes(start-len(gfx))+blocks
    gfx+=bytes(-len(gfx)%0x10000)
    assert v%16==0 and v+0x100<65536 and len(gfx)<0x10000000
    name=label.encode('ascii')+b'\0'
    if len(name)>0x88:raise ValueError('texture name too long')
    sys+=bytes(0x100)
    pm=W.u64(sys,8)-0x50000000
    assert sys[pm+8]==1 and sys[pm+9] in (1,2)
    sys[pm+9]=1
    struct.pack_into('<Q',sys,slot,0x50000000+v)
    struct.pack_into('<IHHI',sys,v+8,len(blocks)//8,8,8,0x980)
    struct.pack_into('<Q',sys,v+0x18,0x60000000+start)
    struct.pack_into('<QHHHBBBBB',sys,v+0x30,0x50000000+v+0x70,SIZE,SIZE,1,1,72,5,0,12)
    sys[v+0x78:v+0x78+len(name)]=name
    return bytes(sys+gfx),len(sys)


def extract(drawable):
    """Follow shader -> texture -> pixel pointer, checking allocation bounds."""
    from . import writer as W
    s=drawable.r.sys
    _,at=diffuse_slot(s)
    assert W.u16(s,at+12)==8 and W.u16(s,at+14)==8
    assert struct.unpack_from('<HHHBBBBB',s,at+56)==(2048,2048,1,1,72,5,0,12)
    off=drawable.r.gfx_off(W.u64(s,at+24))
    n=8*W.u32(s,at+8)
    assert off is not None and off%65536==0 and n==2797568
    assert all(x.gfx_off+x.bytes<=off for x in drawable.bufs)
    assert len(drawable.r.gfx)>=off+n
    return bytes(drawable.r.gfx[off:off+n])
