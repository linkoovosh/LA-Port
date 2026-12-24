"""Atomic publication and exact-variant lookup for local MSC1 shards."""
from collections import defaultdict
import hashlib
import io
import json
import os
from pathlib import Path
import re
import struct
import shutil
import uuid

BODY = {'female':1, 'male':2, 'other':0}
LIMIT = 512 << 20


def digest(data):
    return hashlib.sha256(data).hexdigest()


def filehash(path):
    with open(path, 'rb') as f:
        return hashlib.file_digest(f,'sha256').hexdigest()


def encode(obj):
    return json.dumps(obj,sort_keys=True,separators=(',',':')).encode()


def atomic(path, data):
    path.parent.mkdir(parents=True,exist_ok=True)
    tmp = path.with_name(uuid.uuid4().hex+'.tmp')
    with tmp.open('xb') as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp,path)


def image(data, fmt):
    from PIL import Image
    if not 24 <= len(data) <= 262144:
        raise ValueError('Bad card length')
    with Image.open(io.BytesIO(data),formats=[fmt.upper()]) as im:
        if im.size != (192,192) or 'A' not in im.getbands() or not im.getchannel('A').getbbox():
            raise ValueError('Invalid or blank preview')
        im.load()


def fnv(blob):
    h = 2166136261
    for b in blob:
        h = (h ^ b)*16777619 & 0xffffffff
    return h


def assemble(images):
    if not 0 < len(images) <= 100000:
        raise ValueError('Invalid pack count')
    start = 8 + 20*len(images)
    data = bytearray(start)
    struct.pack_into('<4sI',data,0,b'MSC1',len(images))
    seen = {}
    for i,((b,h),blob) in enumerate(sorted(images.items())):
        if blob not in seen:
            if len(data)+len(blob)>LIMIT:
                raise ValueError('Pack exceeds 512 MiB. Choose WebP or fewer categories.')
            seen[blob] = len(data),len(blob),fnv(blob)
            data.extend(blob)
        struct.pack_into('<5I',data,8+i*20,b,h,*seen[blob])
    return data


def validate(data, fmt):
    magic,n = struct.unpack_from('<4sI',data)
    end = 8+20*n
    if magic!=b'MSC1' or not 0<n<=100000 or not end<=len(data)<=LIMIT:
        raise ValueError('Invalid pack header')
    result,seen = {},{}
    last = (-1,0)
    for b,h,off,size,total in struct.iter_unpack('<5I',data[8:end]):
        if b>2 or h==0 or (b,h)<=last or not 24<=size<=262144 or off+size>len(data):
            raise ValueError('Invalid key, order or bounds')
        if (off,size) not in seen:
            if off!=end:
                raise ValueError('Pack overlap or gap')
            end+=size
            blob=bytes(data[off:end])
            image(blob,fmt)
            seen[off,size]=fnv(blob)
        if seen[off,size]!=total:
            raise ValueError('Card checksum mismatch')
        last=b,h
        result[last]=off,size
    if end!=len(data):
        raise ValueError('Trailing pack data')
    return result


def current(folder, identity, previous=False):
    # The pointer authenticates the manifest against accidental corruption.
    try:
        token = (folder/('previous' if previous else 'current')).read_text('ascii')
        if not re.fullmatch('[a-f0-9]{64}',token):
            return None
        root = folder/token
        raw = (root/'manifest.json').read_bytes()
        if digest(raw)!=token:
            return None
        m = json.loads(raw)
        if m['identity']!=identity or not m['files']:
            return None
        for name,entry in m['files'].items():
            if not re.fullmatch(r'(?:states/[0-9a-f]{8}/)?stock\.msc',name):
                return None
            if filehash(root/name)!=entry['sha256']:
                return None
        return root
    except (OSError,ValueError,KeyError,TypeError):
        return None


def lookup(root, body, h, v):
    """No cross-variant fallback. Return encoded bytes or None."""
    name=f'states/{v:08x}/stock.msc'
    raw=(root/'manifest.json').read_bytes()
    if digest(raw)!=root.name:
        raise ValueError('Invalid manifest')
    m=json.loads(raw)
    if name not in m['files']:
        return None
    data=(root/name).read_bytes()
    if digest(data)!=m['files'][name]['sha256']:
        raise ValueError('Invalid pack')
    entry=validate(data,m['format']).get((body,h))
    if entry:
        off,n=entry
        return data[off:off+n]
    return None


def publish(folder,identity,fmt,rows,paths,missing,check):
    groups=defaultdict(dict)
    for k,row in sorted(rows.items()):
        b,h,v=k.split(':')
        key=BODY[b],int(h,16)
        if not key[1] or not re.fullmatch('[0-9a-f]{8}',v):
            raise ValueError('Bad preview key')
        groups['states/'+v+'/stock.msc'][key]=paths[k]
        if row['single'] and v=='44e21c90':
            groups['stock.msc'][key]=paths[k]
    if not groups:
        raise ValueError('No resolved items in this selection')
    files={}
    stage=folder/('pending-'+uuid.uuid4().hex)
    stage.mkdir(parents=True)
    for name,items in sorted(groups.items()):
        blobs={}
        for key,p in items.items():
            data=p.read_bytes()
            if digest(data)!=p.with_suffix('.sha').read_text('ascii'):
                raise ValueError('Cached card changed before packing')
            blobs[key]=data
        data=assemble(blobs)
        del blobs
        path=stage/name
        atomic(path,data)
        sha=digest(data)
        del data
        saved=path.read_bytes()
        if sha!=digest(saved) or validate(saved,fmt).keys()!=items.keys():
            raise ValueError('Pack failed readback')
        del saved
        files[name]=dict(sha256=sha,count=len(items))
    manifest=encode(dict(identity=identity,format=fmt,files=files,count=len(rows),unresolved=sorted(missing)))
    token=digest(manifest)
    atomic(stage/'manifest.json',manifest)
    if filehash(stage/'manifest.json')!=token:
        raise ValueError('Manifest failed readback')
    check()
    root=folder/token
    old=current(folder,identity)
    if old==root:
        shutil.rmtree(stage)
        return old
    if root.exists():
        root.rename(folder/('damaged-'+uuid.uuid4().hex))
    stage.rename(root)
    if old:
        atomic(folder/'previous',old.name.encode())
    atomic(folder/'current',token.encode())
    return root
