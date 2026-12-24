"""Game-independent tests of imported colour, lighting and UV seams."""
import io
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tools/characters'))
import pack
from gta6imp.wctexture import SIZE, sample_axis, srgb, linear
from tools.custom_rig import smoothing_groups
from tools.vertex_colour import adaptive_regions


def material(i):
    return dict(pbrMetallicRoughness=dict(baseColorTexture=dict(index=i)))


def layout():
    data=bytearray()
    views=[]
    for size in (8,32):
        buf=io.BytesIO()
        Image.new('RGB',(size,size)).save(buf,format='PNG')
        views.append(dict(byteOffset=len(data),byteLength=buf.tell()))
        data.extend(buf.getvalue())
    pos=np.eye(3)
    for n in range(1,14):
        doc=dict(materials=[material(i) for i in range(n)],
                 textures=[dict(source=int(i==n-1)) for i in range(n)],
                 images=[dict(bufferView=i) for i in range(2)],bufferViews=views)
        attrs=[(pos,np.array([[0,1,2]]),None,None,i) for i in range(n)]
        regs=adaptive_regions(attrs,np.arange(n),doc,data)
        assert len(regs)==n and regs[-1][2]==(SIZE if n==1 else SIZE//2)
        coverage=np.zeros((4,4),int)
        for x,y,side in regs:
            assert x%side==y%side==0 and max(x,y)+side<=SIZE
            coverage[y//512:(y+side)//512,x//512:(x+side)//512]+=1
        assert coverage.max()==1


def filtering():
    v=np.array([0.,1.])
    def sample(wrap,x,nearest=False):
        return sample_axis(x,0,2,9,wrap,nearest)@v
    assert np.allclose(sample(10497,-.25),1)
    assert np.allclose(sample(33648,-.25),0)
    assert np.allclose(sample(33071,1.25),1)
    assert np.allclose(sample(10497,0),.5)
    assert np.allclose(sample(10497,0,True),0)
    assert np.all(srgb(sample(10497,0))==188)
    assert np.array_equal(srgb(linear(np.arange(256)/255)),np.arange(256))
    # Eight cycles of a one-pixel stripe average to grey.
    assert np.allclose(sample_axis(0,1,16,3,10497,False)@np.tile(v,8),.5)


def shading():
    inv=np.array([1,1,1,2,2,2])
    g=smoothing_groups(inv,np.array([[1,0,0],[1,0,0],[0,1,0],[1,0,0],[0,0,0],[0,0,0]]))
    assert g[0]==g[1] and len(set(g))==5
    # Synthetic parameter table in noncanonical order.
    data=bytearray(512)
    struct.pack_into('<I4sQQ',data,0,0x7574b09b,b'atem',0x50000040,0)
    struct.pack_into('<Q',data,64,0x50000100)
    struct.pack_into('<Q',data,32,0x50000080)
    data[132]=4
    for i,k in enumerate([0x22f30325,0xa98e2243,0xf6712b81,0x6022028b]):
        struct.pack_into('<II',data,136+8*i,k,3|(i*4<<8)|((4 if i==3 else 1)<<22))
    struct.pack_into('<7f',data,256,1,1,1,1.5,1.5,28,28)
    out=pack.neutral_surface(data)
    assert np.allclose(struct.unpack_from('<7f',out,256),[0,.15,0,0,0,28,28])
    assert data[:256]==out[:256] and data[276:]==out[276:]
    for off in (0,136,140,259):
        bad=bytearray(data)
        bad[off]^=1
        try:pack.neutral_surface(bad)
        except ValueError:continue
        raise AssertionError('accepted a changed carrier')


layout()
filtering()
shading()
print('PASS adaptive tiles, linear filtering, wrap modes, smoothing groups, shader constants and rejection')
