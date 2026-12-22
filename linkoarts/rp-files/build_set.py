"""LinkoArts: makes the role-play set (`LARP_RP_FILES`) from our own texts and pictures.

    python -I build_set.py <game folder> <vicerpf.exe> <names.txt> <out>

Reads the game folder to learn where each block lies, its sizes and its sum; nothing of the game's goes into the
set: it holds our bytes, positions and sums only (crates/larp-hle/src/modules/dstorage/rp_files.rs has the form).
A text goes over the game's own only when it is no longer; the rest of the old text's room is zeros. A picture is
encoded by vicerpf (MIT) from zeros, never over the game's bytes.

texts.tsv: language, label hash, our text.   icons/<texture>.png: a mark of the map's set, at its size.
blake3 is computed here in plain Python (no package needed), the same sum the runner checks.
"""
import csv
import json
import os
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

HERE = Path(__file__).parent
BASE = 0x5000_0000  # a resource's virtual block
PIXELS = 0x6000_0000  # and its physical one

IV = (0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A, 0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19)
PERM = (2, 6, 3, 10, 7, 0, 4, 13, 1, 11, 12, 5, 9, 14, 15, 8)
M32 = 0xFFFFFFFF


def _compress(cv, m, counter, length, flags):
    v = [*cv, *IV[:4], counter & M32, counter >> 32, length, flags]
    m = list(m)
    for r in range(7):
        for i, (a, b, c, d) in enumerate(((0, 4, 8, 12), (1, 5, 9, 13), (2, 6, 10, 14), (3, 7, 11, 15),
                                          (0, 5, 10, 15), (1, 6, 11, 12), (2, 7, 8, 13), (3, 4, 9, 14))):
            va, vb, vc, vd = v[a], v[b], v[c], v[d]
            va = (va + vb + m[2 * i]) & M32; vd ^= va; vd = (vd >> 16 | vd << 16) & M32
            vc = (vc + vd) & M32; vb ^= vc; vb = (vb >> 12 | vb << 20) & M32
            va = (va + vb + m[2 * i + 1]) & M32; vd ^= va; vd = (vd >> 8 | vd << 24) & M32
            vc = (vc + vd) & M32; vb ^= vc; vb = (vb >> 7 | vb << 25) & M32
            v[a], v[b], v[c], v[d] = va, vb, vc, vd
        if r < 6:
            m = [m[p] for p in PERM]
    return [v[i] ^ v[i + 8] for i in range(8)] + [v[i + 8] ^ cv[i] for i in range(8)]


def _chunk(data, n):
    cv = IV
    blocks = [data[i:i + 64] for i in range(0, len(data), 64)] or [b""]
    for i, b in enumerate(blocks):
        flags = (1 if i == 0 else 0) | (2 if i == len(blocks) - 1 else 0)
        node = (cv, struct.unpack("<16I", b.ljust(64, b"\0")), n, len(b), flags)
        if i < len(blocks) - 1:
            cv = _compress(*node)[:8]
    return node


def blake3(data):
    nodes = [_chunk(data[i:i + 1024], i // 1024) for i in range(0, len(data), 1024)] or [_chunk(b"", 0)]
    while len(nodes) > 1:
        up = []
        for i in range(0, len(nodes) - 1, 2):
            words = _compress(*nodes[i])[:8] + _compress(*nodes[i + 1])[:8]
            up.append((IV, words, 0, 64, 4))
        nodes = up + ([nodes[-1]] if len(nodes) % 2 else [])
    cv, m, _, length, flags = nodes[0]
    return struct.pack("<8I", *_compress(cv, m, 0, length, flags | 8)[:8]).hex()


class Game:
    def __init__(self, folder, vicerpf, names):
        self.folder, self.tool = Path(folder), vicerpf
        self.env = dict(os.environ, VICERPF_NAMES=str(names))

    def ls(self, path):
        out = subprocess.run([self.tool, "ls", "--json", "-l", f"{self.folder}/{path}"], env=self.env, check=True,
                             capture_output=True, text=True, encoding="utf-8").stdout
        return [json.loads(line) for line in out.splitlines() if line.startswith("{")]

    def resource(self, archive, nested, name):
        """The entry's blocks (offset in the archive, stored size, where it starts, decoded size) and its bytes."""
        base = next(e["offset"] for e in self.ls(archive) if e["path"].endswith(nested))
        entry = next(e for e in self.ls(f"{archive}/{nested}") if e["path"].endswith("/" + name))
        assert not entry["encrypted"], name
        at, data, blocks = base + entry["offset"] + entry["lead"], b"", []
        with open(self.folder / archive, "rb") as f:
            for (stored, pad, _), size in zip(entry["chunk_stored"], entry["chunk_sizes"]):
                f.seek(at)
                raw = zlib.decompress(f.read(stored))
                assert len(raw) == size
                blocks.append((at, stored, len(data), size))
                data += raw
                at += stored + pad
        return blocks, data, entry


def texts(data, wanted):
    """Where each wanted label's text lies in a text table, and its length."""
    u = lambda f, a: struct.unpack_from("<" + f, data, a)
    first, count = u("Q", 0x38)[0] - BASE, u("H", 0x4C)[0]
    regions = [(*u("II", first + i * 16), u("Q", first + i * 16 + 8)[0] - BASE) for i in range(count)]
    values = next(p for k, _, p in regions if k == 0xA8478889)
    _, map_size, table = next(r for r in regions if r[0] == 0x0101)
    groups = u("I", next(p for k, _, p in regions if k == 0x99331089))[0]
    step, found = map_size // groups, {}
    for g in range(groups):
        group = table + g * step
        for s in range(16):
            if data[group + s] & 0x80:
                continue
            label, _, value = u("IIQ", group + 16 + s * 16)
            if label in wanted:
                word = u("Q", values + (value >> 24) * 16 + 8)[0]
                at = regions[(word & 0xFFFFF) - 1][2] + (word >> 20)
                found[label] = (at, data.index(b"\0", at) - at)
    return found


def main():
    game = Game(*sys.argv[1:4])
    listed = {}  # archive -> {block -> (name, sum, edits)}

    def put(archive, name, blocks, data, at, ours):
        block = next(b for b in blocks if b[2] <= at and at + len(ours) <= b[2] + b[3])
        entry = listed.setdefault(archive, {}).setdefault(block, (name, data[block[2]:block[2] + block[3]], []))
        entry[2].append((at - block[2], ours))

    rows = [r for r in csv.reader(open(HERE / "texts.tsv", encoding="utf-8"), delimiter="\t") if r and r[0][0] != "#"]
    for language in sorted({r[0] for r in rows}):
        want = {int(r[1], 16): r[2] for r in rows if r[0] == language}
        nested = f"data/lang/{language}_final.rpf"
        blocks, data, _ = game.resource("data.rpf", nested, "global.zldbmt")
        found = texts(data, want)
        for label, text in want.items():
            at, room = found[label]
            ours = text.encode()
            assert len(ours) <= room, f"{label:#x}: {text} is longer than the game's text"
            assert b"\0" not in ours
            put("data.rpf", f"{language}/global", blocks, data, at, ours.ljust(room, b"\0"))
    nested = "textures/ui/ui_hud.rpf"
    blocks, data, entry = game.resource("textures.rpf", nested, "blips.ztd")
    u = lambda f, a: struct.unpack_from("<" + f, data, a)[0]
    marks = {}
    for i in range(u("H", 0x38)):
        head = u("Q", u("Q", 0x30) - BASE + i * 8) - BASE
        name = u("Q", head + 0x30) - BASE + 8
        marks[data[name:data.index(b"\0", name)].decode()] = head
    pixels = [u("Q", h + 0x18) for h in marks.values()]
    for png in sorted((HERE / "icons").glob("*.png")):
        head = marks[png.stem]
        size, at = u("I", head + 8) * (u("H", head + 12) & 0xFFF), u("Q", head + 0x18)
        assert pixels.count(at) == 1, f"{png.stem} shares its pixels with another mark"
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "head").write_bytes(data[head:head + 0x48])
            subprocess.run([game.tool, "texture", "encode", "--header", f"{tmp}/head", str(png), "-o", f"{tmp}/out"],
                           env=game.env, check=True, capture_output=True)
            ours = (Path(tmp) / "out").read_bytes()
        assert len(ours) == size
        put("textures.rpf", f"blips/{png.stem}", blocks, data, entry["virtual"] + at - PIXELS, ours)

    out = ["linkoarts-rp-files 1", "# Our own texts and pictures over blocks of the game's files; positions and sums."]
    for archive, found in listed.items():
        out.append(f"archive {archive} {(game.folder / archive).stat().st_size}")
        for (at, stored, _, size), (name, own, edits) in sorted(found.items()):
            out.append(f"block {at} {stored} {size} {blake3(own)} {name}")
            out += [f"at {where} {ours.hex()}" for where, ours in sorted(edits)]
    Path(sys.argv[4]).write_text("\n".join(out) + "\n", encoding="ascii", newline="\n")
    print(f"{sys.argv[4]}: {sum(len(f) for f in listed.values())} blocks, "
          f"{sum(len(e[2]) for f in listed.values() for e in f.values())} edits")


if __name__ == "__main__":
    main()
