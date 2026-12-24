# SPDX-License-Identifier: GPL-3.0-or-later
"""Tiled BC1 pool writer and verification reader."""
from pathlib import Path
import sys, hashlib, io, argparse, json, zipfile, re
# SPDX-License-Identifier: GPL-3.0-or-later
# Python port of the Xbox 2D BC path of RageLib / SparkIV 3fed303,
# TtpfPool.cs and Rpf9TextureDictionary.cs (ported from rpf9-explorer).
# Free software under GNU GPL v3 or later. No warranty, including fitness
# or merchantability. See ../../LICENSE.
import struct,zlib,bisect
from dataclasses import dataclass
from PIL import Image
import numpy as np

def up(n,k): return (n+k-1)//k*k
SMALL={8:(1,-1,-2,2,3,-3,4,-4,5),16:(-1,-2,1,2,-3,3,-4,4)}
LARGE={8:(1,-1,2,3,-2,-3,4,-4,5,-5,6,-6,7),16:(1,-1,2,-2,-3,3,-4,4,-5,5,-6,6)}
PAGES={**{x:x for x in range(1,9)},10:12,11:16,12:24,13:32,14:48,15:64,16:128,21:18,22:80,23:96,24:144,26:272,27:384,28:528}
@dataclass
class Record:
    a:int
    b:int
    c:int
    d:int
    def __post_init__(self):
        a,b,c,d=self.a,self.b,self.c,self.d
        self.w,self.h=(a&16383)+1,(a>>14&16383)+1
        self.packed,self.non,self.fmt=a>>28,b&7,b>>3&127
        self.depth,self.dim,self.mode=(b>>10&2047)+1,b>>21&3,b>>23
        self.base,self.meta=(c&2097151)*4096,c>>21
        self.mips=self.packed+self.non
        self.tile=4096 if self.mode&6 else 65536
        self.eb=8 if self.fmt in (71,72,80,81) else 16
        assert self.depth==self.dim==1 and self.fmt in (71,72,77,78,98,99)
        assert 1<=self.mips<=max(self.w,self.h).bit_length()
        assert self.base not in (0,2097151*4096)
        self.chunks=[]
        if self.meta or d:
            assert not (d>>9&1023)
            codes=[((d<<11|self.meta)>>(5*k))&31 for k in range(4)]
            for code in codes:
                if not code:break
                self.chunks.append(PAGES[code])
            assert self.chunks and not any(codes[len(self.chunks):])
            g,pad=d>>19&3,d>>21
            if self.non==1: assert not g and not pad and self.mode in (4,5,36)
            else:
                assert self.non==3 and len(self.chunks)>=2
                assert ((g==1 and self.mode in (2,4) and len(self.chunks)==3 and self.chunks[0]+pad==16)
                  or (g==2 and self.mode in (4,5,36) and sum(self.chunks[:2])+pad==16)
                  or (g==3 and self.mode in (6,7,38) and sum(self.chunks[:2])+pad==8))
        else: assert self.mode in (0,1,2,32,34)

def stream_spans(desc,size):
    # Pages in the independent mip reads, from both stock pedestrian banks.
    # A compressed row must start and end on the same boundaries as those reads.
    if desc.chunks:
        spans=desc.chunks
    elif desc.a==0x71ffc7ff and desc.b==0x200243 and desc.d==desc.meta==0:
        spans=[16,32,128,512]
    else:
        raise ValueError('Unverified layout')
    assert sum(spans)*4096==size and all(0<n<=512 for n in spans)
    return spans

def surface(r):
    small=r.tile==4096
    half,max_tail=(6,8) if small else (8,12)
    log=r.eb.bit_length()-1
    bw,bh=1<<(half-log//2),1<<(half-(log+1)//2)
    assert bw*bh*r.eb==r.tile
    mw,mh=(8,4) if r.eb==8 else (4,4)
    ew,eh=(r.w+3)//4,(r.h+3)//4
    m=[]
    for i in range(r.mips):
        w,h=(ew+(1<<i)-1)>>i,(eh+(1<<i)-1)>>i
        if r.mips>1 and w<=bw//2 and h<=bh and r.mips-i<=max_tail: break
        m.append([up(w,bw),up(w,bw)*up(h,bh)*r.eb,0,0,0])
    tail=len(m)
    size=r.tile if tail<r.mips else 0
    for level in reversed(m):
        level[2]=size
        size+=level[1]
    for i in range(tail,r.mips):
        e=max_tail-1-i+tail
        pos=16<<e if e>6 else e<<8
        xy=lambda bit:sum(((pos>>(bit+2*k))&1)<<k for k in range(6))
        m.append([bw,r.tile,0,xy(9)*mw,xy(8)*mh])
    assert 0<size<=256*1024**2
    if r.chunks: assert sum(r.chunks)*4096==size
    indices=[]
    for i,(pitch,length,base,tx,ty) in enumerate(m):
        xblocks=(max(1,r.w>>i)+3)//4
        yblocks=(max(1,r.h>>i)+3)//4
        y,x=np.indices((yblocks,xblocks))
        # TiledOffset in element units, omitting the low log2(eb) zero bits
        off=(y//bh*(pitch//bw)+x//bw)*(r.tile//r.eb)
        for bit,s in enumerate((SMALL if small else LARGE)[r.eb]):
            off|=((((x+tx) if s>0 else (y+ty))>>(abs(s)-1))&1)<<bit
        assert off.max()*r.eb<length
        indices.append(off.ravel()+base//r.eb)
    allidx=np.concatenate(indices)
    assert len(np.unique(allidx))==len(allidx) and allidx.max()<size//r.eb
    return size,indices,m

class Pool:
    def __init__(self,b):
        magic,n,v=struct.unpack_from('<4sIQ',b)
        assert magic==b'RDS5' and v>>56==22 and 3<=n<=1000002
        self.b=b
        self.rows=[((u&0x3ffffff)*256,(u>>30&0x3fffff)*4096,u>>26&15,u>>52) for u, in struct.iter_unpack('<Q',b[16:16+8*n])]
        self.starts=[row[1] for row in self.rows]
        assert self.starts[-1]==v&((1<<56)-1)
        ix=up(16+8*n,256)
        assert self.rows[0][0]==ix and self.rows[0][1]==0
        magic,ver,self.n,area=struct.unpack_from('<4s3I',b,ix)
        assert magic==b'ETPF' and ver==634 and 0<self.n<=250000 and area>=self.n*16
        assert up(16+area+32*self.n,4096)==self.starts[1]
        assert self.rows[1][0]==ix+self.starts[1]+self.rows[0][3]*256
        assert len(b) in (self.rows[1][0],self.rows[-1][0])
        self.desc=list(struct.iter_unpack('<4I',b[ix+16:ix+16+16*self.n]))
        self.keys=struct.unpack_from('<%dQ'%self.n,b,ix+16+16*self.n)
    def read(self,i,slice_data=None):
        r=Record(*self.desc[i])
        size,indices,levels=surface(r)
        end=next(((t[2]&2097151)*4096 for t in self.desc[i+1:] if (t[2]&2097151)*4096!=r.base),self.starts[-1])
        assert end==r.base+size
        j,k=[bisect.bisect_left(self.starts,t) for t in (r.base,end)]
        assert self.starts[j]==r.base and self.starts[k]==end
        spans=[(self.starts[v+1]-self.starts[v])//4096 for v in range(j,k)]
        if r.chunks or (r.a==0x71ffc7ff and r.b==0x200243): assert spans==stream_spans(r,size)
        origin=self.rows[j][0]
        buf=self.b[origin:self.rows[k][0]] if slice_data is None else slice_data
        assert len(buf)==self.rows[k][0]-origin
        data=bytearray()
        for v in range(j,k):
            off,start,codec,pad=self.rows[v]
            nxt,stop,*_=self.rows[v+1]
            part=buf[off-origin:nxt-origin-pad]
            if codec==8:
                z=zlib.decompressobj()
                part=z.decompress(part,stop-start+1)
                assert z.eof and not z.unused_data and not z.unconsumed_tail
            elif codec:raise ValueError('BCPack unsupported: '+str(codec))
            assert len(part)==stop-start
            data.extend(part)
        assert len(data)==size
        images=[]
        for l,ix in enumerate(indices):
            linear=np.frombuffer(data,dtype='V%d'%r.eb)[ix].tobytes()
            images.append(Image.frombytes('RGBA',(max(1,r.w>>l),max(1,r.h>>l)),linear,'bcn',(1 if r.eb==8 else 7 if r.fmt in (98,99) else 3,)))
        return r,images,levels,self.rows[j:k]

sha=lambda b:hashlib.sha256(b).hexdigest()
def encode(im):
    f=io.BytesIO()
    im.save(f,'DDS',pixel_format='DXT1')
    b=f.getvalue()
    assert b[84:88]==b'DXT1'
    return np.frombuffer(b,dtype='V8',offset=128)
