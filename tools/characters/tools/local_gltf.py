"""Build a temporary GLB from a local glTF 2.0 model and its sidecars."""
import base64
from contextlib import contextmanager
import json
from pathlib import Path, PureWindowsPath
import re
import stat
import struct
import tempfile
from urllib.parse import unquote

LIMIT=256<<20
BIN_TYPES={'application/octet-stream','application/gltf-buffer'}
IMAGES={'.png':'image/png','.jpg':'image/jpeg','.jpeg':'image/jpeg','.webp':'image/webp','.bmp':'image/bmp'}
START={'image/png':b'\x89PNG\r\n\x1a\n','image/jpeg':b'\xff\xd8\xff','image/webp':b'RIFF','image/bmp':b'BM'}


def check(ok,reason):
    if not ok:raise ValueError(reason)


def local_file(root,uri,suffixes):
    check(type(uri) is str and 0<len(uri)<=2048,'invalid local reference')
    check(not re.search(r'%(?![0-9a-fA-F]{2})',uri),'invalid URI escape')
    uri=unquote(uri,errors='strict')
    while uri.startswith('./'):uri=uri[2:]
    check(not any(ord(x)<32 or x in '\\:?#*<>|"%' for x in uri),'expected a relative local file')
    pieces=uri.split('/')
    check(len(pieces)<=32 and all(p not in ('','.','..') and p.rstrip('. ')==p
          and not PureWindowsPath(p).is_reserved() for p in pieces),'unsafe glTF path')
    ext=Path(pieces[-1]).suffix.lower()
    check(ext in suffixes,'expected local BIN, PNG, JPEG or WebP sidecars')
    path=root
    for part in pieces:
        path=path/part
        try:s=path.lstat()
        except FileNotFoundError as e:raise ValueError('Missing glTF file: '+part) from e
        check(not stat.S_ISLNK(s.st_mode) and not getattr(s,'st_file_attributes',0)&0x400,
              'copy linked files into the model folder')
    check(stat.S_ISREG(s.st_mode) and path.resolve(strict=True).is_relative_to(root),'expected local data file')
    return path,ext


def resource(root,uri,image,remaining):
    check(type(uri) is str,'missing glTF resource')
    if uri.startswith('data:'):
        header,sep,encoded=uri.partition(',')
        mime=header[5:].split(';')[0]
        check(sep and header=='data:'+mime+';base64' and mime in (set(IMAGES.values()) if image else BIN_TYPES),
              'use a base64 BIN, PNG, JPEG or WebP resource')
        check(len(encoded)<=4*((remaining+2)//3),'combined glTF exceeds 256 MB')
        try:data=base64.b64decode(encoded,validate=True)
        except ValueError as e:raise ValueError('invalid glTF base64 data') from e
    else:
        path,ext=local_file(root,uri,IMAGES if image else {'.bin'})
        mime=IMAGES.get(ext)
        check(path.stat().st_size<=remaining,'combined glTF exceeds 256 MB')
        with path.open('rb') as stream:data=stream.read(remaining+1)
    check(0<len(data)<=remaining,'empty or oversized glTF resource')
    if image:
        # Files with the wrong ending are common. What counts is what is inside.
        mime=next((m for m,first in START.items() if data.startswith(first)),None)
        check(mime,'a texture is not a PNG, JPEG, WebP or BMP picture')
    return data,mime


def pack(model,resources=None,digest=None):
    root=model.parent.resolve(strict=True)
    check(not model.is_symlink() and model.is_file() and 0<model.stat().st_size<=LIMIT,'choose a local glTF up to 256 MB')
    import hashlib
    original=model.read_bytes()
    if digest is not None:check(hashlib.sha256(original).hexdigest()==digest,'glTF changed after review')
    j=json.loads(original.decode('utf-8-sig'))
    def read(uri,image,limit):
        data,mime=resource(root,uri,image,limit)
        if resources is not None and not uri.startswith('data:'):
            key=hashlib.sha256(uri.encode('utf-8')).hexdigest()
            value=hashlib.sha256(data).hexdigest()
            check(resources.setdefault(key,value)==value,'glTF side file changed while reading')
        return data,mime
    check(j['asset']['version']=='2.0','use glTF 2.0')
    buffers=j['buffers']
    views=j.get('bufferViews',[])
    images=j.get('images',[])
    check(0<len(buffers)<=128 and 0<len(views)<=32768 and len(images)<=256,'invalid glTF resource count')
    start=[]
    raw=bytearray()
    def pad():raw.extend(b'\0'*(-len(raw)%4))
    for buf in buffers:
        length=buf['byteLength']
        pad()
        check(type(length) is int and 0<length<=LIMIT-len(raw),'invalid glTF buffer size')
        data,_=read(buf['uri'],False,length)
        check(len(data)==length,'glTF buffer size mismatch')
        start.append(len(raw))
        raw.extend(data)
    original_count=len(views)
    for view in views:
        k=view['buffer']
        off=view.get('byteOffset',0)
        n=view['byteLength']
        check(type(k) is int and 0<=k<len(buffers) and type(off) is int and type(n) is int
              and 0<=off<off+n<=buffers[k]['byteLength'],'view outside original glTF buffer')
        check(not view.get('extensions'),'use uncompressed glTF buffer views')
        view.update(buffer=0,byteOffset=start[k]+off)
    from tools import intake
    intake.textures(j)
    intake.gloss(j)
    wanted=intake.colour_images(j)
    for k,image in enumerate(images):
        if 'uri' in image:
            check('bufferView' not in image,'ambiguous texture source')
            pad()
            if k not in wanted:
                # A character has no place for normal, roughness and other maps. They need not even be there.
                del image['uri']
                image.pop('mimeType',None)
                continue
            data,mime=read(image.pop('uri'),True,LIMIT-len(raw))
            image.update(mimeType=mime,bufferView=len(views))
            views.append(dict(buffer=0,byteOffset=len(raw),byteLength=len(data)))
            raw.extend(data)
        else:
            idx=image.get('bufferView')
            check(type(idx) is int and 0<=idx<original_count,'invalid texture reference')
    j['buffers']=[dict(byteLength=len(raw))]
    pad()
    doc=json.dumps(j,sort_keys=True,ensure_ascii=False,allow_nan=False,separators=(',',':')).encode('utf8')
    doc+=b' '*(-len(doc)%4)
    size=len(doc)+len(raw)+28
    check(len(doc)<=16<<20 and size<=LIMIT,'combined model exceeds 256 MB or has excessive metadata')
    return struct.pack('<4sIII4s',b'glTF',2,size,len(doc),b'JSON')+doc+struct.pack('<I4s',len(raw),b'BIN\0')+raw


@contextmanager
def assembled(model):
    if model.suffix.lower()!='.gltf':
        yield model
        return
    data=pack(model)
    with tempfile.TemporaryDirectory(prefix='character-lab-') as tmp:
        target=Path(tmp)/model.with_suffix('.glb').name
        with target.open('xb') as out:out.write(data)
        del data
        yield target
