"""Bake store palette variants into separate GLBs when no layered preset exists."""
import collections, hashlib, re
from pathlib import Path
from export import six,save,read,glb

def bake(rows):
    root=Path('tints')
    root.mkdir(exist_ok=True)
    # A batch can have just one tint per drawable.
    groups=collections.defaultdict(dict)
    for key,x in rows.items():
        s=x['style']
        if not x['drawable'] or s.get('preset_colours') or not s.get('tint_rows') or x['slot'] in ('hair','beard'):continue
        spec=s['tint_palette']+':'+'.'.join(map(str,s['tint_rows']))
        groups[x['drawable']].setdefault(spec,[]).append(key)
    index={}
    save(root/'index.json',index)
    while groups:
        batch={d:groups[d].popitem() for d in list(groups)[:20]}
        groups={k:v for k,v in groups.items() if v}
        tag=','.join(d+'='+spec for d,(spec,_) in batch.items())
        path=root/hashlib.sha256(tag.encode()).hexdigest()[:16]/'parts.glb'
        path.parent.mkdir(exist_ok=True)
        try:
            if not path.exists():
                six('outfit','stockcards','--parts',','.join('^'+re.escape(d)+'$' for d in batch),'--tint',tag,'-o',path)
            doc=glb(path)
            found={m['name'].split('/')[0] for m in doc['meshes']}
            for d,(_,keys) in batch.items():
                if d in found:
                    for key in keys: index[key]=path.as_posix()
        except RuntimeError as e: print(str(e)[:180])
        save(root/'index.json',index)
        print('tints',len(index),flush=True)
