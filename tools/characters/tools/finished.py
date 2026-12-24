"""A model that is already finished: skinned to the game's own skeleton, with the game's bone names.

No bone matching and no second fit. The skin goes across bone for bone and the shape stays exactly as it is in the file.
Imported characters always run on the FR1 skeleton, for both leads (characters/model_pose.inc). A model whose joints sit
elsewhere, for example on Jason's skeleton, therefore has each limb moved onto the FR1 joints together with its skin.
"""
import re
import numpy as np
from gta6imp import autokit as K
from tools.custom_rig import bind_matrices, pick, require

# Rest positions of the seventeen main joints, in metres: x to the wearer's left, y backwards, z up, soles near -1.006.
# Left side only: the skeletons are symmetric.
REST = {
    'fr1': ([[0, 0, -.032], [0, 0, -.020], [0, .044, .321], [0, .008, .461], [0, -.016, .555]],
            [[.157, .015, .376], [.361, -.013, .198], [.516, -.161, .046]],
            [[.096, -.001, -.097], [.121, .009, -.510], [.149, .064, -.920]]),
    'mr1': ([[0, .012, .056], [0, .024, .059], [0, .074, .421], [0, .012, .564], [0, -.015, .649]],
            [[.186, .038, .451], [.410, .007, .255], [.563, -.139, .106]],
            [[.093, -.008, -.038], [.128, .006, -.482], [.159, .063, -.902]]),
}
STEMS = ['pelvis', 'spine0', 'spine5', 'neck1', 'head']
for _side in 'lr':
    STEMS.extend(_side + '_' + part for part in ('upperarm', 'forearm', 'hand'))
for _side in 'lr':
    STEMS.extend(_side + '_' + part for part in ('thigh', 'calf', 'foot'))
NEXT = {1: 2, 2: 3, 3: 4, 5: 6, 6: 7, 8: 9, 9: 10, 11: 12, 12: 13, 14: 15, 15: 16}   # the joint at a limb's far end
PELVIS = 0x8133de19
TABLE = 72   # joints in one drawable's table


def rest(sex):
    middle, arm, leg = (np.array(rows, float) for rows in REST[sex])
    mirror = np.array([-1, 1, 1])
    return np.vstack([middle, arm, arm*mirror, leg, leg*mirror])


def game_name(name):
    """The bone's own name without an exporter's namespace: 'Armature|SKEL_Head' and 'rig:SKEL_Head' -> 'SKEL_Head'."""
    return re.split('[:|]', str(name or ''))[-1].strip()


def stem(name):
    """The main joint a bone stands for, or None. SKEL_ is the animated bone, BM_ its skinned twin in the same place."""
    head, _, tail = name.lower().partition('_')
    return STEMS.index(tail) if head in ('skel', 'bm') and tail in STEMS else None


class Bones:
    """Every joint the file's skins use, in game space, with its nearest joint above it."""
    def __init__(self, names, parent, at, main, lift):
        self.names, self.parent, self.at, self.main, self.lift = names, parent, at, main, lift
        self.hashes = np.array([K.joaat(n) for n in names], '<u4')

    def axes(self, v):
        """glTF (Y up, facing +Z) to the game's model space (Z up, facing -Y)."""
        return np.stack([v[:, 0], -v[:, 2], v[:, 1]], axis=1)+[0, 0, self.lift]

    def anchors(self):
        return self.at[self.main]

    def above(self, i):
        """The bone itself, then every bone it hangs on."""
        for _ in range(len(self.names)):
            if i < 0:
                return
            yield i
            i = self.parent[i]


def tables(j, b, graph):
    """Skin tables of a finished model: {skin: (joint -> bone, transform or None)} and its bones."""
    from tools.auto_rig import node_matrix
    _, parent, active = graph
    used = {node['skin'] for i, node in enumerate(j['nodes']) if i in active and 'mesh' in node and 'skin' in node}
    require(used, 'a finished model needs its skin: bind it to the game skeleton first')
    title = [game_name(n.get('name')) for n in j['nodes']]
    names, mats, result, index = [], [], {}, {}
    for s in sorted(used, key=lambda k: (-len(pick(j['skins'], k)['joints']), k)):
        joints = j['skins'][s]['joints']
        require(0 < len(joints) <= 1024 and all(type(n) is int and 0 <= n < len(title) for n in joints), 'invalid skeleton')
        keys = [title[n].lower() for n in joints]
        require(len(set(keys)) == len(keys), 'two bones of this model have the same name')
        own = bind_matrices(j, b, j['skins'][s])
        shared = [k for k, key in enumerate(keys) if key in index]
        transform = None
        if shared:
            # The same bone in two skins shows how the second mesh's space lies in the first one's.
            change = np.stack([np.linalg.inv(mats[index[keys[k]]]) @ own[k] for k in shared])
            require(np.allclose(change, change[0], atol=2e-4) and np.linalg.det(change[0][:3, :3]) > 0,
                    'the meshes of this model were bound in different poses')
            if not np.allclose(change[0], np.eye(4), atol=1e-6):
                transform = change[0]
        for k, key in enumerate(keys):
            if key not in index:
                index[key] = len(names)
                names.append(title[joints[k]])
                mats.append(own[k] if transform is None else own[k] @ np.linalg.inv(transform))
        result[s] = (np.array([index[key] for key in keys]), transform)

    # A main joint that carries no skin may be missing from the skins. Its node still tells where it is.
    world = {}

    def placed(i):
        if i not in world:
            local = node_matrix(j['nodes'][i])
            world[i] = placed(parent[i]) @ local if i in parent else local
        return world[i]
    nodes = {}
    for i, name in enumerate(title):
        nodes.setdefault(name.lower(), i)
    main = []
    for k, tail in enumerate(STEMS):
        key = next((p+tail for p in ('bm_', 'skel_') if p+tail in index), None)
        if key is None:
            key = next((p+tail for p in ('bm_', 'skel_') if p+tail in nodes), None)
            require(key is not None, 'not a finished model: the game bone SKEL_%s is missing' % tail.title())
            near = nodes[names[0].lower()]
            n = nodes[key]
            while n in parent:
                n = parent[n]
                if title[n].lower() in index:
                    near = n
                    break
            bind = np.linalg.inv(mats[index[title[near].lower()]]) @ np.linalg.inv(placed(near)) @ placed(nodes[key])
            index[key] = len(names)
            names.append(title[nodes[key]])
            mats.append(np.linalg.inv(bind))
        main.append(index[key])
    at = np.linalg.inv(np.stack(mats))[:, :3, 3]
    require(np.isfinite(at).all(), 'invalid bind positions')
    up = []
    for name in names:
        n, found = nodes[name.lower()], -1
        while n in parent and found < 0:
            n = parent[n]
            found = index.get(title[n].lower(), -1)
        up.append(found)
    game = np.stack([at[:, 0], -at[:, 2], at[:, 1]], axis=1)
    lift = 0. if abs(game[main[0], 2]) < .35 else -1.006   # the game's own origin, or the soles on zero
    pivots = game[main]+[0, 0, lift]
    away = min(np.linalg.norm(pivots-rest(s), axis=1).max() for s in REST)
    require(away < .35 and pivots[4, 2] > pivots[0, 2]+.3 and pivots[5, 0] > .05 and pivots[8, 0] < -.05,
            'a finished model must be in metres, Y up, facing +Z, in the rest pose of the game skeleton')
    return result, Bones(names, up, game+[0, 0, lift], np.array(main), lift)


def limbs(bones):
    """For every bone: its main joint, the bone that decides how it moves, and the main joint that bone leads to."""
    own = [stem(n) for n in bones.names]
    group = np.zeros(len(own), int)
    below = [set() for _ in own]
    for i, k in enumerate(own):
        group[i] = next((own[n] for n in bones.above(i) if own[n] is not None), 0)
        if k is None:
            continue
        for n in list(bones.above(i))[1:]:
            if own[n] is not None:
                break
            below[n].add(k)
    carrier, follow = np.zeros(len(own), int), np.full(len(own), -1)
    for i in range(len(own)):
        carrier[i] = bones.main[group[i]]
        follow[i] = NEXT.get(group[i], -1)
        for n in bones.above(i):
            if own[n] is not None:
                break
            # A collar bone leads to its upper arm, a middle spine bone to the chest.
            if len(below[n]) == 1 and below[n] != {group[i]}:
                carrier[i], follow[i] = n, next(iter(below[n]))
                break
    return group, carrier, follow


def move(p, w, bones, shift):
    """Carry every vertex with the joints it hangs on. A limb between two moved joints stretches evenly along its length."""
    start = bones.anchors()
    group, carrier, follow = limbs(bones)

    def along(q, origin, first, k):
        if k < 0:
            return np.broadcast_to(first, q.shape)
        d = start[k]-origin
        t = ((q-origin) @ d/max(d @ d, 1e-9)).clip(0, 1)[:, None]
        return first*(1-t)+shift[k]*t
    out = p.copy()
    for c in np.flatnonzero(w.any(0)):
        k, n = group[c], carrier[c]
        origin, first = start[k], shift[k]
        if n != bones.main[k]:
            origin, first = bones.at[n], along(bones.at[n:n+1], start[k], shift[k], NEXT.get(k, -1))[0]
        rows = np.flatnonzero(w[:, c])
        out[rows] += w[rows, c][:, None]*along(p[rows], origin, first, follow[c])
    return out


def fold(w, bones, palette):
    """Bone for bone where the FR1 body knows the bone, else its nearest known bone above. At most 72 bones."""
    palette = {int(x) for x in palette} | {PELVIS}
    own = []
    for h, name in zip(bones.hashes, bones.names):
        h = int(h)
        if h not in palette and name.lower().startswith('skel_'):
            twin = K.joaat('BM_'+name[5:])   # the skinned twin sits on the same joint
            h = twin if twin in palette else h
        own.append(h if h in palette else 0)
    mass = w.sum(0)
    target = []
    for i, name in enumerate(bones.names):
        h = next((own[n] for n in bones.above(i) if own[n]), 0)
        require(h or not mass[i], 'the bone %s is not part of the game skeleton' % name[:60])
        target.append(h)
    lost = float(sum(m for m, h in zip(mass, own) if not h)/max(mass.sum(), 1e-9))
    require(lost < .5, 'most of this model hangs on bones the game body does not have')
    # Main joints stay in the table even when nothing hangs on them: the game's own pieces list them too.
    fixed = {target[i] for i in bones.main}
    require(0 not in fixed, 'the game body lacks a main bone of this model')
    share = {}
    for h, m in zip(target, mass):
        if m > 0:
            share[h] = share.get(h, 0)+m
    spare = sorted((h for h in share if h not in fixed), key=lambda h: share[h])
    for h in spare[:max(0, len(spare)+len(fixed)-TABLE)]:
        to = next((target[n] for n in bones.above(own.index(h)) if own[n] and target[n] != h), None)
        require(to is not None, 'too many bones for one model')
        target = [to if x == h else x for x in target]
    ids = sorted(fixed | {h for h, m in zip(target, mass) if m > 0})
    require(len(ids) <= TABLE, 'too many bones for one model')
    column = {h: i for i, h in enumerate(ids)}
    out = np.zeros((len(w), len(ids)))
    for c in np.flatnonzero(mass > 0):
        out[:, column[target[c]]] += w[:, c]
    return out, np.array(ids, '<u4'), [column.get(h, -1) for h in target], lost


def place(obj, b):
    """The finished model on the FR1 joints: positions, main joints, and its own skin on the bones the game knows."""
    bones = obj.finished
    want = rest('fr1')
    shift = want-bones.anchors()
    moved = float(np.linalg.norm(shift, axis=1).max())
    p = obj.v.copy()
    if moved > .004:
        p = move(p, obj.w, bones, shift)
    palette = np.unique(np.concatenate([K.palettes(d)[0] for d in b.parts]))
    obj.w, obj.bones, column, lost = fold(obj.w, bones, palette)
    group = limbs(bones)[0]
    obj.main = np.zeros(len(obj.bones), int)
    for i in [*range(len(column)), *bones.main]:   # main joints last: they decide their own column
        if column[i] >= 0:
            obj.main[column[i]] = group[i]
    obj.credit['finished'] = dict(bones=len(obj.bones), moved_mm=round(moved*1e3, 1) if moved > .004 else 0.,
                                  to_parent=round(lost, 4))
    print('Finished model:', len(obj.bones), 'game bones,',
          'joints moved by up to %.0f mm onto the FR1 skeleton,' % (moved*1e3) if moved > .004 else 'shape unchanged,',
          '%.1f%% of the skin hangs on bones the body lacks' % (lost*100))
    return p, want
