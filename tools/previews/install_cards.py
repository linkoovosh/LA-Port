# SPDX-License-Identifier: GPL-3.0-or-later
"""Publish only complete, validated local item cards. Preserve the last pack."""
from pathlib import Path
import json
import os
import uuid

from bundle import digest, filehash, validate, LIMIT
from inputs import local, safe_path
from previews import check, processes


def install(root, plugins, fmt, snapshot=processes):
    # The ordinary pack is a catalogue illustration, not a record of how a
    # specific variant is worn. Never pick an arbitrary alternative for an ID.
    name='states/44e21c90/stock.msc'
    raw=(root/'manifest.json').read_bytes()
    if digest(raw)!=root.name:
        raise ValueError('Invalid local manifest')
    entry=json.loads(raw)['files'][name]
    path=root/name
    if path.stat().st_size>LIMIT:
        raise ValueError('Preview pack too large')
    data=path.read_bytes()
    if digest(data)!=entry['sha256'] or len(validate(data,fmt))!=entry['count']:
        raise ValueError('Preview pack failed verification')
    write_pack(plugins,data,entry,snapshot,False)


def progress(plugins,paths,fmt,snapshot=processes):
    from bundle import BODY,assemble
    cards={}
    for key,path in paths.items():
        body,item,state=key.split(':')
        if state!='44e21c90':continue
        data=path.read_bytes()
        if digest(data)!=path.with_suffix('.sha').read_text('ascii'):
            raise ValueError('Cached card changed during generation')
        cards[BODY[body],int(item,16)]=data
    if not cards:return
    data=assemble(cards)
    if set(validate(data,fmt))!=set(cards):
        raise ValueError('Partial picture pack failed verification')
    write_pack(plugins,data,dict(sha256=digest(data),count=len(cards)),snapshot,True)


def write_pack(plugins,data,entry,snapshot,partial):
    check(snapshot,set())
    plugins=Path(plugins).absolute()
    if local(plugins)!=plugins or plugins.name.lower()!='plugins' or not (plugins/'modmee.asi').is_file():
        raise ValueError('Select the installed Modmee plugins folder')
    dest=plugins/'modmee_thumbs'
    safe_path(dest)
    dest.mkdir(exist_ok=True)
    target=dest/('progress.msc' if partial else 'stock.msc')
    if partial:
        if (dest/'stock.msc').exists():return
        safe_path(target)
        if target.exists():
            import struct
            with target.open('rb') as f:head=f.read(8)
            if len(head)==8 and head[:4]==b'MSC1' and struct.unpack_from('<I',head,4)[0]>entry['count']:
                return
    safe_path(target)
    before=filehash(target) if target.exists() else None
    if before==entry['sha256']:
        print('Verified existing picture pack. No changes needed.')
        return
    tmp=dest/(uuid.uuid4().hex+'.tmp')
    try:
        with tmp.open('xb') as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        if filehash(tmp)!=entry['sha256']:
            raise IOError('Incomplete picture pack')
        if before and not partial:
            backup=dest/('stock-'+before+'.bak')
            safe_path(backup)
            if not backup.exists():
                # Copied in full before it takes its name: a copy that stops (disk full, Pause, a game
                # start) leaves no partial backup, which every later install would refuse.
                import shutil
                part=dest/(uuid.uuid4().hex+'.tmp')
                try:
                    with target.open('rb') as src, part.open('xb') as out:
                        shutil.copyfileobj(src,out)
                        out.flush()
                        os.fsync(out.fileno())
                    if filehash(part)!=before:
                        raise IOError('Backup verification failed')
                    part.rename(backup)
                finally:
                    part.unlink(missing_ok=True)
            if filehash(backup)!=before:
                raise IOError('Backup verification failed')
        safe_path(target)
        if (filehash(target) if target.exists() else None)!=before:
            raise IOError('Local pictures changed. Try again.')
        check(snapshot,set())
        os.replace(tmp,target)
    finally:
        tmp.unlink(missing_ok=True)
    print('Preview checkpoint' if partial else 'Installed',entry['count'],'local pictures. Open F5 on your next launch.')
