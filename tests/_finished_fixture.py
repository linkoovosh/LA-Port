"""A made-up body of tubes on the game's skeleton, as a finished character or garment for the importers."""
import re

import numpy as np

import _garment_fixtures as f

STEMS = ['pelvis', 'spine0', 'spine5', 'neck1', 'head'] + [s+'_'+n for s in 'lr' for n in ('upperarm', 'forearm', 'hand')] \
    + [s+'_'+n for s in 'lr' for n in ('thigh', 'calf', 'foot')]


def main_joints(sex):
    """the main joints of tools/characters/tools/finished.py, read as text: this file also runs without NumPy extras"""
    text = (f.ROOT/'tools/characters/tools/finished.py').read_text(encoding='utf-8')
    space = {}
    exec(re.search(r"^REST = \{.*?^\}", text, re.S | re.M).group(0), space)
    middle, arm, leg = (np.array(rows, float) for rows in space['REST'][sex])
    return np.vstack([middle, arm, arm*[-1, 1, 1], leg, leg*[-1, 1, 1]])


PARENT = {'spine0': 'pelvis', 'spine5': 'spine0', 'neck1': 'spine5', 'head': 'neck1'}
for s in 'lr':
    PARENT |= {s+'_upperarm': 'spine5', s+'_forearm': s+'_upperarm', s+'_hand': s+'_forearm',
               s+'_thigh': 'pelvis', s+'_calf': s+'_thigh', s+'_foot': s+'_calf'}


def gltf(p):
    """game space -> glTF space"""
    p = np.asarray(p, float)
    return np.stack([p[..., 0], p[..., 2], -p[..., 1]], axis=-1)


def model(path, sex='fr1', rename=None, extra=(), scale=1., raised=0., turned=False, skinned=True, drop=(), shirt=False, dense=False):
    """A body of tubes on the game's skeleton. extra: (bone, parent, game position, [(bone, share)...]) small rings.
    shirt: only its trunk and arms, a little wider, as a garment for that body.
    dense: its trunk of 24,000 triangles (or as many as it says) in no order at all."""
    g = f.Gltf()
    rest = dict(zip(STEMS, main_joints(sex)))
    bones = [('SKEL_'+s.title().replace('_u', '_U'), 'SKEL_'+PARENT[s].title() if s in PARENT else None, rest[s]) for s in STEMS]
    bones += [('BM_'+s.title(), 'SKEL_'+s.title(), rest[s]) for s in ('spine0', 'l_calf')]   # the skinned twins
    bones += [(n, up, np.asarray(at, float)) for n, up, at, _ in extra]
    number = {n.lower(): i for i, (n, _, _) in enumerate(bones)}
    turn = np.diag([-1., 1, -1]) if turned else np.eye(3)
    spot = [(gltf(at)+[0, raised, 0]) @ turn*scale for _, _, at in bones]
    for i, (n, up, _) in enumerate(bones):
        base = spot[number[up.lower()]] if up else np.zeros(3)
        g.node(name=(rename or (lambda x: x))(n), translation=[float(v) for v in spot[i]-base])
    for i, (_, up, _) in enumerate(bones):
        if up:
            g.doc['nodes'][number[up.lower()]].setdefault('children', []).append(i)
    listed = [i for i in range(len(bones)) if bones[i][0].lower() not in drop]
    ibm = np.stack([np.r_[np.eye(4)[:3].ravel(), -spot[i], 1.].reshape(4, 4) for i in listed]).astype('<f4')
    v = g.view(ibm.tobytes())
    g.doc['accessors'].append(dict(bufferView=v, componentType=5126, count=len(listed), type='MAT4'))
    g.doc['skins'] = [dict(joints=listed, inverseBindMatrices=len(g.doc['accessors'])-1)]
    column = {i: k for k, i in enumerate(listed)}
    paint = g.material('Cloth', texture=g.image(f.shirt_texture(), 'image/png'))
    prims = []

    def ring(centres, radius, shares, sides=12):
        """shares: per centre [(bone, weight)...]"""
        c = np.asarray(centres, float)
        P, N, U, J, Wt, T = [], [], [], [], [], []
        for i in range(len(c)):
            d = c[min(i+1, len(c)-1)]-c[max(i-1, 0)]
            d /= np.linalg.norm(d)
            side = np.cross(d, [0, 1, 0]) if abs(d[1]) < .9 else np.cross(d, [1, 0, 0])
            side /= np.linalg.norm(side)
            other = np.cross(side, d)
            for q in range(sides+1):
                a = 2*np.pi*q/sides
                r = side*np.cos(a)+other*np.sin(a)
                P.append(c[i]+r*radius)
                N.append(r)
                U.append((q/sides, i/max(1, len(c)-1)))
                row = [(column[number[n.lower()]], w) for n, w in shares[i]]+[(0, 0.)]*4
                J.append([k for k, _ in row[:4]])
                Wt.append([w for _, w in row[:4]])
        for i in range(len(c)-1):
            for q in range(sides):
                a, b = i*(sides+1)+q, i*(sides+1)+q+1
                T += [a, a+sides+1, b, b, a+sides+1, b+sides+1]
        out = dict(pos=((gltf(P)+[0, raised, 0]) @ turn*scale).astype('<f4'), nrm=gltf(N) @ turn, uv=np.array(U),
                   idx=np.array(T), material=paint)
        if skinned:
            out |= dict(joints=np.array(J), weights=np.array(Wt))
        prims.append(out)

    def limb(chain, radius):
        """a tube through the joints of a limb, each stretch handed over from one bone to the next"""
        at, shares = [], []
        for a, b in zip(chain, chain[1:]):
            for t in np.linspace(0, 1, 6)[:-1]:
                at.append(rest[a]*(1-t)+rest[b]*t)
                hand = max(0., (t-.6)/.4)*.5
                shares.append([('SKEL_'+a.title(), 1-hand), ('SKEL_'+b.title(), hand)])
        at.append(rest[chain[-1]])
        shares.append([('SKEL_'+chain[-1].title(), 1.)])
        ring(at, radius, shares)
    steps = (24000 if dense is True else dense)//160+1 if dense else 9
    ring([(0, 0, z) for z in np.linspace(-.1, .5, steps)], .17 if shirt else .15,
         [[('BM_Spine0', 1-t), ('SKEL_Spine5', t)] for t in np.linspace(0, 1, steps)], 80 if dense else 12)
    if dense:
        prims[0]['idx'] = np.random.default_rng(6).permutation(prims[0]['idx'].reshape(-1, 3)).ravel()
    if not shirt:
        ring([(0, 0, z) for z in np.linspace(.56, .71, 5)], .08, [[('SKEL_Head', 1.)]]*5)
    for s in 'lr':
        limb([s+'_upperarm', s+'_forearm', s+'_hand'], .055 if shirt else .04)
        if not shirt:
            limb([s+'_thigh', s+'_calf', s+'_foot'], .06)
            ring([rest[s+'_foot']-[0, .1*t, .04] for t in np.linspace(0, 1, 4)], .04, [[('SKEL_'+s.title()+'_Foot', 1.)]]*4)
    for n, _, at, share in extra:
        ring([np.asarray(at, float)+[0, 0, -.004*k] for k in range(3)], .01, [share]*3)
    title = 'Shirt' if shirt else 'Body'
    mesh = g.node(name=title, mesh=g.mesh(title, prims), **(dict(skin=0) if skinned else {}))
    g.doc['scenes'][0]['nodes'] = [0, mesh]
    path.write_bytes(g.glb())
    return prims, [bones[i][0] for i in listed]
