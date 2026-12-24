"""name64 = MurmurHash3 x64 128 (seed 0) low 64 of the lower-case name. python3 -I name64.py name..."""
import sys
M = (1 << 64) - 1
def rotl(x, r): return ((x << r) | (x >> (64 - r))) & M
def fmix(k):
    k ^= k >> 33; k = (k * 0xff51afd7ed558ccd) & M; k ^= k >> 33; k = (k * 0xc4ceb9fe1a85ec53) & M; return k ^ (k >> 33)
def name64(s):
    key = s.lower().encode(); C1, C2 = 0x87c37b91114253d5, 0x4cf5ad432745937f
    h1 = h2 = 0; n = len(key) // 16
    w = lambda b: int.from_bytes(b, 'little')
    for i in range(n):
        b = key[i*16:i*16+16]
        h1 ^= rotl((w(b[:8]) * C1) & M, 31) * C2 & M
        h1 = (rotl(h1, 27) + h2) & M; h1 = (h1 * 5 + 0x52dce729) & M
        h2 ^= rotl((w(b[8:]) * C2) & M, 33) * C1 & M
        h2 = (rotl(h2, 31) + h1) & M; h2 = (h2 * 5 + 0x38495ab5) & M
    t = key[n*16:]
    if len(t) > 8: h2 ^= rotl((w(t[8:]) * C2) & M, 33) * C1 & M
    if t: h1 ^= rotl((w(t[:8]) * C1) & M, 31) * C2 & M
    h1 ^= len(key); h2 ^= len(key)
    h1 = (h1 + h2) & M; h2 = (h2 + h1) & M
    h1 = fmix(h1); h2 = fmix(h2)
    return (h1 + h2) & M
if __name__ == '__main__':
    for a in sys.argv[1:]: print('%016x %s' % (name64(a), a))
