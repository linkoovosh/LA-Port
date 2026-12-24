"""Read-only discovery and input identity. No installation or network operations."""
import contextlib
import ctypes
import os
from pathlib import Path
import re
import shutil
import subprocess as sp
import stat
import sys
import xml.etree.ElementTree as ET
from bundle import filehash, digest, encode
from export import FLAGS, HERE

VERSION='1.0.2.1'
ZIP_SHA='36a96062dab211be48014c49b712222072d278d3fbecabab1d8099e87ab1b74e'
SLOTS=set('top full bottom feet hat helmet mask glasses ears neck watch bracelet ring gloves bag outer hair beard other'.split())
SCRIPTS='install_cards.py previews.py inputs.py generate.py bundle.py export.py wardrobe.py npc.py npc_style.py decals.py tints.py serve.mjs browser_lifecycle.mjs render.mjs'.split()


def local(path):
    path=Path(path).expanduser()
    if os.name=='nt':
        for p in (path.absolute(),path.resolve()):
            if p.drive.startswith('\\\\') or ctypes.windll.kernel32.GetDriveTypeW(str(p.anchor))!=3:
                raise ValueError('Use a fixed local drive: '+str(p))
    return path.resolve()


def detect(explicit, env, candidates, marker):
    if explicit or os.getenv(env):
        candidates=[explicit or os.getenv(env)]
    choices={p for p in map(local,candidates) if (p/marker).is_file()}
    if len(choices)!=1:
        raise ValueError(f'Set a unique {env} path containing {marker}')
    return choices.pop()


def safe_path(path):
    if path.resolve()!=path:
        raise ValueError('Linked output path: '+str(path))
    if path.exists():
        st=path.lstat()
        if (getattr(st,'st_file_attributes',0)&stat.FILE_ATTRIBUTE_REPARSE_POINT or
            stat.S_ISLNK(st.st_mode) or (stat.S_ISREG(st.st_mode) and st.st_nlink>1)):
            raise ValueError('Linked output path: '+str(path))


def writable_cache(dest,meta,cache):
    # Only controlled names are written in packs/cards. SixNG may write anywhere in its index.
    for p in (dest,dest/'first',dest/'story',meta,cache):
        safe_path(p)
    if cache.exists():
        for child in cache.iterdir():
            safe_path(child)
    if meta.exists():
        for root,dirs,files in os.walk(meta,onerror=raise_error):
            for name in dirs+files:safe_path(Path(root,name))


def raise_error(e):
    raise e


def require(path):
    p=local(path)
    if not p.is_file() or not p.stat().st_size:
        raise ValueError('Missing or empty prerequisite: '+str(p))
    return p


def game_version(game):
    manifest=require(game/'AppxManifest.xml')
    if manifest.stat().st_size>4<<20:
        raise ValueError('Unexpected manifest size')
    identity=ET.parse(manifest).find('{*}Identity')
    if identity is None or identity.get('Version')!=VERSION:
        raise ValueError('Requires AppxManifest.xml Identity Version '+VERSION)
    require(game/'game_scarlett_master.exe')
    for name in ('packs.rpf','data.rpf'):
        archive=require(game/name)
        if not archive.is_relative_to(game):
            raise ValueError('Linked game archive')
        with archive.open('rb') as f:
            if f.read(4) not in (b'RPF9',b'9FPR'):
                raise ValueError('Unexpected RPF9 header: '+name)
        if name=='packs.rpf' and archive.stat().st_size<=0x11ccb2000:
            raise ValueError('packs.rpf too small for wardrobe resource')


def game_key(a):
    game_version(a.game)
    files=[a.game/'AppxManifest.xml',a.game/'game_scarlett_master.exe']
    def fail(e):
        raise e
    for root,dirs,names in os.walk(a.game,onerror=fail):
        # Only game data. No saves, add-ons, caches or mods in the identity.
        if Path(root)==a.game:
            dirs[:]=[d for d in dirs if d.lower() in ('data','packs')]
        for d in dirs:
            p=Path(root,d)
            if local(p)!=p:
                raise ValueError('Linked data folder: '+str(p))
        files.extend(Path(root,n) for n in names if n.lower().endswith(('.rpf','.ttpf','.ttdb')))
    records=[]
    for path in sorted(files):
        if local(path)!=path:
            raise ValueError('Linked input: '+str(path))
        st=path.stat()
        if a.strict or path.suffix.lower()=='.xml':
            token=filehash(path)
        else:
            with path.open('rb') as f:
                first=f.read(4096)
                f.seek(max(0,st.st_size-4096))
                token=digest(first+f.read(4096))
        records.append([path.relative_to(a.game).as_posix(),st.st_size,st.st_mtime_ns,st.st_ino,token])
    return digest(encode([str(a.game),VERSION,ZIP_SHA,a.strict,records]))


def tool_key(a,include_catalog=True):
    import PIL
    paths=[HERE/p for p in SCRIPTS]+[a.three,a.node,*a.browsers]
    if include_catalog:paths.extend(a.catalog)
    return digest(encode([PIL.__version__,sys.version,[(p.name,filehash(p)) for p in paths]]))


def setup(a):
    if sys.version_info<(3,11):
        raise ValueError('Use Python 3.11+')
    try:
        from PIL import features
    except ImportError:
        raise ValueError('This Python needs Pillow')
    if a.format=='webp' and not features.check('webp'):
        raise ValueError('This Pillow build has no WebP support')
    a.slots=list(dict.fromkeys(a.slots.lower().split(',')))
    if a.slots!=['all'] and not set(a.slots)<=SLOTS:
        raise ValueError('Use all or choose from '+', '.join(sorted(SLOTS)))
    if a.body=='other' and not (a.npc or a.all):
        raise ValueError('other requires --npc or --all')
    drive=Path(os.getenv('SystemDrive','C:')+os.sep)
    a.game=detect(a.game,'MODMEE_GAME',[drive/'XboxGames/Grand Theft Auto VI/Content',
                  drive/'Games/Grand Theft Auto VI'],'game_scarlett_master.exe')
    game_version(a.game)
    a.source=detect(a.source,'MODMEE_SOURCE',[HERE.parent,HERE.parent.parent,HERE.parent/'modmee'],
                    'source/src/wardrobe.inc')
    a.out=local(a.out or Path(os.environ['LOCALAPPDATA'])/'Modmee/LocalCards')
    for protected in (a.game,a.source,HERE):
        if a.out.is_relative_to(protected) or protected.is_relative_to(a.out):
            raise ValueError('Use a separate output outside game, source and script folders')
    if a.out.exists() and any(a.out.iterdir()) and not (a.out/'.local-cards-v1').is_file():
        raise ValueError('Choose an empty private directory or existing LocalCards cache')
    a.catalog=[require(a.source/'source/src'/f) for f in ('wardrobe.inc','hairfit.inc')]
    if a.npc or a.all:
        a.catalog.extend(require(a.source/'source/src'/f) for f in ('people_tags.inc','people_adult.inc'))
        a.catalog.append(require(a.source/'plugins/modmee_people.txt'))
    a.six_zip=require(a.six_zip)
    if filehash(a.six_zip)!=ZIP_SHA:
        raise ValueError('Wrong SixNG ZIP SHA-256. Use v0.49.0 Windows x64.')
    a.three=require(a.three)
    if not re.search(rb"""\bREVISION\s*=\s*['"]169['"]""",a.three.read_bytes()):
        raise ValueError('Supply the standalone Three.js r169 module')
    browsers=[Path(os.environ[k])/name for k in ('ProgramFiles(x86)','ProgramFiles') if k in os.environ
              for name in ('Microsoft/Edge/Application/msedge.exe','Google/Chrome/Application/chrome.exe')]
    # Only try another browser for auto-discovery. Respect an explicit --browser.
    found=[a.browser] if a.browser else [p for p in browsers if p.is_file()]
    if not found:raise ValueError('Specify an installed Edge or Chrome with --browser')
    a.browsers=list(dict.fromkeys(require(p) for p in found))
    a.browser=a.browsers[0]
    os.environ['NoDefaultCurrentDirectoryInExePath']='1'
    node=shutil.which(a.node)
    if not node:raise ValueError('Specify an installed Node 22+ with --node')
    a.node=require(node)
    if os.name=='nt' and any(p.suffix.lower()!='.exe' for p in (a.node,*a.browsers)):
        raise ValueError('Supply trusted local .exe files for Node and the browser')
    from previews import GAME
    for p in (a.node,*a.browsers):
        if p.is_relative_to(a.game) or GAME.search(p.name) or p.stem.lower() in {x.lower().removesuffix('.exe') for x in a.runner}:
            raise ValueError('Invalid tool location or name')
    for k in list(os.environ):
        if k.upper().startswith(('STOCK_','SIXNG_','NODE_')):del os.environ[k]
    version=sp.check_output([str(a.node),'--version'],creationflags=FLAGS,timeout=15)
    if not re.match(rb'v[0-9]+\.',version) or int(version.split(b'.')[0][1:])<22:
        raise ValueError('Node 22 or later required')


@contextlib.contextmanager
def exclusive(root):
    root.mkdir(parents=True,exist_ok=True)
    safe_path(root/'.local-cards-v1')
    with (root/'.local-cards-v1').open('a+b') as f:
        try:
            f.seek(0)
            if os.name=='nt':
                import msvcrt
                msvcrt.locking(f.fileno(),msvcrt.LK_NBLCK,1)
            else:
                import fcntl
                fcntl.flock(f,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except OSError:
            raise RuntimeError('Cache locked by another run or inaccessible')
        yield
