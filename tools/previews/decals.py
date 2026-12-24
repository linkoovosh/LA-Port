"""Only extract logo textures requested by the mapped wardrobe."""
import json, os
from pathlib import Path
from export import read, save, six

def decorations(rows=None,prefix=''):
    if rows is None:rows=read('map.json')
    needed={int(d,16) for x in rows.values() if x['drawable'] for d in x['style'].get('decorations',[])}
    found={}
    for d in read(Path(os.environ['SIXNG_WORK'])/'index/ped_decorations.json')['decorations']:
        if d['name'] not in needed: continue
        layers=[]
        for a in d['layers']:
            if a['textures'] and a['textures'][0]:
                layers.append(dict(hash='%016x'%a['textures'][0],uv=a['uv'],zone=a['zone'],
                                   channel=a['record_uv'],opacity=a['opacity']))
        if layers: found['%08x'%d['name']]=layers
    save(prefix+'decor.json',found)
    todo={x['hash'] for layers in found.values() for x in layers if not Path('decals/'+x['hash']+'_m1.png').exists()}
    print('wanted',len(needed),'records',len(found),'textures',len(todo),flush=True)
    for i in range(4):
        if not todo:break
        table=json.loads(six('ttpf',f'decorations_{i}_3.ttpf'))['textures']
        ids=sorted(todo.intersection('%016x'%x['hash'] for x in table))
        for j in range(0,len(ids),120):
            block=ids[j:j+120]
            try:
                six('ttpf',f'decorations_{i}_3.ttpf','--hash',','.join(block),'--out','decals','--mip','1')
            except RuntimeError as e:
                print(str(e)[:150])
            for h in block:
                if Path(f'decals/{h}_m1.png').is_file(): todo.remove(h)
        print('store',i,'remaining',len(todo),flush=True)
    save(prefix+'missing-decals.json',sorted(todo))
