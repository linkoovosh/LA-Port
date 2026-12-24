"""Which bone is which, for skeletons whose names we do not know by heart.

First by words: side and body part in the names of Daz, Rigify, Biped, Source, Maya, VRChat, MikuMikuDance and most
hand-made rigs. Then by shape: two mirrored legs that hang from one joint, two mirrored arms that hang from a joint
above it, and a head on top, whatever the bones are called. Joints a small rig does not have (chest, neck, hands) are
placed where a body has them.

The word lists, the numbered-spine rule and the Japanese names follow VicePeds (importer/src/bonemap.js, MIT,
Copyright (c) 2026 FrosttysBots, see NOTICE-vicepeds.md), extended for the rigs in our own tests. The rest is ours.
"""
import re
import unicodedata

import numpy as np
from scipy.spatial import cKDTree

NAMES = ['Hips', 'Spine', 'Chest', 'Neck', 'Head'] + [
    n + '_' + s for group in (('UpperArm', 'LowerArm', 'Hand'), ('UpperLeg', 'LowerLeg', 'Foot'))
    for s in 'LR' for n in group]
INDEX = {n: i for i, n in enumerate(NAMES)}

SIDE = {'l': 'L', 'left': 'L', 'lf': 'L', 'lft': 'L', 'r': 'R', 'right': 'R', 'rt': 'R', 'rgt': 'R'}
NOISE = {'jnt', 'joint', 'jt', 'bone', 'bn', 'bnd', 'bind', 'skin', 'skn', 'sk', 'def', 'deform', 'env', 'rig', 'c', 'm',
         'ctr', 'center', 'centre', 'char', 'character', 'armature', 'cc', 'base', 'mixamorig', 'valvebiped', 'j', 'b',
         'bip', 'biped', 'skel', 'org', 'main', 'o', 'bend', 'human', 'body', 'avatar', 'ragdoll'}
SKIP = {'twist', 'roll', 'ik', 'fk', 'pole', 'ctrl', 'control', 'target', 'helper', 'mch', 'socket', 'attach', 'prop',
        'weapon', 'nub', 'tip', 'end', 'share', 'corrective', 'top', 'null', 'eff', 'effector', 'cloth', 'skirt', 'hair',
        'breast', 'boob', 'eye', 'eyes', 'jaw', 'tongue', 'teeth', 'ear', 'ears', 'tail', 'wing', 'cape', 'coat',
        'pocket', 'strap', 'armor', 'armour', 'pad', 'gear', 'sleeve', 'ribbon', 'muscle', 'vis', 'phys', 'jiggle'}
PART = {
    'UpperArm': {'upperarm', 'uparm', 'arm', 'shldr', 'bicep', 'biceps', 'humerus'},
    'LowerArm': {'forearm', 'lowerarm', 'lowarm', 'elbow', 'ulna'},
    'Hand': {'hand', 'wrist', 'palm', 'fist'},
    'Clavicle': {'shoulder', 'clavicle', 'clav', 'collar', 'collarbone', 'scapula'},
    'UpperLeg': {'upleg', 'upperleg', 'thigh', 'hip', 'femur'},
    'LowerLeg': {'lowerleg', 'lowleg', 'calf', 'shin', 'knee', 'tibia'},
    'Leg': {'leg'},
    'Foot': {'foot', 'ankle', 'feet'},
    'Toe': {'toebase', 'toe', 'toes', 'ball'},
}
CENTRE = {
    'Hips': {'hip', 'hips', 'pelvis', 'lowerbody'},
    'Spine': {'spine', 'chest', 'torso', 'abdomen', 'waist', 'belly', 'back', 'ribcage', 'stomach', 'upperbody',
              'upperchest', 'thorax', 'abdomenlower', 'abdomenupper', 'chestlower', 'chestupper'},
    'Neck': {'neck', 'necklower', 'neckupper'},
    'Head': {'head'},
}
JAPANESE = {'下半身': 'lowerbody', '上半身': 'upperbody', '首': 'neck', '頭': 'head', '肩': 'shoulder', '腕': 'upperarm',
            'ひじ': 'elbow', '肘': 'elbow', '手首': 'wrist', '足': 'thigh', 'ひざ': 'knee', '膝': 'knee', '足首': 'ankle',
            'つま先': 'toe', '足先': 'toe'}


def words(name):
    """A bone name as its words: LeftUpLeg, upper_arm.L and lShldrBend all come apart here."""
    s = unicodedata.normalize('NFKC', str(name)).split('|')[-1].split(':')[-1]
    jp = re.match(r'^([左右]?)(\D+?)(\d*)([DＤ]?)(EX)?[_.]?([LR左右]?)$', s)
    if jp and jp[2] in JAPANESE:
        side = {'左': 'left', '右': 'right', 'L': 'left', 'R': 'right'}.get(jp[1] or jp[6], '')
        return [x for x in (side, JAPANESE[jp[2]], jp[3]) if x]
    s = re.sub(r'^mixamorig\d*_?', '', s, flags=re.I)
    s = re.sub(r'^(bip0*\d+|character\d+)(?=[ _.\-A-Z]|$)', '', s, flags=re.I)
    s = re.sub(r'([a-z])([A-Z])', r'\1 \2', s)
    s = re.sub(r'([A-Z])([A-Z][a-z])', r'\1 \2', s)
    s = re.sub(r'([A-Za-z])(\d)', r'\1 \2', s)
    s = re.sub(r'(\d)([A-Za-z])', r'\1 \2', s)
    return [w for w in re.split(r'[^a-z0-9]+', s.lower()) if w]


def classify(name):
    """(side, part, number) of a bone name; the part is None when the words say nothing."""
    side = None
    text = []
    number = 0
    for w in words(name):
        if w.isdigit():
            number = int(w)
        elif w in SIDE and side is None:
            side = SIDE[w]
        elif w not in NOISE or w == 'body':
            text.append(w)
    if any(w in SKIP for w in text):
        return side, None, number
    every = [''.join(text), ''.join(reversed(text))]
    if side is None:
        for k in every[:1]:
            m = re.match(r'^(left|right)(.+)$', k) or re.match(r'^(.+?)(left|right)$', k)
            if m:
                a, z = m.groups()
                side, k = (SIDE[a], z) if a in SIDE else (SIDE[z], a)
                every = [k]
            elif k and k[0] in 'lr' and any(k[1:] in v for v in PART.values()):
                side, every = SIDE[k[0]], [k[1:]]
            elif k and k[-1] in 'lr' and any(k[:-1] in v for v in PART.values()):
                side, every = SIDE[k[-1]], [k[:-1]]
    table = CENTRE if side is None else PART
    for part, known in table.items():
        if any(k in known for k in every):
            return side, part, number
    if side is None:
        for part, known in CENTRE.items():      # spineA, neckBase, chest_high
            if any(w in known for w in text) and len(text) <= 2:
                return side, part, number
    elif len(text) == 2:                        # arm_shoulder, leg_knee: the second word is the joint
        for part, known in PART.items():
            if text[1] in known and part not in ('Leg',):
                return side, part, number
        for part, known in PART.items():
            if text[0] in known:
                return side, part, number
    return side, None, number


class Tree:
    def __init__(self, parent):
        self.parent = parent
        self.kids = [[] for _ in parent]
        for i, p in enumerate(parent):
            if p >= 0:
                self.kids[p].append(i)
        self.depth = [len(self.up(i)) for i in range(len(parent))]

    def up(self, i):
        """The joint itself and everything above it."""
        out = []
        while i >= 0 and len(out) <= len(self.parent):
            out.append(i)
            i = self.parent[i]
        return out

    def under(self, i):
        out, todo = [], [i]
        while todo:
            k = todo.pop()
            out.append(k)
            todo.extend(self.kids[k])
        return out

    def common(self, a, b):
        above = set(self.up(a))
        return next((k for k in self.up(b) if k in above), -1)

    def path(self, top, low):
        """From just below `top` down to `low`, or None when low does not hang under top."""
        line = self.up(low)
        return line[:line.index(top)][::-1] if top in line else None


def shared_prefix(names):
    """Rigs that write the same words in front of every bone."""
    first = [re.match(r'^[^_.:\-| ]+[_.:\-| ]', n) for n in names]
    heads = [m[0] for m in first if m]
    if heads:
        top = max(set(heads), key=heads.count)
        if heads.count(top) >= .7 * len(names) and classify(top)[0] is None and classify(top)[1] is None:
            return top
    return ''


def by_words(names, parent):
    """{target name: joint} for what the names tell, and the side joints we use along the way."""
    tree = Tree(parent)
    cut = shared_prefix(names)
    names = [n[len(cut):] if cut and n.startswith(cut) else n for n in names]
    # Some exporters append _01, _02 ... to every joint. Those numbers say nothing.
    numbered = re.compile(r'_0\d+$')
    if sum(bool(numbered.search(n)) for n in names) >= max(4, len(names) / 2):
        names = [numbered.sub('', n) for n in names]
    said = [classify(n) for n in names]
    order = sorted(range(len(names)), key=lambda i: (tree.depth[i], said[i][2], i))
    found = {}

    def first(side, part, among=None):
        return next((i for i in order if said[i][0] == side and said[i][1] == part and
                     (among is None or i in among)), None)
    for part in ('Hips', 'Neck', 'Head'):
        k = first(None, part)
        if k is not None:
            found[part] = k
    if 'Neck' not in found:
        # Reallusion (Character Creator, iClone) calls its two neck bones NeckTwist01 and NeckTwist02.
        k = next((i for i in order if [w for w in words(names[i]) if w not in NOISE and not w.isdigit()] ==
                  ['neck', 'twist']), None)
        if k is not None:
            found['Neck'] = k
    for s in 'LR':
        got = {p: first(s, p) for p in PART}
        leg = got['Leg']
        if leg is not None:
            if got['UpperLeg'] is None:
                got['UpperLeg'] = leg
                if got['LowerLeg'] is None:
                    got['LowerLeg'] = next((i for i in order if i != leg and said[i][:2] == (s, 'Leg') and
                                            leg in tree.up(i)), None)
            elif got['LowerLeg'] is None:
                got['LowerLeg'] = leg
        # shoulder, elbow, wrist: here the shoulder is the upper arm
        if got['UpperArm'] is None and got['Clavicle'] is not None:
            got['UpperArm'] = next((i for i in reversed(order) if said[i][:2] == (s, 'Clavicle') and
                                    (got['LowerArm'] is None or i in tree.up(got['LowerArm']))), None)
            if got['UpperArm'] == got['Clavicle']:
                got['Clavicle'] = None
        for part in ('UpperArm', 'LowerArm', 'Hand', 'UpperLeg', 'LowerLeg', 'Foot'):
            if got[part] is not None:
                found[part + '_' + s] = got[part]
        for a, b, c in (('UpperArm', 'LowerArm', 'Hand'), ('UpperLeg', 'LowerLeg', 'Foot')):
            a, b, c = (x + '_' + s for x in (a, b, c))
            if a in found and c in found and b not in found:
                line = tree.path(found[a], found[c])
                if line and len(line) > 1:
                    found[b] = line[(len(line) - 1) // 2]
        if got['Clavicle'] is not None:
            found['Clavicle_' + s] = got['Clavicle']
        if got['Toe'] is not None:
            found['Toe_' + s] = got['Toe']
    group = {}
    for i, (s, part, _) in enumerate(said):
        if s and part and part not in ('Leg', 'Clavicle', 'Toe'):
            group[i] = part + '_' + s
    return found, group


def by_shape(at, parent, load, points):
    """The same from the joints' places alone. Needs mirrored limbs, like every character that stands."""
    tree = Tree(parent)
    n = len(at)
    size = np.ptp(at, axis=0).max()
    if n < 9 or size <= 0:
        return {}
    look = cKDTree(at)
    best = None
    for axis in range(3):
        for mid in {float(np.median(at[:, axis])), float((at[:, axis].min() + at[:, axis].max()) / 2),
                    float(np.median(points[:, axis])) if len(points) else 0.}:
            twin = at.copy()
            twin[:, axis] = 2 * mid - twin[:, axis]
            d, j = look.query(twin)
            off = abs(at[:, axis] - mid) > .012 * size
            pair = off & (d < .02 * size) & (j[j] == np.arange(n)) & (j != np.arange(n))
            score = pair.sum() - .5 * (off & ~pair).sum()
            if best is None or score > best[0]:
                best = (score, axis, mid, np.where(pair, j, -1))
    _, side_axis, mid, twin = best
    if (twin >= 0).sum() < 8:
        return {}

    def reach(i):
        """The way down from a joint to its farthest tip."""
        line = [i]
        while tree.kids[line[-1]]:
            line.append(max(tree.kids[line[-1]], key=lambda k: (far[k], len(tree.under(k)))))
        return line
    far = [0.] * n
    for i in sorted(range(n), key=lambda k: -tree.depth[k]):
        far[i] = max((far[k] + float(np.linalg.norm(at[k] - at[i])) for k in tree.kids[i]), default=0.)
    limbs = []
    for i in range(n):
        j = int(twin[i])
        if j <= i or j < 0:
            continue
        root = tree.common(i, j)
        if root < 0 or root in (i, j):
            continue
        # the first mirrored pair under their common joint
        if any(twin[k] >= 0 for k in tree.path(root, i)[:-1]):
            continue
        limbs.append((far[i] + float(np.linalg.norm(at[i] - at[root])), i, j, root))
    limbs.sort(reverse=True)
    choice = None
    for a in range(min(len(limbs), 6)):
        for b in range(min(len(limbs), 6)):
            legs, arms = limbs[a], limbs[b]
            if a != b and legs[3] != arms[3] and legs[3] in tree.up(arms[3]):
                value = legs[0] + arms[0]
                if choice is None or value > choice[0]:
                    choice = (value, legs, arms)
    if choice is None:
        return {}
    _, legs, arms = choice
    lift = at[arms[3]] - at[legs[3]]
    lift[side_axis] = 0
    if not np.linalg.norm(lift) > .02 * size:
        return {}
    k = int(np.argmax(abs(lift)))
    up = np.zeros(3)
    up[k] = np.sign(lift[k])
    height = at @ up
    skin = points @ up if len(points) else height
    floor, tall = float(skin.min()), float(np.ptp(skin))

    def steep(line):
        """The part of a leg above the foot: it ends where the next bone leans forward by more than 30 degrees."""
        for c in range(1, len(line)):
            step = at[line[c]] - at[line[c - 1]]
            down = -float(step @ up)
            if c >= 3 and .58 * down < np.linalg.norm(step + down * up):
                return line[:c]
        return line

    def three(line, last=None):
        """Hip, knee and ankle, or shoulder, elbow and wrist: the longest even pair of segments."""
        top = None
        for c in range(2, len(line)):
            if last is not None and not last(line, c):
                continue
            for b in range(1, c):
                for a in range(b):
                    p, q = (float(np.linalg.norm(at[line[y]] - at[line[x]])) for x, y in ((a, b), (b, c)))
                    value = min(p, q) - .5 * abs(p - q)
                    if top is None or value > top[0] + 1e-9:
                        top = (value, line[a], line[b], line[c])
        return top[1:] if top else None

    def wrist(line, c):
        fingers = len(tree.kids[line[c]])
        later = any(len(tree.kids[line[x]]) >= 3 for x in range(2, len(line)))
        return fingers >= 3 if later else c >= len(line) - 2

    def ankle(line, c):
        return (height[line[c]] - floor) < .22 * tall and (load[line[c]] > 0 or c < len(line) - 1 or c == 2)
    found = {}
    order = []
    for one, other in ((legs[1], arms), (legs[2], arms)):
        leg = three(steep(reach(one)), ankle)
        if leg is None:
            return {}
        order.append(leg)
    hands = [three(reach(k), wrist) for k in arms[1:3]]
    if None in hands:
        return {}
    # A collar bone starts near the breast bone, an upper arm clearly farther out than the leg under it.
    wide = 1.45 * np.mean([abs(at[leg[0], side_axis] - mid) for leg in order])
    for c, k0 in enumerate(arms[1:3]):
        line = reach(k0)
        line = line[:line.index(hands[c][1])]
        out = [i for i in line if abs(at[i, side_axis] - mid) >= wide]
        hands[c] = ((out or line[-1:])[0],) + tuple(hands[c][1:])
    # Which way it looks: from the ankles to the toes, by joints or else by the skin of the feet.
    front = 3 - side_axis - k
    ahead = 0.
    for leg in order:
        below = [i for i in tree.under(leg[2]) if i != leg[2]]
        if below:
            ahead += float(np.mean(at[below, front]) - at[leg[2], front])
    if abs(ahead) < .01 * tall and len(points):
        low = points[(points @ up - floor) < .06 * tall]
        foot = np.mean([at[leg[2], front] for leg in order])
        ahead = float((low[:, front].max() - foot) - (foot - low[:, front].min())) if len(low) else 0.
    face = np.zeros(3)
    face[front] = 1. if ahead >= 0 else -1.
    left = np.cross(up, face)
    for limb, titles in ((order, ('UpperLeg', 'LowerLeg', 'Foot')), (hands, ('UpperArm', 'LowerArm', 'Hand'))):
        first_left = float((at[limb[0][0]] - at[limb[1][0]]) @ left) > 0
        for line, s in zip(limb, 'LR' if first_left else 'RL'):
            for title, joint in zip(titles, line):
                found[title + '_' + s] = joint
    found['Hips'] = legs[3]
    top = crown(tree, at, load, arms[1], arms[2])
    if not top:
        return {}
    found.update(top)
    return found


def crown(tree, at, load, left, right):
    """Head and neck: the joints between the two arms that go up from where the arms meet."""
    root = tree.common(left, right)
    if root < 0:
        return {}
    middle = (at[left] + at[right]) / 2
    across = at[left] - at[right]
    wide = np.linalg.norm(across)
    if not wide > 0:
        return {}
    across = across / wide
    low = at[tree.up(root)[-1]]
    rise = middle - low if np.linalg.norm(middle - low) > .2 * wide else middle - at.mean(0)
    rise = rise - (rise @ across) * across
    k = int(np.argmax(abs(rise)))
    up = np.zeros(3)
    up[k] = np.sign(rise[k]) or 1.
    taken = set(tree.under(left)) | set(tree.under(right))
    above = [i for i in tree.under(root) if i not in taken and i != root and
             abs((at[i] - middle) @ across) < .2 * wide and (at[i] - at[root]) @ up > .03 * wide]
    if not above:
        return {}
    tip = max(above, key=lambda i: at[i] @ up)
    line = [i for i in tree.path(root, tip) if i in above]
    if not line:
        return {}
    head = max(range(len(line)), key=lambda c: (sum(load[i] for i in tree.under(line[c])) if c else 0) + load[line[c]])
    if len(line) > 1 and head == 0 and load[line[1]] > .2 * load[line[0]]:
        head = 1
    found = {'Head': line[head]}
    if head:
        found['Neck'] = line[0]
    return found


def spine(found, tree):
    """Spine and chest: the first and the last joint between the hips and the arms."""
    ends = [found.get(p + '_' + s) for s in 'LR' for p in ('Clavicle', 'UpperArm')]
    l, r = ends[0] if ends[0] is not None else ends[1], ends[2] if ends[2] is not None else ends[3]
    if l is None or r is None:
        return
    top = tree.common(l, r)
    if 'Hips' not in found or found['Hips'] not in tree.up(found.get('UpperLeg_L', -1)):
        a, b = found.get('UpperLeg_L'), found.get('UpperLeg_R')
        low = tree.common(a, b) if a is not None and b is not None else -1
        if low >= 0:
            found['Hips'] = low
    if top < 0 or 'Hips' not in found:
        return
    line = tree.path(found['Hips'], top)
    if line is None:            # the spine does not hang under the hips: take what is above the arms' joint
        line = [i for i in tree.up(top)[::-1] if i not in tree.up(found['Hips'])]
    line = [i for i in line if i not in (l, r)]
    if line:
        found['Chest'] = line[-1]
        if len(line) > 1:
            found['Spine'] = line[0]


def check(found, at):
    """The parts must lie in the order of a body, or the names lied."""
    def p(n):
        return at[found[n]]
    need = [a + '_' + s for s in 'LR' for a in ('UpperArm', 'LowerArm', 'UpperLeg', 'LowerLeg')] + ['Hips', 'Head']
    if any(n not in found for n in need) or len({found[n] for n in need}) < len(need):
        return False
    up = p('Head') - p('Hips')
    tall = np.linalg.norm(up)
    if not tall > 1e-9:
        return False
    up = up / tall
    for s in 'LR':
        if (p('LowerLeg_' + s) - p('UpperLeg_' + s)) @ up > -.15 * tall:
            return False
        if (p('UpperArm_' + s) - p('Hips')) @ up < .3 * tall:
            return False
        if np.linalg.norm(p('LowerArm_' + s) - p('UpperArm_' + s)) < .05 * tall:
            return False
    across = p('UpperArm_L') - p('UpperArm_R')
    legs = p('UpperLeg_L') - p('UpperLeg_R')
    return bool(across @ legs > 0)


def outward(tree, joint, start, reach, points, owner):
    """Where a limb without its last joint goes on: along the skin its last bone holds."""
    if owner is None or not len(owner):
        return None
    below = np.zeros(len(tree.parent), bool)
    below[tree.under(joint)] = True
    held = points[below[owner]]
    if len(held) < 4:
        return None
    far = np.linalg.norm(held - start, axis=1)
    tip = held[far > .8 * far.max()].mean(0) - start
    size = np.linalg.norm(tip)
    if size < .3 * reach:
        return None
    return start + tip / size * min(reach, .95 * far.max())


def complete(found, at, tree=None, points=None, owner=None):
    """Places for joints the rig does not have, and which ones those are."""
    place = np.full((17, 3), np.nan)
    for n, i in found.items():
        if n in INDEX:
            place[INDEX[n]] = at[i]
    missing = []

    def give(n, value):
        place[INDEX[n]] = value
        missing.append(n)
    hips, head = place[0], place[4]
    for s in 'LR':
        a, b, c = (INDEX[x + '_' + s] for x in ('UpperArm', 'LowerArm', 'Hand'))
        if np.isnan(place[c]).any():
            on = (place[b] - place[a]) * .92
            along = None
            if tree is not None and 'LowerArm_' + s in found:
                along = outward(tree, found['LowerArm_' + s], place[b], np.linalg.norm(on), points, owner)
            give('Hand_' + s, place[b] + on if along is None else along)
        a, b, c = (INDEX[x + '_' + s] for x in ('UpperLeg', 'LowerLeg', 'Foot'))
        if np.isnan(place[c]).any():
            give('Foot_' + s, place[b] + (place[b] - place[a]) * .95)
    if np.isnan(place[3]).any():
        top = (place[INDEX['UpperArm_L']] + place[INDEX['UpperArm_R']]) / 2
        give('Neck', top + (head - top) * .45 if np.isfinite(top).all() else hips + (head - hips) * .84)
    neck = place[3]
    if np.isnan(place[2]).any():
        give('Chest', hips + (neck - hips) * .55)
    if np.isnan(place[1]).any():
        chest = place[2].copy()
        if 'Chest' in found and np.linalg.norm(chest - hips) < .35 * np.linalg.norm(neck - hips):
            # One spine bone just above the hips: that is the spine, and the chest is the one missing.
            found['Spine'] = found.pop('Chest')
            place[1] = chest
            give('Chest', hips + (neck - hips) * .55)
        else:
            give('Spine', hips + (chest - hips) * .3)
    return place, missing


def nearest(place, point):
    """The body part whose bone runs closest to a point."""
    ends = {0: 1, 1: 2, 2: 3, 3: 4}
    best = None
    for a in range(17):
        b = ends.get(a, a + 1 if a > 4 and (a - 5) % 3 < 2 else a)
        d = place[b] - place[a]
        t = np.clip(((point - place[a]) @ d) / max(d @ d, 1e-12), 0, 1)
        far = np.linalg.norm(point - place[a] - t * d)
        if best is None or far < best[0]:
            best = (far, a)
    return best[1]


def find(names, parent, at, load, points, fixed=None, owner=None):
    """Anchor joints, a group for every joint, the 17 places and what had to be placed; None when nothing fits."""
    tree = Tree(parent)
    how = 'names'
    found, said = by_words(names, parent)
    if fixed:
        found.update(fixed)
    if 'Head' not in found and 'UpperArm_L' in found and 'UpperArm_R' in found:
        # Rigify calls neck and head spine.004 and spine.006.
        top = crown(tree, at, load, *(found.get('Clavicle_' + s, found['UpperArm_' + s]) for s in 'LR'))
        found.update({k: v for k, v in top.items() if k not in found})
    spine(found, tree)
    if not check(found, at):
        shape = by_shape(at, parent, load, points)
        shape.update(fixed or {})
        spine(shape, tree)
        if not check(shape, at):
            return None
        found, said, how = shape, {}, 'shape'
    place, missing = complete(found, at, tree, points, owner)
    anchor = {i: INDEX[n] for n, i in found.items() if n in INDEX}
    groups = [None] * len(names)
    for i in range(len(names)):
        if i in anchor:
            groups[i] = anchor[i]
            continue
        if i in said and said[i] in found:
            groups[i] = INDEX[said[i]]
            continue
        up = next((anchor[k] for k in tree.up(i)[1:] if k in anchor), None)
        if up is not None:
            groups[i] = up
            continue
        # Nothing known above it (a flat list of bones): the nearest bone of the body.
        groups[i] = nearest(place, at[i])
    return anchor, groups, place, missing, how
