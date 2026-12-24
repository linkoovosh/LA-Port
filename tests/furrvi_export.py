"""A saved garment and an imported character as .glb files for FurrVI Studio and Blender (garment_studio/gs_export.hpp).

Made by the hidden program and read back with a strict reader written here: every triangle, colour and weight must be where the
game's own files have it. Then through Modmee's own reader for Studio files, as part of a project. Then everything it must refuse.
Made-up bodies, garments and rig files only; the Studio itself was not at hand.
"""
import hashlib
import io
import json
import os
import shutil
import struct
import subprocess
import sys
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory

import numpy as np
from PIL import Image

import _furrvi_fixtures as X
import _garment_fixtures as f
from _browser_character import textured

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/characters'))
from gta6imp import writer as W  # noqa: E402

MAIN = 'SKEL_Pelvis BM_Spine0 BM_Spine5 BM_Neck1 BM_Head'.split()
for side in 'LR':
    MAIN += [n % side for n in ('BM_%s_UpperArm', 'BM_%s_Forearm', 'SKEL_%s_Hand', 'BM_%s_Thigh', 'BM_%s_Calf', 'BM_%s_Foot')]


def read(data):
    """a .glb, or an assertion: everything the format promises is checked"""
    magic, version, size, n, kind = struct.unpack_from('<4sIIII', data)
    assert (magic, version, size, kind) == (b'glTF', 2, len(data), 0x4E4F534A) and n % 4 == 0
    doc = json.loads(data[20:20+n].decode())
    m, kind = struct.unpack_from('<II', data, 20+n)
    blob = data[28+n:]
    assert kind == 0x004E4942 and m == len(blob) and m % 4 == 0 and [b['byteLength'] for b in doc['buffers']] == [m]
    ends = 0
    for v in doc['bufferViews']:
        assert v['byteOffset'] >= ends and v['byteOffset'] % 4 == 0 and v['byteOffset']+v['byteLength'] <= m
        ends = v['byteOffset']+v['byteLength']

    def values(i):
        a = doc['accessors'][i]
        wide = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}[a['type']]
        kind = np.dtype({5121: 'u1', 5123: '<u2', 5126: '<f4'}[a['componentType']])
        v = doc['bufferViews'][a['bufferView']]
        assert a['count']*wide*kind.itemsize == v['byteLength']
        out = np.frombuffer(blob, kind, a['count']*wide, v['byteOffset']).reshape(a['count'], wide)
        if kind.kind == 'f':
            assert np.isfinite(out).all()
        if 'min' in a:
            assert np.array_equal(out.min(0), np.float32(a['min'])) and np.array_equal(out.max(0), np.float32(a['max']))
        return out

    assert doc['asset']['version'] == '2.0' and doc['asset']['generator'] == 'Modmee'
    (mesh,), (skin,) = doc['meshes'], doc['skins']
    (prim,) = mesh['primitives']
    pos, nrm, uv, joint, weight = (values(prim['attributes'][k]) for k in ('POSITION', 'NORMAL', 'TEXCOORD_0', 'JOINTS_0', 'WEIGHTS_0'))
    idx = values(prim['indices']).ravel()
    assert len(pos) == len(nrm) == len(uv) == len(joint) == len(weight) and idx.max() < len(pos) and len(idx) % 3 == 0
    assert 'min' in doc['accessors'][prim['attributes']['POSITION']]
    assert abs(np.linalg.norm(nrm, axis=1)-1).max() < 1e-5
    assert abs(weight.sum(1)-1).max() < 1e-5 and weight.min() >= 0 and joint.max() < len(skin['joints']) and not joint[weight == 0].any()
    # the skeleton: one tree, every joint in it once, and the rest pose the inverse matrices say
    names, at = {}, {}

    def walk(node, up):
        assert node not in at
        d = doc['nodes'][node]
        assert not {'rotation', 'scale', 'matrix'} & d.keys()
        at[node] = up+np.array(d.get('translation', (0, 0, 0)), float)
        names[node] = d['name']
        for c in d.get('children', ()):
            walk(c, at[node])

    scene = doc['scenes'][doc['scene']]['nodes']
    for root in scene:
        walk(root, np.zeros(3))
    assert len(at) == len(doc['nodes']) and len(set(names.values())) == len(names)
    assert [n for n in scene if doc['nodes'][n].get('mesh') == 0 and doc['nodes'][n]['skin'] == 0] and skin['skeleton'] in scene
    inverse = values(skin['inverseBindMatrices']).reshape(-1, 4, 4)
    for k, node in enumerate(skin['joints']):
        assert np.allclose(inverse[k][:3, :3], np.eye(3)) and np.allclose(inverse[k][3], [*-at[node], 1], atol=1e-6)
    joints = [names[n] for n in skin['joints']]
    assert sorted(joints) == sorted(MAIN)
    paint = doc['materials'][prim['material']]['pbrMetallicRoughness']
    image = doc['images'][doc['textures'][paint['baseColorTexture']['index']]['source']]
    v = doc['bufferViews'][image['bufferView']]
    picture = blob[v['byteOffset']:v['byteOffset']+v['byteLength']]
    assert image['mimeType'] == 'image/png' and picture[:8] == b'\x89PNG\r\n\x1a\n'
    one = np.zeros((len(pos), len(joints)))
    np.add.at(one, (np.arange(len(pos))[:, None], joint.astype(int)), weight)
    turn = lambda p: np.stack([p[:, 0], -p[:, 2], p[:, 1]], axis=1)  # noqa: E731  (into the game's axes)
    return dict(doc=doc, pos=turn(pos), nrm=turn(nrm), uv=uv, idx=idx, joints=joints, weight=one, picture=picture, at={names[n]: p for n, p in at.items()},
                copyright=doc['asset'].get('copyright', ''), about=doc['asset']['extras']['modmee'], name=mesh['name'])


def colours(m, most=0):
    """the picture's colour at every point; most: the picture first made smaller, as the importer reads it"""
    im = np.asarray(Image.open(io.BytesIO(m['picture'])).convert('RGB'))
    h, w = im.shape[:2]
    if step := -(-max(h, w)//most) if most else 0:
        h, w = h//step, w//step
        im = (im[:h*step, :w*step].astype(int).reshape(h, step, w, step, 3).sum((1, 3))+step*step//2)//(step*step)
    return im[np.clip((m['uv'][:, 1]*h).astype(int), 0, h-1), np.clip((m['uv'][:, 0]*w).astype(int), 0, w-1)]


# which main joint each of the game's joints moves with, as far as the made-up files use them
def home(name):
    side = next((s for s in 'LR' if '_%s_' % s in name), '')
    bone = name.replace('_%s_' % side, '_') if side else name
    for words, main in ((('Finger', 'Hand'), 'SKEL_%s_Hand'), (('Toe', 'Foot'), 'BM_%s_Foot'), (('Calf',), 'BM_%s_Calf'), (('Thigh', 'Quadriceps', 'Hamstrings'), 'BM_%s_Thigh'),
                        (('Forearm', 'Brachioradialis'), 'BM_%s_Forearm'), (('UpperArm', 'Bicep', 'Tricep', 'Deltoid'), 'BM_%s_UpperArm')):
        if side and any(w in bone for w in words):
            return main % side
    for words, main in ((('Neck', 'Throat', 'Mastoid', 'Trap', 'Hood'), 'BM_Neck1'), (('Head', 'Cheek', 'Chin', 'Occipitalis'), 'BM_Head'),
                        (('Pelvis', 'pelvis', 'ROOT', 'Butt', '_low', 'WeaponTuck'), 'SKEL_Pelvis'), (('Spine_Root', 'Spine0', 'Spine1', 'Spine2'), 'BM_Spine0')):
        if any(w in bone for w in words) and 'Trapezius' not in bone:
            return main
    return 'BM_Stomach' == bone and 'BM_Spine0' or 'BM_Spine5'


def fitted(path):
    """Modmee's own file of a fitted garment"""
    d = path.read_bytes()
    assert d[:4] == b'MGF1' and struct.unpack_from('<I', d, len(d)-4)[0] == zlib.crc32(d[:-4])
    nv, nt, nr = struct.unpack_from('<3I', d, 20)
    wide = {1: 4, 2: 8}[struct.unpack_from('<I', d, 4)[0]]  # joints a point
    kind = np.dtype([('pos', '<f4', 3), ('nrm', '<f4', 3), ('uv', '<f4', 2), ('region', 'u1'), ('weld', '<u4'), ('joint', '<u4', wide), ('weight', '<f4', wide)])
    v = np.frombuffer(d, kind, nv, 92)
    at = 92+nv*kind.itemsize
    idx = np.frombuffer(d, '<u4', nt*3, at)
    at += nt*12
    return v, idx, np.array([list(d[at+10*r+3:at+10*r+6]) for r in range(nr)])


def by_joint(joint, weight, names):
    """weights of the game's joints on the main ones, in the order of `names`"""
    order = {n: i for i, n in enumerate(names)}
    out = np.zeros((len(joint), len(names)))
    for h in np.unique(joint[weight > 0]):
        r, c = np.nonzero((joint == h) & (weight > 0))
        out[r, order[home(KNOWN[int(h)])]] += weight[r, c]
    return out/out.sum(1, keepdims=True)


KNOWN = {}
for line in (ROOT/'source/src/garment_studio/gs_export.hpp').read_text().split('"'):
    for word in line.split():
        if word.startswith(('SKEL_', 'BM_')):
            for side in 'LR':
                KNOWN[f.joaat(word.replace('*', side))] = word.replace('*', side)


with TemporaryDirectory(prefix='modmee-export-') as tmp, ThreadPoolExecutor(3) as pool:
    tmp = Path(tmp)
    helper = Path(sys.argv[1]) if len(sys.argv) > 1 else tmp/'modmee_garment'
    reader = tmp/'projects'  # (tests/furrvi_projects.cpp: the mod's reader of Studio files and the importer's reader of models)
    flags = ['clang++', '-std=c++20', '-O1', '-g1', '-Isource/src', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-DMGS_TEST_PINS']
    builds = [subprocess.Popen(flags+[ROOT/'tests/furrvi_projects.cpp', '-o', reader], cwd=ROOT)]
    if len(sys.argv) < 2:
        builds.append(subprocess.Popen(flags+['source/src/garment_studio/helper_main.cpp', '-o', helper], cwd=ROOT))
    assert [b.wait() for b in builds] == [0]*len(builds)
    game = tmp/'game'
    root = game/'mods'  # (Modmee's folder, inside the game's)
    (root/'modmee_core').mkdir(parents=True)
    (root/'modmee_characters').mkdir()
    (game/'packs.rpf').write_bytes(b'inert fixture')
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=0')

    def run(cmd, *args, expected=0, **more):
        p = subprocess.run([helper, cmd, *map(str, args)], capture_output=True, env=env | more, timeout=170)
        assert p.returncode == expected, (cmd, args, p.returncode, p.stdout[-400:], p.stderr[-600:])
        return p.stdout.decode()

    def character():
        """an imported character: the real converter with made-up rig files"""
        rig, pins = tmp/'rig', {}
        rig.mkdir()
        for name, (buf, v) in {**f.body_files(2, True), **f.carrier_files()}.items():
            if name.startswith('gilet'):
                buf, v = textured(buf, v)
            (rig/(name+'.zdd')).write_bytes(buf)
            pins[name] = (v, hashlib.sha256(buf).hexdigest().upper())
        pack, actual = tmp/'pack.py', ROOT/'tools/characters/pack.py'
        pack.write_text('import runpy, sys\nsys.path.insert(0, %r)\nfrom gta6imp import autofit\nassert autofit.REFERENCES.keys() == %r.keys()\n'
                        'autofit.REFERENCES = %r\nrunpy.run_path(%r, run_name="__main__")\n' % (str(actual.parent), pins, pins, str(actual)))
        (root/'modmee_core/character.bin').write_bytes(b'inert fixture')
        (root/'modmee.asi').write_bytes(b'inert fixture')
        (root/'modmee_people.txt').write_text('fixture=1')
        job, model = tmp/'job character', tmp/'ada.glb'
        job.mkdir()
        model.write_bytes(f.rigged_shirt_glb(full=True))
        (job/'source.txt').write_text(str(model))
        run('inspect', '--job', job, '--avatar-preview', 'yes', '--plugins', root)
        (job/'credit.txt').write_text('Sketchfab / "Ada" by J\u00f6rg \\ CC BY 4.0')
        (job/'title.txt').write_text('Ada: the second')
        said = run('avatar', '--job', job, '--plugins', root, '--sha', X.sha(model.read_bytes()), '--rig-mode', 'skin',
                   MODMEE_MODEL_PYTHON=sys.executable, MODMEE_CHARACTER_PACK=str(pack), MODMEE_FR1_RIG=str(rig), OPENBLAS_NUM_THREADS='1', OMP_NUM_THREADS='1')
        assert 'OK avatar' in said
        return root/'modmee_characters'/(root/'modmee_characters/selected.txt').read_text().split()[0]

    def garments():
        """the same made-up shirt saved for Lucia and for Jason"""
        refs = {**f.carrier_files(), **f.body_files(2), **f.body_files(1)}
        given = tmp/'game files'
        given.mkdir()
        for name, (data, _) in refs.items():
            (given/(name+'.zdd')).write_bytes(data)
        (tmp/'pins.txt').write_text(''.join('%s %d %s\n' % (n, v, hashlib.sha256(d).hexdigest()) for n, (d, v) in refs.items()))
        pins = dict(MGS_TEST_PINS=str(tmp/'pins.txt'))
        run('reference', '--plugins', root, '--from', given, **pins)
        shirt = tmp/'shirt.glb'
        shirt.write_bytes(f.rigged_shirt_glb())

        def one(sex, label, colours):
            job = tmp/('job %d' % sex)
            job.mkdir()
            (job/'source.txt').write_text(str(shirt)+'\n')
            run('inspect', '--job', job, '--plugins', root, **pins)
            (job/'plan.txt').write_text('\n'.join([
                'Modmee garment plan 1', 'source '+str(shirt), 'source_sha256 '+X.sha(shirt.read_bytes()), 'source_size %d' % shirt.stat().st_size,
                'sex %d' % sex, 'kind top', 'parts 0,1,2', 'colours %d' % colours, 'size 1.0000', 'width 1.0000', 'depth 1.0000', 'length 1.0000',
                'offset 0.0000 0.0000 0.0000', 'turn 0.00 0.00 0.00', 'region 0 10C040', 'label '+label, 'credit Made by a tester', 'end', '']))
            run('fit', '--job', job, '--plugins', root, **pins)
            said = [l for l in run('save', '--job', job, '--plugins', root, **pins).splitlines() if l.startswith('OK save')]
            return root/'modmee_garments/library'/('lucia' if sex == 2 else 'jason')/said[0].split()[2]
        return list(map(one, (2, 1), ('Red Stage Shirt', 'His shirt'), (8, 1)))

    made = pool.submit(character), pool.submit(garments)
    slot, (hers, his) = made[0].result(), made[1].result()
    before = {p: X.sha(p.read_bytes()) for p in sorted(root.rglob('*')) if p.is_file()}
    out = tmp/'My files \u00e4'
    out.mkdir()

    def export(*what, to=out, expected=0):
        said = run('export', '--plugins', root, *what, '--to', to, expected=expected).splitlines()[-1]
        assert expected or '/' not in said, said  # (no path in it: this line goes into modmee.log)
        return Path(to)/said[len('OK export '):] if not expected else said

    def again(path, m, garment):
        """the exported file as the model of a Studio project: Modmee's own readers must find the same model in it"""
        shop = tmp/('Workshop %d' % garment)
        more = dict(host='tshirt_%s_003_slim_full' % dict(jason='mr1', lucia='fr1')[m['about']['body']]) if garment else {}  # (the game piece says whose it is)
        project = (X.garment_project if garment else X.body_project)(shop/path.stem, name=path.stem, who=m['about']['body'], glb=path.read_bytes(), **more)
        model = project/('fitted.glb' if garment else 'build/character.glb')

        def ask(*args):
            p = subprocess.run([reader, *map(str, args)], capture_output=True, env=env, timeout=100)
            assert p.returncode == 0, (args, p.returncode, p.stdout[-400:], p.stderr[-900:])
            return p.stdout.decode().rstrip('\n')

        for given in (project, model):
            what, sex, _, ok, name, problem, notes, at = ask('open', given).split('|')
            assert (what, ok, name, problem, notes, at) == ('Garment' if garment else 'Body', '1', path.stem, '', '', str(model)), (path.name, what, ok, problem, notes)
            assert sex == {'jason': '1', 'lucia': '2'}[m['about']['body']]
        job = shop/'job'
        job.mkdir(exist_ok=True)
        assert ask('joints', model, job) == '1 '+str(model) and not any(job.iterdir())  # the game's skeleton, every joint there: taken as it is
        nv, nt, *bones = ask('read', model, tmp/'seen').split()
        assert (int(nv), int(nt)) == (len(m['pos']), len(m['idx'])//3) and sorted(bones) == sorted(m['joints']), (nv, nt, bones)
        raw = (tmp/'seen').read_bytes()
        kind = np.dtype([('pos', '<f4', 3), ('nrm', '<f4', 3), ('uv', '<f4', 2), ('colour', 'u1', 4), ('weight', '<f4', len(bones))])
        v = np.frombuffer(raw, kind, int(nv))
        idx = np.frombuffer(raw, '<u4', int(nt)*3, int(nv)*kind.itemsize)
        turn = lambda p: np.stack([p[:, 0], -p[:, 2], p[:, 1]], axis=1)  # noqa: E731
        assert abs(turn(v['pos'])-m['pos']).max() < 1e-6 and abs(turn(v['nrm'])-m['nrm']).max() < 1e-5 and np.array_equal(v['uv'], m['uv'])
        assert abs(v['weight'][:, [bones.index(j) for j in m['joints']]]-m['weight']).max() < 1e-6
        # the same triangles in the same order; the reader turns one round whose points face the other way
        mine, theirs = m['idx'].reshape(-1, 3), idx.reshape(-1, 3)
        turned = ~(mine == theirs).all(1)
        assert np.array_equal(mine[turned][:, [0, 2, 1]], theirs[turned]) and turned.mean() < .05, turned.mean()
        assert (v['colour'][:, 3] == 255).all() and np.array_equal(v['colour'][:, :3], colours(m, 512))
        return int(turned.sum())

    # ---- a garment: its triangles, colours and weights
    for folder, sex, name in ((hers, 'lucia', 'Red Stage Shirt'), (his, 'jason', 'His shirt')):
        path = export('--garment', sex+'/'+folder.name)
        assert path == out/(name+'.glb'), path
        m = read(path.read_bytes())
        v, idx, paint = fitted(folder/'fit.mgf')
        assert np.array_equal(m['pos'][m['idx']], v['pos'][idx]) and abs(m['nrm'][m['idx']]-v['nrm'][idx]).max() < 1e-5
        region = np.sort(v['region'][idx].reshape(-1, 3), axis=1)[:, 1]  # what most of a triangle's points say (three different ones: the middle one)
        clear = np.array([len(set(t)) < 3 for t in v['region'][idx].reshape(-1, 3)])
        shown = colours(m)[m['idx']].reshape(-1, 3, 3)
        assert np.array_equal(shown[clear], np.repeat(paint[region][:, None], 3, axis=1)[clear]) and clear.mean() > .99
        assert (0x10, 0xC0, 0x40) in {tuple(c) for c in paint} and len(paint) == (1 if sex == 'jason' else len(paint)) and (sex == 'jason' or len(paint) > 1)
        # the weights; a Studio file has room for four joints a point: the strongest four, together all of it again
        given, want = m['weight'][m['idx']], by_joint(v['joint'], v['weight'], m['joints'])[idx]
        kept = np.where(given > 0, want, 0)
        assert abs(given-kept/kept.sum(1, keepdims=True)).max() < 1e-5 and abs(np.sort(want, 1)[:, -4:].sum(1)-kept.sum(1)).max() < 1e-5
        assert kept.sum(1).min() > .8, kept.sum(1).min()
        assert m['about'] == dict(version=1, what='top', body=sex) and m['copyright'] == 'Made by a tester' and m['name'] == name
        assert m['at']['SKEL_L_Hand'][0] > .5 and m['at']['SKEL_R_Hand'][0] < -.5 and m['at']['BM_Head'][1] > .5 and m['at']['BM_L_Foot'][1] < -.85
        faces = m['pos'][m['idx']].reshape(-1, 3, 3)
        outward = np.einsum('ij,ij->i', np.cross(faces[:, 1]-faces[:, 0], faces[:, 2]-faces[:, 0]), m['nrm'][m['idx']].reshape(-1, 3, 3).sum(1))
        assert (outward > 0).mean() > .95, (outward > 0).mean()
        again(path, m, True)
        print('PASS %s: %d triangles, %d points, %d colours, as they are in the wardrobe item and in a Studio project' % (name, len(m['idx'])//3, len(m['pos']), len(paint)))

    # ---- a character: the game's own file and its picture
    path = export('--character', slot.name)
    assert path == out/'Ada the second.glb', path
    m = read(path.read_bytes())
    (whole,) = slot.glob('kits/*/*_whole+hi.zdd')
    data = whole.read_bytes()
    d = W.Drawable(data[16:], struct.unpack_from('<I', data, 8)[0] & 0x7ffffff0, whole.stem)
    g = d.geometry(0)
    tris = np.asarray(g['tris']).ravel()
    assert np.array_equal(np.float32(m['pos'][m['idx']]), np.float32(g['pos'])[tris]) and np.array_equal(m['uv'][m['idx']], np.float32(g['uv0'])[tris])
    assert m['picture'] == (slot/'diffuse.png').read_bytes() and m['about'] == dict(version=1, what='character', body='lucia')
    assert m['copyright'].startswith('Sketchfab / "Ada" by ') and m['name'].startswith('Ada: the second'), m['copyright']
    # each limb hangs on its own joint
    for joint in ('SKEL_L_Hand', 'SKEL_R_Hand', 'BM_L_Foot', 'BM_R_Foot', 'BM_Head'):
        mine = m['weight'][:, m['joints'].index(joint)] > .9
        where = m['pos'][mine].mean(0)
        assert mine.any() and np.linalg.norm(where-[m['at'][joint][0], -m['at'][joint][2], m['at'][joint][1]]) < .35, (joint, where)
    again(path, m, False)
    print('PASS Ada: %d triangles and the whole picture, as they are in the game file and in a Studio project' % (len(m['idx'])//3))

    # ---- a name that is taken is never written over
    first = path.read_bytes()
    assert export('--character', slot.name) == out/'Ada the second 2.glb' and path.read_bytes() == first == (out/'Ada the second 2.glb').read_bytes()
    (out/'Ada the second 3.glb').symlink_to(tmp/'nowhere')
    assert export('--character', slot.name).name == 'Ada the second 4.glb' and not (tmp/'nowhere').exists()

    # ---- what it must refuse
    tidy = tmp/'refused'
    tidy.mkdir()
    (tmp/'a file').write_text('x')
    (tmp/'a link').symlink_to(tidy)
    (game/'DLC').mkdir()
    ok = ('--garment', 'lucia/'+hers.name)
    refused = [(('--garment', g), tidy, 'say which' if '/' not in g or g.split('/')[0] not in ('lucia', 'jason') else 'not a saved garment') for g in (
        'bob/'+hers.name, hers.name, '/', '..', 'lucia/', 'lucia/..', 'lucia/../jason/'+his.name, 'lucia/'+hers.name+'/', 'lucia/'+'a'*60, 'lucia/C:', 'lucia/'+hers.name.upper())]
    refused += [(('--character', c), tidy, 'say which') for c in ('8', '-1', '00', '0/..', 'x', ' ')] + [(('--character', '7'), tidy, 'not there any more')]
    refused += [((), tidy, 'say which'), ((*ok, '--character', slot.name), tidy, 'say which'), (('--garment', 'jason/'+hers.name), tidy, 'cannot be exported')]
    refused += [(ok, to, why) for to, why in (
        ('', 'Choose a folder on one of your drives'), ('.', 'Choose a folder on one of your drives'), ('files', 'Choose a folder on one of your drives'), ('/', 'Choose a folder on one of your drives'),
        ('//server/share', 'not there'), (tmp/'missing', 'not there'), (tmp/'a file', 'not there'), (tmp/'a link', 'is a link'), (root, 'belongs to the game'),
        (root/'modmee_core', 'belongs to the game'), (game, 'belongs to the game'), (game/'DLC', 'belongs to the game'), (tidy/'..'/'game'/'DLC', 'belongs to the game'))]
    for (what, to, why), said in zip(refused, pool.map(lambda r: export(*r[0], to=r[1], expected=1), refused)):
        assert said.startswith('FAIL ') and why in said, (what, to, said)

    # damaged and hostile files: each in its own copy of Modmee's folder
    def copy(name):
        there = tmp/('copy '+name)
        shutil.copytree(root, there, symlinks=True)
        return there, there/slot.relative_to(root), there/hers.relative_to(root)

    def sealed(kit, data):
        """a changed body file whose checksum is right again: the reader itself has to refuse it"""
        (kit/whole.name).write_bytes(data)
        listed = json.loads((kit/'manifest.txt').read_text())
        listed[whole.stem]['sha256'] = X.sha(data)
        (kit/'manifest.txt').write_text(json.dumps(listed))

    def damaged(name):
        there, body, coat = copy(name)
        kit = body/whole.parent.relative_to(slot)
        what, args = name.split(' ', 1)[0], ('--character', slot.name)
        good = whole.read_bytes()
        if what == 'removed':
            (body/'remove-pending.txt').write_text('1')
        elif what == 'changed':
            sealed(kit, good)
            (kit/whole.name).write_bytes(good[:900]+bytes([good[900] ^ 1])+good[901:])
        elif what == 'cut':
            sealed(kit, good[:int(name.split()[1])])
        elif what == 'numbers':
            rng = np.random.default_rng(int(name.split()[1]))
            data = bytearray(good)
            for at in rng.integers(16, 3000, 6):
                data[at:at+4] = rng.choice([b'\xff\xff\xff\xff', b'\0\0\0\x80', b'\0\0\xc0\x7f', b'\xff\xff\0\0'])
            sealed(kit, bytes(data))
        elif what == 'no-manifest':
            (kit/'manifest.txt').unlink()
        elif what == 'manifest':
            (kit/'manifest.txt').write_text('['*200000)
        elif what == 'two':
            shutil.copy(kit/whole.name, kit/('x'+whole.name))
        elif what == 'picture':
            (body/'diffuse.png').write_bytes({'cut': b'\x89PNG', 'huge': b'\x89PNG\r\n\x1a\n\0\0\0\rIHDR'+struct.pack('>II', 1 << 30, 1 << 30)+b'\x08\x06\0\0\0'+bytes(9),
                                              'other': b'GIF89a'+bytes(90)}[name.split()[1]])
        elif what == 'linked-picture':
            (body/'diffuse.png').unlink()
            (body/'diffuse.png').symlink_to(slot/'diffuse.png')
        elif what == 'linked-slot':
            shutil.rmtree(body)
            body.symlink_to(slot)
        else:
            args = ok
            data = (coat/'fit.mgf').read_bytes()
            if what == 'garment-byte':
                (coat/'fit.mgf').write_bytes(data[:500]+bytes([data[500] ^ 1])+data[501:])
            elif what == 'garment-cut':
                cut = data[:len(data)//2]
                (coat/'fit.mgf').write_bytes(cut)
                (coat/'entry.txt').write_text((coat/'entry.txt').read_text().replace(X.sha(data), X.sha(cut)))
            elif what == 'garment-link':
                shutil.rmtree(coat)
                coat.symlink_to(hers)
        to = tmp/('to '+name)
        to.mkdir()
        p = subprocess.run([helper, 'export', '--plugins', there, *args, '--to', to], capture_output=True, env=env, timeout=100)
        said = p.stdout.decode().strip().splitlines()[-1]
        assert (p.returncode, said[:5]) in ((1, 'FAIL '), (0, 'OK ex')), (name, p.returncode, p.stdout[-300:], p.stderr[-900:])
        for made in to.iterdir():
            read(made.read_bytes())  # (a changed number can still be a good file: then the export is one, too)
        assert len(list(to.iterdir())) == (p.returncode == 0)
        shutil.rmtree(there)
        return name, p.returncode, said

    mesh = 16+(struct.unpack_from('<I', data, 8)[0] & 0x7ffffff0)+max(b.gfx_off+b.bytes for b in d.bufs)  # (behind it come pictures the export does not need)
    must = ['removed', 'changed', *('cut %d' % n for n in (0, 9, 2000, mesh//3, mesh-mesh//9)), 'no-manifest', 'manifest', 'two', 'picture cut', 'picture huge', 'picture other',
            'linked-picture', 'linked-slot', 'garment-byte', 'garment-cut', 'garment-link']
    results = list(pool.map(damaged, must+['numbers %d' % i for i in range(24)]))
    for name, code, said in results[:len(must)]:
        assert code == 1, (name, said)
        assert str(tmp) not in said, said
    assert not any(tidy.iterdir())

    # names from outside: always one plain file in the folder that was chosen
    def named(pair):
        label, want = pair
        there, body, _ = copy('n%d' % (zlib.crc32(label.encode())))
        (body/'custom.txt').write_text(label+'\n')
        to = tmp/('names %d' % zlib.crc32(label.encode()))
        to.mkdir()
        run('export', '--plugins', there, '--character', slot.name, '--to', to)
        shutil.rmtree(there)
        (only,) = to.iterdir()
        read(only.read_bytes())
        assert only.name == want, (label, only.name)

    list(pool.map(named, (('..\\..\\evil', '.. .. evil.glb'), ('/etc/passwd', 'etc passwd.glb'), ('con', 'Modmee con.glb'), ('LPT1.x', 'Modmee LPT1.x.glb'), ('a<b>:"c"|?*. .', 'a b c.glb'),
                          ('\u540d\u524d', 'Modmee export.glb'), ('x'*300, 'x'*60+'.glb'), ('"},{"name":"\\', '},{ name.glb'))))
    assert before == {p: X.sha(p.read_bytes()) for p in sorted(root.rglob('*')) if p.is_file()}, 'the export changed one of its sources'
    print('PASS refusals: %d wrong requests, %d damaged files, 24 with wild numbers (%d still whole), 8 odd names; nothing written over, no source changed'
          % (len(refused), len(must), sum(c == 0 for _, c, _ in results[len(must):])))
