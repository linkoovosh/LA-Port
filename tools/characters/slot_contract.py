"""FR1 slot contract shared by the offline converter and the two C++ targets.

Run this module with --write after editing slots.json. Normal imports only read it.
"""
import json
from pathlib import Path
import re

from gta6imp.autokit import joaat
from gta6imp.name64 import name64

ROOT = Path(__file__).resolve().parent
VERSION = 1
RIG = 'fr1'


def unique_keys(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'Duplicate slot field {key}')
        result[key] = value
    return result


def load(path=ROOT / 'slots.json'):
    doc = json.loads(path.read_text(encoding='utf-8'), object_pairs_hook=unique_keys)
    if (type(doc) is not dict or doc.keys() != {'version', 'rig', 'slots'} or
            type(doc['version']) is not int or doc['version'] != VERSION or doc['rig'] != RIG):
        raise ValueError('Expected character slot schema 1 for FR1')
    rows = doc['slots']
    if type(rows) is not list or len(rows) != 8:
        raise ValueError('Expected eight character slots')
    identifiers, kits, seeds = set(), set(), set()
    for i, row in enumerate(rows):
        if type(row) is not dict or row.keys() != {'i', 'stem', 'kit', 'mesh', 'names', 'keys', 'seed'}:
            raise ValueError(f'Unexpected fields in slot {i}')
        stem, seed = row['stem'], row['seed']
        if (type(row['i']) is not int or row['i'] != i or type(stem) is not str or
                not re.fullmatch(r'modmee_imp_wc_i39s_[a-f0-9]{16}_fr1', stem) or
                type(seed) is not str or not re.fullmatch(r'[a-zA-Z0-9_]{1,64}', seed) or seed in seeds):
            raise ValueError(f'Invalid identity in slot {i}')
        base = stem + '_whole'
        if (type(row['kit']) is not int or type(row['mesh']) is not int or
                row['kit'] != joaat(stem) or row['mesh'] != joaat(base) or row['kit'] in kits):
            raise ValueError(f'Invalid kit or mesh in slot {i}')
        meshes, keys = row['names'], row['keys']
        if (meshes != [name64(base + suffix) for suffix in ('', '+hi', '+lo')] or
                type(keys) is not list or len(keys) != 5):
            raise ValueError(f'Expected three mesh names and five texture keys in slot {i}')
        for value in meshes + keys:
            if type(value) is not int or not 0 < value < 2**64 or value in identifiers:
                raise ValueError(f'Invalid or repeated 64-bit ID in slot {i}')
            identifiers.add(value)
        kits.add(row['kit'])
        seeds.add(seed)
    return rows


def render(rows):
    header = f'// Generated from slots.json v{VERSION} ({RIG}) by slot_contract.py.\n'
    kits = ','.join(f"0x{r['kit']:08x}u" for r in rows)
    def ids(values):
        return ','.join(f'0x{v:016x}ULL' for v in values)
    profiles = []
    for row in rows:
        profiles.append('{"%s",0x%08xu,{%s},{%s},0x%016xULL},' % (
            row['stem'], row['kit'], ids(row['names']), ids(sorted(row['keys'])), row['keys'][-1]))
    return {
        'slot_kits.inc': header + 'constexpr uint32_t kit32[]={' + kits + '};\n',
        'slot_profiles.inc': header + 'constexpr Profile32 profiles32[]={\n' + '\n'.join(profiles) + '\n};\n',
    }


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--write', action='store_true')
    args = parser.parse_args()
    for name, text in render(load()).items():
        output = ROOT.parents[1] / 'source/src/characters' / name
        if args.write:
            output.write_text(text, encoding='ascii', newline='\n')
        elif output.read_text(encoding='ascii') != text:
            raise SystemExit(f'Stale C++ table {name}')
