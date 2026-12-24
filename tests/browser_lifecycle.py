"""The picture renderer's browser life (#81, from PR #90): a clean exit of the first browser process is not the end
of the render, and the browser is closed through its own DevTools endpoint. Runs the node tests and checks that the
helper ships wherever serve.mjs does. No browser needed."""
from pathlib import Path
import re
import shutil
import subprocess

root = Path(__file__).resolve().parents[1]
node = shutil.which('node')
assert node, 'node (22 or later) is needed for this check'
for f in ('serve.mjs', 'browser_lifecycle.mjs', 'browser_lifecycle.test.mjs'):
    subprocess.run([node, '--check', str(root / 'tools/previews' / f)], check=True)
r = subprocess.run([node, '--test', str(root / 'tools/previews/browser_lifecycle.test.mjs')],
                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
assert r.returncode == 0 and re.search(r'^# fail 0$', r.stdout, re.M), r.stdout
passed = int(re.search(r'^# pass (\d+)$', r.stdout, re.M).group(1))
assert passed >= 6, r.stdout
serve = (root / 'tools/previews/serve.mjs').read_text(encoding='utf8')
assert "from './browser_lifecycle.mjs'" in serve and 'await closeBrowser(profile)' in serve and 'waitForRender(' in serve
assert 'running()&&Date.now()' not in serve.replace(' ', '')  # the old loop ended on any exit of the first process
inputs = (root / 'tools/previews/inputs.py').read_text(encoding='utf8')
scripts = re.search(r"^SCRIPTS='([^']*)'", inputs, re.M).group(1).split()
assert 'browser_lifecycle.mjs' in scripts and 'serve.mjs' in scripts
package = (root / 'tools/package_universal.py').read_text(encoding='utf8')
assert '"browser_lifecycle.mjs"' in package and '"serve.mjs"' in package
ignore = (root / 'tools/previews/.gitignore').read_text(encoding='utf8').split()
assert '!browser_lifecycle.mjs' in ignore and '!browser_lifecycle.test.mjs' in ignore
print('PASS picture browser life: %d node tests (hand-off, failed exit, timeouts, DevTools close), shipped with serve.mjs' % passed)
