"""Read and edit only the base colour factors used in the active scene. Alpha stays as it is."""
import re
from tools.custom_rig import require,pick
from tools.model_shapes import title


def swatch(factor):
    require(isinstance(factor,list) and len(factor)==4 and
            all(type(x) in (int,float) and 0<=x<=1 for x in factor),'invalid material factor')
    def channel(x):
        v=12.92*x if x<=.0031308 else 1.055*x**(1/2.4)-.055
        return round(255*v)
    return ''.join('%02X'%channel(x) for x in factor[:3])


def linear(code):
    require(type(code) is str and re.fullmatch('[a-fA-F0-9]{6}',code),'expected six hex digits for a colour')
    def channel(n):
        v=n/255.
        return v/12.92 if v<=.04045 else ((v+.055)/1.055)**2.4
    return [channel(n) for n in bytes.fromhex(code)]


def catalog(doc,active):
    original=doc.get('materials',[])
    used=set()
    implicit=False
    total=0
    for n in sorted(active):
        node=doc['nodes'][n]
        if 'mesh' not in node:continue
        mesh=pick(doc['meshes'],node['mesh'])
        total+=len(mesh['primitives'])
        require(total<=1024,'too many primitives')
        for primitive in mesh['primitives']:
            if 'material' not in primitive:
                implicit=True
                continue
            index=primitive['material']
            pick(original,index)
            used.add(index)
    rows={}
    for key in sorted(used):
        mat=original[key]
        pbr=mat.get('pbrMetallicRoughness',{})
        factor=pbr.get('baseColorFactor',[1.]*4)
        rgb=swatch(factor)
        rows[str(key)]=dict(name=title(mat.get('name'),'Material '+str(key+1)),
                            colour=rgb,texture='baseColorTexture' in pbr)
    if implicit:rows['default']=dict(name='Default',colour='FFFFFF',texture=False)
    return rows


def parse(items):
    result={}
    for item in items:
        key,sep,value=item.partition('=')
        require(sep and key not in result and re.fullmatch('default|0|[1-9][0-9]{0,6}',key),
                'use one colour per material')
        rgb=value.removeprefix('#')
        linear(rgb)
        result[key]=rgb.upper()
    return result


def apply(materials,available,edits):
    """Materials includes the importer-created fallback in its final slot."""
    require(type(edits) is dict and edits.keys()<=available.keys(),'material missing from the selected scene')
    changes={}
    for key,value in edits.items():
        channels=linear(value)
        # Keep all of the original floating point precision on reset.
        if value.upper()!=available[key]['colour']:
            index=len(materials)-1 if key=='default' else int(key)
            changes[key]=(index,channels,value.upper())
    for index,channels,_ in changes.values():
        pbr=materials[index].setdefault('pbrMetallicRoughness',{})
        alpha=pbr.get('baseColorFactor',[1.]*4)[3]
        pbr['baseColorFactor']=channels+[float(alpha)]
    return {k:entry[2] for k,entry in changes.items()}
