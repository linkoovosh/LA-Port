"""Export local, shared stock texture copies. Never change the installed banks."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys
import tempfile
import zlib

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from characters import pool
from material_colours import exchange
from prepare_character import check

# Fingerprint the decoded diffuse map before assuming a centred iris.
EYES = {
    "047a0ccd9ec53d59": "28a065f7ee0f6f2326e7f7a6538c3e4ef5d48b35ba5074ce12ba6c34b1fc65fb",
    "242b967b64e4e425": "4e4363bb8d068e3ccb44bbe3569c6619bfedc836c250ff8f0a6a16917cdffcf3",
    "307eedd0f1687fbc": "dbd9884eb53298cab57e8c2c25c4ff3a13d032bd0bb04cc8a4d174a96bbf6a4a",
    "39e23c8d94a8e2a1": "c976ba7f4ccd3184fa62c5b38e7f197862a3f2fbe04cf32a00b792287f2bb29f",
    "429453b7a2eb9980": "dee8cca5474056d520fc2b8a234cda9ede21335cbcdbbbaabf0ecbd3b48a6e0b",
    "794f6d1c8c269f94": "6f106cb09b0e84585cfc83e200b11082b1aafcc59cd79920749b858a187aaa4e",
    "84a890b1c4906038": "d69221d5741b4b45f7a7a9915ac83a10e91bef65a88e1cc34ec5ff2824dd3a37",
    "8bd44f831a9c0af5": "99ad54f8247b10ca9ae8de0de3530ad241e589bf8e11f4ad7f4de8fca4e9f271",
    "bee188857a5fbf11": "5b75ba2ef5c9083b717d69958af7f3d130a1a64add50d5bd7b789789baa23991",
    "f4840ef42714d070": "a3ca6901e6b9d1bfe877817a1f0388a338c7a8fbe8cf9d441cdf4408cb857fe8",
}
# BC7 mode -> first RGB bit, endpoint count, bits per RGB endpoint component.
# P-bits, selectors and alpha remain unchanged. Skip channel rotations.
MODES = ((5, 6, 4), (8, 4, 6), (9, 6, 5), (10, 4, 7),
         (8, 2, 5), (8, 2, 7), (7, 2, 7), (14, 4, 5))


def colour(endpoints, rgb, pivot):
    # Preserve light and dark detail even for white or black.
    y = endpoints @ np.array([.299, .587, .114], dtype=np.float32)
    d = y[..., None] - pivot
    return np.clip(rgb + d * np.where(d < 0, np.minimum(.65, np.maximum(12, rgb) / max(1, pivot)),
                                      np.minimum(.65, np.maximum(12, 255 - rgb) / max(1, 255 - pivot))), 0, 255)


def bc7(blocks, rgb, pivot):
    bits = np.unpackbits(blocks, axis=1, bitorder="little")
    check(bits[:, :8].any(axis=1).all(), "Invalid BC7 mode")
    modes = bits[:, :8].argmax(axis=1)
    for mode, (start, n, depth) in enumerate(MODES):
        take = modes == mode
        if mode in (4, 5):
            take &= ~bits[:, mode+1:mode+3].any(axis=1)
        if not take.any():
            continue
        span = slice(start, start + 3*n*depth)
        words = bits[take, span].reshape(-1, 3, n, depth)
        shifts = np.arange(depth, dtype=np.uint8)
        scale = (2**depth - 1) / 255.
        old = (words @ (1 << shifts)).transpose(0, 2, 1) / scale
        new = np.rint(colour(old, rgb, pivot) * scale).astype(np.uint8)
        bits[take, span] = ((new.transpose(0, 2, 1)[..., None] >> shifts) & 1).reshape(len(new), -1)
    return np.packbits(bits, axis=1, bitorder="little")


def bc1(blocks, rgb, pivot):
    # BC3 has the same RGB endpoints, preceded by eight alpha bytes.
    out = blocks.copy()
    words = out.view("<u2")
    at = 0 if blocks.shape[1] == 8 else 4
    old = words[:, at:at+2]
    shift = np.array([11, 5, 0])
    mask = np.array([31, 63, 31])
    endpoints = ((old[..., None] >> shift) & mask) * (255. / mask)
    quant = np.rint(colour(endpoints, rgb, pivot) * (mask / 255.)).astype(np.int32)
    new = np.sum(quant << shift, axis=2)
    if not at:
        four = old[:, 0] > old[:, 1]
        # Swapping endpoints also requires permuting the two-bit selectors.
        swap = (new[:, 0] > new[:, 1]) != four
        new[swap] = new[swap, ::-1]
        for i in range(4, 8):
            a = out[:, i]
            a[swap & four] ^= 0x55
            a[swap & ~four] ^= ((~a >> 1) & 0x55)[swap & ~four]
        same = four & (new[:, 0] == new[:, 1])
        # Keep four-colour mode even when quantisation yields a solid colour.
        bump = same & ((new[:, 0] & 31) != 31)
        new[bump, 0] += 1
        new[same & ~bump, 1] -= 1
    old[:] = new
    return out


def area_for(key, img, mask):
    w, h = img.size
    if key in EYES:
        check(mask is None and (w, h) == (512, 512) and
              pool.sha(img.tobytes()) == EYES[key], "Unexpected eye map or mask")
        y, x = np.ogrid[:h, :w]
        r2 = (x - 255.5)**2 + (y - 255.5)**2
        return (r2 > 46**2) & (r2 < 99**2)
    if mask is None:
        return np.ones((h, w), dtype=bool)
    with Image.open(mask, formats=["PNG"]) as m:
        check(m.size == img.size and m.mode in ("L", "1") and m.n_frames == 1,
              "Use a matching grayscale PNG mask")
        return np.asarray(m.convert("L")) >= 128


def paint(bank, i, blob, code, mask=None):
    key = f"{bank.keys[i]:016x}"
    check(re.fullmatch("[A-Fa-f0-9]{6}", code), "Use RRGGBB")
    rgb = np.array(list(bytes.fromhex(code)), dtype=np.float32)
    r = pool.Record(*bank.desc[i])
    check(r.fmt in (72, 78, 99) and max(r.w, r.h) <= 4096 and
          min(r.w, r.h) >= 4 and all(x & (x-1) == 0 for x in (r.w, r.h)),
          "Expected a power-of-two BC1, BC3 or BC7 sRGB map up to 4096")
    _, images, _, rows = bank.read(i, blob)
    raw = bytearray()
    start = rows[0][0]
    for off, _, codec, pad in rows:
        check(codec == 8, "Expected zlib streams")
        raw.extend(zlib.decompress(blob[off-start:]))
    size, indices, _ = pool.surface(r)
    check(len(raw) == size, "Unexpected mip layout")
    data = np.frombuffer(raw, np.uint8).reshape(-1, r.eb)
    area = area_for(key, images[0], mask)
    pivot = None
    permitted = []
    for image, ix in zip(images, indices):
        w, h = image.size
        pixels = np.asarray(image)
        if min(w, h) < 4:
            permitted.append(np.zeros((h, w), bool))
            continue
        # Only completely covered 4x4 blocks. Mixed boundary blocks stay original.
        allowed = area.reshape(h, r.h//h, w, r.w//w).all(axis=(1, 3)) & (pixels[..., 3] > 0)
        active = allowed.reshape(h//4, 4, w//4, 4).all(axis=(1, 3))
        use = active.repeat(4, 0).repeat(4, 1)
        permitted.append(use)
        if pivot is None:
            check(use.any(), "No complete visible blocks selected")
            pivot = float(np.median(pixels[use, :3] @ [.299, .587, .114]))
        selected = ix[active.ravel()]
        transform = bc7 if r.fmt == 99 else bc1
        if len(permitted) == 1:
            # Estimate quantisation drift from a bounded sample of complete blocks.
            # Always regenerate from the original endpoints, never from an earlier tint.
            sample = data[selected[::max(1, len(selected)//4096)]]
            ink = rgb.copy()
            best, error = ink, float("inf")
            for _ in range(4):
                trial = transform(sample, ink, pivot)
                codec = {72: 1, 78: 3, 99: 7}[r.fmt]
                decoded = Image.frombytes("RGBA", (4, 4*len(sample)), trial.tobytes(), "bcn", (codec,))
                delta = rgb - np.median(np.asarray(decoded).reshape(-1, 4)[:, :3], axis=0)
                distance = float(delta @ delta)
                if distance < error:
                    best, error = ink, distance
                if distance <= 1:
                    break
                ink = np.clip(ink + delta, -45, 300)
        for a in range(0, len(selected), 32768):
            sl = selected[a:a+32768]
            data[sl] = transform(data[sl], best, pivot)
    chunks = []
    for j, (_, virtual, _, _) in enumerate(rows):
        end = rows[j+1][1] if j+1 < len(rows) else r.base + size
        chunks.append(zlib.compress(raw[virtual-r.base:end-r.base], 9))
    return chunks, images, permitted


def verify(images, after, permitted):
    check(len(images) == len(after) == len(permitted), "Mip count changed")
    for a, b, mask in zip(images, after, permitted):
        x, y = np.asarray(a), np.asarray(b)
        check(x.shape == y.shape and np.array_equal(x[..., 3], y[..., 3]) and
              np.array_equal(x[~mask], y[~mask]), "Alpha or protected pixels changed")
    x, y = np.asarray(images[0]), np.asarray(after[0])
    changed = (x != y).any(axis=2)
    check(changed.any(), "No visible change after compression")
    return int(changed.sum()), np.median(y[permitted[0], :3], axis=0).tolist()


def read_bank(path):
    with path.open("rb") as src:
        magic, n, _v, row = struct.unpack("<4sIQQ", src.read(24))
        check(magic == b"RDS5" and 3 <= n <= 1000002, "Invalid bank")
        size = (row & 0x3ffffff) * 256
        check(size == pool.up(16+8*n, 256), "Invalid table size")
        src.seek(0)
        header = src.read(size+16)
        _, _, count, length = struct.unpack_from("<4sIII", header, size)
        total = size + pool.up(16+length+32*count, 4096)
        check(total <= 64 << 20, "Excessive header")
        src.seek(0)
        bank = pool.Pool(src.read(total))
    check(bank.rows[-1][0] == path.stat().st_size and len(set(bank.keys)) == len(bank.keys) and
          all(a[0] < b[0] and a[1] < b[1] for a, b in zip(bank.rows, bank.rows[1:])),
          "Ambiguous or truncated bank")
    return bank


def payload(src, bank, i):
    r = pool.Record(*bank.desc[i])
    check(max(r.w, r.h) <= 4096, "Texture too large")
    start = bank.starts.index(r.base)
    end = bank.starts.index(r.base + pool.surface(r)[0])
    check(all(j == i or not (r.base <= (c & 0x1fffff)*4096 < bank.starts[end])
              for j, (_, _, c, _) in enumerate(bank.desc)), "Aliased map")
    src.seek(bank.rows[start][0])
    return start, src.read(bank.rows[end][0] - bank.rows[start][0])


def rebuild(path, dest, edits, masks):
    bank = read_bank(path)
    changes = {}
    checks = {}
    with path.open("rb") as src:
        for key, value in edits.items():
            i = bank.keys.index(int(key, 16))
            start, blob = payload(src, bank, i)
            chunks, images, allowed = paint(bank, i, blob, value, masks.get(key))
            checks[i] = (images, allowed)
            for j, chunk in enumerate(chunks, start):
                check(j not in changes, "Overlapping streams")
                changes[j] = chunk
        header = bytearray(bank.b)
        original = hashlib.sha256()
        kept = hashlib.sha256()
        with dest.open("xb") as out:
            out.write(header)
            src.seek(0)
            original.update(src.read(len(header)))
            for j in range(1, len(bank.rows)):
                off, _v, _codec, pad = bank.rows[j]
                if j in changes:
                    pad = -len(changes[j]) % 256
                check(out.tell() < 1 << 34, "Bank too large")
                word = struct.unpack_from("<Q", header, 16+j*8)[0]
                word = (word & 0x000ffffffc000000) | (out.tell()//256) | (pad << 52)
                struct.pack_into("<Q", header, 16+j*8, word)
                if j+1 == len(bank.rows):
                    break
                check(src.tell() == off, "Source offset mismatch")
                length = bank.rows[j+1][0] - off
                check(0 < length <= 32 << 20, "Unsupported stream size")
                raw = src.read(length)
                check(len(raw) == length, "Short read")
                original.update(raw)
                if j in changes:
                    raw = changes[j] + bytes(pad)
                else:
                    kept.update(raw)
                out.write(raw)
            out.seek(0)
            out.write(header)
    test = read_bank(dest)
    check(bank.desc == test.desc and bank.keys == test.keys and bank.starts == test.starts and
          bank.b[bank.rows[0][0]:] == test.b[test.rows[0][0]:], "Bank index changed")
    digest = hashlib.sha256()
    details = {}
    with dest.open("rb") as src:
        src.seek(len(header))
        for j in range(1, len(test.rows)-1):
            off, _, _, _ = test.rows[j]
            if j not in changes:
                digest.update(src.read(test.rows[j+1][0] - off))
            else:
                src.seek(test.rows[j+1][0])
        check(digest.digest() == kept.digest(), "Unrelated texture stream changed")
        for i, (before, allowed) in checks.items():
            _, blob = payload(src, test, i)
            after = test.read(i, blob)[1]
            key = f"{test.keys[i]:016x}"
            count, median = verify(before, after, allowed)
            details[key] = dict(rgb=edits[key], changedPixels=count, median=median, mips=len(after))
            print(key, details[key])
        src.seek(0)
        output = hashlib.file_digest(src, "sha256").hexdigest()
    return dict(original=original.hexdigest(), exported=output, textures=details)


NAMES = {"lucia": "429453b7a2eb9980", "jason": "242b967b64e4e425",
         "alternate": "047a0ccd9ec53d59", "vest": "a78721bb49dcbe80"}


def parse(values):
    items = {}
    for arg in values:
        k, sep, v = arg.partition("=")
        k = NAMES.get(k.lower(), k.lower())
        check(re.fullmatch("[0-9a-f]{16}", k) and sep and v and k not in items, "Use unique KEY=VALUE")
        items[k] = v
    return items


def main():
    check(__debug__, "Run without -O for validation")
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("peds", type=Path, help="Original data/ttdb/peds folder")
    p.add_argument("output", type=Path, help="New folder outside the game")
    mode = p.add_mutually_exclusive_group(required=True)
    mode.add_argument("--set", action="append", metavar="KEY=RRGGBB")
    mode.add_argument("--plugins", type=Path, help="Request colours through F5")
    p.add_argument("--target", action="append", default=[], help="16-digit texture key to offer in F5")
    p.add_argument("--mask", action="append", default=[], help="KEY=mask.png for a fabric area")
    args = p.parse_args()
    root = args.peds.resolve(strict=True)
    out = args.output.absolute()
    check(not out.exists() and not out.is_symlink() and out.parent.is_dir() and
          not out.resolve().is_relative_to(root), "Choose a new output folder away from the original banks")
    masks = parse(args.mask)
    edits = parse(args.set or [])
    if args.plugins:
        edits = parse([k+"=808080" for k in args.target])
    check(all(re.fullmatch("[0-9a-fA-F]{6}", v) for v in edits.values()), "Expected six hex digits")
    check(1 <= len(edits) <= 16 and masks.keys() <= edits.keys() and
          bool(args.plugins) == bool(args.target), "Select 1-16 maps. Use --target only with --plugins")
    paths = {}
    pixels = 0
    for path in sorted(root.glob("ttdb_peds_*_3.ttpf")):
        bank = read_bank(path)
        for k in edits:
            if int(k, 16) in bank.keys:
                check(k not in paths, "Duplicate map across banks")
                paths[k] = path
                r = pool.Record(*bank.desc[bank.keys.index(int(k, 16))])
                pixels += r.w * r.h
                check(pixels <= 32 << 20, "Process fewer large textures together")
    check(paths.keys() == edits.keys(), "Map missing from these banks")
    if args.plugins:
        labels = {k: v.title() for v, k in NAMES.items()}
        rows = {k: (value, ("Iris " if k in EYES else "Fabric ") + labels.get(k, k)) for k, value in edits.items()}
        edits = exchange(args.plugins, rows, stock=True)
        check(edits, "No edits selected")
    report = {}
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage = Path(tmp)/"export"
        folder = stage/"data/ttdb/peds"
        folder.mkdir(parents=True)
        for path in sorted({paths[k] for k in edits}):
            group = {k: v for k, v in edits.items() if paths[k] == path}
            report[path.name] = rebuild(path, folder/path.name, group, masks)
        (stage/"checksums.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
        check(not out.exists(), "Output folder now occupied")
        stage.rename(out)
    print("Verified shared texture copies in", out, "Original banks unchanged.")


if __name__ == "__main__":
    try:
        main()
    except (AssertionError, ValueError, TypeError, OSError, IndexError, struct.error, zlib.error) as err:
        raise SystemExit(f"Stock export failed - {err or 'unsupported texture layout'}") from None
