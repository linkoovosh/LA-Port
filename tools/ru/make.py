#!/usr/bin/env python3
# LinkoArts (fork): writes plugins/linkoarts_names.ru.tsv, the Russian names the player reads in LinkoArts' window.
#   python tools/ru/make.py
# people.tsv: the people offered (id<TAB>name ...); words.tsv: the editor's own words.
# A key is "<kind>|<English name>", "c|<colour>" ("c38|" what a tattoo shows), "one|<kind>" (a piece without a name of its own), "m|<model>" or a plain
# word of the editor. Stops with an error when one name of the catalogue is left in English. GPL-3.0-or-later.
import json, re, sys
from pathlib import Path
here = Path(__file__).resolve().parent; root = here.parent.parent
sys.path.insert(0, str(here))
import colours, garments, looks, ink, sliders

src = (root / 'source/src/wardrobe.inc').read_text(encoding='utf-8')
i = src.index('Piece PIECES[')
words = [json.loads(x) for x in re.findall(r'"(?:\\.|[^"\\])*"', re.search(r'STR\[\d*\]\s*=\s*\{(.*?)\n\};', src[:i], re.S).group(1))]
pieces = re.findall(r'\{0x[0-9A-Fa-f]+U?,\s*(\d+),\s*(\d+),\s*(\d+),\s*\d', src[i:src.index('};', i)])
assert len(pieces) == int(re.search(r'PIECES\[(\d+)\]', src).group(1)), 'the catalogue is read differently now'
# WD_SHORT's order (wear.inc)
ONE = ('Футболка|Рубашка|Свитшот|Худи|Куртка|Жилет|Бра|Боди|Платье|Комбинезон|Брюки|Шорты|Юбка|Бикини|Легинсы|Обувь|Носки|Головной убор|Шлем|Маска|'
       'Очки|Наушники|Цепочка|Часы|Браслет|Кольцо|Перчатки|Сумка|Бронежилет|Комплект|Вещь|Причёска|Цвет волос|Борода|Цвет бороды|Брови|Макияж|Ногти|'
       'Тату|Пирсинг|Грилзы|Волосы на груди|Вещь').split('|')
by = {31: looks.hair, 32: looks.SHADE.get, 33: looks.BEARD.get, 34: looks.SHADE.get, 35: looks.BROWS.get, 36: looks.MAKEUP.get, 37: looks.NAILS.get,
      38: ink.INK.get, 39: looks.PIERCING.get, 40: looks.PIERCING.get, 41: looks.PIERCING.get}
out, left = {}, []
def put(key, ru, en):
    if ru: out[key] = ru
    else: left.append(key)
for k, n, v in pieces:
    k, n, v = int(k), words[int(n)], words[int(v)]
    if n: put(f'{k}|{n}', by.get(k, garments.name)(n), n)
    if v and k == 38 and v in colours.DRAWN: out[f'c38|{v}'] = colours.DRAWN[v]
    elif v: put(f'c|{v}', colours.one(v), v)
for k, ru in enumerate(ONE): out[f'one|{k}'] = ru
for line in (here / 'people.tsv').read_text(encoding='utf-8-sig').splitlines():
    f = line.split('\t')
    if len(f) > 1 and f[0].startswith('m:') and f[1]: out['m|' + f[0][2:]] = f[1]
for line in (here / 'words.tsv').read_text(encoding='utf-8-sig').splitlines():
    f = line.split('\t')
    if len(f) == 2 and f[0] and line[0] != '#': out.setdefault(f[0], f[1])
for k, ru in sliders.WORDS.items(): out.setdefault(k, ru)
# the sliders' names as the editor has them
for file, arr, col in (('sculpt.inc', 'FS_CTLS', 1), ('creator.inc', 'CC_PAIRS', 0), ('creator.inc', 'CC_NAMES', 1), ('creator.inc', 'CC_NAMES', 0)):
    body = re.search(arr + r'\[\w*\]\s*=\s*\{(.*?)\n\};', (root / 'source/src' / file).read_text(encoding='utf-8'), re.S).group(1)
    for row in re.findall(r'^\s*\{(.*)$', body, re.M):
        for part in re.split(r'\},\s*\{(?=0x)', row):
            s = re.findall(r'"((?:\\.|[^"\\])*)"', part)
            if len(s) > col and s[col] not in out: left.append(s[col])
if left:
    sys.exit('left in English: ' + ' / '.join(sorted(set(left))[:40]))
latin = [f'{k} = {v}' for k, v in out.items() if '|' in k and re.search('[A-Za-z]{3,}', re.sub('«[^»]*»', '', v))]
path = root / 'plugins/linkoarts_names.ru.tsv'
path.write_text('# LinkoArts (fork): made by tools/ru/make.py. GPL-3.0-or-later.\n' + ''.join(f'{k}\t{v}\n' for k, v in sorted(out.items())), encoding='utf-8', newline='\n')
print(len(out), 'names;', len(latin), 'with a Latin name outside quotes'); print('\n'.join(latin[:40]))
