"""Write tests/face_hosts.txt: real vodka.exe bytes for tests/face_hosts.cpp (face display resolver).

    python3 -I tests/_face_hosts_fixture.py 0.7.7=<vodka-win64.zip> 0.8.1=<vodka-win64.zip> > tests/face_hosts.txt

Only the official github.com/skuza-oss/vodka release zips are accepted (pinned SHA-256 below). The zips and the
executable are read as data with zipfile/struct; nothing from them is run. Vodka is GPL-3.0-or-later.

Per build the fixture holds the PE headers up to the COFF header, the section table, the three vertex-copy fill
callbacks, the start of the renderer range update they call, the address of Larp's three window slots, and the
displacement offsets of the matching resolver layout. The RVAs and instruction offsets below were read from a
disassembly of each build (llvm-objdump) and checked against the Rust source at the same tag:
apps/larp/src/hooks.rs vertex_copy_filled<N> -> crates/larp-gpu/src/streamed.rs filled(windows, memory, len).
"""
import hashlib
import struct
import sys
import zipfile

BUILDS = {
    "0.7.7": dict(
        zip="33adef9bf127396137a40876e6ff0eae59da65ca95745c61224234db10961971",
        exe="185f9c0a669d08fd0c0a15d0c1cee5bc3661d1eeae5aaadb870fb01c43a14185",
        pe=0x6B234131, layout="update077",
        callbacks=(0x9BC90, 0x9BD50, 0x9BE10), update=0xE1BAA0, slots=0x22676F8,
        # rel32 / rip displacements inside update077's 128 bytes (each 4 bytes)
        wild=(61, 68, 82, 91, 124),
        # (offset, replacement, what) in the range update: each must be refused
        mutate=(
            (35, "48894d20", "memory spilled from rcx instead of rdx"),
            (39, "909090909090909090", "memory null check removed"),
            (42, "0f85", "memory null check inverted"),
            (48, "4c89ce", "len taken from r9 instead of r8"),
            (51, "909090909090909090", "len null check removed"),
            (54, "0f85", "len null check inverted"),
            (60, "9090909090", "note_windows(&windows) call removed"),
            (60, "e9", "note_windows(&windows) call made a jump"),
            (72, "909090909090909090", "range table check removed"),
            (81, "9090909090", "state lock call removed"),
            (88, "9090909090909090909090909090", "state None check removed"),
            (105, "488b5528", "range start reloaded from another slot"),
            (109, "4829d6", "range end = memory - len"),
            (109, "909090", "range end left as len"),
            (112, "488d4db8", "found list moved"),
            (120, "4989d0", "range end replaced by memory"),
            (123, "e9", "range lookup call made a jump"),
        ),
    ),
    "0.8.1": dict(
        zip="e12bd35aa927ef22825e6ae130b85f83de66baf06bf6e869c755f0d3662de040",
        exe="f48d913f99a127c7f398f8f8f375a77fc6ed1d9192754c05b188052cdefda0a5",
        pe=0x6B261629, layout="update081",
        callbacks=(0x114D50, 0x114E10, 0x114ED0), update=0x96D700, slots=0x2383108,
        # rel32 / rip displacements inside update081's 163 bytes (each 4 bytes)
        wild=(60, 67, 88, 101, 120, 127, 159),
        mutate=(
            (35, "4885c9", "rcx tested instead of rdx (memory)"),
            (35, "909090909090909090", "memory null check removed"),
            (38, "0f85", "memory null check inverted"),
            (44, "4c89ce", "len taken from r9 instead of r8"),
            (47, "909090909090909090", "len null check removed"),
            (50, "0f85", "len null check inverted"),
            (56, "4889cf", "memory taken from rcx instead of rdx"),
            (59, "9090909090", "note_windows(&windows) call removed"),
            (59, "e9", "note_windows(&windows) call made a jump"),
            (71, "909090909090909090", "range table check removed"),
            (84, "90", "state lock without the lock prefix"),
            (92, "0f84", "state lock result inverted"),
            (98, "90909090909090909090909090909090909090", "panic count check removed"),
            (124, "9090909090909090909090909090", "state None check removed"),
            (145, "4829fe", "range end = memory - len"),
            (145, "909090", "range end left as len"),
            (148, "488d4db8", "found list moved"),
            (152, "4889f2", "range start replaced by the end"),
            (155, "4989f8", "range end replaced by memory"),
            (158, "e9", "range lookup call made a jump"),
        ),
    ),
}
# The fill callback (same 0x92 bytes in both builds): (offset, replacement, what), each must be refused.
CALLBACK_MUTATE = (
    (0x1E, "9090", "original fill not called"),
    (0x27, "9090909090", "owner copy null check removed"),
    (0x30, "9090909090", "vertex buffer null check removed"),
    (0x44, "480fafd1", "len computed into rdx"),
    (0x48, "4c8b4018", "memory loaded into r8"),
    (0x71, "488945e848894de0", "cpu and size stored in swapped places"),
    (0x7D, "488d55e0", "windows struct passed in rdx"),
    (0x81, "e9", "range update tail-jumped"),
)
# rip / rel32 displacements in the callback: the original fill, three window slots, the range update
DISP = (0x1A, 0x56, 0x60, 0x6A, 0x82)
UPDATE_BYTES = 0xB0  # the longest layout reads 163 bytes


class Image:
    def __init__(self, data):
        self.data = data
        self.lfa = struct.unpack_from("<I", data, 0x3C)[0]
        assert data[self.lfa:self.lfa + 4] == b"PE\0\0"
        self.stamp = struct.unpack_from("<I", data, self.lfa + 8)[0]
        count = struct.unpack_from("<H", data, self.lfa + 6)[0]
        at = self.lfa + 24 + struct.unpack_from("<H", data, self.lfa + 20)[0]
        self.sections = []
        for _ in range(count):
            name = data[at:at + 8].rstrip(b"\0").decode()
            vsize, va, rsize, raw = struct.unpack_from("<IIII", data, at + 8)
            flags = struct.unpack_from("<I", data, at + 36)[0]
            self.sections.append((name, va, vsize, raw, rsize, flags))
            at += 40

    def read(self, rva, n):
        for name, va, vsize, raw, rsize, flags in self.sections:
            if va <= rva and rva + n <= va + rsize:
                return self.data[raw + rva - va: raw + rva - va + n]
        raise SystemExit(f"rva {rva:#x}+{n:#x} not in a section's file bytes")

    def section(self, rva):
        for s in self.sections:
            if s[1] <= rva < s[1] + max(s[2], s[4]):
                return s
        raise SystemExit(f"rva {rva:#x} not in a section")


def rel(rva, code, offset):
    return rva + offset + 4 + struct.unpack_from("<i", code, offset)[0]


def main():
    out = ["# Real vodka.exe bytes for tests/face_hosts.cpp. Written by tests/_face_hosts_fixture.py from the official",
           "# github.com/skuza-oss/vodka release zips (Vodka, GPL-3.0-or-later). Data only: never executed.",
           "# Offsets and RVAs are hex; 'wild' lists the layout's 4-byte displacement offsets."]
    for arg in sys.argv[1:]:
        label, path = arg.split("=", 1)
        b = BUILDS[label]
        blob = open(path, "rb").read()
        if hashlib.sha256(blob).hexdigest() != b["zip"]:
            raise SystemExit(f"{label}: {path} is not the verified release zip")
        exe = zipfile.ZipFile(path).read("vodka.exe")
        if hashlib.sha256(exe).hexdigest() != b["exe"]:
            raise SystemExit(f"{label}: vodka.exe differs from the verified build")
        img = Image(exe)
        assert img.stamp == b["pe"], hex(img.stamp)
        first = b["callbacks"][0]
        span = b["callbacks"][-1] + 0x92 - first
        callbacks = img.read(first, (span + 15) & ~15)
        update = img.read(b["update"], UPDATE_BYTES)
        for cb in b["callbacks"]:
            code = callbacks[cb - first: cb - first + 0x92]
            same = [i for i in range(0x92) if code[i] != callbacks[i]]
            assert all(any(o <= i < o + 4 for o in DISP) for i in same), f"{label}: callback {cb:#x} differs"
            assert rel(cb, code, 0x82) == b["update"], f"{label}: callback {cb:#x} calls elsewhere"
            slots = [rel(cb, code, o) for o in (0x56, 0x60, 0x6A)]
            assert slots == [b["slots"], b["slots"] + 8, b["slots"] + 16], f"{label}: window slots {slots}"
        assert img.section(b["slots"])[5] & 0x20000000 == 0, "window slots in code"
        assert img.section(b["update"])[5] & 0x20000000, "update not in code"
        out += [f"host {label}", f"zip {b['zip']}", f"exe {b['exe']}", f"pe {img.stamp:08X}", f"layout {b['layout']}"]
        for name, va, vsize, raw, rsize, flags in img.sections:
            kind = "x" if flags & 0x20000000 else "w" if flags & 0x80000000 else "r"
            out.append(f"section {va:x} {max(vsize, rsize):x} {kind} {name}")
        out.append("callbacks " + " ".join(f"{c:x}" for c in b["callbacks"]))
        out.append(f"update {b['update']:x}")
        out.append(f"slots {b['slots']:x}")
        out.append("wild " + " ".join(f"{w:x}" for w in b["wild"]))
        out.append(f"bytes 0 {exe[:img.lfa + 24].hex()}")
        out.append(f"bytes {first:x} {callbacks.hex()}")
        out.append(f"bytes {b['update']:x} {update.hex()}")
        for off, data, what in b["mutate"]:
            out.append(f"mutate update {off:x} {data} {what}")
        for off, data, what in CALLBACK_MUTATE:
            out.append(f"mutate callback {off:x} {data} {what}")
        out.append("end")
    print("\n".join(out))


if __name__ == "__main__":
    main()
