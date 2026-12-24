"""Compare a local Kerosene source tree to Modmee without importing or executing it."""
import argparse
import json
from pathlib import Path
import re

src=Path(__file__).resolve().parents[1]/'source/src'

def check(condition,detail):
    if not condition:
        raise ValueError(detail)

def read_unique(pattern,text):
    rows=re.findall(pattern,text)
    data={int(k,16):tuple(map(int,v)) for k,*v in rows}
    check(len(data)==len(rows) and len(data)==6311,'unrecognized catalogue or duplicate IDs')
    return data

def audit(folder):
    local=read_unique(r'\{0x([A-Fa-f0-9]+)U, (\d+), \d+, \d+, (\d+)\}',
                      (src/'wardrobe.inc').read_text())
    def reference(path):
        f=folder/path
        return (f if f.exists() else folder/f.name).read_text(encoding='utf-8')
    remote=read_unique(r'\{0x([A-Fa-f0-9]+)u, (\d+), \d+, \d+, (\d+), \d+, (\d+)\}',
                       reference('src/wardrobe_catalog.inc'))
    check(local.keys()==remote.keys(),'catalogue item IDs differ')
    mismatches=[f'{h:08x}' for h,(k,sex) in local.items() if k!=remote[h][2]]
    check(not mismatches,f'functional kind conflicts: {mismatches}')
    narrower=sum(1 for h,(k,s) in local.items() if s==0 and remote[h][1]!=0)
    check(not any(s and s!=remote[h][1] for h,(k,s) in local.items()),'opposite body restrictions')
    print(f'PASS {len(local)} IDs and functional kinds. {narrower} broader fit flags in Modmee, '
          f'{sum(x[0]!=x[2] for x in remote.values())} display categories differ.')
    # Use only actual shared IDs. Unnamed categories are hex slot IDs.
    names={name:int(raw,16) for raw,name in re.findall(
        r'^\s*\d+\s+([0-9A-F]{8})\s+(\w+)',reference('research/wardrobe/metaped_categories.txt'),re.M)}
    check([names.get(k) for k in ('heads','eyes','hair')]==[0x378ad10c,0xea24b45e,0x864b03ae],
          'head, eye or hair category changed')
    slots={int(h,16):int(sl,16) for h,sl in re.findall(
        r'\{0x(\w+)u, 0x(\w+)u\}',(src/'people_slots.inc').read_text())}
    check(len(slots)==3562,'incomplete adult slot table')
    kits=json.loads(reference('tools/re/wardrobe_audit/npc_kit_items.json'))
    overlap=set()
    basketball=set()
    for piece in kits:
        h=int(piece['item'],16)
        if 'a_m_y_aa_basketball_casual_mixed_mid_00' in piece['models']:
            basketball.add((h,int(piece['pack'],16)))
        if h not in slots: continue
        label=piece['metaped_category']
        expected=names.get(label)
        if expected is None and re.fullmatch('[0-9a-fA-F]{8}',label): expected=int(label,16)
        check(slots[h]==expected,f'conflicting slot for {h:08x}: {label}')
        overlap.add(h)
    check(len(overlap)>=261,'reference overlap unexpectedly low')
    print(f'PASS {len(overlap)} shared adult NPC piece slots across {len(kits)} kit rows.')
    print(f'Basketball Casual male 00: {len(basketball)} item/variant pairs for '
          f'{len({p[0] for p in basketball})} unique items. No face identification inferred.')

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reference',type=Path)
    audit(parser.parse_args().reference)
