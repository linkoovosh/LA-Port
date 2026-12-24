"""FurrVI Studio's Workshop projects and VicePeds characters (gs_furrvi.hpp): good, unfinished, newer, cut-off and hostile ones."""
import hashlib
import json
import os
import struct
import subprocess
import sys
import time
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tests'))
import _furrvi_fixtures as x  # noqa: E402

ENV = os.environ | {'ASAN_OPTIONS': 'detect_leaks=0'}
done = 0


def check(ok, *what):
    global done
    done += 1
    if not ok:
        raise SystemExit('FAIL ' + ' '.join(str(w) for w in what))


def png_bomb(w, h):
    """a tiny picture that claims to be huge"""
    def chunk(t, d):
        return struct.pack('>I', len(d))+t+d+struct.pack('>I', zlib.crc32(t+d))
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))+chunk(b'IDAT', zlib.compress(b'\0'*1000))+chunk(b'IEND', b'')


def read_glb(b):
    n, = struct.unpack_from('<I', b, 12)
    total, = struct.unpack_from('<I', b, 8)
    assert b[:4] == b'glTF' and total == len(b) and n % 4 == 0
    return json.loads(b[20:20+n]), b[20+n:]


with TemporaryDirectory() as t:
    t = Path(t)
    exe = t/'projects'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-g', '-Wall', '-Wextra', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', ROOT/'source/src', ROOT/'tests/furrvi_projects.cpp', '-o', exe], check=True)

    def run(*a, code=0):
        r = subprocess.run([exe, *map(str, a)], capture_output=True, env=ENV, timeout=300)
        out = r.stdout.decode()
        check(r.returncode == code, a[0], 'gave', r.returncode, out[-600:], r.stderr.decode()[-2500:])
        return out

    def look(p):
        what, sex, kind, ok, name, problem, notes, model = run('open', p).rstrip('\n').split('|')
        return dict(what=what, sex=int(sex), kind=kind, ok=ok == '1', name=name, problem=problem, notes=notes, model=model)

    run('names')
    w = t/'Workshop'
    # ---- good ones
    x.body_project(w/'neon-ada')
    r = look(w/'neon-ada')
    check(r == dict(what='Body', sex=2, kind='top', ok=True, name='Neon Ada', problem='', notes='', model=str(w/'neon-ada/build/character.glb')), r)
    check(look(w/'neon-ada/build/character.glb') == r, 'the model itself')
    x.garment_project(w/'stage-shirt')
    r = look(w/'stage-shirt')
    check(r == dict(what='Garment', sex=2, kind='top', ok=True, name='Red Stage Shirt', problem='', notes='', model=str(w/'stage-shirt/fitted.glb')), r)
    check(look(w/'stage-shirt/fitted.glb') == r, 'the garment itself')
    x.garment_project(w/'boots', name='Boots', host='shoesflipflops_mr1_006_low_fh_full', who='jason')
    r = look(w/'boots')
    check((r['what'], r['sex'], r['kind'], r['ok']) == ('Garment', 1, 'shoes', True), r)
    source = x.body_glb(drop=(), extras=dict(characterswap=dict(tool='VicePeds Importer', target='female')))
    ada = x.character(t/'chars/ada.character', source)
    r = look(ada)
    check((r['what'], r['sex'], r['ok'], r['name'], r['model']) == ('Custom Body', 2, True, 'Neon Ada', str(ada)), r)
    run('source', ada, t/'ada.glb')
    check((t/'ada.glb').read_bytes() == source, 'the model comes out as it went in')
    # a name in any language, control characters and marks that turn text around are gone
    x.body_project(w/'names', name='Ada \u202e|\u0007 \u00fcber \u6771\u4eac')
    r = look(w/'names')
    check(r['ok'] and r['name'] == 'Ada \u00fcber \u6771\u4eac', r)

    # ---- not finished, or nothing to import: one plain sentence
    x.write(w/'new/project.json', dict(workflow='body', version=1, name='New'))
    x.write(w/'raw/project.json', dict(workflow='garment', name='Raw'))
    x.write(w/'raw/source.glb', b'x')
    x.write(w/'print/project.json', dict(workflow='texture', name='Stars', body='jason'))
    x.write(w/'face/project.json', dict(workflow='face', version=2, name='Face', character='vicki'))
    for name, what, text in (('new', 'Body', 'Not built yet'), ('raw', 'Garment', 'Not fitted yet'), ('print', 'Picture', 'holds no model'), ('face', 'Face', 'no way to put one on')):
        r = look(w/name)
        check(r['what'] == what and not r['ok'] and text in r['problem'] and not r['model'], r)
    r = look(x.character(t/'chars/old.character'))
    check(not r['ok'] and 'Save it again in the VicePeds importer' in r['problem'], r)
    for p in (t/'nothing', t, t/'ada.glb', w):
        check(look(p)['what'] == '', p, 'is no project')

    # ---- a newer Studio or VicePeds
    x.body_project(t/'newer/a', version=2)
    r = look(t/'newer/a')
    check(not r['ok'] and 'newer FurrVI Studio (version 2)' in r['problem'], r)
    r = look(t/'newer/a/build/character.glb')
    check(r['ok'] and 'newer FurrVI Studio' in r['notes'], 'a model chosen by hand still opens', r)
    x.body_project(t/'newer/b', runtime='format=2\ncharacter=lucia\nglb=build\\character.glb\n')
    check('newer FurrVI Studio' in look(t/'newer/b')['problem'], 'runtime.txt format 2')
    r = look(x.character(t/'newer/c.character', source, format=3))
    check(not r['ok'] and 'another version of VicePeds' in r['problem'], r)

    # ---- paths that leave the project
    for i, path in enumerate(('..\\other\\build\\character.glb', '../secret.glb', 'C:\\Windows\\x.glb', '\\\\server\\share\\x.glb', '/etc/hostname.glb', 'build\\nul.glb', 'CON', 'build\\character.glb:x',
                              'build\\character.tex')):
        x.body_project(t/f'path/{i}', runtime='format=1\ncharacter=lucia\nglb='+path+'\n')
        r = look(t/f'path/{i}')
        check(not r['ok'] and 'outside its own folder' in r['problem'], path, r)
    x.body_project(t/'path/tex', runtime='format=1\ncharacter=jason\nglb=build\\character.glb\ntex=..\\..\\x.tex\n')
    r = look(t/'path/tex')
    check(r['ok'] and r['sex'] == 1 and 'outside the project' in r['notes'], r)
    # links
    x.write(t/'secret.glb', x.body_glb())
    x.body_project(t/'link/a')
    (t/'link/a/build/character.glb').unlink()
    (t/'link/a/build/character.glb').symlink_to(t/'secret.glb')
    check(not look(t/'link/a')['ok'], 'a linked model')
    (t/'link/b').symlink_to(w/'neon-ada')
    check(look(t/'link/b')['what'] == '', 'a linked project')
    (t/'link/c.character').symlink_to(ada)
    check(look(t/'link/c.character')['what'] == '', 'a linked character')

    # ---- sizes and claims
    p = x.body_project(t/'huge/a')
    with open(p/'build/character.glb', 'r+b') as h:
        h.truncate((128 << 20)+1)
    check('larger than 128 MB' in look(p)['problem'], 'a huge model')
    p = x.body_project(t/'huge/b')
    with open(p/'project.json', 'r+b') as h:
        h.truncate((1 << 20)+1)
    check(not look(p)['ok'], 'a huge project.json')
    p = x.body_project(t/'huge/c')
    x.write(p/'project.json', b'{"workflow":"body","x":'+b'['*100000)
    check('damaged' in look(p)['problem'], 'deep brackets')
    p = x.character(t/'huge/d.character', source)
    with open(p, 'r+b') as h:
        h.truncate((512 << 20)+1)
    check('larger than 512 MB' in look(p)['problem'], 'a huge character')
    head = lambda parts: x.character(t/'huge/e.character', source, parts=parts)  # noqa: E731
    good = [48, len(source), x.sha(source)]
    for part in ([-16, 100, good[2]], [8, 100, good[2]], [2**40, 100, good[2]], [48, 2**40, good[2]], [48, 0, good[2]], [48, len(source)+16, good[2]], [48.5, 100, good[2]], [48, 100, 'zz'*32],
                 [48, 100, 'ab'], [1e300, 1e300, good[2]], [48], [], [None, None, None], [48, 2**63, good[2]], ['48', '100', good[2]]):
        check(not look(head(dict(source=part)))['ok'], 'part', part)
    check(look(head(dict(source=good)))['ok'], 'the good part')
    p = head(dict(source=[48, len(source), '0'*64]))
    check(look(p)['ok'], 'a wrong checksum shows only when the model is read')
    check('checksum does not match' in run('source', p, t/'no.glb', code=3) and not (t/'no.glb').exists() and not list(t.glob('no.glb*')), 'nothing is left of it')
    p = x.body_project(t/'huge/f')
    for data, text in ((b'FTEX', 'picture sheet is not'), (b'PNG!'+x.tex()[4:], 'not a picture sheet'), (x.tex()[:4]+b'\x03'+x.tex()[5:], 'another version'), (x.tex()[:-1], 'incomplete'),
                       (x.tex()+b'x', 'incomplete'), (struct.pack('<4sHHIII', b'FTEX', 2, 0, 65535, 65535, 1), 'damaged'), (struct.pack('<4sHHIII', b'FTEX', 2, 0, 0, 16, 1), 'damaged')):
        x.write(p/'build/character.tex', data)
        r = look(p)
        check(r['ok'] and text in r['notes'], text, r)
    # a picture that claims 60000 x 60000: the header reader does not touch it (the importer refuses it, tests/furrvi_import.py)
    import _garment_fixtures as f
    g = f.Gltf()
    g.image(png_bomb(60000, 60000), 'image/png')
    x.body_project(t/'huge/g', glb=g.glb())
    check(look(t/'huge/g')['ok'], 'only the header is read in the game')
    p = x.body_project(t/'cut/a')
    whole = (p/'build/character.glb').read_bytes()
    for data, text in ((whole[:-4], 'incomplete'), (whole+b'xxxx', 'incomplete'), (whole[:12], 'not a .glb'), (b'', 'not a .glb'), (b'PK\3\4'+whole[4:], 'not a .glb'),
                       (whole[:4]+b'\x01'+whole[5:], 'not a .glb'), (whole[:12]+b'\xff\xff\xff\xff'+whole[16:], 'damaged'), (whole[:16]+b'BIN\0'+whole[20:], 'damaged')):
        x.write(p/'build/character.glb', data)
        r = look(p)
        check(not r['ok'] and text in r['problem'], text, r)

    # ---- lists: newest first, projects only, never more than 200
    order = []
    for i in range(230):
        order.append(x.write(t/f'many/p{i:03}/project.json', dict(workflow='body', version=1)).parent.name)
        os.utime(t/f'many/p{i:03}/project.json', (1_700_000_000+i, 1_700_000_000+i))
    x.write(t/'many/loose.txt', 'x')
    (t/'many/empty').mkdir()
    (t/'many/linked').symlink_to(w/'neon-ada')
    check(run('list', t/'many', 0).split() == order[::-1][:200], 'newest first')
    check(sorted(run('list', t/'chars', 1).split()) == ['ada.character', 'old.character'] and not run('list', t/'chars', 0) and not run('list', t/'nothing', 0), 'characters')

    # ---- the joints pack.py cannot do without
    job = t/'job'
    job.mkdir()
    built = x.write(t/'built.glb', x.body_glb(drop=('Spine0', 'R_Foot')))
    out = run('joints', built, job).split()
    check(out == ['1', str(job/'finished.glb')], out)
    made = (job/'finished.glb').read_bytes()
    doc, rest = read_glb(made)
    old, old_rest = read_glb(built.read_bytes())
    check(rest == old_rest and doc['nodes'][:len(old['nodes'])] == old['nodes'] and len(doc['nodes']) == len(old['nodes'])+2, 'only two nodes more')
    check(all(doc[k] == old[k] for k in old if k != 'nodes') and set(doc) == set(old), 'nothing else changed')
    at = x.places()
    for node, name in zip(doc['nodes'][-2:], ('Spine0', 'R_Foot')):
        check(node['name'].lower() == 'skel_'+name.lower() and max(abs(a-b) for a, b in zip(node['translation'], at[name])) < 1e-3, node)
    run('joints', built, job)
    check((job/'finished.glb').read_bytes() == made, 'the same copy every time')
    (job/'finished.glb').unlink()
    whole = x.write(t/'whole.glb', x.body_glb(drop=()))
    check(run('joints', whole, job).split() == ['1', str(whole)] and not list(job.iterdir()), 'a complete model goes in as it is')
    # turned joints, a normal rig, a circle, "nodes" written in odd places
    def changed(glb, edit, raw=None):
        doc, rest = read_glb(glb)
        edit(doc)
        js = (raw(json.dumps(doc)) if raw else json.dumps(doc)).encode()
        js += b' '*(-len(js) % 4)
        return x.write(t/'changed.glb', struct.pack('<4sII', b'glTF', 2, 20+len(js)+len(rest))+struct.pack('<I4s', len(js), b'JSON')+js+rest)
    first = built.read_bytes()
    p = changed(first, lambda d: d['nodes'][0].update(rotation=[0, .7071, 0, .7071]))
    check(run('joints', p, job).split() == ['1', str(p)], 'turned joints: left alone')
    p = changed(first, lambda d: [n.update(name=n['name'].replace('SKEL_', 'mixamorig:')) for n in d['nodes']])
    check(run('joints', p, job).split()[0] == '0', 'another rig')
    p = changed(first, lambda d: [n.update(name=n['name'].replace('Spine5', 'Spine3').replace('Neck1', 'Neck_1')) for n in d['nodes']])
    check(run('joints', p, job).split()[0] == '0', 'the rig of an older game')
    p = changed(first, lambda d: d['nodes'][1].setdefault('children', []).append(0))
    check('circle' in run('joints', p, job, code=3), 'a circle')
    # sixty thousand nodes in one chain, all called like a main joint: the first of a name counts, and nobody waits
    n = len(read_glb(first)[0]['nodes'])
    p = changed(first, lambda d: d['nodes'].extend([dict(name='bm_head', translation=[0, 0, 1], children=[n+i+1]) for i in range(60000)]))
    began = time.monotonic()
    out = run('joints', p, job).split()
    took = time.monotonic()-began
    check(out[0] == '1' and took < 20, 'a long chain', out, took)
    p = changed(first, lambda d: d.update(asset=dict(version='2.0', generator='"nodes":[{"nodes":[]}] \\" nodes'), extras=dict(nodes=[1, 2, 3])))
    out = run('joints', p, job).split()
    doc, _ = read_glb((job/'finished.glb').read_bytes())
    check(out[1] == str(job/'finished.glb') and len(doc['nodes']) == len(old['nodes'])+2 and doc['extras'] == dict(nodes=[1, 2, 3]), 'the right list grew')
    (job/'finished.glb').unlink()
    p = changed(first, lambda d: None, raw=lambda s: s[:-1]+',"nodes":[]}')
    check(run('joints', p, job).split() == ['1', str(p)], 'a key written twice: left alone')
    p = changed(first, lambda d: None, raw=lambda s: s[:-1]+',"n\\u006fdes":[]}')
    check(run('joints', p, job).split() == ['1', str(p)], 'the same, spelled another way')

    # ---- cut off anywhere, changed anywhere
    jobs = []
    for i, (kind, name) in enumerate((('body', 'project.json'), ('body', 'build/runtime.txt'), ('body', 'build/build.json'), ('body', 'build/character.glb'), ('body', 'build/character.tex'),
                                      ('garment', 'fit.json'), ('garment', 'fitted.glb'), ('character', ''))):
        d = t/f'hurt/{i}'
        d.mkdir(parents=True)
        if kind == 'character':
            jobs.append((x.character(d/'a.character', source), d))
        else:
            jobs.append(((x.body_project if kind == 'body' else x.garment_project)(d/'p')/name, d))
    with ThreadPoolExecutor(4) as pool:
        for r in pool.map(lambda a: subprocess.run([exe, 'hurt', *map(str, a)], capture_output=True, env=ENV, timeout=300), jobs):
            check(r.returncode == 0 and b' 0 bad' in r.stdout, r.stdout.decode()[-600:], r.stderr.decode()[-2500:])
print(f'FurrVI projects: {done} checks passed')
