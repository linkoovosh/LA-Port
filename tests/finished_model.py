"""A character that is already finished (pack.py --finished): the game's own bone names, no bone matching, no second fit.

Made-up bodies and rig files only. The converted drawables are decoded again and compared with the model that went in.
"""
import contextlib
import hashlib
import io
import json
import struct
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

import numpy as np

import _garment_fixtures as f
from _browser_character import textured
from _finished_fixture import model

ROOT = Path(__file__).resolve().parents[1]
sys.path[:] = [p for p in sys.path if not p.endswith('tools/clothing/app')]
for name in [n for n in sys.modules if n.split('.')[0] == 'gta6imp']:
    del sys.modules[name]
sys.path.insert(0, str(ROOT/'tools/characters'))
import pack  # noqa: E402
from gta6imp import autofit, autokit as K, writer as W  # noqa: E402
from tools import custom_rig, finished as F  # noqa: E402

def decode(stage, profile):
    """name of the bone hash -> per vertex, from the converted model on disk"""
    kit = stage/'kits/additem-arm3-f'
    out = []
    for suffix in ('+hi', '', '+lo'):
        data = (kit/(profile['stem']+'_whole'+suffix+'.zdd')).read_bytes()
        virt = W.u32(data, 8) & 0x7ffffff0
        dr = W.Drawable(data[16:], virt, profile['stem']+'_whole'+suffix)
        for i, table in enumerate(K.palettes(dr)):
            geo = dr.geometry(i)
            j = np.frombuffer(geo['raw'][8][1], 'u1').reshape(-1, 4)
            w = np.frombuffer(geo['raw'][6][1], 'u1').reshape(-1, 4)
            out.append((geo['pos'], table[j], w/255., geo['uv0'], geo['tris'], table))
    assert len(out) == 4
    return out


def match(level, prims, names, joaat, want=None, tolerance=2e-5):
    """Every vertex that went in must come out in the same place, on the same bones, with the same texture point."""
    pos, bones, weight, uv, tris, table = level
    source = np.vstack([p['pos'] for p in prims]).astype(float)
    source = np.stack([source[:, 0], -source[:, 2], source[:, 1]], axis=1) if want is None else want
    given = [dict() for _ in source]
    at = 0
    for p in prims:
        for i in range(len(p['pos'])):
            for j, w in zip(p['joints'][i], p['weights'][i]):
                if w > 0:
                    h = joaat(names[j])
                    given[at+i][h] = given[at+i].get(h, 0)+w
        at += len(p['pos'])
    texture = np.vstack([p['uv'] for p in prims])
    from scipy.spatial import cKDTree
    d, near = cKDTree(source).query(pos)
    assert d.max() < tolerance, d.max()
    worst = 0
    for i, k in enumerate(near):
        same = np.flatnonzero(np.linalg.norm(source-source[k], axis=1) < 1e-6)
        mine = {}
        for h, w in zip(bones[i], weight[i]):
            if w > 0:
                mine[int(h)] = mine.get(int(h), 0)+w
        ways = []
        for s in same:
            ways.append(max(abs(mine.get(h, 0)-given[s].get(h, 0)) for h in {*mine, *given[s]}))
        worst = max(worst, min(ways))
    assert worst < .006, worst
    return texture


with TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    rig = tmp/'rig'
    rig.mkdir()
    pins = {}
    for name, (buf, v) in {**f.body_files(2, True), **f.carrier_files()}.items():
        if name.startswith('gilet'):
            buf, v = textured(buf, v)
        (rig/(name+'.zdd')).write_bytes(buf)
        pins[name] = (v, hashlib.sha256(buf).hexdigest().upper())
    profile = pack.slots()[0]
    count = 0

    def convert(path, **kw):
        global count
        count += 1
        stage = tmp/('stage%d' % count)
        stage.mkdir()
        note = io.StringIO()
        with contextlib.ExitStack() as during:
            during.enter_context(patch.object(autofit, 'REFERENCES', pins))
            during.enter_context(contextlib.redirect_stdout(note))
            if count > 1:   # one full texture bank is enough, the other cases look at the meshes
                during.enter_context(patch.object(pack, 'atlas'))
                during.enter_context(patch.object(pack.installation, 'verify_assets'))
            pack.convert(path, rig, stage, profile, finished=True, **kw)
        return stage, note.getvalue()

    def refused(text, name, **kw):
        path = tmp/(name+'.glb')
        model(path, **kw)
        try:
            convert(path)
        except ValueError as e:
            assert text in str(e), str(e)
        else:
            raise AssertionError('accepted: '+name)

    twins = {K.joaat('SKEL_'+s): K.joaat('BM_'+s) for s in F.STEMS if s not in ('pelvis', 'l_hand', 'r_hand')}

    def known(name):
        """the body skins on BM_ where that twin exists"""
        h = K.joaat(name)
        return twins.get(h, h)

    # Bone for bone, nothing moved. A bone of the body that the seventeen-bone importer never uses keeps its skin too.
    table = set(f.palette72())
    more = [n for n in ('modmee_test_joint_%02d' % i for i in range(120)) if f.joaat(n) in table]
    prims, names = model(tmp/'own.glb', extra=[(more[0], 'SKEL_L_Hand', (.54, -.17, .02), [(more[0], .75), ('SKEL_L_Hand', .25)])])
    stage, note = convert(tmp/'own.glb')
    levels = decode(stage, profile)
    for level in levels:
        match(level, prims, names, known)
        assert len(level[5]) == 72 and K.joaat(more[0]) in level[5]
    assert 'shape unchanged' in note, note
    credit = json.loads(next(stage.glob('converted/*/credit.json')).read_text())
    assert credit['finished']['moved_mm'] == 0 and credit['rig_source'].startswith('Finished model')
    print('PASS a finished character on Lucia\'s joints keeps every point and every bone, on all four detail levels')

    # A donor piece without far-away boxes has none to keep right: the import does its work all the same.
    donors = {n: ((rig/(n+'.zdd')).read_bytes(), pin) for n, pin in pins.items() if n.startswith('gilet')}
    for name, (buf, pin) in donors.items():
        bare = f.no_far_boxes(buf)
        (rig/(name+'.zdd')).write_bytes(bare)
        pins[name] = pin[0], hashlib.sha256(bare).hexdigest().upper()
    boxes = []
    for again in (True, False):
        old, _ = convert(tmp/'own.glb')
        for level in decode(old, profile):
            match(level, prims, names, known)
        for file in sorted((old/'kits').rglob('*_whole*.zdd')):
            data = file.read_bytes()
            piece = W.Drawable(data[16:], W.u32(data, 8) & 0x7ffffff0, file.stem)
            boxes.append((len(W.tilted_boxes(piece.r.sys, piece.geos)), len(piece.geos)))
        if again:                                                # the second round has its usual donor back
            for name, (buf, pin) in donors.items():
                (rig/(name+'.zdd')).write_bytes(buf)
                pins[name] = pin
    assert len(donors) == 3 and [n for n, _ in boxes] == [0]*3+[many for _, many in boxes[3:]] and len(boxes) == 6, boxes
    print('PASS a donor piece without far-away boxes')

    # The same body exported with its soles on the floor, and with a namespace in front of the bone names.
    plain = [(p, n) for p, n in [model(tmp/'floor.glb', raised=1.006, rename=lambda n: 'Armature|'+n)]][0]
    stage, _ = convert(tmp/'floor.glb')
    want = np.vstack([p['pos'] for p in plain[0]]).astype(float)
    want = np.stack([want[:, 0], -want[:, 2], want[:, 1]-1.006], axis=1)
    match(decode(stage, profile)[0], plain[0], plain[1], known, want=want, tolerance=3e-5)
    print('PASS soles on zero and names with a namespace')

    # A bone the body does not have hands its skin to the nearest bone above it. A main bone missing from the skin is
    # taken from its node.
    prims, names = model(tmp/'odd.glb', drop=('skel_neck1',),
                         extra=[('MH_Test_Helper', 'SKEL_R_Forearm', (-.4, -.03, .15), [('MH_Test_Helper', 1.)])])
    stage, note = convert(tmp/'odd.glb')
    match(decode(stage, profile)[0], prims, names, lambda n: known('SKEL_R_Forearm') if n == 'MH_Test_Helper' else known(n))
    print('PASS an unknown helper bone follows the bone above it, an unused main bone may be left out of the skin')

    # On Jason's skeleton the limbs move onto the FR1 joints, because every imported character runs on that skeleton.
    model(tmp/'jason.glb', sex='mr1')
    with patch.object(autofit, 'REFERENCES', pins), contextlib.redirect_stdout(io.StringIO()):
        obj = custom_rig.prepare(tmp/'jason.glb', reference=rig, finished=True)
        body = autofit.load_rig(rig, 'fr1')
        before, full = obj.v.copy(), obj.w.copy()
        after, joints = F.place(obj, body)
    assert np.allclose(joints, F.rest('fr1')) and np.linalg.norm(F.rest('fr1')-F.rest('mr1'), axis=1).max() > .09
    bones = obj.finished
    for k, name in enumerate(F.STEMS):
        if name in ('pelvis', 'spine0', 'spine5', 'neck1'):
            continue
        column = bones.main[k]
        ring = np.flatnonzero((full[:, column] > .999) & (np.linalg.norm(before-bones.at[column], axis=1) < .07))
        if len(ring):
            offset = (after-before)[ring].mean(0)-(F.rest('fr1')-F.rest('mr1'))[k]
            assert np.linalg.norm(offset) < .02, (name, offset)
    stage, note = convert(tmp/'jason.glb')
    assert 'onto the FR1 skeleton' in note
    print('PASS a character on Jason\'s skeleton arrives on the joints the game uses')

    # At most 72 bones: the smallest helpers give way to the bone above them, the main bones never do.
    chain = ['SKEL_Spine5']+['EX_%d' % i for i in range(80)]
    bones = F.Bones(F.STEMS and ['SKEL_'+s.title() for s in F.STEMS]+chain[1:], [-1]+[0]*16+[2]+list(range(17, 96)),
                    np.zeros((97, 3)), np.arange(17), 0.)
    share = np.r_[np.ones(17), np.arange(1, 81)/100.]
    folded, ids, column, lost = F.fold(np.diag(share), bones, bones.hashes)
    assert len(ids) == 72 and lost == 0 and np.allclose(folded.sum(1), share)
    assert {int(h) for h in bones.hashes[:17]} <= {int(h) for h in ids}
    assert {int(h) for h in ids} == {int(h) for h in np.r_[bones.hashes[:17], bones.hashes[42:]]}
    assert all(column[i] == column[2] for i in range(17, 42))
    print('PASS a model with too many bones keeps the main ones')

    refused('the game bone SKEL_Pelvis is missing', 'mixamo', rename=lambda n: 'mixamorig:'+n[5:])
    refused('metres', 'centimetres', scale=100.)
    refused('metres', 'backwards', turned=True)
    refused('needs its skin', 'plain', skinned=False)
    refused('hangs on bones', 'foreign', extra=[('XX_%d' % i, 'SKEL_Head', (.01*i, 0, .6), [('XX_%d' % i, 1.)]) for i in range(80)])
    for extra in (dict(static=True), dict(joints={'a': 'Hips'})):
        try:
            convert(tmp/'own.glb', **extra)
        except ValueError:
            pass
        else:
            raise AssertionError('accepted with '+str(extra))
    print('PASS other bone names, wrong units, a model facing backwards, no skin and foreign bones are refused with a reason')
