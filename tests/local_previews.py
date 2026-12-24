"""Use private synthetic thumbnails only, never game assets or the desktop."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
import errno
import io
import sys

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tools/previews'))
import bundle, export, install_cards, previews
from PIL import Image

catalogue=list(export.catalogue(root/'source/src'))
assert len(catalogue)==5350
assert ('female','0300020b',1,'Hawaiian Shirt Blue Painted Landscape') in catalogue
assert all(any(export.slot(r[2])==s for r in catalogue) for s in ('ring','neck','bracelet','watch','ears'))
for n in ['vodka.exe','bin.vodka.exe','larp.exe','GTA6.exe','game_scarlett_master.exe','']:
    try: previews.check(lambda:[n],set())
    except RuntimeError: pass
    else: raise AssertionError(n)

with TemporaryDirectory() as tmp:
    p=Path(tmp)
    target=p/'plugins'
    target.mkdir()
    (target/'modmee.asi').write_bytes(b'test')
    pack=target/'modmee_thumbs/stock.msc'
    pack.parent.mkdir()
    def create():
        buf=io.BytesIO()
        Image.new('RGBA',(192,192),(60,120,220,255)).save(buf,format='PNG')
        return buf.getvalue()
    image=create()
    path=p/'example.png'
    path.write_bytes(image)
    path.with_suffix('.sha').write_text(bundle.digest(image))
    paths={key:path for key in ('female:0300020b:44e21c90','male:00000002:44e21c90','male:00000003:abcdef01')}
    folder=bundle.publish(p/'out','synthetic','png',{k:{'single':False} for k in paths},paths,[],lambda:None)
    partial=pack.with_name('progress.msc')
    install_cards.progress(target,dict(list(paths.items())[:1]),'png',lambda:['idle'])
    assert len(bundle.validate(partial.read_bytes(),'png'))==1 and not pack.exists()
    install_cards.progress(target,paths,'png',lambda:['idle'])
    assert len(bundle.validate(partial.read_bytes(),'png'))==2
    install_cards.progress(target,dict(list(paths.items())[:1]),'png',lambda:['idle'])
    assert len(bundle.validate(partial.read_bytes(),'png'))==2
    pack.write_bytes(b'previous')
    # The disk fills up while the previous pack is backed up (half of it reached the disk): the pack stays,
    # no part of the backup is left under its name, and once there is room the next install backs it up.
    def disk_full(src,out,*args):
        out.write(src.read()[:4])
        raise OSError(errno.ENOSPC,'No space left on device')
    with patch('shutil.copyfileobj',disk_full):
        try:install_cards.install(folder,target,'png',lambda:['idle'])
        except OSError:pass
        else:raise AssertionError('Backup write fault ignored')
    assert pack.read_bytes()==b'previous' and not list(pack.parent.glob('*.bak')) and not list(pack.parent.glob('*.tmp'))
    def reject(probe):
        try:install_cards.install(folder,target,'png',probe)
        except (RuntimeError,ValueError):return
        raise AssertionError('Unexpected success')
    reject(lambda:['vodka.exe'])
    snapshots=iter([['idle'],['larp.exe']])
    reject(lambda:next(snapshots))
    assert pack.read_bytes()==b'previous'
    for _ in range(2):install_cards.install(folder,target,'png',lambda:['idle'])
    saved=pack.read_bytes()
    assert set(bundle.validate(saved,'png'))=={(1,0x0300020b),(2,2)}
    assert [f.read_bytes() for f in pack.parent.glob('*.bak')]==[b'previous']
    (folder/'states/44e21c90/stock.msc').write_bytes(b'bad')
    reject(lambda:['idle'])
    assert pack.read_bytes()==saved
    assert not list(pack.parent.glob('*.tmp'))
print('PASS 5350 catalogue rows, game guard, interrupted publish, default cards, backup, backup on a full disk, cache hit, corruption')
