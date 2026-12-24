#!/usr/bin/env python3
# LinkoArts (fork): the table of everything Modmee can set and where it is in LinkoArts' window. GPL-3.0-or-later.
#   python tools/settings.py          writes tools/settings.tsv
#   python tools/settings.py check    the same, and an error when the table on the disk is another one
# Everything is read from the editor's own code. A slider, a kind of piece or an action (CcAct) without a line here is an
# error: a new one of Modmee has to get a place in the window or a reason why it has none.
# The last two columns come from the game: tools/settings_seen.json, written by the sweep.
import json, re, sys
from pathlib import Path
here = Path(__file__).resolve().parent; root = here.parent; src = root / 'source/src'
text = lambda n: (src / n).read_text(encoding='utf-8')
creator, entry, sculpt = text('creator.inc'), text('editapi.inc'), text('sculpt.inc')
names = dict(l.split('\t', 1) for l in (root / 'plugins/linkoarts_names.ru.tsv').read_text(encoding='utf-8').splitlines() if '\t' in l and l[0] != '#')
seen = json.loads((here / 'settings_seen.json').read_text(encoding='utf-8')) if (here / 'settings_seen.json').exists() else {}
bad, rows = [], []
def array(t, name):
    m = re.search(r'\b' + name + r'\[\w*\]\s*=\s*\{(.*?)\n?\};', t, re.S)
    if not m: raise SystemExit(f'{name} is not in the code any more')
    return re.sub(r'//[^\n]*', '', m.group(1))
def ru(en):
    if en not in names: bad.append(f'no Russian name: {en}')
    return names.get(en, en)
def add(what, en, page, ident, line, others, why=''):
    if ident and ident.startswith('s:') and '%' not in ident:
        stem = re.sub(r'(?<=[.])(p|c)[0-9a-f]{8}$', r'\1%08x', ident)
        key = stem.split('.', 1)[1]
        if stem not in entry and f'"{key}"' not in entry and f'"{key[2:]}"' not in entry and page not in ('face', 'fit') and not key.startswith('b_'):
            bad.append(f'{en}: {ident} is not in editapi.inc')
    if line not in known: bad.append(f'{en}: the look has no line "{line}"')
    s = seen.get(ident, {})
    rows.append([what, en, ru(en) if page else names.get(en, ''), page, ident, line, others, why, s.get('seen', ''), s.get('kept', '')])
known = set(re.findall(r'"(\w+)"', re.search(r'for \(auto k: \{(.*?)\}\)', text('core/document.hpp'), re.S).group(1)))
yes, me = 'да', 'нет (только себе)'

# ---- the body ----
add('ползунок', 'Whole body size', 'body', 's:body.size', 'size', yes)
add('ползунок', 'Body fat', 'body', 's:body.fat', 'c', yes)
add('ползунок', 'Muscle', 'body', 's:body.muscle', 'c', yes)
pairs = re.findall(r'\{(0x[0-9a-f]+)u, (0x[0-9a-f]+)u, "([^"]+)", (\d)\}', array(creator, 'CC_PAIRS'))
paired = {x for p in pairs for x in p[:2]}
for m, _, en, _ in pairs: add('ползунок', en, 'body', f's:body.p{m[2:]}', 'c', yes)
single = [(i, l) for i, _, l in re.findall(r'\{(0x[0-9a-f]+)u, "([^"]+)", "([^"]+)"\}', array(creator, 'CC_NAMES')) if i not in paired]
for i, en in single: add('ползунок', en, 'body', f's:body.c{i[2:]}', 'c', yes)
if len(pairs) + len(single) + 3 != 39: bad.append(f'the body has {len(pairs)} pairs and {len(single)} single ones: not 39 with the three general ones')
for i, en in re.findall(r'\{(0x[0-9a-f]+)u, 0, "([^"]+)"\}', array(creator, 'CC_MORE_NAMES')):
    add('ползунок', en, '', '', 'c', '', 'размер головы: шея рвётся; у Modmee сам не предлагается')
add('ползунок', 'Regional fat', 'body', 's:body.more_fat', 'c', yes)
add('ползунок', 'Regional muscle', 'body', 's:body.more_muscle', 'c', yes)
FIN = ['waist', 'hip_l', 'hip_r', 'thigh_l', 'thigh_r', 'calf_l', 'calf_r', 'chest_l', 'chest_r', 'follow', 'definition', 'stretch', 'cellulite', 'tan', 'match']
labels = re.findall(r'"([^"]+)"', re.search(r'labels\[\]=\{(.*?)\}', text('core/body_finish.hpp'), re.S).group(1))
if len(labels) != len(FIN): bad.append('core/body_finish.hpp has another number of sliders')
for k, en in zip(FIN, labels):
    page = 'body' if FIN.index(k) < 9 else 'fit' if k == 'follow' else 'skin'
    add('ползунок', en, page, f's:{page}.f_{k}', 'finish1', me)
for key, en in re.findall(r'\{"(\w+)", "([^"]+)", -?[\d.]+f', array(text('jiggle.inc'), 'JG_CTLS')):
    if key == 'rear_height': add('ползунок', en, 'body', 's:body.rear_height', 'jiggle', me)
    else: add('ползунок', en, '', '', 'jiggle', '', 'не предлагаем: не внешность, а движение тела; в окне РП ему не место')
fit = re.findall(r'\{"(\w+)", "([^"]+)", (-?[\d.]+)f\}', array(text('fit.inc'), 'CF_CTLS'))
for n, (key, en, _) in enumerate(fit):
    add('ползунок', en, 'fit' if n < 6 else 'body', f's:fit.{key}' if n < 6 else f's:body.b_{key}', 'fit', me)
for key, en in re.findall(r'\{"(\w+)", "([^"]+)"\}', array(text('clothmesh.inc'), 'CM_CTLS')):
    add('форма вещи', en, '', '', 'cloth', '', 'сам Modmee 0.42.1 больше не применяет: правка меняла вещь у всех сразу; старые числа в файле остаются')
# ---- the face ----
for row in re.findall(r'^\s*\{(.*)\},?\s*$', array(sculpt, 'FS_CTLS'), re.M):
    key, en = re.findall(r'"([^"]*)"', row)[:2]
    toggle = row.rstrip().endswith('-1, true')
    mesh = 'FM_' in row
    if toggle: add('ползунок', en, '', '', 'face', '', 'сам: зубы становятся по надетой голове')
    else: add('ползунок', en, 'face', f's:face.{key}', 'face', me if mesh else yes)
# ---- colours, skin ----
add('цвет', 'Eye colour', 'face', 'colour:iris', 'iris', me)
add('ползунок', 'Skin tone', 'skin', 's:skin.tone', 'skin', yes)
add('ползунок', 'Skin warmth', 'skin', 's:skin.warm', 'warmth', yes)
add('ползунок', 'Wet skin', 'skin', 's:skin.wet', 'wet', me)
for z, en in enumerate(('face', 'upper body', 'legs')): add('выключатель', f'Freckles and moles: {en}', 'skin', f'marks:{z}', 'marks', yes)
add('цвет', 'Hair colour', 'hair', 'colour:hair', 'haircol', yes)
add('цвет', 'Beard and brows colour', 'hair', 'colour:beard', 'haircol', yes)
add('цвет', 'Colour of the hair tips', 'hair', 'colour:hair_tips', 'haircol', me)
add('ползунок', 'Streaks', 'hair', 's:hair.streaks', 'haircol', me)
add('цвет', 'Own colour of a piece', 'clothes', 'colour:<вид вещи>', 'dye', me)
add('походка', 'Walk', 'walk', 'k:…', 'walkstyle', me)
# ---- the kinds of pieces ----
wear = text('wear.inc')
kinds = re.findall(r'"([^"]+)"', array(wear, 'WD_SHORT'))
pages = [set(map(int, re.findall(r'\d+', g))) for g in re.findall(r'\{([\d,\s]+)\}', array(wear, 'WD_PAGES'))] if re.search(r'WD_PAGES\[', wear) else []
one = [names.get(f'one|{k}', '') for k in range(len(kinds))]
window = ['hair', 'makeup', 'tattoo', 'clothes', 'extras']
for k, en in enumerate(kinds):
    at = next((window[i] if i < len(window) else '?' for i, p in enumerate(pages) if k in p), '')
    if not at and k not in (42,): bad.append(f'the kind {k} ({en}) is on no page')
    if not one[k]: bad.append(f'the kind {k} ({en}) has no Russian name')
    rows.append(['вид вещи', en, one[k], at, f'kind:{k}', 'wear', yes if at else '', '' if at else 'вещи без вида: показываются в «Другое»', seen.get(f'kind:{k}', {}).get('seen', ''), seen.get(f'kind:{k}', {}).get('kept', '')])
# ---- every action of the panel ----
W, OWN = 'в окне', 'своё у Modmee'
ACT = {
 'A_NONE': 'строка без действия', 'A_SIZE A_CTL A_PAIR A_FAT A_MUSCLE A_FS A_SKIN A_WARMTH A_WET A_CF A_JG A_FINISH A_HC A_HC_ON A_HC_TIP A_MARKS': f'{W}: ползунки и цвета (строки выше)',
 'A_GN A_NAKED A_ANATOMY': 'не предлагаем: нагота и анатомия, в нашей сборке этого кода нет',
 'A_MEASURE A_READ_ALL A_MORE_ALL A_LOCAL_REPORT A_REPAIR_BODY': f'{OWN}: измерения и починка, не внешность',
 'A_RESET_ALL A_FS_RESET A_RESET_BODY A_WD_RESET A_DEFAULTS A_ORIGINAL A_CM_RESET A_RESTORE_ENTRY': f'{W}: reset, restore',
 'A_GLASSES': f'{W}: вид «Очки»', 'A_PERSON A_FSEX A_FAGE A_FSKIN A_SEARCH': f'{W}: готовые люди, отбор и поиск', 'A_OWN': 'правило own: чистый герой не предлагается (решение координатора)',
 'A_HEADFROM A_COPY_MODE A_FC_KEEP A_FC_CANCEL A_FC_RESTORE A_SKIN_MATCH A_SKIN_GAIN': 'не предлагаем: голова или тело отдельно дают шов; тон головы и тела сходится сам',
 'A_NEAREST A_NPC A_NPC_NEAR A_PE_SIZE A_PE_CTL A_PE_SAVE A_PE_RESET A_PE_LOOK A_PE_SKIN A_PE_SLOT A_PE_SLOT_NEW': f'{OWN}: правка прохожих, не своего персонажа',
 'A_RANDOM_PERSON A_RANDOM_BODY A_RANDOM_FACE A_SURPRISE_WD A_SURPRISE_PART A_SURPRISE_ALL': f'{W}: «случайно»',
 'A_SLOT_NEW A_SLOT A_UI3_SLOT A_SAVED_PART A_KEEP_PART': 'облик хранит сервер, в одиночной игре свой файл; места Modmee не нужны',
 'A_WD_KIND A_WD_PIECE A_WD_NONE A_WD_OWN A_WD_ALL A_WD_JUMP A_WD_DEFAULT A_LOOK_CLOTHES': f'{W}: вещи',
 'A_SETTING': f'{OWN}: клавиши, язык, файлы, вид его окна', 'A_OUTFIT A_OUTFIT_NEW A_UI3_OUTFIT': 'гардероб нарядов: свои наряды хранит окно (текст облика)',
 'A_IX_PASTE A_IX_EXPORT A_IX_OPEN A_IX_FILE A_IX_REVEAL': f'{OWN}: файлы и обмен', 'A_CM A_CM_PIECE': 'форма вещи: не применяется самим Modmee',
 'A_PP_OUTFIT': 'наряд готового человека целиком', 'A_WD_HAIR_FIT': 'сам: причёска под головной убор', 'A_BP_OPEN A_BP_PICK A_BP_APPLY A_BP_CANCEL A_BP_WHOLE A_BP_BASE A_SHAPES_REFRESH A_SHAPES_HIDE A_SHAPES_BLEND A_SHAPES_APPLY':
 'не предлагаем: чужие тела из файлов, другие игроки увидят шов', 'A_WD_CLOTHES_FILTER A_WD_FAVORITES': 'избранное хранит окно', 'A_FINISH_OPEN': 'раскрытие строк на странице Modmee',
}
acts = re.findall(r'\bA_\w+', re.sub(r'//[^\n]*', '', re.search(r'enum CcAct \{(.*?)\n\};', creator, re.S).group(1)))
place = {a: why for k, why in ACT.items() for a in k.split()}
for a in acts:
    if a not in place: bad.append(f'{a}: a new action of the editor without a place in the window')
for a in place:
    if a not in acts: bad.append(f'{a} is not an action of the editor any more')
for a in acts: rows.append(['действие', a, '', '', '', '', '', place.get(a, '?'), '', ''])
if bad: sys.exit('settings: ' + '\n  '.join(['%d without a place' % len(bad)] + bad))
out = '\t'.join(['что', 'в Modmee', 'в окне', 'страница', 'id', 'строка текста облика', 'видят другие', 'пояснение', 'видно в игре', 'то же после перезахода']) + '\n' + ''.join('\t'.join(r) + '\n' for r in rows)
f = here / 'settings.tsv'
if sys.argv[1:] == ['check']:
    if not f.exists() or f.read_text(encoding='utf-8') != out: sys.exit('settings: tools/settings.tsv is old: python tools/settings.py')
else: f.write_text(out, encoding='utf-8', newline='\n')
offered = [r for r in rows if r[4]]
print(f'settings: {len(rows)} lines, {len(offered)} offered, {sum(r[6] == me for r in offered)} of them seen by the player only; {sum(bool(r[8]) for r in offered)} looked at in the game')
