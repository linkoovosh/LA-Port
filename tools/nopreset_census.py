"""Offline census of clothing pieces without a material preset (garment_any round 2).

Reads the shop catalogue (stockcards/shops-clothing.json, SixNG export) and the people pieces
(stockcards/ped-variations-63b7010.json) and counts the pieces whose item data names no
GarmentPreset (class `no-preset` in the in-game census). Read only. Usage:
    python3 tools/nopreset_census.py [stockcards dir] [--list]
"""
import collections, json, os, sys

def main(argv):
    root = next((a for a in argv[1:] if not a.startswith('--')),
                os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'stockcards'))
    shop = json.load(open(os.path.join(root, 'shops-clothing.json')))['items']
    out = collections.OrderedDict()
    out['shop items'] = len(shop)
    hair = [i for i in shop if 'hair_preset' in (i.get('styling') or {})]
    clothes = [i for i in shop if 'hair_preset' not in (i.get('styling') or {})]
    preset = [i for i in clothes if 'preset' in i['styling']]
    nop = [i for i in clothes if 'preset' not in i['styling']]
    out['body hair (hair_preset, not clothing)'] = len(hair)
    out['clothing with a preset'] = len(preset)
    out['clothing without a preset (no-preset)'] = len(nop)
    pal = [i for i in nop if 'tint_palette' in i['styling']]
    flat = [i for i in nop if 'colour' in i['styling']]
    out['  no-preset with a tint palette (palette rows)'] = len(pal)
    out['  no-preset with a flat colour'] = len(flat)
    out['  no-preset with neither (texture or default block)'] = len([i for i in nop if 'tint_palette' not in i['styling'] and 'colour' not in i['styling']])
    # Same drawable worn with a preset by another item: the mesh is known to draw from the
    # per-piece block (e.g. c620dae0 / ad37e894 costumeanimal ws00), so route 2 can reach it.
    with_preset = {i['drawable'] for i in preset}
    sib = [i for i in nop if i['drawable'] in with_preset]
    out['  no-preset whose drawable has a preset variant (route 2 strong)'] = len(sib)
    out['  no-preset whose drawable has no preset variant (route 2 unknown)'] = len(nop) - len(sib)
    by_slot = collections.Counter(i['slot'] for i in nop)
    for k, v in sorted(by_slot.items()):
        out['  no-preset in ' + k] = v
    people = json.load(open(os.path.join(root, 'ped-variations-63b7010.json')))
    seen = {}
    for peds in people.values():
        for p in peds:
            for it in p['items']:
                if 'drawable' in it:
                    seen[it['item']] = it
    worn = [it for it in seen.values() if 'hair_preset' not in it and 'head' not in (it.get('tags') or {}).get('fb1d65c5', [])]
    out['people pieces with a drawable (unique items, no hair/head)'] = len(worn)
    out['  people pieces with a preset'] = len([it for it in worn if 'preset' in it])
    out['  people pieces without a preset'] = len([it for it in worn if 'preset' not in it])
    for k, v in out.items():
        print(f'{v:6d}  {k}')
    if '--list' in argv:
        for i in nop:
            s = i['styling']
            kind = 'palette' if 'tint_palette' in s else 'flat' if 'colour' in s else 'plain'
            print(i['id'], i['slot'], kind, 'sibling' if i['drawable'] in with_preset else '-', i['drawable'])
    return out

if __name__ == '__main__':
    main(sys.argv)
