"""Write tests/iris_hosts.txt: where real Vodka builds put the hook of the iris renderer check's function.

    python3 -I tests/_iris_hosts_fixture.py 0.7.7=<vodka-win64.zip or vodka.exe> 0.8.1=<...> > tests/iris_hosts.txt

Only the official github.com/skuza-oss/vodka builds are accepted (the pinned SHA-256 of vodka.exe below, the same
builds as tests/_face_hosts_fixture.py). The zips and the executable are read as data with zipfile/struct; nothing
from them is run. Vodka is GPL-3.0-or-later.

Per build the fixture holds the section table and the RVA and first bytes of the hook Vodka detours
gbuf_material_set_texture_index_q (1.0.2.1 +4f669b0) to: apps/larp/src/heap_events.rs material_texture_set, registered
in heap_events() as ("gbuf_material_set_texture_index_q", &e.material_set_texture, material_texture_set, 9). The
script finds the name in .rdata, the detour table entry that loads it, and the hook address stored after it, and
checks the hook loads the original from ORIGINALS, tail-jumps to it when the feed is off and otherwise calls it.
"""
import hashlib
import io
import re
import struct
import sys
import zipfile

BUILDS = {
    "0.7.7": dict(exe="185f9c0a669d08fd0c0a15d0c1cee5bc3661d1eeae5aaadb870fb01c43a14185", pe=0x6B234131, hook=0x7A470),
    "0.8.1": dict(exe="f48d913f99a127c7f398f8f8f375a77fc6ed1d9192754c05b188052cdefda0a5", pe=0x6B261629, hook=0xA4550),
}
NAME = b"gbuf_material_set_texture_index_q"
HOOK_BYTES = 0x60


class Image:
    def __init__(self, data):
        self.data = data
        lfa = struct.unpack_from("<I", data, 0x3C)[0]
        assert data[lfa:lfa + 4] == b"PE\0\0"
        self.stamp = struct.unpack_from("<I", data, lfa + 8)[0]
        count = struct.unpack_from("<H", data, lfa + 6)[0]
        at = lfa + 24 + struct.unpack_from("<H", data, lfa + 20)[0]
        self.sections = []
        for _ in range(count):
            name = data[at:at + 8].rstrip(b"\0").decode()
            vsize, va, rsize, raw = struct.unpack_from("<IIII", data, at + 8)
            flags = struct.unpack_from("<I", data, at + 36)[0]
            self.sections.append((name, va, vsize, raw, rsize, flags))
            at += 40

    def section(self, name):
        return next(s for s in self.sections if s[0] == name)

    def read(self, rva, n):
        for name, va, vsize, raw, rsize, flags in self.sections:
            if va <= rva and rva + n <= va + rsize:
                return self.data[raw + rva - va: raw + rva - va + n]
        raise SystemExit(f"rva {rva:#x}+{n:#x} not in a section's file bytes")


def leas(text, text_va, target):
    """RVAs of the rip-relative lea instructions in .text that load target."""
    for m in re.finditer(rb"[\x48\x4c]\x8d[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]", text):
        i = m.start()
        if text_va + i + 7 + struct.unpack_from("<i", text, i + 3)[0] == target:
            yield text_va + i


def main():
    out = ["# Real vodka.exe facts for tests/iris_renderer.py. Written by tests/_iris_hosts_fixture.py from the official",
           "# github.com/skuza-oss/vodka builds (Vodka, GPL-3.0-or-later). Data only: never executed. Hex numbers."]
    for arg in sys.argv[1:]:
        label, path = arg.split("=", 1)
        b = BUILDS[label]
        blob = open(path, "rb").read()
        exe = zipfile.ZipFile(io.BytesIO(blob)).read("vodka.exe") if blob[:2] == b"PK" else blob
        if hashlib.sha256(exe).hexdigest() != b["exe"]:
            raise SystemExit(f"{label}: vodka.exe differs from the verified build")
        img = Image(exe)
        assert img.stamp == b["pe"], hex(img.stamp)
        _, text_va, _, text_raw, text_size, text_flags = img.section(".text")
        assert text_flags & 0x20000000
        _, rdata_va, _, rdata_raw, rdata_size, _ = img.section(".rdata")
        rdata = exe[rdata_raw:rdata_raw + rdata_size]
        names = [rdata_va + m.start() for m in re.finditer(re.escape(NAME), rdata)]
        assert len(names) == 1, f"{label}: name found {len(names)} times"
        text = exe[text_raw:text_raw + text_size]
        refs = list(leas(text, text_va, names[0]))
        assert len(refs) == 1, f"{label}: name loaded {len(refs)} times"
        # The table entry: name, its length 0x21, the Function, then the hook and its ORIGINALS row 9.
        entry = text[refs[0] - text_va: refs[0] - text_va + 0x40]
        hooks = list(leas(entry, refs[0], b["hook"]))
        assert len(hooks) == 1, f"{label}: hook {b['hook']:#x} not stored after the name"
        after = entry[hooks[0] - refs[0] + 7:]
        assert re.match(rb"\x48\x89[\x45\x4d]..?\x48\xc7[\x45\x85]..?\x09\x00\x00\x00", after, re.S) or \
            re.match(rb"\x48\x89[\x85\x8d].{4}\x48\xc7\x85.{4}\x09\x00\x00\x00", after, re.S), f"{label}: row is not 9"
        code = img.read(b["hook"], HOOK_BYTES)
        load = re.search(rb"\x48\x8b\x1d(.{4})", code, re.S)
        assert load, f"{label}: hook does not load the original into rbx"
        originals = b["hook"] + load.start() + 7 + struct.unpack_from("<i", code, load.start() + 3)[0]
        assert img.section(".data")[1] <= originals, f"{label}: original slot not in .data"
        assert b"\x48\xff\xe0" in code, f"{label}: no tail jump to the original"
        assert b"\xff\xd3" in code, f"{label}: no call of the original"
        out += [f"host {label}", f"exe {b['exe']}", f"pe {img.stamp:08X}"]
        for name, va, vsize, raw, rsize, flags in img.sections:
            kind = "x" if flags & 0x20000000 else "w" if flags & 0x80000000 else "r"
            out.append(f"section {va:x} {max(vsize, rsize):x} {kind} {name}")
        out.append(f"hook {b['hook']:x}")
        out.append(f"originals {originals:x}")
        out.append(f"bytes {b['hook']:x} {code.hex()}")
        out.append("end")
    print("\n".join(out))


if __name__ == "__main__":
    main()
