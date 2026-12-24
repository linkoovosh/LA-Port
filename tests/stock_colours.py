"""Synthetic sRGB texture banks. No installed game or game data required."""
import struct
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch
import zlib

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import stock_colours as stock
from stock_colours import pool


def make_bank(path):
    # Two different formats sharing one file and independent chunk boundaries.
    h = bytearray(4096)
    struct.pack_into("<4sIII", h, 0, b"ETPF", 634, 2, 48)
    struct.pack_into("<QQ", h, 48, 1, 2)
    page, streams = 1, []
    for i, (a, b, c, d) in enumerate([(0x507fc1ff, 0x220031b, 0x90400000, 0x15000f5),
                                      (0x603fc1ff, 0x2200241, 0x2cc00000, 0)]):
        r = pool.Record(a, b, c | page, d)
        struct.pack_into("<4I", h, 16+16*i, r.a, r.b, r.c, r.d)
        block = bytes([64] + [170]*15) if i == 0 else bytes.fromhex("ffff00001b1b1b1b")
        for count in r.chunks:
            raw = block * (count*4096 // len(block))
            streams.append((page, zlib.compress(raw)))
            page += count
    buf = bytearray(256)+h
    struct.pack_into("<4sIQQ", buf, 0, b"RDS5", len(streams)+2, (22 << 56) | page*4096, 1)
    for j, (v, raw) in enumerate(streams, 1):
        pad = -len(raw) % 256
        struct.pack_into("<Q", buf, 16+j*8, len(buf)//256 | (8 << 26) | (v << 30) | (pad << 52))
        buf += raw + bytes(pad)
    struct.pack_into("<Q", buf, 24+j*8, len(buf)//256 | (page << 30))
    path.write_bytes(buf)


with TemporaryDirectory() as t:
    root = Path(t)
    original = root/"ttdb_peds_0_3.ttpf"
    make_bank(original)
    data = original.read_bytes()
    bank = stock.read_bank(original)
    with original.open("rb") as src:
        _, blob = stock.payload(src, bank, 0)
        src_image = bank.read(0, blob)[1][0]
    eye, fabric = "0000000000000001", "0000000000000002"
    mask = root/"mask.png"
    Image.fromarray(np.where(np.indices((256, 512))[1] < 129, 255, 0).astype("uint8")).save(mask)
    with patch.dict(stock.EYES, {eye: pool.sha(src_image.tobytes())}):
        for n, edits in enumerate([{eye: "13A7D5"}, {fabric: "FF8000"}, {eye: "000000", fabric: "FFFFFF"}]):
            target = root/f"bank{n}"
            report = stock.rebuild(original, target, edits, {fabric: mask})
            assert pool.sha(data) == report["original"]
            assert pool.sha(target.read_bytes()) == report["exported"]
            assert original.read_bytes() == data
            for k, item in report["textures"].items():
                assert item["changedPixels"] == (22272 if k == eye else (24576 if edits[k] == "FFFFFF" else 32768))
            try:
                stock.rebuild(original, target, edits, {fabric: mask})
            except FileExistsError:
                pass
            else:
                raise AssertionError("Existing destination overwritten")
    try:
        stock.parse(["lucia=123456", "429453b7a2eb9980=554433"])
    except ValueError:
        pass
    else:
        raise AssertionError("Duplicate accepted")
    rng = np.random.default_rng(42)
    for mode in range(8):
        raw = rng.integers(0, 256, (256, 16), dtype=np.uint8)
        raw[:, 0] = (raw[:, 0] & (255 ^ ((2 << mode)-1))) | (1 << mode)
        dyed = stock.bc7(raw, np.array([30, 100, 245]), 128)
        def alpha(blocks):
            return Image.frombytes("RGBA", (4, 1024), blocks.tobytes(), "bcn", (7,)).getchannel("A").tobytes()
        assert alpha(raw) == alpha(dyed)
    print("PASS protected iris and mask, BC1/BC7, alpha in all BC7 modes, mip readback, unrelated streams and refusal")

    import shared_colours as shared
    import shutil
    source, test = root / "stock", root / "test/peds"
    source.mkdir()
    test.mkdir(parents=True)
    src, dst = source / original.name, test / original.name
    shutil.copyfile(original, src)
    shutil.copyfile(original, dst)
    edits = {fabric: "D0AB12"}
    shared.apply(source, test, edits)
    first = dst.read_bytes()
    assert first != data and src.read_bytes() == data
    shared.apply(source, test, edits)
    assert dst.read_bytes() == first and len(list(test.parent.glob("modmee-backup-*"))) == 1
    # Simulate failure after staging, including replacement of the texture file.
    replace = Path.replace
    def interrupted(self, target):
        if self.name == shared.STATE:
            raise PermissionError("locked")
        return replace(self, target)
    with patch.object(Path, "replace", interrupted):
        try:
            shared.apply(source, test, {})
        except PermissionError:
            pass
        else:
            raise AssertionError("Expected rollback")
    assert dst.read_bytes() == first
    shared.apply(source, test, {})
    assert src.read_bytes() == dst.read_bytes() == data
    dst.write_bytes(b"another mod")
    for a, b in [(source, test), (source, source)]:
        try:
            shared.apply(a, b, edits)
        except ValueError:
            pass
        else:
            raise AssertionError("Accepted mismatched bank or original path")
    assert dst.read_bytes() == b"another mod" and src.read_bytes() == data
    dst.unlink()
    dst.hardlink_to(src)
    try:
        shared.apply(source, test, edits)
    except ValueError:
        pass
    else:
        raise AssertionError("Accepted linked bank")
    assert src.read_bytes() == data
    print("PASS private install, unchanged repeat, rollback, restore and refusal of modified or linked files")
