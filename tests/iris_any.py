"""Check iris masks, saved colours and texture pool round trips using synthetic data."""
from pathlib import Path
import os, struct, subprocess, sys, tempfile, zlib

here = Path(__file__).resolve().parent
root = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else here.parent
src = root / 'source/src'
fails = 0


def check(ok, what):
    global fails
    if not ok:
        fails += 1
        print('FAIL', what)


def rows_of(b):
    magic, n, v = struct.unpack_from('<4sIQ', b)
    assert magic == b'RDS5' and v >> 56 == 22, 'RDS5 header'
    rows = [((u & 0x3ffffff) * 256, (u >> 30 & 0x3fffff) * 4096, u >> 26 & 15, u >> 52) for u, in struct.iter_unpack('<Q', b[16:16 + 8 * n])]
    assert rows[-1][1] == v & ((1 << 56) - 1), 'total pages'
    return rows


def read_pool(b):
    """independent reader: [(record, key, data)] for every texture of a pool"""
    rows = rows_of(b)
    ix = (16 + 8 * len(rows) + 255) // 256 * 256
    magic, ver, n, area = struct.unpack_from('<4s3I', b, ix)
    assert magic == b'ETPF' and ver == 634 and area == 24 * n, 'ETPF header'
    assert (16 + area + 32 * n + 4095) // 4096 * 4096 == rows[1][1], 'index page'
    assert rows[1][0] == ix + rows[1][1], 'first chunk offset'
    assert len(b) == rows[-1][0], 'file length'
    recs = list(struct.iter_unpack('<4I', b[ix + 16:ix + 16 + 16 * n]))
    keys = struct.unpack_from('<%dQ' % n, b, ix + 16 + 16 * n)
    out = []
    starts = [r[1] for r in rows]
    for rec, key in zip(recs, keys):
        base = (rec[2] & 0x1fffff) * 4096
        j = starts.index(base)
        data = bytearray()
        for k, pages in enumerate((2, 4, 16, 64)):
            off, start, codec, pad = rows[j + k]
            nxt, stop = rows[j + k + 1][0], rows[j + k + 1][1]
            assert start == base + 4096 * sum((2, 4, 16, 64)[:k]) and stop - start == pages * 4096, 'chunk pages'
            part = b[off:nxt - pad]
            if codec == 0:  # round 4: a chunk that does not compress is stored raw (as a packer does)
                assert len(part) == pages * 4096, 'raw chunk size'
                data += part
                continue
            assert codec == 8, 'codec'
            z = zlib.decompressobj()
            raw = z.decompress(part)
            assert z.eof and not z.unused_data, 'one whole zlib stream'
            assert len(raw) == pages * 4096, 'chunk size'
            data += raw
        out.append((rec, key, bytes(data)))
    return out


def write_pool(data, key):
    """our own writer (Python zlib level 9) with the eye record layout"""
    a, b, meta, d = 0x507fc1ff, 0x0220031b, 1154, 0x015000f5
    head = bytearray(4096)
    struct.pack_into('<4sIII', head, 0, b'ETPF', 634, 1, 24)
    struct.pack_into('<4I', head, 16, a, b, meta << 21 | 1, d)
    struct.pack_into('<Q', head, 32, key)
    head[40:72] = bytes(range(32))
    buf = bytearray(256) + head
    rows = [1]
    page, at = 1, 0
    pad = 0
    for pages in (2, 4, 16, 64):
        z = zlib.compress(data[at:at + pages * 4096], 9)
        pad = (-len(z)) % 256
        rows.append(len(buf) // 256 | 8 << 26 | page << 30 | pad << 52)
        buf += z + bytes(pad)
        at += pages * 4096
        page += pages
    rows.append(len(buf) // 256 | page << 30 | pad << 52)
    struct.pack_into('<4sIQ', buf, 0, b'RDS5', len(rows), 22 << 56 | page * 4096)
    for i, r in enumerate(rows):
        struct.pack_into('<Q', buf, 16 + 8 * i, r)
    return bytes(buf)


with tempfile.TemporaryDirectory() as tmp:
    t = Path(tmp)
    exe = t / 'iris_any'
    r = subprocess.run(['clang++', '-std=c++20', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                        '-Wall', '-Wextra', '-Werror=return-type', '-I', str(src), str(here / 'iris_any.cpp'), '-o', str(exe)],
                       capture_output=True, text=True)
    if r.returncode:
        print(r.stderr[-4000:])
        sys.exit('FAIL: the harness does not build')
    if r.stderr.strip():
        print(r.stderr[-2000:])
    run = subprocess.run([str(exe), 'synthetic', tmp], capture_output=True, text=True)
    print(run.stdout.rstrip())
    if run.returncode:
        print(run.stderr[-3000:])
    check(run.returncode == 0, 'synthetic harness')
    key = next((int(l.split()[1], 16) for l in run.stdout.splitlines() if l.startswith('KEY ')), 0)
    check(key and not key & 3, 'key of our own')
    pool = (t / 'pool.bin').read_bytes()
    data = (t / 'data.bin').read_bytes()
    stock = (t / 'stock.bin').read_bytes()
    check(len(data) == 352256 and len(stock) == 352256, 'map sizes')
    check(data != stock, 'the recoloured map differs from the stock map')
    # the tiled layout, computed again here (pure-Python port of the Xbox layout, after SparkIV TtpfPool /
    # RageLib, GPL-3.0) for the eye record, against the C++ block_offset of every block of every mip (offsets.bin)
    def surface_offsets(a, b, c, d):
        w, h = (a & 16383) + 1, (a >> 14 & 16383) + 1
        packed, non, fmt = a >> 28, b & 7, b >> 3 & 127
        mode = b >> 23
        mips = packed + non
        tile = 4096 if mode & 6 else 65536
        eb = 8 if fmt in (71, 72, 80, 81) else 16
        small = tile == 4096
        half, max_tail = (6, 8) if small else (8, 12)
        log = eb.bit_length() - 1
        bw, bh = 1 << (half - log // 2), 1 << (half - (log + 1) // 2)
        assert bw * bh * eb == tile
        mw, mh = (8, 4) if eb == 8 else (4, 4)
        ew, eh = (w + 3) // 4, (h + 3) // 4
        up = lambda n, k: (n + k - 1) // k * k
        m = []
        for i in range(mips):
            ww, hh = (ew + (1 << i) - 1) >> i, (eh + (1 << i) - 1) >> i
            if mips > 1 and ww <= bw // 2 and hh <= bh and mips - i <= max_tail:
                break
            m.append([up(ww, bw), up(ww, bw) * up(hh, bh) * eb, 0, 0, 0])
        tail = len(m)
        size = tile if tail < mips else 0
        for level in reversed(m):
            level[2] = size
            size += level[1]
        for i in range(tail, mips):
            e = max_tail - 1 - i + tail
            pos = 16 << e if e > 6 else e << 8
            xy = lambda bit: sum(((pos >> (bit + 2 * k)) & 1) << k for k in range(6))
            m.append([bw, tile, 0, xy(9) * mw, xy(8) * mh])
        bits = {8: (1, -1, -2, 2, 3, -3, 4, -4, 5), 16: (-1, -2, 1, 2, -3, 3, -4, 4)} if small else \
               {8: (1, -1, 2, 3, -2, -3, 4, -4, 5, -5, 6, -6, 7), 16: (1, -1, 2, -2, -3, 3, -4, 4, -5, 5, -6, 6)}
        out = []
        for i, (pitch, length, base, tx, ty) in enumerate(m):
            xb, yb = (max(1, w >> i) + 3) // 4, (max(1, h >> i) + 3) // 4
            for y in range(yb):
                for x in range(xb):
                    off = (y // bh * (pitch // bw) + x // bw) * (tile // eb)
                    for bit, sh in enumerate(bits[eb]):
                        off |= ((((x + tx) if sh > 0 else (y + ty)) >> (abs(sh) - 1)) & 1) << bit
                    out.append((off + base // eb) * eb)
        return size, out
    size, want = surface_offsets(0x507fc1ff, 0x0220031b, 1154 << 21 | 1, 0x015000f5)
    got = list(struct.unpack('<%dI' % (len((t / 'offsets.bin').read_bytes()) // 4), (t / 'offsets.bin').read_bytes()))
    check(size == 352256 and got == want, 'tiled layout: C++ block_offset differs from the lab layout (%d of %d blocks equal)' %
          (sum(a == b for a, b in zip(got, want)), len(want)))
    print('OK tiled layout equals the lab surface() for all %d blocks' % len(want))
    # our pool, read by Python
    try:
        got = read_pool(pool)
        check(len(got) == 1 and got[0][1] == key and got[0][2] == data, 'pool file read back by Python')
        rec = got[0][0]
        check((rec[0], rec[1], rec[2] >> 21, rec[3]) == (0x507fc1ff, 0x0220031b, 1154, 0x015000f5), 'stock eye record layout')
        print('OK python reads our pool (%d bytes, key %016x)' % (len(pool), key))
        # round 4 (GUESS G-Z): every chunk a compressed zlib stream (78 DA) smaller than the chunk, as the game's own
        rows = rows_of(pool)
        for k in range(1, 5):
            off, start, codec, pad = rows[k]
            size = rows[k + 1][0] - off - pad
            check(codec == 8 and size < rows[k + 1][1] - start and pool[off:off + 2] == b'\x78\xda',
                  'chunk %d: codec %d, %d of %d bytes, header %s' % (k, codec, size, rows[k + 1][1] - start, pool[off:off + 2].hex()))
        print('OK chunks compressed: %s of 8192/16384/65536/262144 bytes' %
              '/'.join(str(rows[k + 1][0] - rows[k][0] - rows[k][3]) for k in range(1, 5)))
        noisy = read_pool((t / 'noisy_pool.bin').read_bytes())
        check(len(noisy) == 1 and rows_of((t / 'noisy_pool.bin').read_bytes())[1][2] == 0, 'a raw chunk (codec 0) read by Python')
    except AssertionError as e:
        check(False, 'python pool reader: %s' % e)
    # a pool with real deflate (dynamic Huffman), read by the C++ reader
    other = key ^ 0x5a5a5a5a00000000
    p9 = write_pool(data, other)
    (t / 'p9.ttpf').write_bytes(p9)
    rp = subprocess.run([str(exe), 'readpool', str(t / 'p9.ttpf'), '%016x' % other, str(t / 'data.bin')], capture_output=True, text=True)
    print(rp.stdout.rstrip())
    check(rp.returncode == 0, 'C++ reads a zlib-9 pool')
    # the same with the stock map: a different payload, the reader must not mix them up
    p9s = write_pool(stock, other)
    (t / 'p9s.ttpf').write_bytes(p9s)
    rp = subprocess.run([str(exe), 'readpool', str(t / 'p9s.ttpf'), '%016x' % other, str(t / 'data.bin')], capture_output=True, text=True)
    check(rp.returncode != 0, 'readpool tells two maps apart')
if fails:
    sys.exit('%d FAILED' % fails)
print('iris_any: all checks passed')
