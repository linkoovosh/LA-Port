"""FurrVI Studio's projects and a VicePeds character all the way into the game's own files, through the hidden program.

They stand on the game's skeleton already, so every point must arrive where it was. Needs the importer's way for finished
models (tools/characters/tools/finished.py); a build without it says so and has nothing to prove here.
Made-up bodies and rig files only.
"""
import hashlib
import json
import os
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory

import numpy as np
from scipy.spatial import cKDTree

import _furrvi_fixtures as X
import _garment_fixtures as f

ROOT = Path(__file__).resolve().parents[1]
if not (ROOT/'tools/characters/tools/finished.py').is_file():
    print('SKIP this build has no way for finished models: Studio projects take the usual one (tests/furrvi_import.py)')
    sys.exit(0)

from _browser_character import textured  # noqa: E402
from _finished_fixture import STEMS, main_joints  # noqa: E402

sys.path.insert(0, str(ROOT/'tools/characters'))
from gta6imp import writer as W  # noqa: E402


def stand_on(sex):
    """the made-up skeleton on the joints of the game's body"""
    at = {s: np.array([p[0], p[2], -p[1]]) for s, p in zip(STEMS, main_joints(sex))}
    X.JOINTS = {n: (up, tuple(at[n.lower()]-(at[up.lower()] if up else 0))) for n, (up, _) in X.JOINTS.items()}


def points(glb):
    """every point of a .glb in the game's space"""
    n = struct.unpack_from('<I', glb, 12)[0]
    doc, blob = json.loads(glb[20:20+n]), glb[28+n:]
    out = []
    for mesh in doc['meshes']:
        for prim in mesh['primitives']:
            a = doc['accessors'][prim['attributes']['POSITION']]
            v = doc['bufferViews'][a['bufferView']]
            out.append(np.frombuffer(blob, '<f4', a['count']*3, v.get('byteOffset', 0)+a.get('byteOffset', 0)).reshape(-1, 3))
    p = np.vstack(out).astype(float)
    return np.stack([p[:, 0], -p[:, 2], p[:, 1]], axis=1)


def apart(a, b):
    """the longest way from a point of one to the nearest point of the other"""
    return max(cKDTree(b).query(a)[0].max(), cKDTree(a).query(b)[0].max())


def off_surface(p, glb):
    """the longest way from a point to the surface of a .glb"""
    n = struct.unpack_from('<I', glb, 12)[0]
    doc, blob = json.loads(glb[20:20+n]), glb[28+n:]
    at, tris = points(glb), []
    first = 0
    for mesh in doc['meshes']:
        for prim in mesh['primitives']:
            a = doc['accessors'][prim['indices']]
            v = doc['bufferViews'][a['bufferView']]
            kind = {5123: '<u2', 5125: '<u4'}[a['componentType']]
            tris.append(np.frombuffer(blob, kind, a['count'], v.get('byteOffset', 0)+a.get('byteOffset', 0)).reshape(-1, 3).astype(int)+first)
            first += doc['accessors'][prim['attributes']['POSITION']]['count']
    a, b, c = at[np.vstack(tris)].transpose(1, 0, 2)
    best = np.full(len(p), 9.)
    for q0, q1, q2 in zip(a, b, c):
        # inside the triangle: along its normal; else to its nearest edge
        e0, e1 = q1-q0, q2-q0
        m = np.cross(e0, e1)
        if m @ m < 1e-18:
            continue
        d = p-q0
        v, w = np.cross(d, e1) @ m/(m @ m), np.cross(e0, d) @ m/(m @ m)
        inner = np.where((v >= 0) & (w >= 0) & (v+w <= 1), abs(d @ m)/np.sqrt(m @ m), 9.)
        for o, z in ((q0, q1), (q1, q2), (q2, q0)):
            u = z-o
            t = np.clip((p-o) @ u/max(u @ u, 1e-18), 0, 1)
            inner = np.minimum(inner, np.linalg.norm(p-o-t[:, None]*u, axis=1))
        best = np.minimum(best, inner)
    return best.max()


def drawables(folder):
    for path in sorted(folder.rglob('*.zdd')):
        data = path.read_bytes()
        yield path, W.Drawable(data[16:], struct.unpack_from('<I', data, 8)[0] & 0x7ffffff0, path.stem)


with TemporaryDirectory(prefix='modmee-studio-') as tmp:
    tmp = Path(tmp)
    stand_on('fr1')
    helper = Path(sys.argv[1]) if len(sys.argv) > 1 else tmp/'modmee_garment'
    if len(sys.argv) < 2:
        subprocess.run(['clang++', '-std=c++20', '-O1', '-g1', '-Isource/src', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                        '-DMGS_TEST_PINS', 'source/src/garment_studio/helper_main.cpp', '-o', str(helper)], cwd=ROOT, check=True)

    # ---- characters
    rig = tmp/'rig'
    rig.mkdir()
    pins = {}
    for name, (buf, v) in {**f.body_files(2, True), **f.carrier_files()}.items():
        if name.startswith('gilet'):
            buf, v = textured(buf, v)
        (rig/(name+'.zdd')).write_bytes(buf)
        pins[name] = (v, hashlib.sha256(buf).hexdigest().upper())
    pack, actual = tmp/'pack.py', ROOT/'tools/characters/pack.py'
    pack.write_text('# the real pack.py with made-up rig files (it knows --finished)\nimport runpy, sys\nsys.path.insert(0, %r)\n'
                    'from gta6imp import autofit\nassert autofit.REFERENCES.keys() == %r.keys()\nautofit.REFERENCES = %r\n'
                    'runpy.run_path(%r, run_name="__main__")\n' % (str(actual.parent), pins, pins, str(actual)))
    root = tmp/'plugins'
    (root/'modmee_core').mkdir(parents=True)
    (root/'modmee_characters').mkdir()
    (root/'modmee_core/character.bin').write_bytes(b'inert fixture')
    (root/'modmee.asi').write_bytes(b'inert fixture')
    (root/'modmee_people.txt').write_text('fixture=1')
    env = dict(os.environ, MODMEE_MODEL_PYTHON=sys.executable, MODMEE_CHARACTER_PACK=str(pack), MODMEE_FR1_RIG=str(rig),
               OPENBLAS_NUM_THREADS='1', OMP_NUM_THREADS='1')

    def run(cmd, *args, **more):
        p = subprocess.run([helper, cmd, *map(str, args)], capture_output=True, env=env | more, timeout=170)
        assert p.returncode == 0, (cmd, p.returncode, p.stdout[-400:], p.stderr[-600:])
        return p.stdout.decode()

    def character(path, name):
        """what the importer page does with a character"""
        job = tmp/('job '+name)
        job.mkdir()
        (job/'source.txt').write_text(str(path))
        run('inspect', '--job', job, '--avatar-preview', 'yes', '--plugins', root)
        (job/'credit.txt').write_text('Made in FurrVI Studio')
        (job/'title.txt').write_text(name)
        sha = hashlib.sha256(Path((job/'source.txt').read_text().strip()).read_bytes()).hexdigest()  # (taken out of a .character)
        assert 'OK avatar' in run('avatar', '--job', job, '--plugins', root, '--sha', sha, '--rig-mode', 'skin')
        slot = (root/'modmee_characters/selected.txt').read_text().split()[0]
        return root/'modmee_characters'/slot, (job/'conv.log').read_text()

    ada = X.body_project(tmp/'Workshop'/'Neon Ada', glb=X.body_glb(title='ada'))
    model = (ada/'build/character.glb').read_bytes()
    other = X.body_glb(title='someone else')
    X.character(tmp/'Someone.character', other, 'Someone Else')
    for path, name, source, words in (
            (ada/'build/character.glb', 'Neon Ada', model, 'with the joints it left out'),
            (tmp/'Someone.character', 'Someone Else', other, 'taken out of its file')):
        slot, log = character(path, name)
        assert 'furrvi: finished model' in log and words in log, log[-900:]
        credit = json.loads((slot/'CREDIT.json').read_text())
        assert credit['finished'] and 'no second fit' in credit['adaptation'], credit
        # (the converter lays the soles on the game's floor: one step for the whole body, the same for every point)
        want, seen = points(source), 0
        for piece, d in drawables(slot):
            for i in range(len(d.geos)):
                got = d.geometry(i)['pos'].astype(float)
                assert apart(got, want) < 3e-5, (name, piece.name, apart(got, want))
                seen += 1
        assert seen >= 3
        print('PASS %s: every point of the model where the file has it, in %d pieces' % (name, seen))

    # ---- a garment
    refs = {**f.carrier_files(), **f.body_files(2), **f.body_files(1)}
    given = tmp/'game files'
    given.mkdir()
    for name, (data, _) in refs.items():
        (given/(name+'.zdd')).write_bytes(data)
    (tmp/'pins.txt').write_text(''.join('%s %d %s\n' % (n, v, hashlib.sha256(d).hexdigest()) for n, (d, v) in refs.items()))
    env['MGS_TEST_PINS'] = str(tmp/'pins.txt')
    clothes = tmp/'clothes'
    clothes.mkdir()
    run('reference', '--plugins', clothes, '--from', given)
    shirt = X.garment_project(tmp/'Workshop'/'Red Stage Shirt')
    job = tmp/'job shirt'
    job.mkdir()
    (job/'source.txt').write_text(str(shirt/'fitted.glb')+'\n')
    run('finished', '--job', job, '--plugins', clothes, '--sex', 2, '--kind', 'top', '--label', 'Red Stage Shirt', '--credit', 'FurrVI Studio')
    note = (job/'fit.txt').read_text()
    assert 'its shape is kept as it is' in note, note
    answer = [l for l in run('save', '--job', job, '--plugins', clothes).splitlines() if l.startswith('OK save')]
    assert answer and answer[0].split()[3] == 'kit', answer
    kit = next((clothes/'modmee_garments/library/lucia'/answer[0].split()[2]).glob('additem-*'))
    want, seen = points((shirt/'fitted.glb').read_bytes()), 0
    for piece, d in drawables(kit):
        got = d.geometry(0)['pos'].astype(float)
        # (the saved mesh is finer: every point of the file is in it, and those between them lie on the same surface)
        there, off = cKDTree(got).query(want)[0].max(), off_surface(got, (shirt/'fitted.glb').read_bytes())
        assert there < 1e-4 and off < 1e-3, (piece.name, there, off)
        seen += 1
    assert seen == 3
    print('PASS Red Stage Shirt: saved as a wardrobe item in its own shape')
