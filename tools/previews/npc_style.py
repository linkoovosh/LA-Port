"""Bind per-item texture substitutions and non-layered tints to NPC meshes."""
import collections
import hashlib
import re
from pathlib import Path
from decals import decorations
from export import read,save,six,glb

def bake(rows,prefix='npc-'):
    decorations(rows,prefix)
    root=Path(prefix+'tints')
    root.mkdir(exist_ok=True)
    groups=collections.defaultdict(list)
    for k,r in rows.items():
        if not r['drawable'] or r['slot'] in ('hair','beard'):continue
        s=r['style']
        spec=s.get('tint',{}).get('spec','') if not s.get('preset_colours') else ''
        remaps=tuple(sorted(map(tuple,s.get('tex_remap',[]))))
        if spec or remaps:groups[r['drawable'],spec,remaps].append(k)
    index={};failures={}
    def run(batch):
        tag=hashlib.sha256(repr(batch).encode()).hexdigest()[:16]
        dst=root/tag/'parts.glb'
        dst.parent.mkdir(exist_ok=True)
        args=['outfit','stockcards','--parts',','.join('^'+re.escape(d)+'$' for d,s,r in batch),'-o',dst,'--lod','0']
        tints=[d+'='+s for d,s,r in batch if s]
        texture=sorted({a+'='+b for d,s,r in batch for a,b in r})
        if tints:args+=['--tint',','.join(tints)]
        if texture:args+=['--tex-remap',','.join(texture)]
        try:
            if not dst.exists():six(*args)
            doc=glb(dst)
            meshes={m['name'].split('/')[0] for m in doc['meshes']}
            for k in batch:
                for key in groups[k]:
                    if k[0] in meshes:index[key]=dst.as_posix()
                    else:failures[key]='no mesh'
        except (RuntimeError,ValueError,AssertionError) as e:
            if len(batch)>1:
                n=len(batch)//2
                run(batch[:n]);run(batch[n:])
            else:
                for key in groups[batch[0]]:failures[key]=str(e)[:140]
        save(root/'index.json',index);save(root/'failed.json',failures)
        print('NPC tints',len(index),'failed',len(failures),flush=True)
    todo=list(groups)
    while todo:
        # Never mix two variants of a drawable or conflicting old -> new texture substitutions.
        names=set();remap={};batch=[];later=[]
        for key in todo:
            d,s,changes=key
            if len(batch)>=18 or d in names or any(a in remap and remap[a]!=b for a,b in changes):
                later.append(key);continue
            names.add(d);remap.update(changes);batch.append(key)
        run(batch)
        todo=later
    save(root/'index.json',index)
