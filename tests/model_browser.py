"""Self-created GLB and VRM-format fixtures. No network, credentials or game."""
import json, os, struct, subprocess, sys, tempfile
from pathlib import Path
from _garment_fixtures import rigged_shirt_glb
ROOT = Path(__file__).resolve().parents[1]

def fixtures(base):
    base.mkdir()
    glb = rigged_shirt_glb()
    (base/'shirt.glb').write_bytes(glb)
    n = struct.unpack_from('<I', glb, 12)[0]
    doc = json.loads(glb[20:20+n])
    def save(name):
        js = json.dumps(doc).encode()
        js += b' ' * (-len(js)%4)
        raw = struct.pack('<4sIIII',b'glTF',2,len(glb)-n+len(js),len(js),0x4e4f534a)+js+glb[20+n:]
        (base/name).write_bytes(raw)
    doc['extensions']={'VRMC_vrm':dict(specVersion='1.0',meta=dict(name='Demo',authors=['Test Creator'],modification='allowModification',avatarPermission='everyone',allowExcessivelyViolentUsage=True))}
    save('avatar.vrm')
    del doc['extensions']
    doc['buffers'][0]['uri']='../side.bin'
    save('external.glb')

if __name__=='__main__':
    if len(sys.argv)==3 and sys.argv[1]=='--export':
        fixtures(Path(sys.argv[2]))
    else:
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)
            fixtures(folder/'fixtures')
            # Import the character tools in isolation from the clothing importer of the same module name.
            subprocess.run([sys.executable, '-IB', '-c',
                "import sys,runpy,hashlib,pathlib,json; "
                "f=runpy.run_path('tools/characters/pack.py')['local_vrm_credit']; "
                "p=pathlib.Path(sys.argv[1]); "
                "assert json.loads(f(p,hashlib.sha256(p.read_bytes()).hexdigest()))['meta']['authors']==['Test Creator']; "
                "print('PASS original VRM metadata for local-only character handoff')",
                folder/'fixtures'/'avatar.vrm'],cwd=ROOT,check=True)
            subprocess.run([sys.executable,'-IB','tests/_browser_rig.py'],cwd=ROOT,check=True)
            subprocess.run([os.environ.get('CXX','clang++'),'-std=c++20','-O0','-fsanitize=address,undefined','-fno-sanitize-recover=all',
                '-pthread','-Isource/src','tests/model_browser.cpp','-o',folder/'check'],cwd=ROOT,check=True)
            subprocess.run([folder/'check',folder/'fixtures'],cwd=folder,check=True)
