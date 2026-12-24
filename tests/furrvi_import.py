"""FurrVI Studio's finished projects and VicePeds characters through Modmee's importer, with the real hidden program
(garment_studio/helper_furrvi.inc) and the real pages (furrvi_workshop.inc, furrvi_import.cpp).

The converter for characters is a stand-in here that writes down how it was called; the files are made up.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import zlib

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'tests'))
import _furrvi_fixtures as x  # noqa: E402
import _garment_fixtures as f  # noqa: E402

FLAGS = ['clang++', '-std=c++20', '-O0', '-g1', '-Isource/src', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-DMGS_TEST_PINS']
STAND_IN = '''import json, pathlib, sys
here = pathlib.Path(__file__).parent
with open(here/'calls.jsonl', 'a') as log:
    log.write(json.dumps(sys.argv)+'\\n')
say = json.loads((here/'say.json').read_text())
why = say.get('finished' if '%s' in sys.argv else 'usual')
if why is not None:
    sys.exit(why)
print('Imported in slot 1')
'''
checks = 0


def check(ok, *what):
    global checks
    checks += 1
    if not ok:
        print('FAIL', *what)
        raise SystemExit(1)


# The importer's tick may start the next fit: whether the garment keeps its shape is settled before it, as in furrvi_import.cpp.
tick = (root/'source/src/garment_studio.inc').read_text().split('\nvoid gs_tick()\n', 1)[1].split('\n}\n', 1)[0]
check(0 < tick.find('furrvi_finished();') < tick.find('g_studio.tick();'), 'gs_tick: furrvi_finished before the tick')
# A file that is being saved is looked after on every tick, whatever F5 shows.
check(0 < tick.find('furrvi_export_tick();') < tick.find('browser::b.open'), 'gs_tick: furrvi_export_tick before everything that returns')


def png(w, h, data=b'\0'*1000):
    """a tiny picture that claims to be w x h"""
    def chunk(t, d):
        return struct.pack('>I', len(d))+t+d+struct.pack('>I', zlib.crc32(t+d))
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))+chunk(b'IDAT', zlib.compress(data, 9))+chunk(b'IEND', b'')


def with_picture(glb_maker, picture):
    """the same model with another picture in it"""
    keep = f.shirt_texture
    f.shirt_texture = lambda: picture
    try:
        return glb_maker()
    finally:
        f.shirt_texture = keep


def names_of(glb):
    n, = struct.unpack_from('<I', glb, 12)
    return [d.get('name', '') for d in json.loads(glb[20:20+n])['nodes']]


with TemporaryDirectory(prefix='modmee-furrvi-') as t:
    t = Path(t)
    helper, pages = t/'modmee_garment', t/'pages'
    builds = [subprocess.Popen(FLAGS+[src, '-o', str(exe)], cwd=root) for src, exe in
              (('source/src/garment_studio/helper_main.cpp', helper), ('tests/furrvi_import.cpp', pages))]

    shop, peds = t/'files/Workshop', t/'files/Characters'
    ada, shirt = x.body_glb(), x.garment_glb()
    x.body_project(shop/'Ada')
    x.garment_project(shop/'Shirt')
    x.character(peds/'ada.character', source=ada, name='Ada of VicePeds')
    x.character(peds/'changed.character', source=ada, made_sha='0'*64)
    x.write(t/'files/plain.glb', f.rigged_shirt_glb())
    before = {p: x.sha(p.read_bytes()) for p in (t/'files').rglob('*') if p.is_file()}
    plugins, tools, rig = t/'mods', t/'tools', t/'rig'
    for d in (plugins, tools, rig):
        d.mkdir()
    pins = t/'pins.txt'
    refs = dict(f.carrier_files())
    refs.update(f.body_files(2))
    refs.update(f.body_files(1))
    pins.write_text(''.join('%s %d %s\n' % (n, v, hashlib.sha256(d).hexdigest()) for n, (d, v) in refs.items()))
    pack = tools/'pack.py'
    env = {k: v for k, v in os.environ.items() if not k.startswith(('MODMEE_', 'FURRVI_'))}
    env |= dict(ASAN_OPTIONS='detect_leaks=0', UBSAN_OPTIONS='print_stacktrace=1', MGS_TEST_PINS=str(pins), APPDATA=str(t/'roaming'),
                MODMEE_MODEL_PYTHON=sys.executable, MODMEE_CHARACTER_PACK=str(pack), MODMEE_FR1_RIG=str(rig))
    check(all(b.wait() == 0 for b in builds), 'the two programs are built')

    def tool(knows=True, finished=None, usual=None):
        pack.write_text(STAND_IN % ('--finished' if knows else '-'))
        (tools/'say.json').write_text(json.dumps(dict(finished=finished, usual=usual)))
        (tools/'calls.jsonl').unlink(missing_ok=True)

    def calls():
        p = tools/'calls.jsonl'
        return [json.loads(line) for line in p.read_text().splitlines()] if p.exists() else []

    def run(cmd, *args, ok=True):
        r = subprocess.run([helper, cmd, *map(str, args)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', env=env, timeout=60)
        check(r.returncode == (0 if ok else 1), cmd, args, r.returncode, r.stdout[-3000:])
        lines = [line for line in r.stdout.splitlines() if line.startswith('OK ' if ok else 'FAIL ')]
        check(len(lines) == 1, r.stdout[-1500:])
        return lines[0].split(' ', 1)[1]

    jobs = 0

    def job(source):
        global jobs
        jobs += 1
        d = t/('job%d' % jobs)
        x.write(d/'source.txt', str(source)+'\n')
        return d

    def avatar(source, ok=True, mode='skin', sha=None):
        d = job(source)
        run('inspect', '--job', d, '--avatar-preview', 'yes', '--plugins', plugins)
        said = run('avatar', '--job', d, '--plugins', plugins, '--sha', sha or x.sha(Path(source).read_bytes()), '--rig-mode', mode, ok=ok)
        return d, said

    def usual(d, source, sha=None):
        return [str(pack), str(source), '--rig', str(rig), '--plugins', str(plugins), '--browser-sha', sha or x.sha(Path(source).read_bytes()), '--browser-job', str(d)]

    model = shop/'Ada/build/character.glb'
    # ---- a finished body: pack.py's way for finished models, with the joints the Studio leaves out put back
    tool()
    d, _ = avatar(model)
    made = (d/'finished.glb').read_bytes()
    check(calls() == [usual(d, d/'finished.glb', x.sha(made))+['--finished']], calls())
    was, now = ([n.lower() for n in names_of(g)] for g in (ada, made))  # (pack.py reads bone names in any case)
    check('skel_spine0' not in was and now == was+['skel_spine0'], now)
    check('with the joints it left out' in (d/'conv.log').read_text())
    # all joints there: the file itself, untouched
    whole = x.write(t/'whole/build/character.glb', x.body_glb(drop=()))
    tool()
    d, _ = avatar(whole)
    check(calls() == [usual(d, whole)+['--finished']] and not (d/'finished.glb').exists(), calls())
    # a pack.py without that way, a static import, a model that is not on the game's skeleton: the usual call, once
    tool(knows=False)
    d, _ = avatar(model)
    check(calls() == [usual(d, model)] and not (d/'finished.glb').exists(), calls())
    tool()
    d, _ = avatar(model, mode='static')
    check(calls() == [usual(d, model)+['--static']], calls())
    plain = t/'files/plain.glb'
    tool()
    d, _ = avatar(plain)
    check(calls() == [usual(d, plain)], calls())
    # "Not a finished model" is not the end: the usual way gets the player's own file
    for no in ('Import failed - not a finished model: the game bone SKEL_Head is missing',
               'Import failed - a finished model must be in metres, Y up, facing +Z, in the rest pose of the game skeleton',
               'Import failed - ', 'Traceback (most recent call last):', 'Import failed - C:\\Users\\x\\gone.glb', 7):
        tool(finished=no)
        d, _ = avatar(model)
        check(len(calls()) == 2 and calls()[1] == usual(d, model), no, calls())
    # any other reason is the answer, in one line
    for no, shown in (('Import failed - Already imported in slot 2', 'Already imported in slot 2'), ('Import failed - no free character slot\nmore', 'no free character slot')):
        tool(finished=no)
        _, said = avatar(model, ok=False)
        check(said == shown and len(calls()) == 1, said, calls())
    # and what the usual way says after it is said as before
    tool(finished='Import failed - not a finished model: x', usual='Import failed - atlas requires opaque materials')
    _, said = avatar(model, ok=False)
    check(said.startswith('atlas requires opaque materials') and len(calls()) == 2, said)
    # another file under that name: no converter runs
    tool()
    _, said = avatar(model, ok=False, sha='0'*64)
    check('Reopen' in said and not calls(), said, calls())

    # ---- a VicePeds character: its own model, by its own checksum
    d = job(peds/'ada.character')
    run('inspect', '--job', d, '--avatar-preview', 'yes', '--plugins', plugins)
    check((d/'model.glb').read_bytes() == ada and (d/'source.txt').read_text() == str(d/'model.glb')+'\n' and x.sha(ada) in (d/'inspect.txt').read_text())
    check((d/'preview.bin').exists() or 'M image' in (d/'inspect.txt').read_text() or any(p.suffix for p in d.iterdir()))
    good = (peds/'ada.character').read_bytes()
    bad = {'cut': good[:-100], 'short': good[:40], 'empty': b'', 'changed': good[:-40]+bytes([good[-40] ^ 1])+good[-39:],
           'zip': b'PK\3\4'+good[4:], 'newer': good[:8]+struct.pack('<I', 9)+good[12:], 'long header': good[:12]+struct.pack('<I', 1 << 30)+good[16:]}
    x.character(t/'bad/only model.character')
    x.character(t/'bad/not a model.character', source=b'hello, not a model at all'*9)
    for name, data in bad.items():
        x.write(t/'bad'/(name+'.character'), data)
    for p in sorted((t/'bad').iterdir()):
        d = job(p)
        said = run('inspect', '--job', d, '--avatar-preview', 'yes', '--plugins', plugins, ok=False)
        check(20 < len(said) < 200 and str(t) not in said and not (d/'inspect.txt').exists(), p.name, said)
    # a source.txt that names a link, a folder or a network path is refused like any other file
    os.symlink(peds/'ada.character', t/'bad/link.character')
    (t/'bad/folder.character').mkdir()
    for p in (t/'bad/link.character', t/'bad/folder.character', t/'bad/none.character', '\\\\pc\\share\\ada.character'):
        run('inspect', '--job', job(p), '--avatar-preview', 'yes', ok=False)

    # ---- a finished garment: read with all its parts, fitted by the bones it is bound to
    d = job(shop/'Shirt/fitted.glb')
    run('inspect', '--job', d)
    read = (d/'inspect.txt').read_text()
    check('Pelvis' not in read and read.count('part') >= 3, read)
    # pictures that claim to be huge, or grow a thousandfold: refused, and quickly
    for w, h, data in ((60000, 60000, b'\0'*1000), (16, 16, b'\0'*80_000_000), (0, 0, b''), (0x7fffffff, 1, b'')):
        for maker, name in ((x.garment_glb, 'fitted.glb'), (x.body_glb, 'character.glb')):
            p = x.write(t/'bomb'/name, with_picture(maker, png(w, h, data)))
            d = job(p)
            r = subprocess.run([helper, 'inspect', '--job', d]+(['--avatar-preview', 'yes', '--plugins', plugins] if 'char' in name else []),
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=env, timeout=20)
            check(r.returncode in (0, 1) and 'Sanitizer' not in r.stdout and 'runtime error' not in r.stdout, w, h, name, r.stdout[-800:])
            if w*h > 1 << 26 or w == 16:
                print('   %-13s %d x %d: %s' % (name, w, h, r.stdout.splitlines()[-1][:150]))

    # ---- the pages, with the real program behind them
    tool()
    x.write(t/'roaming/com.furrvi.launcher/studio/body/active.txt', str(shop/'Ada')+'\n')
    (t/'documents').mkdir()
    r = subprocess.run([pages, helper, plugins, plugins, t/'files', t/'documents'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=env, timeout=100)
    print(r.stdout[-6000:].rstrip())
    check(r.returncode == 0, 'pages')
    sent = calls()
    check(len(sent) == 2 and all(c[-1] == '--finished' for c in sent), sent)
    check({p: x.sha(p.read_bytes()) for p in (t/'files').rglob('*') if p.is_file()} == before, "nothing in the Studio's or VicePeds' folders changed")
    print('PASS %d checks on finished FurrVI Studio and VicePeds files in the importer' % checks)
