"""A built players' dll (arguments) has nothing that undresses a character and no way into Modmee's own window. Every "nude" and "naked"
left in it is a name of the game's (a person, a nail polish, a mask, a part of a hand), of the words our window leaves people out by."""
import re, sys
from pathlib import Path
NONE = ['Naked', 'naked:', 'Clothes come off', 'penis', 'vulva', 'lower anatomy', 'anatomy_lucia',
        'own_window', 'editor_own_panel', "Modmee's own window is", 'gtafits.com', 'WINHTTP']
NAMES = re.compile(rb'nudist|_nude_|Nudist|Nude Mixed|Peach Nude|cs_naked_john', re.S)
# Words that are the whole of a text, each once: the colour "Nude" of a mask (wardrobe.inc), and the words our window leaves people out by
# (editapi.inc). The compiler puts them beside any other texts, so they are known by standing alone.
ALONE = {'Nude': ('"Creepy Man Mask", "Nude", "Creepy Woman Mask"',), **{w: ('{"dancer", "stripper", "nude", "naked", "topless"}', '"dummy", "nude", "naked", "head"') for w in ('nude', 'naked', 'topless')}}
SOURCE = Path(__file__).resolve().parent.parent / 'source' / 'src'
LINES = [l for f in SOURCE.rglob('*') if f.suffix in ('.inc', '.cpp', '.hpp') for l in f.read_text(encoding='utf-8', errors='replace').splitlines()]
for w, known in ALONE.items():
    assert all(any(k in l for k in known) for l in LINES if f'"{w}"' in l), f'"{w}" is something else too'
def alone(data, m):
    return data[m.start() - 1:m.start()] == b'\0' == data[m.end():m.end() + 1] and m.group().decode() in ALONE
def times(data, word):
    return sum(data.count(word.encode(e)) for e in ('utf-8', 'utf-16-le'))
assert len(sys.argv) > 1, 'the dll'
bad = False
for name in sys.argv[1:]:
    data = Path(name).read_bytes()
    found = {w: times(data, w) for w in NONE}
    print(name, len(data), 'bytes:', ', '.join(f'{w!r} {n}' for w, n in found.items()))
    other = [m.start() for m in re.finditer(rb'(?i)nude|naked|topless', data) if not NAMES.search(data[max(0, m.start() - 40):m.end() + 40]) and not alone(data, m)]
    assert all(data.count(b'\0' + w.encode() + b'\0') <= 1 for w in ALONE), 'one of the words more than once'
    print('  nude, naked, topless:', len(re.findall(rb'(?i)nude|naked|topless', data)), 'times, not a name', len(other))
    for at in other[:8]:
        print('   ', re.sub(rb'[^\x20-\x7e]', b'.', data[max(0, at - 40):at + 40]).decode())
    bad |= any(found.values()) or bool(other)
    assert times(data, 'MODMEE_EDITOR_API') and times(data, 'old_look'), 'it is not our engine'
sys.exit('FOUND' if bad else 0)
