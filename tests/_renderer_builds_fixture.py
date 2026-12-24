"""Write tests/renderer_builds.txt: the vertex-copy callback of real runner builds, for tests/renderer_call.py.

    python3 -I tests/_renderer_builds_fixture.py <name>=<larp.exe or vodka.exe> ... > tests/renderer_builds.txt

The executables come from the official release files of Larp, larp-more-better and Vodka (all GPL-3.0-or-later); the
one named "selfbuilt" was compiled from the source of Larp 1.3.1-rc.4 (compilers differ, so do its bytes). They
are read as data and never run. Per build: the callback the runner puts on the game's first vertex fill (apps/larp/src/
hooks.rs, vertex_copy_filled), the address of its three window pointers, and the start of each function it calls.
"""
import hashlib
import re
import struct
import sys

print("# The vertex-copy callback of real runner builds. Written by tests/_renderer_builds_fixture.py from the\n"
      "# release files of Larp, larp-more-better and Vodka (GPL-3.0-or-later). Data only: never executed. Hex.")
for arg in sys.argv[1:]:
    name, path = arg.split("=", 1)
    b = open(path, "rb").read()
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    stamp, optional = struct.unpack_from("<I", b, pe + 8)[0], struct.unpack_from("<H", b, pe + 20)[0]
    size, va, raw_size, raw = struct.unpack_from("<IIII", b, pe + 24 + optional + 8)
    assert b[pe + 24 + optional:][:5] == b".text"
    text = b[raw:raw + raw_size]
    starts = []
    # copy = [owner+32], buffer = [copy+32], both checked, then buffer +12, +8 and +24
    for m in re.finditer(rb"\x48\x8b[\x40-\x7f]\x20\x48\x85.\x74.\x48\x8b[\x40-\x7f]\x20\x48\x85.\x74.", text):
        after = text[m.end():m.end() + 48]
        if all(re.search(rb"[\x40-\x7f]" + x, after) for x in (rb"\x0c", rb"\x18", rb"\x08")):
            k = m.start()
            while text[k - 1] not in (0xCC, 0xC3) and text[k - 2:k] != b"\0\0":
                k -= 1
            starts.append(k)
    assert len(starts) == 3, (name, starts)
    s = starts[0]
    hook = text[s:text.index(b"\x5d\xc3", s) + 2]
    at = lambda i, k: s + i + k + struct.unpack_from("<i", hook, i + k - 4)[0]
    slots = [va + at(i, 7) for i in range(0x40, len(hook) - 7) if hook[i] in (0x48, 0x4C) and hook[i + 1] == 0x8B and hook[i + 2] & 0xC7 == 5]
    assert slots == [slots[0], slots[0] + 8, slots[0] + 16], (name, slots)
    print(f"build {name} {stamp:08X} {hashlib.sha256(b).hexdigest()}\ncallback {va + s:x} {slots[0]:x} {hook.hex()}")
    for i in range(0x60, len(hook) - 5):
        if hook[i] == 0xE8 and 0 <= at(i, 5) < len(text):
            print(f"calls {i:x} {va + at(i, 5):x} {text[at(i, 5):at(i, 5) + 0xB0].hex()}")
