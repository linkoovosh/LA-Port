"""Render the shipped ZDD triangles, skin and diffuse map after readback. Offline."""
from pathlib import Path
import sys, json, hashlib, io, struct
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import numpy as np
from PIL import Image,ImageFont,ImageDraw
from gta6imp import writer as W,autokit as K
from gta6imp.wctexture import extract
from scipy.spatial.transform import Rotation
from tools.wholechar import PARTS,sha,segment_names

def untile(blocks):
    # Independent inverse using vicerpf texture.rs order and Morton tail slots.
    src=np.frombuffer(blocks,'<u8')
    tiled=src.reshape(-1,512)
    lut=np.empty((16,32),int)
    for n in range(512):
        x=y=0
        for bit,axis in enumerate('xyyxxyxyx'[::-1]):
            value=(n>>(8-bit))&1
            if axis=='x': x=x*2+value
            else:y=y*2+value
        lut[y,x]=n
    tiles=tiled[:,lut]
    mip=[]
    for i in range(7):
        morton=(8,6,5,4,3,2,1)[i]
        x=8*((morton>>1&1)+2*(morton>>3&1))
        y=4*((morton&1)+2*(morton>>2&1))
        size=max(1,16>>i)
        mip.append(tiles[0,y:y+size,x:x+size].tobytes())
    start=1
    for d in (32,64,128,256,512):
        end=start+d*d//512
        mip.insert(0,tiles[start:end].reshape(d//16,d//32,16,32).transpose(0,2,1,3).copy().tobytes())
        start=end
    assert start==len(tiles)
    return b''.join(mip)
