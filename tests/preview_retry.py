"""Renderer selection and batch isolation. No browser or game files needed."""
import os
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import patch


sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools/previews'))
import generate

rows={'key':dict(body='female',state='44e21c90',item='12345678')}
a=SimpleNamespace(node='node',three='three',browsers=[Path('edge'),Path('chrome')])
calls=[]
def run(cmd,**kwargs):
    browser,dest,mode=cmd[2],Path(cmd[4]),cmd[-1]
    calls.append((browser,mode))
    dest.mkdir()
    output=dest/'A/female/44e21c90/12345678.png'
    output.parent.mkdir(parents=True)
    if (browser,mode)==('edge','default'):
        output.write_bytes(b'partial')
        (dest/'error.json').write_text('{"error":"WebGL2 unavailable"}')
        return SimpleNamespace(returncode=1)
    (dest/'complete.json').write_text('{"failed":[],"rendered":{"A":1}}')
    if browser=='chrome':
        output.write_bytes(b'fixture')
    return SimpleNamespace(returncode=0)

def validate(data,fmt):
    assert (data,fmt)==(b'fixture','png')

def attempt():
    origin=Path.cwd()
    with TemporaryDirectory() as folder,patch.object(generate.sp,'run',run),patch.object(generate,'image',validate):
        try:
            os.chdir(folder)
            return generate.render_cards(a,'story',rows)
        finally:
            os.chdir(origin)
server=(generate.HERE/'serve.mjs').read_text(encoding='utf8')
assert "mode==='software'" in server and '--use-angle=swiftshader' in server
assert attempt()==Path('retry-2')
assert calls==[('edge','default'),('edge','software'),('chrome','default')]
calls.clear()
assert attempt()==Path('cards') and calls==[('chrome','default')]
a.browsers=[Path('edge')]
calls.clear()
try:attempt()
except RuntimeError as e:assert 'No renderer' in str(e)
else:raise AssertionError('accepted incomplete batch')
assert calls==[('edge','default'),('edge','software')]
print('PASS isolated retries, missing picture rejection, sticky success and explicit browser')
