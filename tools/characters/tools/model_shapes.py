"""Select position morphs on active mesh instances before fitting a model."""
import base64
import hashlib
import json
import math
import re
import sys
import unicodedata
import zipfile
from tools.custom_rig import pick,require


def title(raw,fallback):
    if not isinstance(raw,str):return fallback
    clean=''.join(c if not unicodedata.category(c).startswith('C') else ' ' for c in raw[:256])
    return ' '.join(clean.split())[:72] or fallback


def catalog(doc,active):
    available={}
    for node_id in sorted(active):
        node=doc['nodes'][node_id]
        if 'mesh' not in node:continue
        mesh=pick(doc['meshes'],node['mesh'])
        prim=mesh['primitives']
        require(0<len(prim)<=256,'invalid primitive count')
        count=len(prim[0].get('targets',[]))
        require(count<=256 and all(len(p.get('targets',[]))==count for p in prim),
                'inconsistent shape count in one mesh')
        if not count:continue
        weights=node.get('weights',mesh.get('weights',[0.]*count))
        require(isinstance(weights,list) and len(weights)==count,'invalid number of morph weights')
        group=title(node.get('name'),title(mesh.get('name'),'Object '+str(node_id+1)))
        extra=mesh.get('extras')
        labels=extra.get('targetNames') if isinstance(extra,dict) else None
        for i,weight in enumerate(weights):
            if not any('POSITION' in p['targets'][i] for p in prim):continue
            require(type(weight) in (int,float) and abs(weight)<=8,'invalid morph weight')
            label=labels[i] if isinstance(labels,list) and i<len(labels) else None
            name=title(label,'Shape '+str(i+1))
            available[f'{node_id}/{i}']=(group+'  ·  '+name,float(weight))
            require(len(available)<=4096,'too many editable shapes')
    return available


def parse(entries):
    values={}
    for entry in entries:
        key,sep,raw=entry.partition('=')
        require(sep and raw and len(raw)<=32 and key not in values,'expected one value per node/shape')
        try:value=float(raw)
        except ValueError:raise ValueError('expected a numeric shape value') from None
        require(math.isfinite(value) and abs(value)<=8,'shape value outside -8 to 8')
        values[key]=value
    return values


def preview_settings(path,digest):
    """Read only the settings in a previously checked local preview."""
    from tools.lab_package import FORMAT,SEGMENTED
    require(path.is_file() and not path.is_symlink() and 0<path.stat().st_size<=200<<20,
            'choose a local preview package')
    require(isinstance(digest,str) and re.fullmatch('[0-9a-f]{64}',digest),'missing preview checksum')
    with path.open('rb') as stream:
        require(hashlib.file_digest(stream,'sha256').hexdigest()==digest,'the preview package changed')
        stream.seek(0)
        with zipfile.ZipFile(stream) as archive:
            members=archive.infolist()
            require(1<=len(members)<=4096,'invalid preview package')
            manifests=[m for m in members if m.orig_filename=='lab.json']
            require(len(manifests)==1,'expected one preview manifest')
            info=manifests[0]
            require(0<info.file_size<=1<<20 and info.compress_size<=2<<20 and not info.flag_bits
                    and info.compress_type==zipfile.ZIP_DEFLATED,'invalid preview manifest')
            raw=archive.read(info)
    doc=json.loads(raw)
    require(isinstance(doc,dict) and doc.get('format') in (FORMAT,SEGMENTED)
            and isinstance(doc.get('fits'),dict) and doc['fits']
            and doc['fits'].keys()<={'mr1','fr1'},'invalid saved rigs')
    meta=doc.get('credit')
    require(isinstance(meta,dict) and meta.get('rig_source') in ('Estimated from geometry','Authored skin'),
            'invalid saved skeleton')
    rigs=tuple(r for r in ('mr1','fr1') if r in doc['fits'])
    return rigs,meta['rig_source']=='Estimated from geometry',settings(meta)


def previous(path,digest,rigs,static):
    saved,estimated,values=preview_settings(path,digest)
    require(set(saved)==set(rigs),'this preview uses different rigs')
    require(estimated==static,'this preview uses a different skeleton')
    return values


def settings(meta):
    """Accept only the numeric controls used by both presets and variations."""
    expected=meta.get('sha256')
    require(isinstance(expected,str) and re.fullmatch('[0-9a-f]{64}',expected),'missing model checksum')
    scene=meta.get('scene')
    require(scene is None or (type(scene) is int and 0<=scene<1024),'invalid saved scene')
    edits=meta.get('shapes',{})
    require(isinstance(edits,dict) and len(edits)<=1024 and
            all(re.fullmatch('(?:0|[1-9][0-9]{0,3})/(?:0|[1-9][0-9]{0,2})',k)
                and type(v) in (float,int) and abs(v)<=8
                for k,v in edits.items()),'invalid saved shape settings')
    colours=meta.get('material_colours',{})
    require(isinstance(colours,dict) and len(colours)<=256 and
            all(re.fullmatch('default|0|[1-9][0-9]{0,6}',k) and isinstance(v,str) and
                re.fullmatch('[0-9A-F]{6}',v) for k,v in colours.items()),'invalid saved material colours')
    # The source name and paths in a package are never used for file access.
    return expected,scene,edits,colours


def restore_scene(doc,scene):
    count=len(doc.get('scenes',[]))
    if count<2:
        require(scene is None,'saved scene is missing')
        return None
    require(scene is not None and scene<count,'saved scene is missing')
    print('RESTORED',scene,sep='\t',flush=True)
    return scene


def choose(rows,previous=None,materials=None,stored=None):
    if previous is not None:
        require(rows or materials,'this scene has no editable shapes')
        require(previous.keys()<=rows.keys(),'a saved shape is missing from this scene')
    if materials is not None:
        require(0<len(materials)<=256,'invalid material list')
        require(not stored or stored.keys()<=materials.keys(),'a saved material is missing from this scene')
    elif not rows:
        print('Reading model without editable shapes',flush=True)
        return {}
    require(len(rows)<=1024,'too many shapes for the desktop picker')
    fields=[]
    for key,(label,weight) in rows.items():
        text=base64.b64encode(label.encode('utf8')).decode('ascii')
        saved='' if previous is None else ','+str(previous.get(key,weight))
        fields.append(f'{key},{weight},{text}{saved}')
    if materials is not None:
        for key,m in materials.items():
            label=m['name']+('  ·  Texture' if m['texture'] else '  ·  Solid')
            text=base64.b64encode(label.encode('utf8')).decode('ascii')
            code=m['colour']
            saved='' if previous is None else ','+(stored or {}).get(key,code)
            fields.append(f'c{key},{code},{text}{saved}')
    print('SHAPES',*fields,sep='\t',flush=True)
    reply=sys.stdin.readline(65537)
    require(0<len(reply)<=65536 and reply.endswith('\n'),'incomplete shape selection')
    reply=reply.strip()
    if reply=='cancel':raise SystemExit(3)
    if reply=='default':return {} if materials is None else ({},{})
    require(reply.startswith('set '),'invalid shape selection')
    entries=reply[4:].split()
    if materials is None:return parse(entries)
    from tools import model_palette
    return (parse([x for x in entries if not x.startswith('c')]),
            model_palette.parse([x[1:] for x in entries if x.startswith('c')]))


def describe(rows):
    print(json.dumps({k:dict(name=v[0],weight=v[1]) for k,v in rows.items()},indent=2))
    raise SystemExit(0)


def apply(doc,active,edits):
    if edits is None:return {}
    available=catalog(doc,active)
    if callable(edits):edits=edits(available)
    require(type(edits) is dict,'invalid shape list')
    updates={}
    for key,value in edits.items():
        require(key in available,'shape is missing in this scene')
        require(type(value) in (float,int) and abs(value)<=8,'invalid morph weight')
        if value==available[key][1]:continue
        n,i=map(int,key.split('/'))
        node=doc['nodes'][n]
        mesh=doc['meshes'][node['mesh']]
        count=len(mesh['primitives'][0]['targets'])
        if 'weights' not in node:node['weights']=list(mesh.get('weights',[0.]*count))
        node['weights'][i]=float(value)
        updates[key]=float(value)
    return updates
