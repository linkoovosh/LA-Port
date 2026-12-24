"""Offline x64 release contract. Inspect bytes only, never load the modules."""
from pathlib import Path
import re
from struct import unpack_from

HOST = {"vise_plugin_init", "vise_plugin_shutdown"}
EXPORTS = {
    "modmee.asi": HOST | {"shvi_plugin_load", "shvi_plugin_unload"},
    "modmee_core.dll": {"core_init", "core_tick", "core_shutdown"},
    "character.bin": HOST | {"modmee_character_" + n for n in
        ("leads_v1", "prepare_v1", "ready_v1", "retire_v1", "status_v1", "step", "view_step_v1")},
}
# VS 2022 static CRT, rc.4 Release import tables. Review toolchain changes explicitly.
COMMON = set("""kernel32.dll user32.dll gdi32.dll ole32.dll oleaut32.dll
d3d11.dll dwmapi.dll""".split()) | {
    "api-ms-win-core-" + suffix + ".dll" for suffix in """
    heap-l2-1-0 localization-l1-2-0 synch-l1-2-0 synch-l1-1-0 processthreads-l1-1-0
    string-l1-1-0 file-l1-1-0 file-l1-2-2 file-l2-1-0 processthreads-l1-1-1
    util-l1-1-0 debug-l1-1-0 errorhandling-l1-1-0 interlocked-l1-1-0
    winrt-l1-1-0 winrt-error-l1-1-1""".split()}
IMPORTS = {
    "modmee.asi": {"kernel32.dll"},
    "modmee_core.dll": COMMON | {"winhttp.dll", "shell32.dll", "d2d1.dll", "dwrite.dll"},
    "character.bin": COMMON | {"bcrypt.dll", "api-ms-win-core-sysinfo-l1-1-0.dll",
                                "api-ms-win-core-rtlsupport-l1-1-0.dll"},
}
PROGRAMS = {"modmee_garment.exe", "modmee_online.exe"}
for program in PROGRAMS:
    EXPORTS[program] = set()
# Garment Studio's converter reads files and writes files: no network, no sign-in, no window. Nothing but Kernel32.
IMPORTS["modmee_garment.exe"] = {"kernel32.dll"}
# F5 -> Models: HTTPS (WinHTTP), pictures (WIC through COM), the profile folder (Shell32) and the Sketchfab sign-in
# window (User32; Advapi32 is Microsoft's WebView2 loader). No sockets, no Credential Manager, no browser start.
IMPORTS["modmee_online.exe"] = {"kernel32.dll", "winhttp.dll", "ole32.dll", "shell32.dll", "user32.dll", "advapi32.dll"}
NOT_IN_PROGRAMS = {"CredReadW", "CredWriteW", "CredDeleteW", "ShellExecuteW", "ShellExecuteExW"}
PRODUCT = "Modmee Character Editor"


def source_version():
    """CORE_VERSION: the one place where the version number is written."""
    text = (Path(__file__).resolve().parents[1] / "source/src/plugin.cpp").read_text(encoding="utf-8")
    return re.search(r'^#define CORE_VERSION "([^"]+)"', text, re.M)[1]


def version_strings(data):
    """The texts of a VS_VERSIONINFO resource: {"ProductName": ..., "FileVersion": ...}."""
    found = {}

    def node(at, end):
        length, value, text = unpack_from("<3H", data, at)
        if length < 8 or at+length > end:
            raise ValueError("damaged version information")
        stop, at = at+length, at+6
        key = at
        while data[at:at+2] != b"\0\0":
            at += 2
        key, at = data[key:at].decode("utf-16-le"), (at+2+3) & ~3
        if text and value:
            found[key] = data[at:at+value*2].decode("utf-16-le").rstrip("\0")
            return stop
        at = (at+value+3) & ~3
        while at+6 <= stop:
            at = (node(at, stop)+3) & ~3
        return stop

    node(0, len(data))
    return found


def verify(name, data, version=None):
    def require(ok, what):
        if not ok:
            raise ValueError(f"{name}: {what}")

    def get(at, fmt="I"):
        from struct import calcsize
        require(0 <= at <= len(data)-calcsize("<"+fmt), "truncated header")
        return unpack_from("<"+fmt, data, at)[0]

    pe = get(60)
    require(data[:2] == b"MZ" and pe >= 64 and data[pe:pe+6] == b"PE\0\0d\x86", "expected AMD64")
    opt = pe+24
    program = name in PROGRAMS
    if program:
        # an x64 console program (subsystem 3), never a DLL
        require(get(pe+20, "H") == 240 and not get(pe+22, "H") & 0x2000 and get(pe+22, "H") & 0x0002 and
                get(opt, "H") == 0x20b and get(opt+108) == 16 and get(opt+68, "H") == 3, "expected PE32+ console program")
    else:
        require(get(pe+20, "H") == 240 and get(pe+22, "H") & 0x2000 and
                get(opt, "H") == 0x20b and get(opt+108) == 16, "expected PE32+ DLL")
    require(get(opt+112+13*8, "Q") == 0, "unexpected delay imports")
    sections = []
    count = get(pe+6, "H")
    require(1 <= count <= 96, "bad section count")
    for i in range(count):
        s = opt+240+i*40
        va, size, offset = get(s+12), get(s+16), get(s+20)
        require(offset+size <= len(data), "truncated section")
        sections.append((va, size, offset, get(s+36)))

    def locate(rva, length, code=False):
        for va, size, offset, flags in sections:
            if va <= rva and rva+length <= va+size:
                require(not code or flags & 0x20000000, "non-code export")
                return offset+rva-va
        raise ValueError(f"{name}: unmapped RVA")

    def string(rva):
        at = locate(rva, 1)
        end = data.find(b"\0", at, at+256)
        require(end > at, "invalid name")
        locate(rva, end-at+1)
        return data[at:end].decode("ascii")

    exp, length = get(opt+112), get(opt+116)
    if program:
        require(length == 0, "a program with exports")
    else:
        require(length >= 40, "missing exports")
        table = locate(exp, length)
        n = get(table+24)
        require(n == get(table+20) == len(EXPORTS[name]), "wrong export count")
        functions = locate(get(table+28), 4*n)
        names = locate(get(table+32), 4*n)
        ordinals = locate(get(table+36), 2*n)
        symbols = []
        indices = set()
        for j in range(n):
            symbols.append(string(get(names+j*4)))
            index = get(ordinals+2*j, "H")
            require(index < n and index not in indices, "invalid export ordinal")
            indices.add(index)
            target = get(functions+index*4)
            require(not exp <= target < exp+length, "forwarded export")
            locate(target, 1, code=True)
        require(symbols == sorted(EXPORTS[name]), f"unexpected exports {symbols}")
    root = get(opt+128)
    require(root, "no version information")

    def resource(at, want=None):
        """the first data entry under one level of the resource tree (want: the resource type)"""
        base = locate(root, 16)
        for i in range(get(base+at+12, "H"), get(base+at+12, "H")+get(base+at+14, "H")):
            entry, target = get(base+at+16+i*8), get(base+at+20+i*8)
            if want in (None, entry):
                return resource(target & 0x7fffffff) if target >> 31 else (get(base+target), get(base+target+4))
        raise ValueError(f"{name}: no version information")
    at, size = resource(0, 16)
    who = version_strings(data[locate(at, size):locate(at, size)+size])
    require(who.get("ProductName") == PRODUCT and who.get("OriginalFilename") == name and who.get("FileDescription") and
            who.get("FileVersion") == who.get("ProductVersion") == (version or source_version()) and
            "GPL-3.0" in who.get("LegalCopyright", ""), f"version information {who}")
    size = get(opt+124)
    require(40 <= size <= 4096, "invalid import directory")
    imports = locate(get(opt+120), size)
    libraries = set()
    for at in range(imports, imports+size-19, 20):
        if data[at:at+20] == bytes(20):
            break
        lib = string(get(at+12)).lower()
        require(lib in IMPORTS[name], f"unexpected dependency {lib}")
        libraries.add(lib)
        slots = get(at) or get(at+16)
        locate(get(at+16), 8)
        while program and (entry := get(locate(slots, 8), "Q")):
            require(entry >> 63 or string((entry & 0x7fffffff)+2) not in NOT_IN_PROGRAMS, "stored passwords or browser start in a program")
            slots += 8
    else:
        raise ValueError(f"{name}: unterminated imports")
    require("kernel32.dll" in libraries, "missing Kernel32")
    return sorted(libraries)
