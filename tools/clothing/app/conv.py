# SPDX-License-Identifier: GPL-3.0-or-later
"""Local AutoFit driver. F5 reads PROGRESS, OK and FAIL lines on stdout.
Run with python -IB -X utf8 app/conv.py MODEL --sex mr1|fr1 --out NEW_DIRECTORY.
"""
import tempfile
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time

VERSION = 'Modmee AutoFit 0.38.0'
APP = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(APP)
PY = sys.executable
MODELS = ('.glb', '.gltf', '.fbx', '.obj', '.vrm')
_log = None


def say(kind, text):
    line = '%s %s' % (kind, text)
    sys.stdout.write(line.replace('\r', ' ').replace('\n', ' ') + '\n')
    sys.stdout.flush()
    log(line)


def log(text):
    if _log:
        _log.write(time.strftime('%H:%M:%S ') + text.rstrip('\n') + '\n')
        _log.flush()


def progress(pct, text):
    say('PROGRESS', '%d %s' % (max(0, min(100, int(pct))), text))


class Fail(Exception):
    pass


def find_blender():
    env = os.environ.get('GTA6IMP_BLENDER')
    if env and os.path.isfile(env):
        return env
    for base in (os.environ.get('ProgramFiles', r'C:\Program Files'), os.environ.get('ProgramFiles(x86)', '')):
        d = os.path.join(base, 'Blender Foundation')
        if base and os.path.isdir(d):
            for v in sorted(os.listdir(d), reverse=True):
                exe = os.path.join(d, v, 'blender.exe')
                if os.path.isfile(exe):
                    return exe
    return None


def fbx_to_glb(path, work):
    exe = find_blender()
    if not exe:
        raise Fail('an .fbx needs Blender to read it, and Blender is not installed - export the model as .glb and import that')
    script = os.path.join(APP, 'tools', 'blender_fbx2glb.py')
    out = os.path.join(work, 'model.glb')
    progress(4, 'reading the .fbx with Blender')
    r = run([exe, '-b', '--factory-startup', '--disable-autoexec', '-noaudio', '--python-exit-code', '1', '-P', script, '--', path, out], 600, None)
    if r != 0 or not os.path.isfile(out):
        raise Fail('Blender could not read the .fbx (exit %s) - export the model as .glb and import that' % r)
    return out


def run(cmd, timeout, on_line):
    """runs a child hidden, every stdout/stderr line to conv.log (and on_line); -> exit code"""
    log('run: ' + ' '.join('"%s"' % c if ' ' in c else c for c in cmd))
    env = dict(os.environ, OPENBLAS_NUM_THREADS='1', PYTHONIOENCODING='utf-8', PYTHONUTF8='1')
    flags = 0x08000000 if os.name == 'nt' else 0  # CREATE_NO_WINDOW
    p = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, env=env,
                         creationflags=flags, cwd=APP, text=True, encoding='utf-8', errors='replace', bufsize=1)
    t0 = time.time()
    tail = []
    for line in p.stdout:
        log('  | ' + line)
        tail = (tail + [line.strip()])[-8:]
        if on_line:
            on_line(line)
        if time.time() - t0 > timeout:
            p.kill()
            raise Fail('took longer than %d s - stopped' % timeout)
    rc = p.wait()
    run.tail = tail
    return rc


run.tail = []


def last_error():
    for l in reversed(run.tail):
        if re.search(r'(Error|Exception|assert|refused|not )', l):
            return l[-160:]
    return (run.tail[-1] if run.tail else 'no output')[-160:]


# --- fitsrc: the decoded donor files, made from the game's own archives (vicerpf extract), read only there ---
def vicerpf():
    for p in (os.path.join(ROOT, 'bin', 'vicerpf.exe'),):
        if p and os.path.isfile(p):
            return p
    return None


def game_dir(arg):
    for g in (arg, os.environ.get('MODMEE_GAME')):
        if g and os.path.isfile(os.path.join(g, 'packs.rpf')):
            return g
    return None


def fitsrc_ok(src):
    toc = os.path.join(src, 'toc.jsonl')
    if not os.path.isfile(toc):
        return False
    names = [json.loads(l)['name'] for l in open(toc, encoding='utf-8-sig') if l.strip()]
    want = [l.strip().rsplit('/', 1)[1][:-4] for l in open(os.path.join(APP, 'fitsrc-names.txt')) if l.strip()]
    return set(want) <= set(names) and all(os.path.isfile(os.path.join(src, n + '.zdd')) for n in want)


def setup(src, game):
    """fitsrc from the game: one `vicerpf ls --json` per archive (the toc lines) + one `vicerpf extract` per file"""
    exe, g = vicerpf(), game_dir(game)
    if not exe:
        raise Fail('the converter has no vicerpf.exe (modmee_conv\\bin) to read the game files with')
    if not g:
        raise Fail('the game folder (with packs.rpf) was not found - pass --game <folder>')
    want = [l.strip() for l in open(os.path.join(APP, 'fitsrc-names.txt')) if l.strip()]
    by_arch = {}
    for p in want:
        a, n = p.rsplit('/', 1)
        by_arch.setdefault(a, []).append(n)
    if os.path.lexists(src):
        raise Fail('choose a fresh fitting data folder')
    tmp = tempfile.mkdtemp(dir=os.path.dirname(os.path.abspath(src)))
    toc = []
    done = 0
    flags = 0x08000000 if os.name == 'nt' else 0
    for a, names in sorted(by_arch.items()):
        arch = g + os.sep + a  # vicerpf takes the nested path (packs.rpf/packs/base/models/x.rpf) as is
        r = subprocess.run([exe, 'ls', '--json', arch], capture_output=True, text=True, encoding='utf-8', errors='replace',
                           creationflags=flags, timeout=300)
        rows = {}
        for l in r.stdout.splitlines():
            if l.startswith('{'):
                d = json.loads(l)
                if not d.get('name'):  # nameless rows (hash-only entries, e.g. in metapeds_player.rpf) are never ours
                    continue
                rows[d['name'] + '.' + (d.get('type') or 'zdd')] = d
        for n in names:
            if n not in rows:
                raise Fail('the game has no %s in %s (another game version?)' % (n, a))
            toc.append(rows[n])
            x = os.path.join(tmp, 'x')
            shutil.rmtree(x, ignore_errors=True)
            r2 = subprocess.run([exe, 'extract', arch, '-p', n, '-o', x], capture_output=True, text=True, encoding='utf-8',
                                errors='replace', creationflags=flags, timeout=300)
            got = [os.path.join(dp, f) for dp, _, fs in os.walk(x) for f in fs if f.lower() == n.lower()]
            if r2.returncode != 0 or len(got) != 1 or not os.path.getsize(got[0]):
                raise Fail('vicerpf could not extract %s (exit %s): %s' % (n, r2.returncode, (r2.stderr or r2.stdout)[-200:]))
            shutil.move(got[0], os.path.join(tmp, n))
            done += 1
            progress(100 * done // len(want), 'game files read: %d of %d' % (done, len(want)))
    shutil.rmtree(os.path.join(tmp, 'x'), ignore_errors=True)
    with open(os.path.join(tmp, 'toc.jsonl'), 'w', encoding='utf-8', newline='\n') as f:
        for d in toc:
            f.write(json.dumps(d, sort_keys=True, separators=(',', ':')) + '\n')
    os.rename(tmp, src)
    log('fitsrc: %d files from %s' % (done, g))


# Fit, then return only a verified garment kit.
def route_autofit(model, sex, out, src):
    af = os.path.join(out, 'af')
    if os.path.lexists(af):
        raise Fail('choose a fresh output folder')
    n = [0]

    def on_line(line):
        n[0] += 1
        if n[0] % 3 == 0:
            progress(min(90, 5 + n[0]), 'converting: ' + line.strip()[:60])

    progress(5, 'converting (autofit)')
    rc = run([PY, '-I', '-B', '-X', 'utf8', os.path.join(APP, 'tools', 'autofit.py'), model, '--sex', sex, '--out', af, '--src', src], 1800, on_line)
    rp = os.path.join(af, 'result.json')
    if not os.path.isfile(rp):
        raise Fail('autofit stopped (exit %s) without a result: %s' % (rc, last_error()))
    res = json.load(open(rp, encoding='utf-8'))
    if res.get('verdict') != 'PASS' or not res.get('kit') or rc != 0:  # (rejected: no kit is used, no other route tried)
        bad = res.get('failed') if isinstance(res.get('failed'), list) else []
        raise Fail('the fit did not pass its checks (%s, %s)%s' % (res.get('kind') or '?', res.get('verdict') or 'FAIL',
                                                                     (': ' + ', '.join(map(str, bad)))[:160] if bad else ''))
    kit = os.path.normpath(os.path.join(af, res['kit']))
    if not os.path.isfile(os.path.join(kit, 'additem.txt')):
        raise Fail('autofit said PASS but its kit has no additem.txt')
    if os.path.isfile(os.path.join(af, 'preview.png')):
        shutil.copy(os.path.join(af, 'preview.png'), os.path.join(kit, 'preview.png'))
    return kit, res.get('name')


def kit_label(kit):
    for l in open(os.path.join(kit, 'additem.txt'), encoding='utf-8'):
        if l.startswith('label '):
            return l[6:].strip()
    return ''


def main(argv):
    global _log
    if '--version' in argv:
        print(VERSION)
        return 0
    a = {'--sex': None, '--out': None, '--src': os.path.join(ROOT, 'fitsrc'), '--game': None}
    pos = []
    i = 0
    flags = set()
    while i < len(argv):
        if argv[i] in a and i + 1 < len(argv):
            a[argv[i]] = argv[i + 1]
            i += 2
        elif argv[i].startswith('--'):
            flags.add(argv[i])
            i += 1
        else:
            pos.append(argv[i])
            i += 1
    src = a['--src']
    if '--setup' in flags:
        os.makedirs(os.path.join(ROOT, 'logs'), exist_ok=True)
        _log = open(os.path.join(ROOT, 'logs', 'setup.log'), 'a', encoding='utf-8')
        try:
            setup(src, a['--game'])
            say('OK', src + '|fitsrc|-|-')
            return 0
        except Exception as e:  # noqa: BLE001 - one FAIL line, always
            say('FAIL', str(e) if isinstance(e, Fail) else 'setup: %s: %s' % (type(e).__name__, e))
            return 1
    if len(pos) != 1 or a['--sex'] not in ('mr1', 'fr1') or not a['--out']:
        print('FAIL usage: conv.py <model file> --sex mr1|fr1 --out <dir> [--src fitsrc] [--game dir]')
        return 1
    model, sex, out = os.path.abspath(pos[0]), a['--sex'], os.path.abspath(a['--out'])
    if os.path.lexists(out):
        print('FAIL choose a fresh output folder')
        return 1
    os.makedirs(out)
    _log = open(os.path.join(out, 'conv.log'), 'a', encoding='utf-8')
    log('%s: %s --sex %s --out %s (python %s)' % (VERSION, model, sex, out, sys.version.split()[0]))
    try:
        ext = os.path.splitext(model)[1].lower()
        if ext not in MODELS:
            raise Fail('not a model file Modmee reads (%s)' % ', '.join(MODELS))
        if not os.path.isfile(model):
            raise Fail('the file is not there any more')
        if os.path.getsize(model) > 96 << 20:
            raise Fail('the file is bigger than 96 MiB')
        progress(1, 'reading ' + os.path.basename(model))
        if not fitsrc_ok(src):
            progress(2, 'first import: reading the game files it needs (once)')
            setup(src, a['--game'])
        h = hashlib.sha1()
        with open(model, 'rb') as f:
            for b in iter(lambda: f.read(1 << 20), b''):
                h.update(b)
        work_model = model
        if ext == '.fbx':
            work_model = fbx_to_glb(model, out)
        kit, name = route_autofit(work_model, sex, out, src)
        json.dump(dict(model=model, sha1=h.hexdigest(), sex=sex, name=name, label=kit_label(kit), kit=kit, version=VERSION,
                       route='autofit'),
                  open(os.path.join(out, 'conv.json'), 'w', encoding='utf-8'), indent=1)
        progress(100, 'done')
        say('OK', '%s|%s|%s|%s' % (kit, kit_label(kit), name, sex))
        return 0
    except Exception as e:  # noqa: BLE001 - one FAIL line, always
        say('FAIL', str(e) if isinstance(e, Fail) else '%s: %s' % (type(e).__name__, str(e)[:200]))
        import traceback
        log(traceback.format_exc())
        return 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
