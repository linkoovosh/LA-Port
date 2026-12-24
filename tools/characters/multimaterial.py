"""Experimental offline multi-material character conversion. No installer."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import struct
import tempfile
import zlib

import numpy as np
from PIL import Image
import pack
from pack import W, T, tx, name64, require
from gta6imp import multidraw as md
from prepare_character import read, write
from tools import wholechar as wc, custom_rig, skinning, layers
from tools.local_gltf import assembled


def normalize(source, target):
    doc, data = read(source)
    ext = 'KHR_materials_pbrSpecularGlossiness'
    for m in doc.get('materials', []):
        old = m.get('extensions', {}).get(ext)
        if old is None:
            continue
        require(old.get('specularFactor') == [0, 0, 0] and 'specularGlossinessTexture' not in old,
                'Specular-glossiness maps require a separate shader')
        p = dict(baseColorFactor=old.get('diffuseFactor', [1]*4), metallicFactor=0, roughnessFactor=1)
        if 'diffuseTexture' in old:
            p['baseColorTexture'] = old['diffuseTexture']
        m['pbrMetallicRoughness'] = p
        del m['extensions'][ext]
    for key in ('extensionsRequired','extensionsUsed'):
        if ext in doc.get(key, []):
            doc[key].remove(ext)
    for node in doc['nodes']:
        if node.get('name','').startswith('mixamorig:'):
            node['name'] = re.sub(r'_\d+$', '', node['name'])
    write(target, doc, data)


def encoded(rgb):
    desc = tx.Record(0x71ffc7ff, 0x200243, 1, 0)
    size, indexes, _ = tx.surface(desc)
    raw = np.zeros(size//8, 'V8')
    level = T.linear(rgb.astype('f')/255)
    for i, ix in enumerate(indexes):
        side = T.SIZE >> i
        if i:
            level = level.reshape(side,2,side,2,3).mean(axis=(1,3))
        raw[ix] = tx.encode(Image.fromarray(T.srgb(level) if i else rgb))
    return raw.tobytes()


def write_bank(records, out):
    # One keyed entry per material. The header and the stream table grow
    # independently at 16-byte and 256-byte boundaries.
    n = len(records)
    require(1 <= n <= 14, 'Material budget exceeded')
    area = tx.up(24*n, 16) + 16
    header = bytearray(4096)
    struct.pack_into('<4sIII', header, 0, b'ETPF', 634, n, area)
    desc = tx.Record(0x71ffc7ff, 0x200243, 1, 0)
    page, chunks = 1, []
    for i,(key,blob) in enumerate(sorted(records.items())):
        struct.pack_into('<4I',header,16+16*i,desc.a,desc.b,page,0)
        struct.pack_into('<Q',header,16+16*n+8*i,key)
        start = 16+area+32*i
        header[start:start+32] = hashlib.sha256(struct.pack('<Q',key)+blob).digest()
        off = 0
        for pages in tx.stream_spans(desc,len(blob)):
            chunks.append((page,zlib.compress(blob[off:off+4096*pages],6)))
            page += pages
            off += pages*4096
    rows = len(chunks)+2
    start = tx.up(16+8*rows,256)
    buf = bytearray(start)+header
    struct.pack_into('<4sIQQ',buf,0,b'RDS5',rows,(22<<56)|page*4096,start//256)
    for i,(offset,chunk) in enumerate(chunks,1):
        pad = (-len(chunk))%256
        struct.pack_into('<Q',buf,16+i*8,len(buf)//256|(8<<26)|(offset<<30)|(pad<<52))
        buf.extend(chunk)
        buf.extend(bytes(pad))
    struct.pack_into('<Q',buf,16+(rows-1)*8,len(buf)//256|(page<<30))
    out.write_bytes(buf)
    reread = tx.Pool(out.read_bytes())
    require(list(reread.keys)==sorted(records),'texture directory mismatch')
    for i,key in enumerate(reread.keys):
        r, images, _, spans = reread.read(i)
        require(len(images)==10 and r.fmt==72,'texture format')
        payload = b''.join(zlib.decompress(buf[pos:reread.rows[reread.starts.index(virtual)+1][0]-pad])
                           for pos,virtual,_,pad in spans)
        require(payload==records[key],'texture payload changed')


def build(source, reference, out, clothes=()):
    require(__debug__, 'run with assertions enabled')
    parts, records = [], {}
    # Distinct garments and their texture overrides must never alias a bare bank.
    inputs = [[wc.sha(c.path), c.mode, c.joint, c.virtual, c.geometry,
               wc.sha(c.texture) if c.texture else None] for c in clothes]
    identity = json.dumps([wc.sha(source),inputs],separators=(',',':')).encode()
    stem = 'mm_surface_'+hashlib.sha256(identity).hexdigest()[:16]
    def split(obj, doc, raw, attrs, used):
        uv = np.vstack([a[2] for a in attrs])[used].astype(float)
        ids = np.repeat([a[-1] for a in attrs], [len(a[0]) for a in attrs])[used]
        tri = ids[obj.faces]
        require(np.all(tri==tri[:,:1]),'cross-material triangle')
        obj.surface = tri[:,0]
        require(len(set(obj.surface))<=14,'Maximum 14 materials')
        for number in sorted(set(obj.surface.tolist())):
            mask = ids==number
            mat = doc['materials'][number]
            require(mat.get('alphaMode','OPAQUE')=='OPAQUE','Transparent material needs an alpha-capable shader')
            p = mat['pbrMetallicRoughness']
            key = name64(stem+'_base_'+str(number))
            require(key and key not in records,'texture key collision')
            rgb = np.empty_like(obj.atlas)
            uv[mask] = T.atlas_tile(rgb,doc,raw,number,uv[mask],region=(0,0,T.SIZE))
            records[key] = encoded(rgb)
            meta = dict(index=number,name=mat['name'],key='%016x'%key,
                        faces=int((obj.surface==number).sum()),source=mat,
                        layer=int(obj.layer[obj.inv[mask][0]]) if obj.layer is not None else 0)
            # Preserve originals including extra maps. Only base colour is
            # sampled by this drawable profile. No guessed material classes.
            maps = {}
            for role,info in {**mat,**p}.items():
                if not role.endswith('Texture') or not isinstance(info,dict):
                    continue
                tex = doc['textures'][info['index']]
                img = doc['images'][tex['source']]
                view = doc['bufferViews'][img['bufferView']]
                begin = view.get('byteOffset',0)
                blob = raw[begin:begin+view['byteLength']]
                digest = tx.sha(blob)
                path = out/(digest+('.png' if img['mimeType']=='image/png' else '.jpg'))
                if not path.exists():
                    path.write_bytes(blob)
                require(wc.sha(path)==digest,'source texture changed')
                with Image.open(io.BytesIO(blob)) as im:
                    maps[role]=dict(file=path.name,size=im.size,sampler=doc['samplers'][tex['sampler']] if 'sampler' in tex else {})
            meta['images']=maps
            parts.append(meta)
        obj.uv=uv
    with tempfile.TemporaryDirectory() as tmp:
        model=Path(tmp)/'source.glb'
        normalize(source,model)
        obj=custom_rig.prepare(model,clothes=clothes,reference=reference,surfaces=split)
    rig=wc.A.load_rig(reference.resolve(),'fr1')
    points,_=wc.retarget(obj,rig)
    if clothes:
        layers.settle(obj,points,refine=True)
    obj.w,stats=skinning.check(points,obj.inv[obj.faces],obj.w,False)
    skin=wc.weights(obj,rig)
    box=np.stack([points.min(0)-1e-5,points.max(0)+1e-5])
    frames=wc.surface_frames(obj,points,box)
    keys=list(records)
    write_bank(records,out/(stem+'.ttpf'))
    blocks=[]
    for part in parts:
        selection=obj.surface==part['index']
        require(np.all(obj.layer[obj.inv[obj.faces[selection]]]==part['layer']) if clothes else True,'mixed layers')
        blobs,ind,tri,table,rows,mesh,local,order=wc.encode_part(obj,rig,points,skin,box,selection,frames)
        require(np.array_equal(ind[tri],mesh.ids[mesh.F]),'corner order changed')
        blocks.append((blobs,ind,tri,table,rows,mesh))
    error=0
    levels=0
    for suffix in ('+hi','','+lo'):
        name=stem+suffix
        template=rig.load(wc.K.CARRIER+suffix)
        data=md.combine(template,[b[0][suffix] for b in blocks],stem,keys,pack.neutral_surface)
        path=out/(name+'.zdd')
        path.write_bytes(data)
        raw=path.read_bytes()
        wc.K.base_offset(raw,name)
        for dr,indices in md.inspect(raw,keys):
            levels+=1
            palettes=wc.K.palettes(dr)
            for i,gi in enumerate(indices):
                _,ind,tri,table,rows,mesh=blocks[i]
                g=dr.geometry(gi)
                require(np.array_equal(palettes[gi],table) and np.array_equal(g['tris'],tri),'wrong material or bones')
                error=max(error,float(np.linalg.norm(g['pos']-mesh.P[ind],axis=1).max()))
                require(error<2e-5 and np.max(abs(g['uv0'][tri]-mesh.U[mesh.F]))<.000062,'geometry or UV drift')
                n=8 if 7 in g['raw'] else 4
                for k,expected in zip((8,6),rows[n]):
                    values=np.hstack([np.frombuffer(g['raw'][k+j][1],'u1').reshape(-1,4) for j in range(n//4)])
                    require(np.array_equal(values,expected[ind]),'changed skinning')
                wc.checks.check_geo(dr,gi,dict(import_v=len(ind)),len(tri))
    require(levels==4 and sum(p['faces'] for p in parts)==len(obj.faces),'incomplete material coverage')
    report=dict(status='OFFLINE ONLY',stem=stem,source_sha256=wc.sha(source),credit=obj.credit,
                triangles=len(obj.faces),skipped=obj.skipped,levels=levels,materials=parts,rig=stats,
                max_position_error_um=error*1e6,hashes={p.name:wc.sha(p) for p in out.iterdir()})
    (out/'materials.json').write_text(json.dumps(report,indent=2,allow_nan=False))
    print('PASS',stem,len(parts),'independent materials',len(obj.faces),'triangles',levels,'levels',round(error*1e6,3),'um')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('reference',type=Path)
    parser.add_argument('output',type=Path)
    for flag in ['fit-native','native-texture','native-anchor','fit-clothing','accessory']:
        parser.add_argument('--'+flag,action='append',default=[])
    args=parser.parse_args()
    garments=layers.options(list(map(Path,args.fit_clothing)),args.fit_native,args.accessory,args.native_texture,args.native_anchor)
    require(not args.output.exists(),'Choose a fresh output folder')
    with assembled(args.source) as src, tempfile.TemporaryDirectory(dir=args.output.parent) as temp:
        ready=Path(temp)/'bundle'
        ready.mkdir()
        build(src,args.reference,ready,garments)
        require(not args.output.exists(),'Output already exists')
        ready.rename(args.output)
