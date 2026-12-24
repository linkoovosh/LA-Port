"""An imported garment's own picture, offline, and what the converter does when one of its steps fails.

tests/garment_picture.cpp has the converter's own source in it. Checked are:
  - the picture shows what the file paints: one picture with its layout inside it, a repeated one, several beside each other,
    points painted over it, a plain colour; another colour for one region changes that region and nothing else;
  - files in which thousands of faces each show all of the picture (made that way or damaged): done in time. The step that goes
    over each face's place in the picture took minutes there, 0.42.0 needed seconds for the same file;
  - the picture file gives back what was written; damaged ones are refused;
  - a step that fails for whatever reason (also one nobody thought of, not only a refusal with words) leaves the way open that
    0.42.0 had: the garment is placed as 0.42.0 did, or it goes on in one plain colour, and a note says why. Cancel stays cancel.
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import hashlib
import json
import os
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / 'tests'))
import _garment_fixtures as F  # noqa: E402

wrong = []


def check(ok, what):
    print(('PASS ' if ok else 'FAIL ') + what, flush=True)
    if not ok:
        wrong.append(what)


def run(*a, env=None, limit=150):
    try:
        r = subprocess.run([str(q) for q in a], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=limit, env=dict(os.environ, **(env or {})))
    except subprocess.TimeoutExpired:
        return 'not done after %d s' % limit, None
    return r.stdout, r.returncode


def main():
    with tempfile.TemporaryDirectory(prefix='modmee-picture-') as folder:
        tmp = Path(folder)
        exe = tmp / 'garment_picture'
        out, rc = run('clang++', '-std=c++20', '-O1', '-I', root / 'source/src', '-DMGS_TEST_PINS', '-Wall', '-Wextra', root / 'tests/garment_picture.cpp', '-o', exe, limit=600)
        if rc or 'warning' in out:
            raise SystemExit(out[-3000:])

        with ThreadPoolExecutor(3) as pool:
            cases = ('stacked', 'layouts', 'order', 'colours', 'stops')
            for name, (out, rc) in zip(cases, pool.map(lambda c: run(exe, c), cases)):
                print(out.rstrip(), flush=True)
                if rc != 0:
                    wrong.append('%s: ended with %s' % (name, rc))

        # ---------------------------------------------------------------- a step fails
        refs = dict(F.carrier_files())
        refs.update(F.body_files(2)), refs.update(F.body_files(1))
        pins = tmp / 'pins.txt'
        pins.write_text(''.join('%s %d %s\n' % (n, v, hashlib.sha256(d).hexdigest()) for n, (d, v) in refs.items()))
        F.obj_shirt(tmp)  # (without bones: its sleeves are laid on the arms, the step that is new since 0.42.0)
        shirt = tmp / 'shirt.obj'
        plan = '\n'.join(['Modmee garment plan 1', 'source %s' % shirt, 'source_sha256 ' + hashlib.sha256(shirt.read_bytes()).hexdigest(), 'source_size %d' % shirt.stat().st_size,
                          'sex 2', 'kind top', 'parts 0,1,2', 'colours 8', 'size 1.0000', 'width 1.0000', 'depth 1.0000', 'length 1.0000', 'offset 0.0000 0.0000 0.0000',
                          'turn 0.0000 0.0000 0.0000', 'region 0 2040A0', 'label Test shirt', 'end']) + '\n'

        def go(fault_fit, fault_save=''):
            """fit and save, each with its own fault: the notes of the fit, the ends of both, what the saved garment holds"""
            here = Path(tempfile.mkdtemp(dir=tmp))
            job, plugins = here / 'job', here / 'plugins'
            fitsrc = plugins / 'modmee_conv/fitsrc'
            job.mkdir(), fitsrc.mkdir(parents=True)
            for n, (d, v) in refs.items():
                (fitsrc / (n + '.zdd')).write_bytes(d)
            (fitsrc / 'toc.jsonl').write_text(''.join(json.dumps(dict(name=n, type='zdd', virtual=v)) + '\n' for n, (d, v) in refs.items()))
            env = dict(MGS_TEST_PINS=str(pins), MODMEE_TEST_FAULT='')
            out, rc = run(exe, 'reference', '--plugins', plugins, env=env)
            assert rc == 0, out
            (job / 'plan.txt').write_text(plan)
            fit, fit_rc = run(exe, 'fit', '--job', job, '--plugins', plugins, env=dict(env, MODMEE_TEST_FAULT=fault_fit))
            r = dict(fit=fit_rc, said=fit, notes='', picture=False, save=None, kits=[])
            if fit_rc == 0:
                r['notes'] = '\n'.join(q for q in (job / 'fit.txt').read_text().splitlines() if q.startswith('note '))
                r['picture'] = bool(list(job.glob('*.ttpf')))
                r['said'], r['save'] = run(exe, 'save', '--job', job, '--plugins', plugins, env=dict(env, MODMEE_TEST_FAULT=fault_save))
            library = plugins / 'modmee_garments/library/lucia'
            r['kits'] = sorted(p.name[8:10] for p in library.glob('*/additem-*')) if library.is_dir() else []
            r['plain'] = [q.split(' plain colour: ', 1)[1] for p in job.glob('*log*') for q in p.read_text().splitlines() if ' plain colour: ' in q]
            r['entries'] = len(list(library.glob('*/entry.txt'))) if library.is_dir() else 0
            return r

        asked = [('', ''), ('limbs range', ''), ('limbs memory', ''), ('limbs error', ''), ('limbs lost', ''), ('limbs cancel', ''), ('bake range', ''), ('bake memory', ''), ('bake cancel', ''),
                 ('', 'recolour range'), ('', 'recolour memory'), ('', 'recolour cancel')]
        with ThreadPoolExecutor(3) as pool:
            got = dict(zip(asked, pool.map(lambda q: go(*q), asked)))
        old, plain = 'fitted the way 0.42.0 did, because this failed: ', 'the game shows it in one plain colour, its picture could not be made: '
        # (the made-up garment of the game has no material of the known form: here every garment ends up with the plain kit alone)
        form = ["the carrier's material is not the known one (0 materials, 0 colour pictures)"]
        r = got['', '']
        check(r['fit'] == 0 and r['save'] == 0 and old not in r['notes'] and plain not in r['notes'] and r['picture'] and r['kits'] == ['gs'] and r['plain'] == form,
              'nothing fails: fitted, with a picture of its own; a game file of another form: saved in one plain colour')
        for kind, why in (('range', 'internal error: test'), ('memory', 'it needs more memory than allowed'), ('error', 'test'), ('lost', 'no place on the body was found for it')):
            r = got['limbs ' + kind, '']
            check(r['fit'] == 0 and r['save'] == 0 and old + why in r['notes'] and 'sleeve lowered' in r['notes'] and r['picture'] and r['kits'] == ['gs'], 'the new way of fitting fails (%s): placed as 0.42.0 did, the reason is noted' % why)
        for kind, why in (('range', 'internal error: test'), ('memory', 'it needs more memory than allowed')):
            r = got['bake ' + kind, '']
            check(r['fit'] == 0 and r['save'] == 0 and plain + why in r['notes'] and old not in r['notes'] and not r['picture'] and r['kits'] == ['gs'] and r['plain'] == ['it was fitted without a picture of its own'], 'its picture cannot be made (%s): one plain colour, the reason is noted' % why)
            r = got['', 'recolour ' + kind]
            check(r['fit'] == 0 and r['save'] == 0 and r['picture'] and r['kits'] == ['gs'] and r['entries'] == 1 and r['plain'] == [why], 'its picture cannot be coloured (%s): saved in one plain colour' % why)
        for q in (('limbs cancel', ''), ('bake cancel', ''), ('', 'recolour cancel')):
            r = got[q]
            check((r['save'] if q[1] else r['fit']) == 3 and 'FAIL cancelled' in r['said'] and not r['entries'], 'cancelled in the step "%s": nothing is saved' % (q[1] or q[0]).split()[0])
        for q, r in got.items():
            if wrong:
                print(q, {k: v for k, v in r.items() if k != "said"}, r["said"][-300:])
    if wrong:
        raise SystemExit('FAIL garment_picture: %d wrong' % len(wrong))
    print('PASS garment_picture')


if __name__ == '__main__':
    main()
