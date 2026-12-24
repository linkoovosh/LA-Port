"""garment_studio: F5 -> Clothes -> Custom clothing (Garment Studio), offline.

Builds the hidden converter (source/src/garment_studio/helper_main.cpp) and tests/garment_studio.cpp with Clang and
ASan/UBSan, makes self-made fixtures (tests/_garment_fixtures.py: no game data) and checks:
  - codec units, hashes against the Python originals (joaat, name64, SHA-256 of the picked file);
  - reading: a rigged multicolour GLB with a removable mannequin, an unrigged OBJ in centimetres, a JPEG texture,
    and damaged files (refused with reasons, no crash);
  - fitting: by bones and by size, mesh toggles, size/position/turn, region colours from texture and material;
  - a clean install without AutoFit: fit, preview and save work; Wear needs the game files;
  - game files set up in F5 by the player's vicerpf (a mock) or from an AutoFit folder (read only);
  - the kit read back with the repository's own decoders (tools/clothing/app/gta6imp), its manifest, embedded name,
    joint tables, weights and region marks; source, reference and AutoFit files unchanged;
  - cloth that follows the many small joints which give the leads their shape (muscles), and the way without them;
  - two leads kept apart, cancellation, a stale plan, a changed source, a damaged saved garment, delete and put back;
  - the F5 pages replayed with the real converter (tests/garment_studio.cpp replay).
Set MODMEE_EVIDENCE=<new folder> to keep previews and a JSON report.
"""
import hashlib
import json
import math
import os
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / 'tests'))
import _garment_fixtures as F  # noqa: E402
from gta6imp import drawable as D, writer as W  # noqa: E402  (made importable by the fixtures module)

FLAGS = ['clang++', '-std=c++20', '-O1', '-g', '-Isource/src', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-DMGS_TEST_PINS']
ENV = dict(os.environ, ASAN_OPTIONS='detect_leaks=0', UBSAN_OPTIONS='print_stacktrace=1')
report = {}


def sha(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def tree_hashes(folder):
    return {str(p.relative_to(folder)): sha(p) for p in sorted(Path(folder).rglob('*')) if p.is_file()}


def run(exe, *args, expect=0, env=None):
    r = subprocess.run([str(exe), *map(str, args)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=env or ENV)
    if expect is not None and r.returncode != expect:
        print(r.stdout[-4000:])
        raise SystemExit('FAIL %s %s exited %d' % (Path(exe).name, ' '.join(map(str, args[:2])), r.returncode))
    return r


def answer(r, kind):
    lines = [l for l in r.stdout.splitlines() if l.startswith(kind + ' ')]
    return lines[-1][len(kind) + 1:] if lines else ''


def mgf(path):
    d = Path(path).read_bytes()
    assert d[:4] == b'MGF1' and struct.unpack_from('<I', d, len(d) - 4)[0] == (__import__('zlib').crc32(d[:-4]) & 0xffffffff)
    version, sex, kind, flags, nv, nt, nr, nbv, nbt = struct.unpack_from('<9I', d, 4)
    adj = struct.unpack_from('<13f', d, 40)
    at = 92
    wide = {1: 4, 2: 8}[version]  # joints a point
    vt = np.dtype([('pos', '<f4', 3), ('nrm', '<f4', 3), ('uv', '<f4', 2), ('region', 'u1'), ('weld', '<u4'), ('joint', '<u4', wide), ('weight', '<f4', wide)])
    v = np.frombuffer(d, vt, nv, at)
    at += nv * vt.itemsize
    idx = np.frombuffer(d, '<u4', nt * 3, at).reshape(-1, 3)
    at += nt * 12
    regions = []
    for r in range(nr):
        a = d[at:at + 3]
        c = d[at + 3:at + 6]
        area = struct.unpack_from('<f', d, at + 6)[0]
        regions.append((tuple(a), tuple(c), area))
        at += 10
    return dict(version=version, sex=sex, kind=kind, posed=bool(flags & 1), real=bool(flags & 2), v=v, idx=idx, regions=regions, adjust=adj, nbv=nbv, nbt=nbt)


def middle(m):
    """the middle of the cloth by its area (points lie closer together where the fit needed more of them)"""
    t = m['v']['pos'].astype(float)[m['idx']]
    area = np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1)
    return (t.mean(1) * area[:, None]).sum(0) / area.sum()


def plan_text(source, sha256, size, sex=2, kind='top', parts=(0, 1, 2), colours=8, size_=1.0, offset=(0, 0, 0), turn=(0, 0, 0), label='Test shirt',
              regions=None):
    t = ['Modmee garment plan 1', 'source ' + str(source), 'source_sha256 ' + sha256, 'source_size %d' % size, 'sex %d' % sex, 'kind ' + kind,
         'parts ' + ','.join(map(str, parts)), 'colours %d' % colours, 'size %.4f' % size_, 'width 1.0000', 'depth 1.0000', 'length 1.0000',
         'offset %.4f %.4f %.4f' % offset, 'turn %.2f %.2f %.2f' % turn]
    for r, rgb in (regions or {}).items():
        t.append('region %d %06X' % (r, rgb))
    t += ['label ' + label, 'end']
    return '\n'.join(t) + '\n'


def palettes(dr):
    """autokit.palettes without scipy: the sorted joint tables, one per geometry"""
    s = dr.r.sys
    sizes = [W.u16(s, r['record'] + 36) for r in dr.geos]
    rows = []
    for off in range(4, len(s) - 28, 8):
        n = W.u16(s, off)
        if n not in sizes or W.u32(s, off - 4) != 0x10001 or W.u16(s, off + 2) != 1:
            continue
        a = dr.r.sys_off(W.u64(s, off + 20))
        if a is None or a + 4 * n > len(s) or any(dr.r.sys_off(W.u64(s, off + k)) is None for k in (4, 12)):
            continue
        t = np.frombuffer(bytes(s), '<u4', n, a)
        if np.all(t[1:] > t[:-1]):
            rows.append(t)
    assert [len(a) for a in rows] == sizes
    return rows


def follows(dr, gi):
    """{joint id: how much each point of a mesh of a kit follows it}"""
    raw, table = dr.geometry(gi)['raw'], palettes(dr)[gi]
    ids = np.hstack([np.frombuffer(raw[k][1], 'u1').reshape(-1, 4) for k in (8, 9) if k in raw])
    weights = np.hstack([np.frombuffer(raw[k][1], 'u1').reshape(-1, 4) for k in (6, 7) if k in raw]).astype(int)
    if ids.shape != weights.shape:  # (a level with 4 joints a point)
        ids = ids[:, :weights.shape[1]]
    assert np.all(weights.sum(1) == 255) and ids[weights > 0].max() < len(table)
    out = {}
    for lane in range(ids.shape[1]):
        for j in np.unique(ids[weights[:, lane] > 0, lane]):
            on = np.flatnonzero((ids[:, lane] == j) & (weights[:, lane] > 0))
            out.setdefault(int(table[j]), np.zeros(len(ids)))[on] += weights[on, lane] / 255
    return out


def muscles(helper, tmp):
    """The game gives the leads their shape with the sizes of many small joints under the skin (Jason's jacket lies on about 150). Cloth
    has to follow the same ones, or the arms come through it: its joint table grows with them, a point follows up to 8. Here a body
    with 92 or 164 such joints, each pushed out by 3 cm: the cloth has to go out with the skin under it."""
    source = tmp / 'shirt.obj'
    F.obj_shirt(tmp)

    def made(name, around, ini='', short=False):
        d = tmp / name
        job, plugins, refs = d / 'job', d / 'plugins', d / 'refs'
        for p in (job, plugins, refs):
            p.mkdir(parents=True)
        body = F.body_files(1, muscles=around)
        files = {**F.carrier_files(short), **body}
        for n, (data, _) in files.items():
            (refs / (n + '.zdd')).write_bytes(data)
        (refs / 'toc.jsonl').write_text(''.join(json.dumps(dict(name=n, type='zdd', virtual=v)) + '\n' for n, (_, v) in files.items()))
        (d / 'pins.txt').write_text(''.join('%s %d %s\n' % (n, v, hashlib.sha256(x).hexdigest()) for n, (x, v) in files.items()))
        env = dict(ENV, MGS_TEST_PINS=str(d / 'pins.txt'))
        if ini:
            (plugins / 'modmee.ini').write_text(ini)
        run(helper, 'reference', '--plugins', plugins, '--from', refs, env=env)
        (job / 'source.txt').write_text(str(source) + '\n')
        run(helper, 'inspect', '--job', job, env=env)
        (job / 'plan.txt').write_text(plan_text(source, sha(source), source.stat().st_size, sex=1))
        run(helper, 'fit', '--job', job, '--plugins', plugins, env=env)
        run(helper, 'save', '--job', job, '--plugins', plugins, env=env)
        kit = next((plugins / 'modmee_garments/library/jason').glob('*/additem-gs*'))
        out = {}
        for f in kit.glob('*.zdd'):
            data = f.read_bytes()
            F.check_far_boxes(data)
            F.check_groups(data)
            dr = W.Drawable(data[16:], struct.unpack_from('<I', data, 8)[0] & 0x7ffffff0, f.stem)
            out[(f.stem.rpartition('_full')[2]) or 'far'] = dr
        assert sorted(out) == ['+hi', '+lo', 'far']
        # the skin under the cloth: the points of trunk and arms, how far each goes when the small joints push
        data, virt = next(v for k, v in body.items() if k.startswith('hand_'))
        skin = W.Drawable(data, virt, 'hand')
        return mgf(job / 'fit.mgf'), out, skin

    def pushed(dr, gi, names):
        """how far the points go when every small joint goes 3 cm away from the middle of the skin it holds"""
        geo = dr.geometry(gi)
        out = np.zeros((len(geo['pos']), 3))
        for j, share in follows(dr, gi).items():
            if j in names:
                out += share[:, None] * names[j]
        return geo['pos'].astype(np.float64), out

    def behind(kit, skin, level, around):
        """how far the cloth stays behind the skin under it, in mm on average"""
        names = {}
        for j, (at, _, t) in F.muscle_names(around).items():
            names[j] = .03 * np.array([math.cos(t), math.sin(t), 0] if isinstance(at, int) else [math.cos(t) * .5, math.sin(t), math.cos(t) * .8])
        at, goes = pushed(skin, 0, names)
        idx = skin.geometry(0)['tris']
        a, b, c = (at[idx[:, k]] for k in range(3))
        n = np.cross(b - a, c - a)
        n /= (n * n).sum(1)[:, None]
        p, q = pushed(kit[level], 0, names)
        off = []
        for i in range(0, len(p), max(1, len(p) // 400)):
            w = np.stack([(np.cross(c - b, p[i] - b) * n).sum(1), (np.cross(a - c, p[i] - c) * n).sum(1), (np.cross(b - a, p[i] - a) * n).sum(1)], 1).clip(0, 1)
            w /= w.sum(1)[:, None]
            t = np.argmin(np.linalg.norm(np.einsum('tk,tkx->tx', w, at[idx]) - p[i], axis=1))  # the nearest place on the skin
            off.append(np.linalg.norm(w[t] @ goes[idx[t]] - q[i]))
        return float(np.mean(off)) * 1000

    cases = {'grown': (8, '', False), 'off': (8, 'garment_muscles=0\n', False), 'short': (8, '', True), 'many': (16, '', False)}
    with ThreadPoolExecutor(2) as pool:
        got = dict(zip(cases, pool.map(lambda c: made(c, *cases[c]), cases)))
    tables, lanes, used, late = {}, {}, {}, {}
    for c, (fitted, kit, skin) in got.items():
        tables[c] = sorted({len(t) for dr in kit.values() for t in palettes(dr)})
        used[c] = set(np.unique(fitted['v']['joint'][fitted['v']['weight'] > 0]).tolist())
        lanes[c] = {level: max(int((np.array(list(follows(dr, gi).values())) > 0).sum(0).max()) for gi in range(len(dr.geos))) for level, dr in kit.items()}
        late[c] = {level: behind(kit, skin, level, cases[c][0]) for level in ('+hi', '+lo')}
    small = set(F.muscle_names(8))
    fitted, kit, _ = got['grown']
    assert fitted['version'] == 2 and tables['grown'] == [len(used['grown'])] and len(used['grown'] & small) > 72, (tables, len(used['grown']))
    assert all(set(t.tolist()) == used['grown'] for dr in kit.values() for t in palettes(dr))
    assert lanes['grown'] == {'+hi': 8, 'far': 4, '+lo': 4}, lanes
    assert late['grown']['+hi'] < 2.6 and late['many']['+hi'] < 2.8, late  # (0.42.1: 4.3 and 8.3 mm)
    assert late['grown']['+hi'] < late['off']['+hi'] * .6 and late['grown']['+lo'] < late['off']['+lo'], late
    assert tables['many'] == [153] and len(used['many']) > 153, (tables, len(used['many']))  # no garment of the game has more
    print('PASS cloth follows the small joints under the skin: %d joints in the table (at most 153), 8 a point near and 4 far; %.1f mm behind the skin, %.1f as 0.42.1'
          % (tables['grown'][0], late['grown']['+hi'], late['off']['+hi']))
    assert got['off'][0]['version'] == 1 and tables['off'] == [72] and set(lanes['off'].values()) == {4}, (tables, lanes)
    assert got['short'][0]['version'] == 2 and tables['short'] == [72] and used['short'] == used['grown'], tables
    print('PASS garment_muscles=0 keeps 72 joints, 4 a point; so does a carrier whose joint table is not laid out as the game\'s files have it')


def main():
    with tempfile.TemporaryDirectory(prefix='modmee-garment-') as tmp:
        tmp = Path(tmp)
        helper, test = tmp / 'modmee_garment', tmp / 'garment_test'
        subprocess.run(FLAGS + ['source/src/garment_studio/helper_main.cpp', '-o', str(helper)], cwd=root, check=True)
        subprocess.run(FLAGS + ['tests/garment_studio.cpp', '-o', str(test)], cwd=root, check=True)
        print(run(test, 'unit').stdout.rstrip())
        from _browser_character import exercise
        exercise(helper,tmp/'full character')
        from model_browser import fixtures
        fixtures(tmp/'browser')
        source=tmp/'browser'/'avatar.vrm'
        bridge=tmp/'avatar-job'
        bridge.mkdir()
        (bridge/'source.txt').write_text(str(source)+'\n')
        response=run(helper,'inspect','--job',bridge,'--avatar-preview','yes')
        assert 'M image' in response.stdout and 'Test Creator' in (bridge/'inspect.txt').read_text()
        no_setup={k:v for k,v in ENV.items() if not k.startswith('MODMEE_')}
        argv=['avatar','--job',bridge,'--plugins',tmp/'browser','--sha',sha(source)]
        missing=run(helper,*argv,expect=1,env=no_setup)
        assert 'optional setup' in missing.stdout and 'MODMEE_MODEL_PYTHON' not in answer(missing, 'FAIL')
        # A stand-in records the exact child argument list, never creates a slot or runs the game.
        fake=bridge/'pack.py'
        fake.write_text("import sys,pathlib,json; pathlib.Path(__file__).with_suffix('.json').write_text(json.dumps(sys.argv))")
        config=dict(no_setup,MODMEE_MODEL_PYTHON=sys.executable,MODMEE_CHARACTER_PACK=str(fake),MODMEE_FR1_RIG=str(bridge))
        run(helper,*argv,env=config)
        import json as json_bridge
        launch=json_bridge.loads(fake.with_suffix('.json').read_text())
        assert launch==[str(fake),str(source),'--rig',str(bridge),'--plugins',str(tmp/'browser'),'--browser-sha',sha(source),'--browser-job',str(bridge)]
        assert 'Reopen' in run(helper,*argv[:-1],'0'*64,env=config,expect=1).stdout
        # #95: a failed check without text printed "Import failed - " alone, and the helper showed it as "Garment".
        for printed, shown in (('', 'Character import stopped.'), ('   ', 'Character import stopped.'),
                               ('\xe4\xf6', 'Character import stopped.'),
                               ('3 faces point against their normals', '3 faces point against their normals'),
                               ('Missing C:\\Users\\x\\model.glb', 'Character import stopped.')):
            fake.write_text('import sys\nprint("checking")\nsys.exit(%r)\n' % ('Import failed - ' + printed))
            out = run(helper, *argv, env=config, expect=1).stdout
            line = [l for l in out.splitlines() if l.startswith('FAIL ')]
            assert len(line) == 1 and line[0].startswith('FAIL ' + shown) and 'Garment' not in line[0], (printed, out)
        source_pack = (root / 'tools/characters/pack.py').read_text()
        handler = compile('def check(): raise raised\ndef main(): check() if ours else dict()["source"]\n' +
                          source_pack[source_pack.index('def reason(error):'):], str(root / 'tools/characters/pack.py'), 'exec')
        damaged = "this file is damaged or not written to the standard. Open it in Blender and export it again (KeyError 'source')"
        for ours, raised, text in ((1, AssertionError(), 'model or texture validation failed'), (1, AssertionError('  '), 'model or texture validation failed'),
                                   (1, ValueError('atlas requires opaque materials'), 'atlas requires opaque materials'), (0, None, damaged)):
            try:
                exec(handler, {'__name__': '__main__', 'raised': raised, 'ours': ours, 'sys': sys, 'traceback': __import__('traceback'),
                               're': __import__('re'), 'Path': Path, 'ROOT': root / 'tools/characters'})
            except SystemExit as stop:
                assert str(stop) == 'Import failed - ' + text, (raised, str(stop))
            else:
                raise AssertionError('pack.py handler did not stop')
        # What the helper shows of it in F5: whole, and short enough for the line.
        fake.write_text('import sys\nsys.exit(%r)\n' % ('Import failed - ' + damaged))
        assert 'FAIL ' + damaged in run(helper, *argv, env=config, expect=1).stdout
        # Arms and legs as 0.41.2 placed them, unless modmee.ini says character_limbs=1. An older pack.py has no such option.
        (tmp / 'browser').mkdir(exist_ok=True)
        ini = tmp / 'browser/modmee.ini'
        for knows in (True, False):
            fake.write_text("import sys,pathlib,json; pathlib.Path(__file__).with_suffix('.json').write_text(json.dumps(sys.argv))" +
                            '  # --limbs-on-joints' * knows)
            for text, new in ((None, False), ('character_limbs=0\n', False), ('; character_limbs=1\n', False), ('character_limbs = 1\n', True)):
                ini.unlink(missing_ok=True)
                if text:
                    ini.write_text(text)
                run(helper, *argv, env=config)
                assert json_bridge.loads(fake.with_suffix('.json').read_text()) == launch + ['--limbs-on-joints'] * (new and knows), (text, knows)
        ini.unlink()
        print('PASS character import failures: an empty or unreadable reason gives the general message, pack.py names a check without text')
        print('PASS independent local VRM preview, missing setup, exact pack.py arguments and changed source rejection')
        # hashes against the Python originals
        names = ['SKEL_Pelvis', 'modmee_imp_gs0123abcd_f', 'tanktopcasual_fr1_023_disheveled_un_full', 'a', '', 'exactly16chars!!',
                 'modmee_imp_gs0123abcd_f_full+hi', 'gilethivis_mr1_000_regular_c_alt_00']
        out = run(test, 'hashes', *names).stdout.splitlines()
        for name, line in zip(names, out):
            w = line.split()
            assert int(w[-2], 16) == F.joaat(name) and int(w[-1], 16) == F.name64(name), name
        print('PASS joaat and name64 equal the Python originals for %d names' % len(names))

        # ---------------------------------------------------------------- fixtures
        fx = tmp / 'fixtures'
        (fx / 'damaged').mkdir(parents=True)
        (fx / 'tools').mkdir()
        (fx / 'shirt-rigged.glb').write_bytes(F.rigged_shirt_glb(True))
        (fx / 'shorts-jpeg.glb').write_bytes(F.shorts_jpeg_glb())
        (fx / 'notes.txt').write_text('not a model')
        F.obj_shirt(fx)
        damaged = F.damaged(fx / 'damaged')
        # a large garment for cancelling: a long fine tube (about a million triangles)
        g = F.Gltf()
        pos, nrm, uv, idx = F.tube([((0, 0.6 + 0.9 * i / 1000, 0), 'y', 0.18, 0.12) for i in range(1001)], n=700)
        m = g.material('Big', rgba=(0.5, 0.5, 0.5, 1))
        g.doc['scenes'][0]['nodes'] = [g.node(name='Coat', mesh=g.mesh('Coat', [dict(pos=pos, nrm=nrm, uv=uv, idx=idx, material=m)]))]
        (fx / 'big.glb').write_bytes(g.glb())
        F.mock_vicerpf(fx / 'tools' / 'vicerpf.exe')
        refs = dict(F.carrier_files())
        refs.update(F.body_files(2))
        refs.update(F.body_files(1))
        pins = tmp / 'pins.txt'
        pins.write_text(''.join('%s %d %s\n' % (n, v, hashlib.sha256(d).hexdigest()) for n, (d, v) in refs.items()))
        env = dict(ENV, MGS_TEST_PINS=str(pins))
        game = tmp / 'game'
        F.fake_game(game, refs)
        before_fixtures = tree_hashes(fx)
        before_game = tree_hashes(game)

        # ---------------------------------------------------------------- inspect
        plugins = tmp / 'clean' / 'plugins'
        plugins.mkdir(parents=True)
        jobs = tmp / 'jobs'

        def job(name, source):
            j = jobs / name
            j.mkdir(parents=True)
            (j / 'source.txt').write_text(str(source) + '\n')
            return j
        j = job('shirt', fx / 'shirt-rigged.glb')
        r = run(helper, 'inspect', '--job', j, env=env)
        ins = (j / 'inspect.txt').read_text()
        assert 'source_sha256 ' + sha(fx / 'shirt-rigged.glb') in ins and 'kind top' in ins and ' posable' in ins, ins
        parts = [l.split() for l in ins.splitlines() if l.startswith('part ')]
        assert len(parts) == 5 and [p[6] for p in parts].count('1') == 2 and parts[0][4] == '1' and parts[0][5] == '1', parts
        print('PASS inspect: 5 meshes (2 mannequin), the print texture read, skin and bones recognised, SHA-256 equals hashlib')
        jo = job('obj', fx / 'shirt.obj')
        run(helper, 'inspect', '--job', jo, env=env)
        assert 'kind top' in (jo / 'inspect.txt').read_text() and len([l for l in (jo / 'inspect.txt').read_text().splitlines() if l.startswith('part ')]) == 3
        jj = job('jpeg', fx / 'shorts-jpeg.glb')
        run(helper, 'inspect', '--job', jj, env=env)
        ij = (jj / 'inspect.txt').read_text()
        assert 'kind bottom' in ij and [l.split()[4] for l in ij.splitlines() if l.startswith('part ')] == ['1', '1', '1'], ij
        print('PASS OBJ with MTL and PNG, and a baseline JPEG texture, read')
        for name in damaged:
            jd = job('damaged-' + name, fx / 'damaged' / name)
            rd = run(helper, 'inspect', '--job', jd, expect=None, env=env)
            if name == 'badtexture.glb':
                assert rd.returncode == 0 and 'checksum' in (jd / 'inspect.txt').read_text(), rd.stdout
            else:
                assert rd.returncode == 1 and answer(rd, 'FAIL'), (name, rd.stdout)
        print('PASS %d damaged files: %d refused with a reason, a bad texture reported and replaced by its material colour' % (len(damaged), len(damaged) - 1))

        # ---------------------------------------------------------------- fit (clean install: the built-in body)
        src_sha, src_size = sha(fx / 'shirt-rigged.glb'), (fx / 'shirt-rigged.glb').stat().st_size

        def fit(j, **kw):
            (j / 'plan.txt').write_text(plan_text(kw.pop('source', fx / 'shirt-rigged.glb'), kw.pop('sha256', src_sha), kw.pop('size', src_size), **kw))
            return run(helper, 'fit', '--job', j, '--plugins', plugins, env=env)
        fit(j)
        base = mgf(j / 'fit.mgf')
        txt = (j / 'fit.txt').read_text()
        assert base['posed'] and not base['real'] and base['sex'] == 2 and len(base['regions']) >= 3 and 'body mannequin' in txt, txt
        clear = [l for l in txt.splitlines() if l.startswith('clearance ')][0].split()
        assert clear[2] == '0', clear  # no point left inside the body
        cols = [c for _, c, _ in base['regions']]
        near = lambda want: min(sum(abs(a - b) for a, b in zip(c, want)) for c in cols) < 70  # noqa: E731
        assert near((200, 30, 30)) and near((20, 30, 120)) and near((63, 179, 89)), cols
        report['fit_regions'] = ['#%02X%02X%02X' % c for c in cols]
        print('PASS fit by bones on the built-in body: %d points, %d triangles, regions %s, nothing inside' % (len(base['v']), len(base['idx']), ' '.join(report['fit_regions'])))
        jm = jobs / 'with-mannequin'
        jm.mkdir()
        fit(jm, parts=(0, 1, 2, 3, 4))
        assert len(mgf(jm / 'fit.mgf')['idx']) > len(base['idx'])
        jt = jobs / 'torso-only'
        jt.mkdir()
        fit(jt, parts=(0,))
        assert len(mgf(jt / 'fit.mgf')['idx']) < len(base['idx'])
        print('PASS mesh toggles change the fitted garment (mannequin in: more, sleeves out: fewer triangles)')
        ja = jobs / 'adjusted'
        ja.mkdir()
        fit(ja, size_=1.2, offset=(0, 0, 0.05), turn=(15, 0, 0))
        adj = mgf(ja / 'fit.mgf')
        b0, b1 = base['v']['pos'], adj['v']['pos']
        assert middle(adj)[2] > middle(base)[2] + 0.05 and np.ptp(b1[:, 2]) > np.ptp(b0[:, 2]) * 1.12 and abs(adj['adjust'][7] - 15) < 1e-3
        print('PASS size, position and turn reach the fitted garment')
        # unrigged OBJ in centimetres: fitted by size, sleeves laid onto the arms
        jo2 = jobs / 'obj-fit'
        jo2.mkdir()
        fit(jo2, source=fx / 'shirt.obj', sha256=sha(fx / 'shirt.obj'), size=(fx / 'shirt.obj').stat().st_size)
        to = (jo2 / 'fit.txt').read_text()
        mo = mgf(jo2 / 'fit.mgf')
        assert not mo['posed'] and 'centimetres' in to and 'sleeves laid on the arms' in to and np.ptp(mo['v']['pos'][:, 2]) < 1.0, to
        print('PASS unrigged OBJ in centimetres fitted by size; held-out sleeves laid onto the arms')
        # modmee.ini garment_fit=0: the same file the way 0.42.0 placed it
        jo3 = jobs / 'obj-fit-0420'
        jo3.mkdir()
        (plugins / 'modmee.ini').write_text('garment_fit=0\n')
        try:
            fit(jo3, source=fx / 'shirt.obj', sha256=sha(fx / 'shirt.obj'), size=(fx / 'shirt.obj').stat().st_size)
        finally:
            (plugins / 'modmee.ini').unlink()
        to = (jo3 / 'fit.txt').read_text()
        assert 'sleeve lowered' in to and 'laid on the arms' not in to and 'lifted over the skin' not in to and (jo3 / 'fit.mgf').read_bytes() != (jo2 / 'fit.mgf').read_bytes(), to
        print('PASS garment_fit=0 in modmee.ini: the sleeves are only lowered, nothing is lifted over the skin')
        jj2 = jobs / 'jpeg-fit'
        jj2.mkdir()
        fit(jj2, source=fx / 'shorts-jpeg.glb', sha256=sha(fx / 'shorts-jpeg.glb'), size=(fx / 'shorts-jpeg.glb').stat().st_size, kind='bottom')
        cj = [c for _, c, _ in mgf(jj2 / 'fit.mgf')['regions']]
        assert any(sum(abs(a - b) for a, b in zip(c, (240, 200, 40))) < 60 for c in cj) and any(sum(abs(a - b) for a, b in zip(c, (40, 160, 220))) < 60 for c in cj), cj
        print('PASS JPEG halves read as two fabric regions: %s' % ' '.join('#%02X%02X%02X' % c for c in cj))

        # ---------------------------------------------------------------- refusals: changed source, stale plan
        changed = fx / 'changed.glb'
        changed.write_bytes((fx / 'shirt-rigged.glb').read_bytes() + b' ')
        jc = jobs / 'changed'
        jc.mkdir()
        (jc / 'plan.txt').write_text(plan_text(changed, src_sha, src_size))
        rc = run(helper, 'fit', '--job', jc, '--plugins', plugins, expect=1, env=env)
        assert 'changed' in answer(rc, 'FAIL')
        changed.unlink()
        (j / 'plan.txt').write_text(plan_text(fx / 'shirt-rigged.glb', src_sha, src_size, size_=1.3))
        rs = run(helper, 'save', '--job', j, '--plugins', plugins, expect=1, env=env)
        assert 'does not belong' in answer(rs, 'FAIL')
        print('PASS a source changed after it was chosen and a plan changed after its fit are refused')

        # ---------------------------------------------------------------- cancel
        jb = job('big', fx / 'big.glb')
        p = subprocess.Popen([str(helper), 'inspect', '--job', str(jb)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env)
        time.sleep(0.2)
        assert p.poll() is None, 'the large file finished too early to cancel'
        p.kill()
        p.wait()
        assert not (jb / 'inspect.txt').exists() and not list(jb.glob('*.tmp*'))
        run(helper, 'inspect', '--job', jb, env=env)  # (the same job again: complete)
        assert (jb / 'inspect.txt').exists()
        print('PASS cancelled mid-way: no partial result; the same job runs again to the end')

        # ---------------------------------------------------------------- save on a clean install (no game files)
        (j / 'plan.txt').write_text(plan_text(fx / 'shirt-rigged.glb', src_sha, src_size, regions={1: 0x10C040}))
        fit(j, regions={1: 0x10C040})
        rs = run(helper, 'save', '--job', j, '--plugins', plugins, env=env)
        entry_id = answer(rs, 'OK').split()[1]
        assert answer(rs, 'OK').split()[2] == 'nokit'
        lucia = plugins / 'modmee_garments' / 'library' / 'lucia' / entry_id
        assert (lucia / 'entry.txt').exists() and (lucia / 'fit.mgf').exists() and not list(lucia.glob('additem-*'))
        assert mgf(lucia / 'fit.mgf')['regions'][1][1] == (0x10, 0xC0, 0x40)
        assert sorted(p.name for p in plugins.iterdir()) == ['modmee_garments'] and not (plugins / 'modmee_conv').exists()
        print('PASS clean install (no AutoFit, no Python): saved for Lucia without a kit, the player\'s region colour kept, nothing outside modmee_garments')

        # ---------------------------------------------------------------- game files: none, then AutoFit's folder, then vicerpf
        rr = run(helper, 'reference', '--plugins', plugins, expect=1, env=env)
        assert 'not found' in answer(rr, 'FAIL')
        autofit = tmp / 'autofit' / 'plugins'
        fitsrc = autofit / 'modmee_conv' / 'fitsrc'
        fitsrc.mkdir(parents=True)
        for n, (d, v) in refs.items():
            (fitsrc / (n + '.zdd')).write_bytes(d)
        (fitsrc / 'toc.jsonl').write_text(''.join(json.dumps(dict(name=n, type='zdd', virtual=v)) + '\n' for n, (d, v) in refs.items()))
        before_autofit = tree_hashes(fitsrc)
        run(helper, 'reference', '--plugins', autofit, env=env)
        assert tree_hashes(fitsrc) == before_autofit and (autofit / 'modmee_garments' / 'reference' / 'reference.txt').exists()
        print('PASS game files taken from an existing AutoFit folder, which stays unchanged')
        jr = jobs / 'reference'
        jr.mkdir()
        rv = run(helper, 'reference', '--plugins', plugins, '--vicerpf', fx / 'tools' / 'vicerpf.exe', '--game', game, '--job', jr, env=env)
        cache = plugins / 'modmee_garments' / 'reference'
        listing = (cache / 'reference.txt').read_text().splitlines()
        assert listing[0] == 'Modmee garment reference 1' and len(listing) == 10, listing
        assert tree_hashes(game) == before_game
        print('PASS game files read in F5 with the player\'s vicerpf (mock): 9 files checked into the cache; the game folder unchanged')

        # vicerpf as players have it (0.41.1): its own CLI shape, no name list, its own errors shown, old versions named,
        # a packs.rpf the running game keeps locked, and the carrier problems told apart
        def vr(case, extra_env=None, expect=0, game_dir=None):
            pl = tmp / ('vr-' + case) / 'plugins'
            jb = tmp / ('vr-' + case) / 'job'
            pl.mkdir(parents=True)
            jb.mkdir(parents=True)
            calls = tmp / ('vr-' + case) / 'calls.jsonl'
            e = dict(env, MOCK_VICERPF_LOG=str(calls), **(extra_env or {}))
            r = run(helper, 'reference', '--plugins', pl, '--vicerpf', fx / 'tools' / 'vicerpf.exe', '--game', game_dir or game, '--job', jb, expect=expect, env=e)
            made = [json.loads(l) for l in calls.read_text().splitlines()] if calls.exists() else []
            return r, pl, made, jb
        r, pl, calls, _ = vr('shape')
        ls = [c for c in calls if 'ls' in c]
        ex = [c for c in calls if 'extract' in c]
        assert calls[0] == ['--version'] and len(ls) == 4 and len(ex) == 9, calls
        assert all(c[0] == '--json' and c[-2] == 'ls' and '\\' not in c[-1] and c[-1].startswith(str(game) + '/packs.rpf/') for c in ls), ls
        assert all(c[0] == 'extract' and c[1].endswith('.zdd') and c[2] == '-o' for c in ex), ex
        print('PASS vicerpf called in its own form: --version first, then --json ls <game>/packs.rpf/... and extract by the entry path, one separator style')
        r, pl, calls, _ = vr('nonames', {'MOCK_VICERPF_NONAMES': '1'})
        assert len((pl / 'modmee_garments' / 'reference' / 'reference.txt').read_text().splitlines()) == 10
        print('PASS vicerpf without its name list: rows matched by name64, files taken by their hash name; 9 files checked')
        r, pl, calls, jb = vr('ls-fails', {'MOCK_VICERPF_FAIL': 'ls'})
        assert len((pl / 'modmee_garments' / 'reference' / 'reference.txt').read_text().splitlines()) == 10
        assert 'error: mock: this archive cannot be listed' in (jb / 'conv.log').read_text()
        print('PASS a vicerpf that cannot list still extracts each file by its path; its error is in conv.log')
        r, pl, calls, jb = vr('all-fail', {'MOCK_VICERPF_FAIL': 'all'}, expect=1)
        why = answer(r, 'FAIL')
        assert 'vicerpf could not list packs.rpf/packs/base/models/metapeds_' in why and 'error: mock: this archive cannot be listed' in why, why
        print('PASS vicerpf failing: its own last error line is in the message (#102):', why[:120])
        r, pl, calls, jb = vr('old', {'MOCK_VICERPF_VERSION': '0.2.0'}, expect=1)
        why = answer(r, 'FAIL')
        assert 'your vicerpf is 0.2.0' in why and '0.2.1 or newer' in why and len(calls) == 1, (why, calls)
        print('PASS an old vicerpf is named, with the version Modmee needs:', why)
        r, pl, calls, jb = vr('lock', {'MOCK_VICERPF_FAIL': 'lock'}, expect=1)
        why = answer(r, 'FAIL')
        cmd = pl / 'modmee_garments' / 'set-up-game-files.cmd'
        assert 'os error 32' in why and 'set-up-game-files.cmd' in why and cmd.exists(), why
        body = cmd.read_text()
        assert ' reference --plugins "%s" --vicerpf "%s" --game "%s"' % (pl, fx / 'tools' / 'vicerpf.exe', game) in body and 'pause' in body, body
        r, pl, calls, jb = vr('locked', {'MGS_TEST_LOCKED': '1'}, expect=1)
        assert 'locked' in answer(r, 'FAIL') and not [c for c in calls if 'ls' in c] and (pl / 'modmee_garments' / 'set-up-game-files.cmd').exists()
        print('PASS a packs.rpf the running game keeps locked: told so, with a set-up-game-files.cmd to run with the game closed')
        nogame = tmp / 'vr-nogame'
        nogame.mkdir()
        r, pl, calls, jb = vr('nogame', expect=1, game_dir=nogame)
        assert 'Choose the game folder' in answer(r, 'FAIL') and not calls
        print('PASS no game folder: the message says which folder to choose')
        bad = tmp / 'vr-bad'
        bad.mkdir()
        carrier = next(n for n in refs if n.endswith('_ws20'))
        (bad / (carrier + '.zdd')).write_bytes(b'not the game file')
        rb = run(helper, 'reference', '--plugins', tmp / 'vr-bad-plugins', '--from', bad, expect=1, env=env)
        assert answer(rb, 'FAIL') == 'found %s.zdd, but it is not from game 1.0.2.1 (a different game version or a changed file)' % carrier, answer(rb, 'FAIL')
        assert answer(rr, 'FAIL').startswith('the garment carrier file ') and answer(rr, 'FAIL').endswith(' was not found'), answer(rr, 'FAIL')
        print('PASS carrier problems told apart: not found (file named) and found but not game 1.0.2.1 (file named)')
        before_cache = tree_hashes(cache)

        # ---------------------------------------------------------------- the kit
        rb = run(helper, 'build', '--entry', lucia, '--plugins', plugins, env=env)
        entry = (lucia / 'entry.txt').read_text()
        kit_line = [l for l in entry.splitlines() if l.startswith('kit ')][0].split()
        kit = lucia / ('additem-' + kit_line[1])
        assert hashlib.sha256((kit / 'manifest.txt').read_bytes()).hexdigest() == kit_line[2]
        plan = (kit / 'additem.txt').read_text().splitlines()
        garment = 'modmee_imp_%s_f' % kit_line[1]
        assert plan[0] == 'item f' and plan[1].startswith('label ') and plan[2] == 'kit %08x %s' % (F.joaat(garment), garment), plan
        assert plan[3] == 'donor 28948af1' and plan[4] == 'sex 2' and plan[-1] == 'end'
        dest = garment + '_full'
        donor_part = 'tanktopcasual_fr1_023_disheveled_un_full'
        assert 'map %016x %s %016x' % (F.name64(donor_part), dest, F.name64(dest)) in plan
        man = json.loads((kit / 'manifest.txt').read_text())
        assert sorted(man) == sorted(dest + s for s in ('', '+hi', '+lo'))
        fitted = mgf(lucia / 'fit.mgf')
        fpos = fitted['v']['pos'].astype(np.float64)
        used_joints = set(np.unique(fitted['v']['joint'][fitted['v']['weight'] > 0]))
        for stem, rec in man.items():
            data = (kit / (stem + '.zdd')).read_bytes()
            F.check_far_boxes(data)
            F.check_groups(data)
            assert len(data) == rec['bytes'] and hashlib.sha256(data).hexdigest() == rec['sha256'] and data[:16].hex() == rec['header']
            assert ('file %s.zdd %d' % (stem, len(data))) in plan
            assert struct.unpack_from('<I', data, rec['joaat_at'])[0] == F.joaat(dest)
            v, p_ = (struct.unpack_from('<I', data, k)[0] & 0x7ffffff0 for k in (8, 12))
            assert 16 + v + p_ == len(data) and data[:16] == W.rsc8_header(v, p_)
            dr = W.Drawable(data[16:], v, stem)
            assert len(dr.geos) == (1 if '+' in stem else 2)
            for gi, table in enumerate(palettes(dr)):
                geo = dr.geometry(gi)
                assert len(table) == 72 and used_joints <= set(table.tolist())
                assert len(geo['tris']) == len(fitted['idx'])
                # every point of the kit is a fitted point (to the quantiser's step)
                gp = geo['pos'].astype(np.float64)
                sample = gp[::max(1, len(gp) // 1500)]
                worst = max(float(np.min(np.linalg.norm(fpos[None, :, :] - c[:, None, :], axis=2), axis=1).max()) for c in np.array_split(sample, 8))
                assert worst < 1e-4, worst
                w8 = geo['raw'][6][1]
                wsum = np.frombuffer(w8, 'u1').reshape(-1, 4).sum(1).astype(int)
                if 7 in geo['raw']:
                    wsum += np.frombuffer(geo['raw'][7][1], 'u1').reshape(-1, 4).sum(1).astype(int)
                assert np.all(wsum == 255)
                assert np.frombuffer(geo['raw'][8][1], 'u1').max() < 72
                marks = set(np.frombuffer(geo['raw'][1][1], 'u1').reshape(-1, 4)[:, 1].tolist())
                assert marks == {4 * r + 2 for r in range(len(fitted['regions']))}, marks
        assert tree_hashes(cache) == before_cache and tree_hashes(fx) == before_fixtures
        report['kit'] = {s: r['sha256'] for s, r in man.items()}
        print('PASS kit read back with the repository decoders: 3 files, RSC8 headers, manifest SHA-256/bytes/joaat_at, 72-joint tables, '
              'weights to 255, %d region marks, %d triangles per level' % (len(fitted['regions']), len(fitted['idx'])))
        print('PASS isolation: a NEW piece %08x (donor 28948af1 only referenced); picked files, game files and reference cache unchanged' % F.joaat(garment))

        # ---------------------------------------------------------------- two leads apart
        jj3 = jobs / 'jason'
        jj3.mkdir()
        (jj3 / 'source.txt').write_text(str(fx / 'shirt-rigged.glb') + '\n')
        before_lucia = tree_hashes(lucia)
        (jj3 / 'plan.txt').write_text(plan_text(fx / 'shirt-rigged.glb', src_sha, src_size, sex=1))
        run(helper, 'fit', '--job', jj3, '--plugins', plugins, env=env)
        mj = mgf(jj3 / 'fit.mgf')
        assert mj['sex'] == 1 and mj['real']  # (the cache holds Jason's body too: the game's own body this time)
        rj = run(helper, 'save', '--job', jj3, '--plugins', plugins, env=env)
        jid = answer(rj, 'OK').split()[1]
        jason = plugins / 'modmee_garments' / 'library' / 'jason' / jid
        jkit = list(jason.glob('additem-*'))
        assert answer(rj, 'OK').split()[2] == 'kit' and len(jkit) == 1
        jplan = (jkit[0] / 'additem.txt').read_text()
        assert 'item m' in jplan and 'donor 4336a5cf' in jplan and 'sex 1' in jplan and tree_hashes(lucia) == before_lucia
        print('PASS Jason\'s fit uses his body, his donor and his own folder; Lucia\'s saved garment unchanged')

        # ---------------------------------------------------------------- damage, delete, put back
        mg = bytearray((jason / 'fit.mgf').read_bytes())
        mg[100] ^= 0xFF
        (jason / 'fit.mgf').write_bytes(bytes(mg))
        rd = run(helper, 'build', '--entry', jason, '--plugins', plugins, expect=1, env=env)
        assert 'damaged' in answer(rd, 'FAIL')
        mg[100] ^= 0xFF
        (jason / 'fit.mgf').write_bytes(bytes(mg))
        run(helper, 'remove', '--plugins', plugins, '--lead', 'jason', '--id', jid, env=env)
        assert not jason.exists()
        rr = run(helper, 'restore', '--plugins', plugins, '--lead', 'jason', env=env)
        assert jason.exists() and answer(rr, 'OK') == 'restore ' + jid
        print('PASS a changed saved garment is refused; delete moves it aside and put back restores it')
        # a Lucia garment whose name holds "jason" stays Lucia's: put back for Jason never takes it
        jl = jobs / 'lucia-named-jason'
        jl.mkdir()
        (jl / 'plan.txt').write_text(plan_text(fx / 'shirt-rigged.glb', src_sha, src_size, label='My jason tee'))
        run(helper, 'fit', '--job', jl, '--plugins', plugins, env=env)
        lid = answer(run(helper, 'save', '--job', jl, '--plugins', plugins, env=env), 'OK').split()[1]
        assert lid.startswith('my-jason-tee-'), lid
        run(helper, 'remove', '--plugins', plugins, '--lead', 'lucia', '--id', lid, env=env)
        rj2 = run(helper, 'restore', '--plugins', plugins, '--lead', 'jason', expect=1, env=env)
        assert 'nothing to put back' in answer(rj2, 'FAIL') and not (plugins / 'modmee_garments' / 'library' / 'jason' / lid).exists()
        assert answer(run(helper, 'restore', '--plugins', plugins, '--lead', 'lucia', env=env), 'OK') == 'restore ' + lid
        assert not list((plugins / 'modmee_garments' / 'library' / 'lucia').glob('build-*')) and not list(jason.parent.glob('build-*'))
        print('PASS put back keeps each lead apart: Lucia\'s "My jason tee" is never put back for Jason; no scratch folder in a library')

        # ---------------------------------------------------------------- the muscles under the skin
        (tmp / 'muscles').mkdir()
        muscles(helper, tmp / 'muscles')

        # ---------------------------------------------------------------- previews and the F5 replay
        evidence = Path(os.environ['MODMEE_EVIDENCE']) if os.environ.get('MODMEE_EVIDENCE') else tmp / 'evidence'
        evidence.mkdir(parents=True, exist_ok=True)
        print(run(test, 'preview', lucia / 'fit.mgf', evidence / 'preview-lucia.png').stdout.rstrip())
        print(run(test, 'preview', jason / 'fit.mgf', evidence / 'preview-jason.png').stdout.rstrip())
        print(run(test, 'preview', jo2 / 'fit.mgf', evidence / 'preview-obj.png').stdout.rstrip())
        replay_plugins = tmp / 'replay' / 'plugins'
        replay_plugins.mkdir(parents=True)
        r = run(test, 'replay', helper, replay_plugins, fx, game, env=env)
        print(r.stdout.rstrip())
        assert tree_hashes(fx) == before_fixtures and tree_hashes(game) == before_game
        # a clean install beside an existing AutoFit converter (modmee.ini import_conv=<its conv.exe>, layered_clothing=0),
        # laid out as AutoFit keeps it: fitsrc with toc.jsonl, Lucia's body in fitsrc/bodysrc-fr1. conv.exe is never run.
        conv_home = tmp / 'AutoFit conv'
        fitsrc_c = conv_home / 'fitsrc'
        (fitsrc_c / 'bodysrc-fr1').mkdir(parents=True)
        (conv_home / 'conv.exe').write_bytes(b'MZ (a stand-in: never run)')
        lucia_body = set(F.body_files(2))
        for n, (d, v) in refs.items():
            ((fitsrc_c / 'bodysrc-fr1') if n in lucia_body else fitsrc_c).joinpath(n + '.zdd').write_bytes(d)
        (fitsrc_c / 'toc.jsonl').write_text(''.join(json.dumps(dict(name=n, type='zdd', virtual=v)) + '\n' for n, (d, v) in refs.items()))
        before_conv = tree_hashes(conv_home)
        conv_plugins = tmp / 'conv-replay' / 'plugins'
        conv_plugins.mkdir(parents=True)
        print(run(test, 'replay_conv', helper, conv_plugins, conv_home / 'conv.exe', fx, env=env).stdout.rstrip())
        conv_listing = (conv_plugins / 'modmee_garments' / 'reference' / 'reference.txt').read_text().splitlines()
        assert tree_hashes(conv_home) == before_conv and len(conv_listing) == 10, conv_listing
        assert sorted(p.name for p in conv_plugins.iterdir()) == ['modmee_garments']
        print('PASS the AutoFit converter folder unchanged; 9 reference files (3 from bodysrc-fr1) in Modmee\'s own cache only')
        report['tests'] = 'pass'
        (evidence / 'garment_studio.json').write_text(json.dumps(report, indent=1))
        print('PASS garment studio offline: fixtures and game folder unchanged after every run')


def export(folder):
    """fixtures for tests/garment_studio_windows.ps1 (the release-built converter on Windows): garments and synthetic
    stand-ins for the game files, which a release build must refuse (no test pins there)"""
    folder = Path(folder)
    folder.mkdir(parents=True)
    (folder / 'shirt-rigged.glb').write_bytes(F.rigged_shirt_glb(True))
    (folder / 'shorts-jpeg.glb').write_bytes(F.shorts_jpeg_glb())
    F.obj_shirt(folder)
    (folder / 'damaged').mkdir()
    F.damaged(folder / 'damaged')
    refs = folder / 'synthetic-refs'
    refs.mkdir()
    files = dict(F.carrier_files())
    files.update(F.body_files(2))
    for n, (d, v) in files.items():
        (refs / (n + '.zdd')).write_bytes(d)
    (refs / 'toc.jsonl').write_text(''.join(json.dumps(dict(name=n, type='zdd', virtual=v)) + '\n' for n, (d, v) in files.items()))
    (folder / 'SHA256SUMS.txt').write_text(''.join('%s  %s\n' % (sha(p), p.relative_to(folder).as_posix()) for p in sorted(folder.rglob('*')) if p.is_file()))
    print('PASS fixtures exported to', folder)


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--export':
        export(sys.argv[2])
    else:
        main()
