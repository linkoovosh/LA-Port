"""Offline release invariants. Uses synthetic binaries and a disposable runtime ZIP."""
from pathlib import Path
import sys
import tempfile
from zipfile import ZipFile
import hashlib

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
import package_universal as u

from _pe_fixture import image

version = "0.42.4"
for path in ("installer/START.txt", "installer/Window.cs", "installer/Pictures.cs", "source/src/plugin.cpp",
             "EDITOR-GUIDE.md", "README.md", "REBUILD.md", "NPC-VARIANTS.md", "CHARACTER-SHARING.md"):
    assert version in (root/path).read_text(encoding="utf-8"), path
assert 'AssemblyVersion("0.42.4.0")' in (root/"installer/Window.cs").read_text(encoding="utf-8")
for path in ("EDITOR-GUIDE.md", "README.md", "installer/START.txt", "source/src/creator.inc"):
    assert b"worldsmith by worldsmithh" in (root/path).read_bytes(), path

with tempfile.TemporaryDirectory() as tmp:
    base = Path(tmp)
    build = base / "Release"
    build.mkdir()
    host = base / "runtime.zip"
    with ZipFile(host, "w") as z:
        for name in (*u.RUNTIME, "xinput1_4.dll", "vise.ini", "plugins/vise-menu-settings.json"):
            z.writestr(u.lmb.VISE_ROOT+name, name.encode())
    for k in u.lmb.BINARIES:
        (build / k).write_bytes(image(k))
    for name in ("modmee_character_1.asi", "modmee.ini", "modmee.log", "save.dat", "model.glb"):
        (build / name).write_bytes(b"private")
    folder = base / "stage"
    try:
        u.stage(build, host, folder)
    except ValueError:
        assert not folder.exists()
    else:
        raise AssertionError("unverified runtime")
    # Pin only the test process to the synthetic archive.
    u.lmb.VISE_SHA256 = hashlib.sha256(host.read_bytes()).hexdigest()
    u.stage(build, host, folder)
    listed = {}
    for line in (folder/u.MANIFEST).read_text().splitlines():
        checksum, name = line.split("  ")
        content = (folder/"payload"/name).read_bytes()
        assert hashlib.sha256(content).hexdigest() == checksum
        assert name.split("/",1)[1] not in listed and content != b"private"
        listed[name.split("/",1)[1]] = name
    assert len(listed)==25
    assert "plugins/modmee_language.ko-KR.tsv" in listed
    assert "plugins/modmee_core/modmee_garment.exe" in listed and "plugins/modmee_core/additem-hosts.txt" in listed
    assert "plugins/modmee_core/modmee_online.exe" in listed
    assert set(u.EDITOR)=={p.name for p in (root/"plugins").iterdir() if p.is_file()}
    assert {p for p in listed if p.startswith("licenses/")} == {
        "licenses/VISE.txt", "licenses/Luau.txt", "licenses/vicehook.txt"}
    assert "xinput1_4.dll" not in listed
    assert not any(p.endswith((".ini", ".cmd", ".ps1", ".log")) for p in listed)
    assert "plugins/modmee.asi" in listed and "plugins/modmee_core/character.bin" in listed
    assert u.archive({"a":b"1","b":b"2"}) == u.archive({"b":b"2","a":b"1"})
    (build/"modmee.asi").write_bytes(b"MZbad")
    try:
        u.payload(build,host)
    except ValueError:
        pass
    else:
        raise AssertionError("unverified Windows architecture")
    print("PASS single payload, Windows x64, VISE pin, licenses, portable paths and private-file exclusion")

    (build/"modmee.asi").write_bytes(image("modmee.asi"))
    core = image("modmee_core.dll")
    for broken in (core.replace(b"core_tick", b"core_tock"), image("character.bin"),
                   core.replace(b"kernel32.dll", b"injected.dll"), core[:-1],
                   core.replace(b"PE\0\0d\x86", b"PE\0\0L\x01"), core[:96]):
        (build/"modmee_core.dll").write_bytes(broken)
        try:
            u.payload(build, host)
        except ValueError:
            continue
        raise AssertionError("bad core accepted")
    print("PASS export, module substitution, dependency, section truncation, architecture and short header rejection")

    # The two programs: only a console program without exports passes. The converter may not even be linked with
    # network, sign-in or window libraries; the online program not with sockets or graphics.
    (build/"modmee_core.dll").write_bytes(image("modmee_core.dll"))
    for name, libraries in (("modmee_garment.exe", (b"winhttp.dll", b"ws2_32.dll", b"advapi32.dll", b"user32.dll", b"bcrypt.dll", b"gdi32.dll")),
                            ("modmee_online.exe", (b"ws2_32.dll", b"bcrypt.dll", b"gdi32.dll"))):
        program = image(name)
        for broken in (image("modmee_core.dll"), image(name, exports={"core_init"}), bytearray(program[:156]) + b"\2\0" + program[158:],
                       *(program.replace(b"kernel32.dll", library.ljust(12, b"\0")) for library in libraries)):
            (build/name).write_bytes(bytes(broken))
            try:
                u.payload(build, host)
            except ValueError as e:
                assert name in str(e), e
                continue
            raise AssertionError("bad program accepted")
        (build/name).write_bytes(program)
        assert u.payload(build, host)["editor/plugins/modmee_core/"+name] == program
    print("PASS both programs: DLL, exports, GUI subsystem, network, sign-in and window imports rejected")

    # Every file says who it is, and all of them are of the version the source tree names
    for name in u.lmb.BINARIES:
        good = image(name)
        for broken in (image(name, ProductName="Other"), image(name, OriginalFilename="other.exe"), image(name, FileDescription=""),
                       image(name, FileVersion="0.0.1", ProductVersion="0.0.1"), image(name, LegalCopyright=""),
                       good[:216] + bytes(8) + good[224:]):
            (build/name).write_bytes(broken)
            try:
                u.payload(build, host)
            except ValueError as e:
                assert name in str(e) and "version information" in str(e), e
                continue
            raise AssertionError("file without its version information accepted")
        (build/name).write_bytes(good)
    print("PASS version information: product, file name, version, licence")
