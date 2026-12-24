"""The engine has no way to undress a character: no such mode in the sources, and no word of it in a built dll (argument)."""
import re, sys
from pathlib import Path
root = Path(__file__).resolve().parent.parent
src = root/'source/src'
for gone in ('naked.inc', 'anatomy.inc', 'bare.inc', 'zrox_bare.hpp'):
    assert not (src/gone).exists(), gone
WORDS = re.compile(r'un_manual|bn_dress|nk_tick|ol_naked|wd_bare_for|MODMEE_ANATOMY|\bA_NAKED\b|\bNaked\b')
for f in sorted([*src.rglob('*.inc'), *src.rglob('*.cpp'), *src.rglob('*.hpp'), *(root/'plugins').glob('*.tsv')]):
    for n, line in enumerate(f.read_text(encoding='utf-8', errors='replace').splitlines(), 1):
        if f.name == 'editapi.inc' and '"Naked" is not handed out' in line:
            continue
        assert not WORDS.search(line), f'{f.name}:{n}: {line.strip()[:120]}'
merge = (src/'wear.inc').read_text(encoding='utf-8')
assert 'std::vector<Item> wd_merge(const std::vector<Item>& cur, const WearSet& w0, bool player_hair = false, bool stock = true)' in merge
for dll in sys.argv[1:]:
    data = Path(dll).read_bytes()
    for word in (b'Naked', b'naked:', b'Clothes come off', b'penis', b'vulva', b'lower anatomy'):
        for text in (word, word.decode().encode('utf-16-le')):
            assert text not in data, f'{dll}: {word!r}'
print('ok: nothing in the engine undresses a character')
