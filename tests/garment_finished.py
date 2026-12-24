"""A garment that is already finished (plan line "finished 1", helper command "finished"): no second fit.

Made-up garments and game files only. The fitted garment and the drawables of its kit are read again and compared with
the file that went in: every point, normal and bone weight. ENTRY of the helper: see the top of helper_main.cpp.
"""
import hashlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

import _garment_fixtures as F
from _finished_fixture import model
from garment_studio import FLAGS, W, answer, mgf, palettes, root, run, sha, ENV


def space(p):
    """glTF space -> the game's"""
    p = np.asarray(p, float)
    return np.stack([p[:, 0], -p[:, 2], p[:, 1]], axis=1)


def nearest(a, b):
    """for every row of a: the distance to b and the row of b"""
    d = np.linalg.norm(a[:, None]-b[None], axis=2)
    return d.min(1), d.argmin(1)


def rest_tables():
    """the joints the C++ side checks against are the ones of tools/characters/tools/finished.py"""
    text = (root/'source/src/garment_studio/gs_finished.hpp').read_text(encoding='utf-8')
    rows = re.findall(r'\{"(\w+)", \{([^}]*)\}, \{([^}]*)\}\}', text)
    assert len(rows) == 11
    from _finished_fixture import main_joints
    for k, sex in ((1, 'fr1'), (2, 'mr1')):
        mine = np.array([[float(v.strip().rstrip('f')) for v in r[k].split(',')] for r in rows])
        want = main_joints(sex)
        assert np.allclose(mine, np.vstack([want[:8], want[11:14]]), atol=1e-6)


def main():
    rest_tables()
    with tempfile.TemporaryDirectory(prefix='modmee-finished-') as tmp:
        tmp = Path(tmp)
        helper = Path(sys.argv[1]) if len(sys.argv) > 1 else tmp/'modmee_garment'   # (a helper built before)
        if len(sys.argv) < 2:
            subprocess.run(FLAGS+['source/src/garment_studio/helper_main.cpp', '-o', str(helper)], cwd=root, check=True)
        refs = {**F.carrier_files(), **F.body_files(2), **F.body_files(1)}
        pins = tmp/'pins.txt'
        pins.write_text(''.join('%s %d %s\n' % (n, v, hashlib.sha256(d).hexdigest()) for n, (d, v) in refs.items()))
        env = dict(ENV, MGS_TEST_PINS=str(pins))
        given = tmp/'game files'
        given.mkdir()
        for n, (d, _) in refs.items():
            (given/(n+'.zdd')).write_bytes(d)
        real, clean = tmp/'real'/'plugins', tmp/'clean'/'plugins'
        real.mkdir(parents=True)
        clean.mkdir(parents=True)
        run(helper, 'reference', '--plugins', real, '--from', given, env=env)

        def finished(name, plugins, *more, expect=0, **kw):
            job = tmp/name
            job.mkdir()
            prims, bones = model(tmp/(name+'.glb'), shirt=True, **kw)
            (job/'source.txt').write_text(str(tmp/(name+'.glb'))+'\n')
            r = run(helper, 'finished', '--job', job, '--plugins', plugins, *more, expect=expect, env=env)
            return job, prims, bones, r

        def same(fitted, prims, bones, lift=0., own=True):
            """every point where it was, with its own normal; own: on its own bones too"""
            source = space(np.vstack([p['pos'] for p in prims]))+[0, 0, lift]
            normal = space(np.vstack([p['nrm'] for p in prims]))
            v = fitted['v']
            far, at = nearest(v['pos'].astype(float), source)
            back, _ = nearest(source, v['pos'].astype(float))
            kept = far < 2e-6
            # (points added on the edges where the picture's colours meet lie between two of the source)
            assert back.max() < 2e-6, back.max()
            source_nrm = v['nrm'][kept]
            best = np.full(len(source_nrm), -1.)
            for i, p in enumerate(v['pos'][kept].astype(float)):
                twins = np.flatnonzero(np.linalg.norm(source-p, axis=1) < 2e-6)
                best[i] = (normal[twins] @ source_nrm[i]).max()
            assert best.min() > .9999, best.min()
            if own:
                j, w = np.vstack([p['joints'] for p in prims]), np.vstack([p['weights'] for p in prims])
                nat = {F.joaat(n) for n in F.NATIVE}
                worst = 0
                for i, k in zip(np.flatnonzero(kept), at[kept]):
                    want = {}
                    for b, x in zip(j[k], w[k]):
                        if x > 0:
                            n = bones[b].lower()
                            h = F.joaat(n)
                            if h not in nat:   # the body's palette holds the other twin
                                h = F.joaat('bm_'+n[5:] if n.startswith('skel_') else 'skel_'+n[3:])
                            want[h] = want.get(h, 0)+x
                    got = {int(b): float(x) for b, x in zip(v['joint'][i], v['weight'][i]) if x > 0}
                    worst = max([worst]+[abs(want.get(h, 0)-got.get(h, 0)) for h in {*want, *got}])
                assert worst < 1e-5, worst

        # its own bones and shape, on the game's body files and on the built-in body, then saved as a kit
        job, prims, bones, r = finished('own', real, '--sex', '2', '--kind', 'top', '--label', 'Finished shirt', '--credit', 'Test Maker')
        note = (job/'fit.txt').read_text()
        assert 'posed 1' in note and 'body reference' in note and 'its shape is kept as it is' in note and 'its own weights' in note, note
        assert 'finished 1\n' in (job/'plan.txt').read_text()
        fitted = mgf(job/'fit.mgf')
        same(fitted, prims, bones)
        saved = answer(run(helper, 'save', '--job', job, '--plugins', real, env=env), 'OK').split()
        assert saved[2] == 'kit'
        kit = next((real/'modmee_garments/library/lucia'/saved[1]).glob('additem-*'))
        source = fitted['v']['pos'].astype(float)
        files = sorted(kit.glob('*.zdd'))
        assert len(files) == 3
        levels = 0
        for f in files:
            data = f.read_bytes()
            F.check_groups(data)
            dr = W.Drawable(data[16:], struct.unpack_from('<I', data, 8)[0] & 0x7ffffff0, f.stem)
            for i, table in enumerate(palettes(dr)):
                geo = dr.geometry(i)
                d, k = nearest(geo['pos'].astype(float), source)
                back, _ = nearest(source, geo['pos'].astype(float))
                assert d.max() < 1e-4 and back.max() < 1e-4 and len(geo['tris']) == len(fitted['idx'])
                j = np.frombuffer(geo['raw'][8][1], 'u1').reshape(-1, 4)
                w = np.frombuffer(geo['raw'][6][1], 'u1').reshape(-1, 4)/255.
                for p in range(0, len(j), 7):
                    got = {int(table[b]): float(x) for b, x in zip(j[p], w[p]) if x > 0}
                    ways = []
                    for s in np.flatnonzero(np.linalg.norm(source-geo['pos'][p], axis=1) < 1e-4):
                        want = {int(b): float(x) for b, x in zip(fitted['v']['joint'][s], fitted['v']['weight'][s]) if x > 0}
                        ways.append(max(abs(want.get(h, 0)-got.get(h, 0)) for h in {*want, *got}))
                    assert min(ways) < .006, ways
                levels += 1
        assert levels == 4
        # a mesh whose triangles lie in no order: neighbours go into one group, or the file would name too many points
        heap, scattered, _, _ = finished('dense', real, '--sex', '2', '--kind', 'top', dense=True)
        idx = scattered[0]['idx'].reshape(-1, 3)
        assert len(W.D.build_meshlets(idx, max_verts=128, max_tris=128)[2]) > 65535
        thick = answer(run(helper, 'save', '--job', heap, '--plugins', real, env=env), 'OK').split()
        assert thick[2] == 'kit'
        for f in (real/'modmee_garments/library/lucia'/thick[1]).glob('additem-*/*.zdd'):
            F.check_groups(f.read_bytes())
        entry = (real/'modmee_garments/library/lucia'/saved[1]/'entry.txt').read_text()
        assert 'credit Test Maker' in entry
        # the same garment again through the saved plan: fit and save are the ordinary commands
        run(helper, 'fit', '--job', job, '--plugins', real, env=env)
        assert mgf(job/'fit.mgf')['v'].tobytes() == fitted['v'].tobytes()
        print('PASS a finished garment keeps every point, normal and weight, in the fit and on all four levels of its kit')

        def case(what):
            return what()

        def clean_body():
            job, prims, bones, _ = finished('built-in body', clean, '--sex', '2', '--kind', 'top')
            assert 'body mannequin' in (job/'fit.txt').read_text()
            same(mgf(job/'fit.mgf'), prims, bones)

        def soles():
            job, prims, bones, _ = finished('soles', real, '--sex', '2', '--kind', 'top', raised=1.006, rename=lambda n: 'Armature|'+n)
            same(mgf(job/'fit.mgf'), prims, bones, lift=-1.006)

        def jason():
            job, prims, bones, _ = finished('jason', real, '--sex', '1', '--kind', 'top', sex='mr1')
            fitted = mgf(job/'fit.mgf')
            assert fitted['sex'] == 1
            same(fitted, prims, bones)

        def no_bones():
            for name, raised in (('bare', 0.), ('bare soles', 1.006)):
                job, prims, bones, _ = finished(name, real, '--sex', '2', '--kind', 'top', skinned=False, raised=raised)
                fitted = mgf(job/'fit.mgf')
                same(fitted, prims, bones, lift=-raised, own=False)
                assert np.allclose(fitted['v']['weight'].sum(1), 1, atol=1e-5)
                note = (job/'fit.txt').read_text()
                # (the skeleton is still in the file, so its place is known; the points have no weights of their own)
                assert "move by the body's weights" in note or "moves by the body's weights" in note, note

        def other_names():
            job, prims, bones, _ = finished('foreign', real, '--sex', '2', '--kind', 'top', rename=lambda n: 'mixamorig:'+n[5:] if n.startswith('SKEL') else 'x'+n)
            same(mgf(job/'fit.mgf'), prims, bones, own=False)
            assert "it moves by the body's weights (no bones with the game's names)" in (job/'fit.txt').read_text()

        def moved():
            job, prims, bones, _ = finished('moved', real, '--sex', '2', '--kind', 'top')
            plan = (job/'plan.txt').read_text().replace('offset 0.0000 0.0000 0.0000', 'offset 0.0000 0.0000 0.0200')
            (job/'plan.txt').write_text(plan)
            run(helper, 'fit', '--job', job, '--plugins', real, env=env)
            same(mgf(job/'fit.mgf'), prims, bones, lift=.02)

        def bare_donor():
            """a donor piece without far-away boxes: the kit is written all the same and has none either"""
            bare = tmp/'bare donor'
            (bare/'from').mkdir(parents=True)
            (bare/'plugins').mkdir()
            lines = []
            for n, (d, v) in refs.items():
                d = F.no_far_boxes(d) if n == F.CARRIER or n.startswith(F.CARRIER+'+') else d
                (bare/'from'/(n+'.zdd')).write_bytes(d)
                lines.append('%s %d %s\n' % (n, v, hashlib.sha256(d).hexdigest()))
            (bare/'pins.txt').write_text(''.join(lines))
            shutil.copytree(tmp/'own', bare/'job')
            other = dict(env, MGS_TEST_PINS=str(bare/'pins.txt'))
            run(helper, 'reference', '--plugins', bare/'plugins', '--from', bare/'from', env=other)
            run(helper, 'fit', '--job', bare/'job', '--plugins', bare/'plugins', env=other)
            made = answer(run(helper, 'save', '--job', bare/'job', '--plugins', bare/'plugins', env=other), 'OK').split()
            assert made[2] == 'kit', made
            for plugins, name, many in ((bare/'plugins', made[1], 0), (real, saved[1], 1)):
                files = list((plugins/'modmee_garments/library/lucia'/name).glob('additem-*/*.zdd'))
                assert len(files) == 3
                for f in files:
                    boxes, points = F.far_boxes(f.read_bytes())
                    assert len(boxes) == many*len(points) and len(points) >= 1, (f.name, len(boxes))
                    F.check_groups(f.read_bytes())

        def refused():
            for name, text, more, kw in (
                    ('other body', "finished on Jason's body, not on Lucia's", (), dict(sex='mr1')),
                    ('centimetres', 'metres, Y up, facing +Z', (), dict(scale=100.)),
                    ('backwards', 'metres, Y up, facing +Z', (), dict(turned=True)),
                    ('far away', 'metres, Y up, facing +Z', (), dict(skinned=False, rename=lambda n: 'x'+n, scale=.01)),
                    ('bad kind', 'bad line: kind', ('--kind', 'boat'), {}),
                    ('bad colours', 'bad line: colours', ('--colours', '9'), {}),
                    ('bad label', 'bad value: label', ('--label', 'a\nsex 1'), {})):
                _, _, _, r = finished(name, real, '--sex', '2', *(more or ('--kind', 'top')), expect=1, **kw)
                assert text in answer(r, 'FAIL'), (name, answer(r, 'FAIL'))
                assert not (tmp/name/'fit.mgf').exists()
            job, *_ = finished('bad plan', clean, '--sex', '2', '--kind', 'top')
            (job/'plan.txt').write_text((job/'plan.txt').read_text().replace('finished 1', 'finished 2'))
            assert 'bad line: finished' in answer(run(helper, 'fit', '--job', job, '--plugins', clean, env=env, expect=1), 'FAIL')
            (tmp/'fbx job').mkdir()
            (tmp/'fbx job'/'source.txt').write_text(str(tmp/'a.fbx')+'\n')
            assert '.glb, .gltf, .vrm or .obj' in answer(run(helper, 'finished', '--job', tmp/'fbx job', '--plugins', clean, env=env, expect=1), 'FAIL')

        with ThreadPoolExecutor(4) as pool:
            list(pool.map(case, (clean_body, soles, jason, no_bones, other_names, moved, bare_donor, refused)))
        print("PASS the built-in body, soles on zero, Jason's body, no bones, other bone names, a move by the player and a donor "
              'piece without far-away boxes')
        print('PASS a garment of the other body, wrong units, a turned one and bad options are refused with a reason')
        assert sha(tmp/'own.glb') and not list(clean.glob('modmee_conv'))


if __name__ == "__main__":
    main()
