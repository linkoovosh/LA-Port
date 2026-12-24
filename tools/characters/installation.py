"""Publish a verified character, its module and finally the selected index."""
from pathlib import Path
import hashlib
import json
import os
import struct
import tempfile
import zlib

from slot_contract import unique_keys


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_catalogue(path):
    require(path.is_file(), "Missing character catalogue (modmee_people.txt)")
    with path.open("rb") as f:
        for raw in f:
            name = raw.partition(b"=")[0].strip()
            if name and not name.startswith((b"#", b";")):
                return
    raise ValueError("Empty character catalogue (modmee_people.txt)")


def verify_assets(slot, profile):
    """Check the exact meshes and texture bank the runtime will open."""
    root = slot / "kits/additem-arm3-f"
    name = profile["stem"] + "_whole"
    try:
        require((slot / "custom.txt").is_file(), "Missing character")
        with (root / "manifest.txt").open("rb") as stream:
            raw = stream.read(16385)
        require(len(raw) <= 16384 and raw.isascii() and b"\\" not in raw, "Invalid FR1 manifest")
        manifest = json.loads(raw.decode("ascii"), object_pairs_hook=unique_keys)
        expected = {name + suffix for suffix in ("", "+hi", "+lo")}
        require(type(manifest) is dict and manifest.keys() == expected, "Wrong mesh set")
        records = (root / "additem.txt").read_text(encoding="utf-8").splitlines()
        require([s for s in records if s.startswith("kit ")] ==
                [f"kit {profile['kit']:08x} {profile['stem']}"], "Wrong character kit")
        files = []
        for stem in expected:
            record = manifest[stem]
            mesh = root / (stem + ".zdd")
            size = mesh.stat().st_size
            require(type(record) is dict and record.keys() in (
                {"sha256", "bytes"}, {"sha256", "bytes", "joaat_at"}
            ), f"Invalid mesh fields for {stem}")
            require(type(record["bytes"]) is int and 0 < size == record["bytes"],
                    f"Wrong mesh size for {stem}")
            if "joaat_at" in record:
                offset = record["joaat_at"]
                require(type(offset) is int and 0 <= offset <= size - 4,
                        f"Mesh offset outside {stem}")
            with mesh.open("rb") as src:
                actual = hashlib.file_digest(src, "sha256").hexdigest()
            require(actual == record["sha256"], f"Changed mesh for {stem}")
            files.append(f"file {stem}.zdd {size}")
        require(sorted(s for s in records if s.startswith("file ")) == sorted(files),
                "Mesh list differs from manifest")
        bank = slot / "pack/variants.ttpf"
        size = bank.stat().st_size
        require(131072 <= size <= 16777216 and size % 256 == 0, "Invalid atlas length")
        data = bank.read_bytes()
        require(len(data) == size and data[:4] == b"RDS5" and data[256:260] == b"ETPF" and
                list(struct.unpack_from("<5Q", data, 352)) == sorted(profile["keys"]),
                "Wrong atlas for this slot")
        label = ["CUSTOM", "MODEL", "ATLAS"]
        require((slot / "asked.txt").read_text().split() == label and
                (slot / "pack/verified.txt").read_text().split() ==
                [str(size), str(zlib.crc32(data)), *label], "Atlas verification failed")
    except (FileNotFoundError, KeyError, TypeError) as err:
        raise ValueError("Incomplete character assets") from err


def verify_slot(slot, profile):
    # A standalone conversion has no game catalogue. A playable slot needs it.
    check_catalogue(slot / "modmee_people.txt")
    verify_assets(slot, profile)


def require_closed(folder,slot):
    # Both modules keep their logs open. A running editor can be using a
    # shadow-loaded DLL even when the .asi on disk is unlocked.
    if os.name!="nt":return
    import ctypes
    from ctypes import wintypes as t
    kernel=ctypes.WinDLL("kernel32",use_last_error=True)
    open_file=kernel.CreateFileW
    open_file.restype=t.HANDLE
    open_file.argtypes=[t.LPCWSTR,t.DWORD,t.DWORD,t.LPVOID,t.DWORD,t.DWORD,t.HANDLE]
    kernel.CloseHandle.argtypes=[t.HANDLE]
    for root in [folder.parent,slot]:
        log=root/"modmee.log"
        if log.exists():
            handle=open_file(str(log),0x80000000,0,None,3,0,None)
            require(handle!=t.HANDLE(-1).value,"Close the game before updating an installed model")
            kernel.CloseHandle(handle)


def replace_slot(ready,folder,profile,template):
    """Replace assets in one slot only. Keep the old directory outside the stage."""
    i=profile['i']
    dest=folder/str(i)
    module=folder.parent/f"modmee_character_{i}.asi"
    require(folder.resolve()==folder.absolute() and dest.resolve()==dest.absolute() and
            module.resolve()==module.absolute(),"Unexpected slot path")
    verify_slot(ready,profile)
    lock=folder/f".install-{i}"
    lock.mkdir()
    try:
        verify_slot(dest,profile)
        require(template.is_file() and 0<template.stat().st_size<=64<<20 and
                module.stat().st_size==template.stat().st_size and module.read_bytes()==template.read_bytes(),
                "Use --refresh-slot with the game closed before replacing an older model")
        require_closed(folder,dest)
        backup=Path(tempfile.mkdtemp(prefix=f"backup-{i}-",dir=folder))
        previous=backup/str(i)
        dest.rename(previous)
        try:
            ready.rename(dest)
            try:
                select(folder,profile)
            except BaseException:
                dest.rename(ready)
                raise
        except BaseException:
            previous.rename(dest)
            backup.rmdir()
            raise
        return previous
    finally:
        lock.rmdir()


def refresh_slot(folder,profile,template):
    """Update the module of one verified slot with an immutable rollback copy."""
    index=profile["i"]
    slot=folder/str(index)
    module=folder.parent/f"modmee_character_{index}.asi"
    require(folder.resolve()==folder.absolute() and slot.resolve()==slot.absolute(),"Unexpected slot path")
    verify_slot(slot,profile)
    for p in (template,module):
        require(p.is_file() and p.resolve()==p.absolute() and 0<p.stat().st_size<=64<<20,"Check the character modules")
    old=module.read_bytes()
    new=template.read_bytes()
    require(all(data.startswith(b'MZ') and b'modmee_character_step\0' in data for data in (old,new)),
            "Expected a Modmee character module")
    require(b'modmee_character_status_v1\0' in new,"Install the updated editor first")
    if old==new:return None
    require_closed(folder,slot)
    backup=folder/f"module-{index}-{hashlib.sha256(old).hexdigest()}.bak"
    lock=folder/f".install-{index}"
    lock.mkdir()
    try:
        if not backup.exists():
            # Written in full before it takes its name: a write that stops (disk full, Ctrl+C) leaves no partial
            # backup, which every later refresh would refuse.
            with tempfile.TemporaryDirectory(dir=folder) as d:
                part=Path(d)/"backup.bin"
                with part.open('xb') as out:
                    out.write(old)
                    out.flush()
                    os.fsync(out.fileno())
                part.rename(backup)
        require(backup.resolve()==backup.absolute() and backup.stat().st_size==len(old) and
                backup.read_bytes()==old,"Module backup differs")
        with tempfile.TemporaryDirectory(dir=folder) as d:
            stage=Path(d)/"character.bin"
            with stage.open('xb') as out:
                out.write(new)
                out.flush()
                os.fsync(out.fileno())
            require(stage.read_bytes()==new and module.read_bytes()==old,"Module changed during refresh")
            os.replace(stage,module)
        require(module.read_bytes()==new,"Updated module differs. Restore the backed up copy.")
        return backup
    finally:
        lock.rmdir()


def select(folder, profile):
    index = profile["i"]
    verify_slot(folder / str(index), profile)
    module = folder.parent / f"modmee_character_{index}.asi"
    require(module.is_file() and module.stat().st_size > 0, "Missing character module")
    with tempfile.NamedTemporaryFile("w", dir=folder, delete=False) as f:
        pending = Path(f.name)
    try:
        with pending.open("w", encoding="ascii") as f:
            f.write(f"{index} {profile['kit']}\n")
            f.flush()
            os.fsync(f.fileno())
        pending.replace(folder / "selected.txt")
    finally:
        pending.unlink(missing_ok=True)


def publish(ready, module, folder, profile):
    """Only roll back objects created by this attempt, never a pre-existing slot."""
    target = folder / str(profile["i"])
    dest = folder.parent / f"modmee_character_{profile['i']}.asi"
    verify_slot(ready, profile)
    require(module.is_file() and module.stat().st_size > 0, "Missing staged module")
    require(not os.path.lexists(dest) and not os.path.lexists(target), "Slot already occupied")
    # Reserve the index across simultaneous conversions. All files live on
    # the same volume. The module is published only after the directory.
    lock = folder / f".install-{profile['i']}"
    lock.mkdir()
    try:
        require(not os.path.lexists(target), "Slot already occupied")
        ready.rename(target)
        installed = False
        try:
            if os.name == "nt":
                module.rename(dest)
            else:
                os.link(module, dest)
            installed = True
            select(folder, profile)
        except BaseException:
            if installed:
                if os.name == "nt":
                    dest.rename(module)
                else:
                    dest.unlink()
            target.rename(ready)
            raise
    finally:
        lock.rmdir()
