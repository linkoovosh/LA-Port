"""Resolve kit contents, default-state layers and masks from SixNG's wardrobe PSO."""
import json
from pathlib import Path

def master():
    objects=json.loads(Path('master/pso/packs/11ccb2000.json').read_bytes())['objects']
    def table(tag):
        return {x['KitName']:x for key,rows in objects.items() if key.endswith(tag) for x in rows}
    return table('f795e8ba'),table('a9d57751')

def chain(items,h):
    seen=set()
    while h in items and h not in seen:
        seen.add(h)
        item=items[h]
        state=next((s for s in item['States'] if s['StateName']==0x44e21c90),None)
        if state: yield state
        h=item['TemplateName']

def refine(rows,shop):
    items,kits=master()
    for r in rows.values():
        h=int(r['item'],16)
        # MSC1 has no variant field. Only admit positively single-state definitions.
        n=h
        seen=set()
        states=set()
        while n in items and n not in seen:
            seen.add(n)
            for st in items[n]['States']:
                states.add(st['StateName'])
                states.update(st.get('ToStateNames') or [])
            n=items[n]['TemplateName']
        r['single']=r['single'] and states=={0x44e21c90} and not n and h not in kits
        parts=['%08x'%p['KitName'] for p in kits.get(h,{}).get('IncludedKits',[])]
        r['parts']=parts
        if r['kind'] in (31,33) and parts:
            candidates=[shop[p] for p in parts if p in shop and shop[p].get('drawable')]
            if candidates:
                x=candidates[0]
                r.update(drawable=x['drawable'],guid=x.get('asset_guid'),style=x.get('styling',{}),
                         grooms=list(dict.fromkeys(c['drawable'] for c in candidates)))
                r['accessories']=[dict(drawable=c['drawable'],style=c.get('styling',{}))
                    for c in candidates[1:] if any(a in c['drawable'] for a in ('hairacc','bandana','hatcap'))]
                h=int(x['id'],16)
        states=list(chain(items,h))
        layer=next((s['KitLayer'] for s in states if s['KitLayer']),None)
        masked=next((s for s in states if s['35ff19d7']),None)
        if layer:
            r.update(layer='%08x'%layer,layer_source='master',hides=[],hides_sub=[])
        if masked:
            r['hides']=[['%08x'%k['Key'],k['Item']] for k in masked['35ff19d7']]
            r['hides_sub']=[['%08x'%k['Key'],v['Key'],v['Item']] for k in masked['3b7601de'] for v in k['Item']]
