"""Check experimental outputs independently, with no game or file writes.
With an original GLB, sample each unmodified colour texture at triangle centres.
"""
import argparse
import hashlib
import io
import json
from pathlib import Path
import struct
import tempfile

import numpy as np
from scipy.ndimage import map_coordinates
from scipy.spatial import cKDTree
from PIL import Image

from multimaterial import md, tx, T, custom_rig, wc, normalize, require, W


def sample(im, uv, mode):
    pixels = np.asarray(im.convert('RGB'), float)
    xy = (uv*im.size-.5).T[::-1]
    return np.column_stack([map_coordinates(pixels[:,:,k], xy, order=1, mode=mode) for k in range(3)])


def trace_block(buf, keys, n):
    decoded = list(md.inspect(buf, keys))
    require(len(decoded)==n, 'missing detail level')
    return decoded


def negative_controls(buf, keys, levels):
    def rejected(data, ids):
        try:
            trace_block(data, ids, levels)
        except ValueError:
            return
        raise AssertionError('bad material assignment accepted')
    rejected(buf[:-16], keys)
    rejected(buf, keys[:-1])
    if len(keys)>1:
        rejected(buf, [keys[0]]*len(keys))
        rejected(buf, list(reversed(keys)))
    sys = buf[16:]
    root = md.ptr(sys, md.ptr(sys, 48))
    last = md.lods(sys, root)[-1]
    model = md.ptr(sys, md.ptr(sys, last)+8*(len(keys)-1))
    data = bytearray(buf)
    struct.pack_into('<H', data, 16+md.ptr(sys,model+32), len(keys))
    rejected(data, keys)


def validate(out):
    report = json.loads((out/'materials.json').read_bytes())
    for name,digest in report['hashes'].items():
        require(Path(name).name==name and wc.sha(out/name)==digest, 'file changed')
    parts = report['materials']
    keys = [int(part['key'],16) for part in parts]
    require(len(keys)==len(set(keys)) and len(keys)>0, 'duplicate or missing colour keys')
    stem = report['stem']
    require(Path(stem).name==stem,'invalid stem')
    pool = tx.Pool((out/(stem+'.ttpf')).read_bytes())
    require(list(pool.keys)==sorted(keys), 'incomplete bank')
    for ix in range(len(keys)):
        desc, images, _, _ = pool.read(ix)
        require(desc.fmt==72 and [im.size for im in images]==[(2048>>k,)*2 for k in range(10)], 'mip chain')
    for suffix,levels in (('+hi',1),('',2),('+lo',1)):
        blob = (out/(stem+suffix+'.zdd')).read_bytes()
        negative_controls(blob,keys,levels)
        for dr,row in trace_block(blob, keys, levels):
            for gi,part in zip(row,parts,strict=True):
                geo = dr.geometry(gi)
                require(len(geo['tris'])==part['faces'] and geo['normal_valid'].all(),'face or normal loss')
                require(np.isfinite(geo['uv0']).all() and np.isfinite(geo['pos']).all(),'invalid vertex')
            if suffix=='+hi':
                high = dr,row
    return report, pool, high


def compare(source, reference, report, pool, high):
    require(wc.sha(source)==report['source_sha256'], 'wrong source')
    require(not report['credit'].get('clothes'), 'compare an undressed export')
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp)/'model.glb'
        normalize(source,src)
        doc, raw, _, attrs, _, _ = custom_rig.adapt(src,wc.NAMES)
        obj = custom_rig.prepare(src)
    pos,_ = wc.retarget(obj, wc.A.load_rig(reference.resolve(),'fr1'))
    xyz = pos[obj.inv]
    uv = np.vstack([r[2] for r in attrs]).astype(float)
    ids = np.repeat([r[-1] for r in attrs], [len(r[0]) for r in attrs])
    require(len(uv)==len(xyz) and sum(len(r[1]) for r in attrs)==len(obj.faces),
            'source needed vertex filtering, cannot compare')
    dr,row = high
    errors = []
    for gi,part in zip(row, report['materials'],strict=True):
        idx = part['index']
        mat = doc['materials'][idx]['pbrMetallicRoughness']
        require(mat.get('baseColorFactor',[1]*4)==[1]*4,'comparison requires unmodified base colour')
        # Match physical corners, including seam UVs. Do not assume packing order.
        used = ids==idx
        original = uv[used]
        span = np.ptp(original,axis=0)
        t = np.divide(original-original.min(0),span,out=np.full_like(original,.5),where=span>0)
        packed = (t*(T.SIZE-2*T.PAD-1)+T.PAD+.5)/T.SIZE
        geo = dr.geometry(gi)
        dist,match = cKDTree(np.c_[xyz[used],packed]).query(np.c_[geo['pos'],geo['uv0']])
        require(dist.max()<.0001,'unexpected corner mapping')
        tri = geo['tris']
        t = doc['textures'][mat['baseColorTexture']['index']]
        smp = doc['samplers'][t['sampler']] if 'sampler' in t else {}
        require(smp.get('wrapS',10497)==smp.get('wrapT',10497),'mixed sampling axes')
        view = doc['bufferViews'][doc['images'][t['source']]['bufferView']]
        start = view.get('byteOffset',0)
        data = raw[start:start+view['byteLength']]
        require(hashlib.sha256(data).hexdigest()==Path(part['images']['baseColorTexture']['file']).stem,
                'original image changed')
        with Image.open(io.BytesIO(data)) as image:
            ref = sample(image,original[match[tri]].mean(1),{10497:'grid-wrap',33071:'nearest',33648:'reflect'}[smp.get('wrapS',10497)])
        image = pool.read(pool.keys.index(int(part['key'],16)))[1][0]
        errors.append(abs(sample(image,geo['uv0'][tri].mean(1),'nearest')-ref).mean(1))
    error = np.concatenate(errors)
    require(len(error)==report['triangles'],'missing triangles')
    print('RGB mean absolute error on 0-255 scale',round(float(error.mean()),4),'samples',len(error))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output',type=Path)
    parser.add_argument('--compare',nargs=2,metavar=('SOURCE','REFERENCE'),type=Path)
    args=parser.parse_args()
    result=validate(args.output)
    if args.compare:
        compare(*args.compare,*result)
    print('PASS offline bank, materials, four levels and corrupt input rejection',args.output)
