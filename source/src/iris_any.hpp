// BC7 iris colouring and local texture cache format.
//
// What it does: reads ONE stock eye map out of a texture pool file of the game (read only), gives its iris another
// colour and writes the result as a pool file of our own with a key of our own. The stock file is never written.
//
// Supported eye texture format and mask geometry:
//  - the eye maps are 512x512 BC7 sRGB with 8 mips in ttdb_peds_*.ttpf: container RDS5, index ETPF 634, zlib chunks,
//    record (a, b, c >> 21, d) = (0x507fc1ff, 0x0220031b, 1154, 0x015000f5), chunk pages 2 / 4 / 16 / 64;
//  - the iris is centred (centre 255.5 at 512): pupil core r < 33, iris to the limbus r 106 (see PUPIL / LIMBUS below),
//    alpha = cornea (not opacity).
// The recolour works on the BC7 blocks themselves: only the colour ENDPOINTS of blocks inside the iris ring are
// rewritten (black stays black, the map's middle brightness becomes the chosen colour, white stays white), the
// index bits, partitions, p-bits and alpha are kept bit for bit. A block with any pixel in the pupil or outside the
// iris ring is not touched at mip 0 and 1 (byte-identical to the stock map).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace iris_any {
using Bytes = std::vector<uint8_t>;
using ReadAt = std::function<bool(uint64_t, void*, size_t)>;  // bytes of a file at an offset

// ------------------------------------------------------------------------------------------------ colour
inline float srgb_decode(int v)
{
    const float s = float(v) / 255.f;
    return s <= .04045f ? s / 12.92f : std::pow((s + .055f) / 1.055f, 2.4f);
}
inline int srgb_encode(float v)
{
    v = std::clamp(v, 0.f, 1.f);
    return int(std::lround(255.f * (v <= .0031308f ? 12.92f * v : 1.055f * std::pow(v, 1.f / 2.4f) - .055f)));
}
inline float ramp(float t)
{
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}
inline float luma(float r, float g, float b) { return .2126f * r + .7152f * g + .0722f * b; }

constexpr int SIDE = 512, MIPS = 8;
constexpr uint32_t RECIPE = 2;  // Bump for any incompatible change to the writer or mask.
// Mask bounds in mip-zero pixels. Keep the pupil, sclera and corneal alpha intact.
constexpr float CENTRE = 255.5f, PUPIL = 33.f, LIMBUS = 106.f, IN_RAMP = 8.f, OUT_RAMP = 8.f;
constexpr float ALPHA_MIN = .03f, ALPHA_RAMP = .10f;

// how much of the new colour a pixel of mip `level` takes by its place alone (0 in the pupil and outside the iris)
inline float inner_weight(float r) { return r > PUPIL ? ramp((r - PUPIL) / IN_RAMP) : 0.f; }
inline float outer_weight(float r) { return r < LIMBUS ? ramp((LIMBUS - r) / OUT_RAMP) : 0.f; }
inline float radius_of(int level, int x, int y)
{
    const float k = float(1 << level);
    return std::hypot((x + .5f) * k - .5f - CENTRE, (y + .5f) * k - .5f - CENTRE);
}
inline float pixel_weight(int level, int x, int y)
{
    const float r = radius_of(level, x, y);
    return inner_weight(r) * outer_weight(r);
}
// One weight for a 4x4 block. Outside edge: the smallest of its pixels at every mip (the white of the eye is never
// tinted). Pupil edge: the smallest at mip 0 and 1; from mip 2 the mean (the blocks are as large as the ring there;
// the tint keeps black black, so the pupil stays dark).
inline float block_weight(int level, int bx, int by)
{
    const int n = std::max(1, SIDE >> level);
    float in_min = 1, in_sum = 0, out_min = 1;
    int cnt = 0;
    for (int y = by * 4; y < by * 4 + 4; ++y)
        for (int x = bx * 4; x < bx * 4 + 4; ++x) {
            if (x >= n || y >= n)
                continue;
            const float r = radius_of(level, x, y);
            const float a = inner_weight(r), b = outer_weight(r);
            in_min = std::min(in_min, a);
            in_sum += a;
            out_min = std::min(out_min, b);
            ++cnt;
        }
    if (!cnt)
        return 0;
    return (level < 2 ? in_min : in_sum / float(cnt)) * out_min;
}

struct Tint {
    float r = 0, g = 0, b = 0;  // the chosen colour, linear
    float pivot = .08f;        // the brightness of the map that becomes exactly that colour (linear)
};
inline Tint tint_of(uint32_t rgb, float pivot)
{
    return {srgb_decode(rgb >> 16 & 255), srgb_decode(rgb >> 8 & 255), srgb_decode(rgb & 255), std::clamp(pivot, .005f, .9f)};
}
// one colour (sRGB bytes) -> the same brightness detail in the chosen colour, mixed in by w
inline void shade(const Tint& t, float w, int& r, int& g, int& b)
{
    if (!(w > 0))
        return;
    const float lr = srgb_decode(r), lg = srgb_decode(g), lb = srgb_decode(b);
    const float y = luma(lr, lg, lb);
    const float f = (y - t.pivot) / (y < t.pivot ? t.pivot : 1.f - t.pivot);
    const auto ch = [&](float c, float tc) {
        const float textured = tc + (f < 0 ? tc : 1.f - tc) * f;
        return srgb_encode(c + (textured - c) * std::min(w, 1.f));
    };
    r = ch(lr, t.r);
    g = ch(lg, t.g);
    b = ch(lb, t.b);
}

// ------------------------------------------------------------------------------------------------ BC7 blocks
struct Bc7Mode {
    int subsets, part_bits, rot_bits, sel_bits, cb, ab, unique_p, shared_p, ib, ib2;
};
constexpr Bc7Mode BC7[8] = {
    {3, 4, 0, 0, 4, 0, 1, 0, 3, 0}, {2, 6, 0, 0, 6, 0, 0, 1, 3, 0}, {3, 6, 0, 0, 5, 0, 0, 0, 2, 0}, {2, 6, 0, 0, 7, 0, 1, 0, 2, 0},
    {1, 0, 2, 1, 5, 6, 0, 0, 2, 3}, {1, 0, 2, 0, 7, 8, 0, 0, 2, 2}, {1, 0, 0, 0, 7, 7, 1, 0, 4, 0}, {2, 6, 0, 0, 5, 5, 1, 0, 2, 0}};
inline uint32_t bits_get(const uint8_t* b, int pos, int n)
{
    uint32_t v = 0;
    for (int i = 0; i < n; ++i)
        v |= uint32_t(b[(pos + i) >> 3] >> ((pos + i) & 7) & 1) << i;
    return v;
}
inline void bits_set(uint8_t* b, int pos, int n, uint32_t v)
{
    for (int i = 0; i < n; ++i) {
        const uint8_t m = uint8_t(1u << ((pos + i) & 7));
        if (v >> i & 1)
            b[(pos + i) >> 3] |= m;
        else
            b[(pos + i) >> 3] &= uint8_t(~m);
    }
}
inline int bc7_mode(const uint8_t* b)
{
    for (int m = 0; m < 8; ++m)
        if (b[0] >> m & 1)
            return m;
    return -1;  // reserved: decodes to nothing, never written by an encoder
}
// a stored endpoint value -> 8 bits (p: the p-bit below it, -1 none)
inline int bc7_expand(uint32_t v, int bits, int p)
{
    if (p >= 0) {
        v = v << 1 | uint32_t(p);
        ++bits;
    }
    v <<= 8 - bits;
    return int(v | v >> bits);
}
// the stored value whose 8-bit form is nearest to want (the p-bit stays as it is)
inline uint32_t bc7_nearest(int want, int bits, int p)
{
    uint32_t best = 0;
    int err = 1 << 20;
    for (uint32_t q = 0; q < (1u << bits); ++q) {
        const int e = std::abs(bc7_expand(q, bits, p) - want);
        if (e < err)
            err = e, best = q;
    }
    return best;
}
struct Bc7Ends {
    int mode = -1, n = 0, rot = 0;
    int c[6][4]{};   // endpoints as the pixels get them (after the rotation): r g b a, 8 bits
    int p[6]{};      // p-bit of each endpoint, -1 none
    int at = 0;      // first endpoint bit
};
inline bool bc7_ends(const uint8_t* b, Bc7Ends& e)
{
    e = {};
    e.mode = bc7_mode(b);
    if (e.mode < 0)
        return false;
    const Bc7Mode& m = BC7[e.mode];
    e.n = m.subsets * 2;
    int pos = e.mode + 1 + m.part_bits;
    e.rot = int(bits_get(b, pos, m.rot_bits));
    pos += m.rot_bits + m.sel_bits;
    e.at = pos;
    const int pb = pos + 3 * e.n * m.cb + e.n * m.ab;
    for (int i = 0; i < e.n; ++i)
        e.p[i] = m.unique_p ? int(bits_get(b, pb + i, 1)) : m.shared_p ? int(bits_get(b, pb + i / 2, 1)) : -1;
    for (int i = 0; i < e.n; ++i) {
        for (int k = 0; k < 3; ++k)
            e.c[i][k] = bc7_expand(bits_get(b, pos + (k * e.n + i) * m.cb, m.cb), m.cb, e.p[i]);
        e.c[i][3] = m.ab ? bc7_expand(bits_get(b, pos + 3 * e.n * m.cb + i * m.ab, m.ab), m.ab, e.p[i]) : 255;
        if (e.rot)
            std::swap(e.c[i][3], e.c[i][e.rot - 1]);
    }
    return true;
}
// Gives the block's colour endpoints the tint. The alpha the pixels get, every index, partition and p-bit stay.
// Returns 1 changed, 0 left alone, -1 not a BC7 block.
inline int tint_block(uint8_t* b, const Tint& t, float w)
{
    Bc7Ends e;
    if (!bc7_ends(b, e))
        return -1;
    if (!(w > 0))
        return 0;
    const Bc7Mode& m = BC7[e.mode];
    int amin = 255;
    for (int i = 0; i < e.n; ++i)
        amin = std::min(amin, e.c[i][3]);
    w *= ramp((float(amin) / 255.f - ALPHA_MIN) / ALPHA_RAMP);  // the cornea only
    if (!(w > 0))
        return 0;
    uint8_t before[16];
    memcpy(before, b, 16);
    for (int i = 0; i < e.n; ++i) {
        int c[4] = {e.c[i][0], e.c[i][1], e.c[i][2], e.c[i][3]};
        shade(t, w, c[0], c[1], c[2]);
        if (e.rot)
            std::swap(c[3], c[e.rot - 1]);  // back to the stored order: the colour channel that sits in the alpha field
        for (int k = 0; k < 3; ++k) {
            if (e.rot && k == e.rot - 1)
                continue;  // this stored channel is the pixels' alpha: kept
            bits_set(b, e.at + (k * e.n + i) * m.cb, m.cb, bc7_nearest(c[k], m.cb, e.p[i]));
        }
        if (e.rot)  // the stored alpha field carries a colour channel
            bits_set(b, e.at + 3 * e.n * m.cb + i * m.ab, m.ab, bc7_nearest(c[3], m.ab, e.p[i]));
    }
    return memcmp(before, b, 16) ? 1 : 0;
}
// Pixels of a block with ONE subset (modes 4, 5, 6): for the tests and the real-map check. false for the others.
inline bool bc7_decode_single(const uint8_t* b, uint8_t out[16][4])
{
    static const int W2[] = {0, 21, 43, 64}, W3[] = {0, 9, 18, 27, 37, 46, 55, 64},
                     W4[] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
    const int mode = bc7_mode(b);
    if (mode != 4 && mode != 5 && mode != 6)
        return false;
    const Bc7Mode& m = BC7[mode];
    int pos = mode + 1;
    const int rot = int(bits_get(b, pos, m.rot_bits));
    pos += m.rot_bits;
    const int sel = int(bits_get(b, pos, m.sel_bits));
    pos += m.sel_bits;
    int e[2][4], p[2] = {-1, -1};
    const int pb = pos + 6 * m.cb + 2 * m.ab;
    if (m.unique_p)
        p[0] = int(bits_get(b, pb, 1)), p[1] = int(bits_get(b, pb + 1, 1));
    for (int i = 0; i < 2; ++i) {
        for (int k = 0; k < 3; ++k)
            e[i][k] = bc7_expand(bits_get(b, pos + (k * 2 + i) * m.cb, m.cb), m.cb, p[i]);
        e[i][3] = bc7_expand(bits_get(b, pos + 6 * m.cb + i * m.ab, m.ab), m.ab, p[i]);
    }
    int ip = pb + (m.unique_p ? 2 : 0);
    int i1[16], i2[16];
    for (int k = 0; k < 16; ++k) {
        const int nb = m.ib - (k == 0 ? 1 : 0);  // the anchor's top bit is not stored
        i1[k] = int(bits_get(b, ip, nb));
        ip += nb;
    }
    for (int k = 0; k < 16; ++k) {
        if (!m.ib2) {
            i2[k] = i1[k];
            continue;
        }
        const int nb = m.ib2 - (k == 0 ? 1 : 0);
        i2[k] = int(bits_get(b, ip, nb));
        ip += nb;
    }
    const auto weights = [](int bits) { return bits == 2 ? W2 : bits == 3 ? W3 : W4; };
    int cbits = m.ib, abits = m.ib2 ? m.ib2 : m.ib;
    const int* ci = i1;
    const int* ai = i2;
    if (sel)
        std::swap(ci, ai), std::swap(cbits, abits);
    for (int k = 0; k < 16; ++k) {
        const int wc = weights(cbits)[ci[k]], wa = weights(abits)[ai[k]];
        int px[4];
        for (int c = 0; c < 3; ++c)
            px[c] = ((64 - wc) * e[0][c] + wc * e[1][c] + 32) >> 6;
        px[3] = ((64 - wa) * e[0][3] + wa * e[1][3] + 32) >> 6;
        if (rot)
            std::swap(px[3], px[rot - 1]);
        for (int c = 0; c < 4; ++c)
            out[k][c] = uint8_t(px[c]);
    }
    return true;
}

// ------------------------------------------------------------------------------------------------ the eye map's layout
// Xbox 2D BC layout adapted from SparkIV TtpfPool / RageLib (GPL-3.0, see NOTICE.md).
// A tile holds 16 by 16 blocks of 16 bytes each.
constexpr uint32_t REC_A = 0x507fc1ffu, REC_B = 0x0220031bu, REC_META = 1154u, REC_D = 0x015000f5u;
constexpr uint32_t PAGE = 4096, CHUNK_PAGES[4] = {2, 4, 16, 64};
constexpr uint32_t DATA_SIZE = 86 * PAGE;  // 352256: tail tile, then mip 3, 2, 1, 0
inline int mip_blocks(int level) { return std::max(1, (SIDE >> level) / 4); }
// byte offset of block (bx, by) of a mip in the map's data
inline uint32_t block_offset(int level, int bx, int by)
{
    static const uint32_t BASE[4] = {90112, 24576, 8192, 4096};
    static const int TX[4] = {8, 4, 0, 0}, TY[4] = {0, 8, 12, 8};  // mips 4..7 inside the tail tile
    uint32_t tile = 0, base = 0;
    int x = bx, y = by;
    if (level < 4) {
        const int pitch = mip_blocks(level) / 16;
        tile = uint32_t((by / 16) * pitch + bx / 16);
        base = BASE[level];
    } else {
        x += TX[level - 4];
        y += TY[level - 4];
    }
    uint32_t off = tile * 256;
    off |= uint32_t(y & 1) | uint32_t(y >> 1 & 1) << 1 | uint32_t(x & 1) << 2 | uint32_t(x >> 1 & 1) << 3 | uint32_t(y >> 2 & 1) << 4 |
           uint32_t(x >> 2 & 1) << 5 | uint32_t(y >> 3 & 1) << 6 | uint32_t(x >> 3 & 1) << 7;
    return base + off * 16;
}

struct Stats {
    int changed = 0, kept = 0, bad = 0;
    int modes[8]{};
    float pivot = 0;
};
// the middle brightness of the iris of this map: the median over the endpoints of the blocks wholly inside the ring
inline float map_pivot(const Bytes& data)
{
    std::vector<float> ys;
    const int n = mip_blocks(0);
    for (int by = 0; by < n; ++by)
        for (int bx = 0; bx < n; ++bx) {
            if (block_weight(0, bx, by) < .999f)
                continue;
            Bc7Ends e;
            if (!bc7_ends(data.data() + block_offset(0, bx, by), e))
                continue;
            for (int i = 0; i < e.n; ++i)
                ys.push_back(luma(srgb_decode(e.c[i][0]), srgb_decode(e.c[i][1]), srgb_decode(e.c[i][2])));
        }
    if (ys.size() < 16)
        return .08f;
    std::nth_element(ys.begin(), ys.begin() + ys.size() / 2, ys.end());
    return ys[ys.size() / 2];
}
// the whole map (all 8 mips), in place
inline bool recolour(Bytes& data, uint32_t rgb, Stats* st = nullptr)
{
    if (data.size() != DATA_SIZE)
        return false;
    Stats s;
    s.pivot = map_pivot(data);
    const Tint t = tint_of(rgb, s.pivot);
    for (int level = 0; level < MIPS; ++level) {
        const int n = mip_blocks(level);
        for (int by = 0; by < n; ++by)
            for (int bx = 0; bx < n; ++bx) {
                uint8_t* b = data.data() + block_offset(level, bx, by);
                const int mode = bc7_mode(b);
                if (mode >= 0 && level == 0)
                    ++s.modes[mode];
                const int r = tint_block(b, t, block_weight(level, bx, by));
                r > 0 ? ++s.changed : r == 0 ? ++s.kept : ++s.bad;
            }
    }
    if (st)
        *st = s;
    return true;
}

// ------------------------------------------------------------------------------------------------ zlib
inline uint32_t adler32(const uint8_t* p, size_t n)
{
    uint32_t a = 1, b = 0;
    while (n) {
        const size_t k = std::min<size_t>(n, 5552);
        for (size_t i = 0; i < k; ++i) {
            a += p[i];
            b += a;
        }
        a %= 65521;
        b %= 65521;
        p += k;
        n -= k;
    }
    return b << 16 | a;
}
// a zlib stream of stored (uncompressed) blocks
inline Bytes zlib_store(const uint8_t* p, size_t n)
{
    Bytes o = {0x78, 0x01};
    size_t at = 0;
    do {
        const size_t k = std::min<size_t>(n - at, 65535);
        o.push_back(at + k == n ? 1 : 0);
        o.push_back(uint8_t(k));
        o.push_back(uint8_t(k >> 8));
        o.push_back(uint8_t(~k));
        o.push_back(uint8_t(~k >> 8));
        o.insert(o.end(), p + at, p + at + k);
        at += k;
    } while (at < n);
    const uint32_t ad = adler32(p, n);
    for (int s = 24; s >= 0; s -= 8)
        o.push_back(uint8_t(ad >> s));
    return o;
}
// Fixed Huffman coding (RFC 1951) with a 32 KiB LZ77 window.
// Return an empty result when the caller should store the raw chunk.
inline Bytes zlib_fixed(const uint8_t* p, size_t n)
{
    Bytes o = {0x78, 0xDA};
    uint64_t bits = 0;
    int nb = 0;
    auto put_bits = [&](uint32_t v, int k) {  // LSB first
        bits |= uint64_t(v) << nb;
        nb += k;
        while (nb >= 8) {
            o.push_back(uint8_t(bits));
            bits >>= 8;
            nb -= 8;
        }
    };
    auto put_code = [&](uint32_t code, int k) {  // Huffman codes go MSB first
        uint32_t r = 0;
        for (int i = 0; i < k; ++i)
            r |= ((code >> i) & 1u) << (k - 1 - i);
        put_bits(r, k);
    };
    auto lit = [&](uint32_t v) {  // the fixed literal/length code of v (0..287)
        if (v < 144)
            put_code(0x30 + v, 8);
        else if (v < 256)
            put_code(0x190 + (v - 144), 9);
        else if (v < 280)
            put_code(v - 256, 7);
        else
            put_code(0xC0 + (v - 280), 8);
    };
    static const uint16_t LBASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t LEXT[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t DBASE[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const uint8_t DEXT[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    put_bits(1, 1);  // BFINAL
    put_bits(1, 2);  // BTYPE 01: fixed Huffman
    constexpr size_t WIN = 32768, HBITS = 15, CHAIN = 96;
    std::vector<int32_t> head(size_t(1) << HBITS, -1), prev(WIN, -1);
    auto hash3 = [&](size_t i) { return ((uint32_t(p[i]) << 10) ^ (uint32_t(p[i + 1]) << 5) ^ p[i + 2]) & ((1u << HBITS) - 1); };
    auto insert = [&](size_t i) {
        if (i + 2 >= n)
            return;
        const uint32_t h = hash3(i);
        prev[i % WIN] = head[h];
        head[h] = int32_t(i);
    };
    size_t i = 0;
    while (i < n) {
        size_t best = 0, dist = 0;
        if (i + 2 < n) {
            int32_t c = head[hash3(i)];
            const size_t maxlen = std::min<size_t>(258, n - i);
            for (size_t chain = 0; c >= 0 && chain < CHAIN && i - size_t(c) <= WIN; ++chain) {
                const size_t j = size_t(c);
                if (p[j + best] == p[i + best]) {
                    size_t l = 0;
                    while (l < maxlen && p[j + l] == p[i + l])
                        ++l;
                    if (l > best) {
                        best = l, dist = i - j;
                        if (l == maxlen)
                            break;
                    }
                }
                const int32_t nx = prev[j % WIN];
                if (nx >= c)
                    break;  // (an older slot overwritten: the chain ends)
                c = nx;
            }
        }
        if (best >= 3) {
            int lc = 28;
            while (LBASE[lc] > best)
                --lc;
            lit(257 + uint32_t(lc));
            put_bits(uint32_t(best - LBASE[lc]), LEXT[lc]);
            int dc = 29;
            while (DBASE[dc] > dist)
                --dc;
            put_code(uint32_t(dc), 5);
            put_bits(uint32_t(dist - DBASE[dc]), DEXT[dc]);
            for (size_t k = 0; k < best; ++k)
                insert(i + k);
            i += best;
        } else {
            lit(p[i]);
            insert(i);
            ++i;
        }
        if (o.size() >= n)
            return {};  // not smaller: the caller stores this chunk raw
    }
    lit(256);  // end of block
    if (nb)
        put_bits(0, 8 - nb);
    const uint32_t ad = adler32(p, n);
    for (int s = 24; s >= 0; s -= 8)
        o.push_back(uint8_t(ad >> s));
    if (o.size() >= n)
        return {};
    return o;
}
namespace inflate_detail {
struct In {
    const uint8_t* p;
    size_t n, pos = 0;
    uint32_t buf = 0;
    int cnt = 0;
    bool bad = false;
    uint32_t get(int need)
    {
        while (cnt < need) {
            if (pos >= n) {
                bad = true;
                return 0;
            }
            buf |= uint32_t(p[pos++]) << cnt;
            cnt += 8;
        }
        const uint32_t v = buf & ((1u << need) - 1);
        buf >>= need;
        cnt -= need;
        return v;
    }
};
struct Huff {
    uint16_t count[16]{}, symbol[288]{};
};
inline bool build(Huff& h, const uint8_t* len, int n)
{
    for (auto& c : h.count)
        c = 0;
    for (int i = 0; i < n; ++i)
        ++h.count[len[i]];
    int left = 1;
    for (int l = 1; l < 16; ++l) {
        left <<= 1;
        left -= h.count[l];
        if (left < 0)
            return false;
    }
    uint16_t offs[16];
    offs[1] = 0;
    for (int l = 1; l < 15; ++l)
        offs[l + 1] = uint16_t(offs[l] + h.count[l]);
    for (int i = 0; i < n; ++i)
        if (len[i])
            h.symbol[offs[len[i]]++] = uint16_t(i);
    return true;
}
inline int decode(In& s, const Huff& h)
{
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; ++l) {
        code |= int(s.get(1));
        if (s.bad)
            return -1;
        const int count = h.count[l];
        if (code - count < first)
            return h.symbol[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}
inline bool codes(In& s, Bytes& out, size_t limit, const Huff& lc, const Huff& dc)
{
    static const uint16_t LB[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint16_t LE[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t DB[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const uint16_t DE[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (;;) {
        int sym = decode(s, lc);
        if (sym < 0)
            return false;
        if (sym < 256) {
            if (out.size() >= limit)
                return false;
            out.push_back(uint8_t(sym));
        } else if (sym == 256) {
            return true;
        } else {
            sym -= 257;
            if (sym >= 29)
                return false;
            const size_t len = LB[sym] + s.get(LE[sym]);
            const int ds = decode(s, dc);
            if (ds < 0 || ds >= 30)
                return false;
            const size_t dist = DB[ds] + s.get(DE[ds]);
            if (s.bad || dist > out.size() || out.size() + len > limit)
                return false;
            for (size_t i = 0; i < len; ++i)
                out.push_back(out[out.size() - dist]);
        }
    }
}
}  // namespace inflate_detail
// a whole zlib stream -> exactly `size` bytes (anything else: false)
inline bool zlib_inflate(const uint8_t* p, size_t n, size_t size, Bytes& out)
{
    using namespace inflate_detail;
    out.clear();
    if (n < 6 || (p[0] & 15) != 8 || ((p[0] << 8) | p[1]) % 31 || (p[1] & 32))
        return false;
    out.reserve(size);
    In s{p + 2, n - 6};
    int last = 0;
    do {
        last = int(s.get(1));
        const int type = int(s.get(2));
        if (s.bad)
            return false;
        if (type == 0) {
            s.buf = 0;
            s.cnt = 0;
            if (s.pos + 4 > s.n)
                return false;
            const size_t len = s.p[s.pos] | s.p[s.pos + 1] << 8, nlen = s.p[s.pos + 2] | s.p[s.pos + 3] << 8;
            s.pos += 4;
            if ((len ^ nlen) != 0xffff || s.pos + len > s.n || out.size() + len > size)
                return false;
            out.insert(out.end(), s.p + s.pos, s.p + s.pos + len);
            s.pos += len;
        } else if (type == 1) {
            uint8_t l[288];
            for (int i = 0; i < 288; ++i)
                l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            uint8_t d[30];
            for (auto& x : d)
                x = 5;
            Huff lc, dc;
            build(lc, l, 288);
            build(dc, d, 30);
            if (!codes(s, out, size, lc, dc))
                return false;
        } else if (type == 2) {
            static const uint8_t ORDER[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            const int nl = int(s.get(5)) + 257, nd = int(s.get(5)) + 1, nc = int(s.get(4)) + 4;
            if (s.bad || nl > 286 || nd > 30)
                return false;
            uint8_t l[320]{};
            for (int i = 0; i < nc; ++i)
                l[ORDER[i]] = uint8_t(s.get(3));
            Huff cl;
            if (s.bad || !build(cl, l, 19))
                return false;
            int i = 0;
            uint8_t ll[320]{};
            while (i < nl + nd) {
                const int sym = decode(s, cl);
                if (sym < 0)
                    return false;
                if (sym < 16) {
                    ll[i++] = uint8_t(sym);
                    continue;
                }
                int rep = 0;
                uint8_t v = 0;
                if (sym == 16) {
                    if (!i)
                        return false;
                    v = ll[i - 1];
                    rep = 3 + int(s.get(2));
                } else if (sym == 17)
                    rep = 3 + int(s.get(3));
                else
                    rep = 11 + int(s.get(7));
                if (s.bad || i + rep > nl + nd)
                    return false;
                while (rep--)
                    ll[i++] = v;
            }
            if (!ll[256])
                return false;
            Huff lc, dc;
            if (!build(lc, ll, nl) || !build(dc, ll + nl, nd) || !codes(s, out, size, lc, dc))
                return false;
        } else
            return false;
    } while (!last);
    if (out.size() != size)
        return false;
    const uint8_t* t = p + n - 4;
    return (uint32_t(t[0]) << 24 | uint32_t(t[1]) << 16 | uint32_t(t[2]) << 8 | t[3]) == adler32(out.data(), out.size());
}

// ------------------------------------------------------------------------------------------------ pool files
template <class T>
inline T le(const uint8_t* p)
{
    T v{};
    memcpy(&v, p, sizeof v);
    return v;
}
template <class T>
inline void put(uint8_t* p, T v) { memcpy(p, &v, sizeof v); }

struct Row {
    uint64_t off = 0, start = 0;
    uint32_t codec = 0, pad = 0;
};
inline Row row_of(uint64_t u) { return {(u & 0x3ffffff) * 256, (u >> 30 & 0x3fffff) * 4096, uint32_t(u >> 26 & 15), uint32_t(u >> 52)}; }

// The eye map `key` out of a pool file: its 352256 bytes of BC7 blocks as the game lays them out. Read only.
// why: what did not fit (the caller logs it and leaves everything as it is).
inline bool load_eye(const ReadAt& rd, uint64_t key, Bytes& data, std::string& why)
{
    uint8_t h[16];
    if (!rd(0, h, 16) || memcmp(h, "RDS5", 4)) {
        why = "not a pool file";
        return false;
    }
    const uint32_t n = le<uint32_t>(h + 4);
    const uint64_t v = le<uint64_t>(h + 8);
    if (v >> 56 != 22 || n < 3 || n > 1000002) {
        why = "pool header";
        return false;
    }
    Bytes tab(size_t(n) * 8);
    if (!rd(16, tab.data(), tab.size())) {
        why = "pool table";
        return false;
    }
    const uint64_t ix = (16 + uint64_t(n) * 8 + 255) / 256 * 256;
    uint8_t eh[16];
    if (!rd(ix, eh, 16) || memcmp(eh, "ETPF", 4) || le<uint32_t>(eh + 4) != 634) {
        why = "pool index";
        return false;
    }
    const uint32_t count = le<uint32_t>(eh + 8);
    if (!count || count > 250000) {
        why = "pool index count";
        return false;
    }
    Bytes keys(size_t(count) * 8);
    if (!rd(ix + 16 + uint64_t(count) * 16, keys.data(), keys.size())) {
        why = "pool keys";
        return false;
    }
    uint32_t i = 0;
    for (; i < count; ++i)
        if (le<uint64_t>(keys.data() + size_t(i) * 8) == key)
            break;
    if (i == count) {
        why = "key not in this pool";
        return false;
    }
    uint8_t d[16];
    if (!rd(ix + 16 + uint64_t(i) * 16, d, 16)) {
        why = "pool record";
        return false;
    }
    const uint32_t a = le<uint32_t>(d), b = le<uint32_t>(d + 4), c = le<uint32_t>(d + 8), dd = le<uint32_t>(d + 12);
    if (a != REC_A || b != REC_B || c >> 21 != REC_META || dd != REC_D) {
        char t[96];
        snprintf(t, sizeof t, "not the eye map layout (%08x %08x %u %08x)", a, b, c >> 21, dd);
        why = t;
        return false;
    }
    const uint64_t base = uint64_t(c & 0x1fffff) * 4096;
    // the four chunks that start at base (the table is in rising order of start)
    size_t lo = 0, hi = n;
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        if (row_of(le<uint64_t>(tab.data() + mid * 8)).start < base)
            lo = mid + 1;
        else
            hi = mid;
    }
    if (lo + 4 >= n) {
        why = "chunk rows";
        return false;
    }
    data.clear();
    data.reserve(DATA_SIZE);
    for (int k = 0; k < 4; ++k) {
        const Row r = row_of(le<uint64_t>(tab.data() + (lo + k) * 8)), nx = row_of(le<uint64_t>(tab.data() + (lo + k + 1) * 8));
        const uint64_t want = uint64_t(CHUNK_PAGES[k]) * PAGE;
        uint64_t at = base;
        for (int q = 0; q < k; ++q)
            at += uint64_t(CHUNK_PAGES[q]) * PAGE;
        if (r.start != at || nx.start != at + want || nx.off <= r.off + r.pad || nx.off - r.off > (1u << 20)) {
            why = "chunk layout";
            return false;
        }
        Bytes part(size_t(nx.off - r.off - r.pad));
        if (!rd(r.off, part.data(), part.size())) {
            why = "chunk read";
            return false;
        }
        if (r.codec == 8) {
            Bytes raw;
            if (!zlib_inflate(part.data(), part.size(), size_t(want), raw)) {
                why = "chunk does not inflate";
                return false;
            }
            data.insert(data.end(), raw.begin(), raw.end());
        } else if (r.codec == 0 && part.size() == want) {
            data.insert(data.end(), part.begin(), part.end());
        } else {
            why = "chunk codec " + std::to_string(r.codec);
            return false;
        }
    }
    return data.size() == DATA_SIZE;
}
// Only the index of a pool file: does it hold key? (for finding the file)
inline bool pool_has(const ReadAt& rd, uint64_t key)
{
    uint8_t h[16], eh[16];
    if (!rd(0, h, 16) || memcmp(h, "RDS5", 4))
        return false;
    const uint32_t n = le<uint32_t>(h + 4);
    if (n < 3 || n > 1000002)
        return false;
    const uint64_t ix = (16 + uint64_t(n) * 8 + 255) / 256 * 256;
    if (!rd(ix, eh, 16) || memcmp(eh, "ETPF", 4))
        return false;
    const uint32_t count = le<uint32_t>(eh + 8);
    if (!count || count > 250000)
        return false;
    Bytes keys(size_t(count) * 8);
    if (!rd(ix + 16 + uint64_t(count) * 16, keys.data(), keys.size()))
        return false;
    for (uint32_t i = 0; i < count; ++i)
        if (le<uint64_t>(keys.data() + size_t(i) * 8) == key)
            return true;
    return false;
}
// Use compressed zlib chunks only when smaller than the original payload.
inline Bytes build_pool(const Bytes& data, uint64_t key)
{
    if (data.size() != DATA_SIZE)
        return {};
    Bytes buf(256 + PAGE);
    uint8_t* head = buf.data() + 256;
    memcpy(head, "ETPF", 4);
    put<uint32_t>(head + 4, 634);
    put<uint32_t>(head + 8, 1);
    put<uint32_t>(head + 12, 24);
    put<uint32_t>(head + 16, REC_A);
    put<uint32_t>(head + 20, REC_B);
    put<uint32_t>(head + 24, REC_META << 21 | 1);
    put<uint32_t>(head + 28, REC_D);
    put<uint64_t>(head + 32, key);
    uint64_t x = key ^ 0x6d6f646d65656972ULL;  // 32 bytes that go with the key (the lab used a digest of the name)
    for (int i = 0; i < 32; ++i) {
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        head[40 + i] = uint8_t(x >> 24);
    }
    uint32_t page = 1, at = 0;
    uint64_t pad = 0;
    uint64_t rows[6] = {1};
    for (int k = 0; k < 4; ++k) {
        const uint32_t len = CHUNK_PAGES[k] * PAGE;
        Bytes z = zlib_fixed(data.data() + at, len);
        const uint64_t codec = z.empty() ? 0 : 8;
        if (z.empty())
            z.assign(data.begin() + long(at), data.begin() + long(at + len));
        pad = (256 - z.size() % 256) % 256;
        rows[k + 1] = uint64_t(buf.size() / 256) | codec << 26 | uint64_t(page) << 30 | pad << 52;
        buf.insert(buf.end(), z.begin(), z.end());
        buf.insert(buf.end(), size_t(pad), 0);
        at += len;
        page += CHUNK_PAGES[k];
    }
    // Stock peds_0_3 rows 22269/22270 repeat both final codec and pad, even on the EOF row.
    // This matches the captured envelope. Whether the streamer consumes the sentinel codec is unknown.
    rows[5] = uint64_t(buf.size() / 256) | (rows[4] & (15ull << 26)) | uint64_t(page) << 30 | pad << 52;
    memcpy(buf.data(), "RDS5", 4);
    put<uint32_t>(buf.data() + 4, 6);
    put<uint64_t>(buf.data() + 8, uint64_t(22) << 56 | uint64_t(page) * PAGE);
    for (int k = 0; k < 6; ++k)
        put<uint64_t>(buf.data() + 16 + k * 8, rows[k]);
    return buf;
}
// "chunks z/z/z/z of 8192/16384/65536/262144 bytes" for the log (z = compressed size, "raw" = codec 0)
inline std::string chunks_note(const Bytes& pool)
{
    if (pool.size() < 16 + 6 * 8)
        return "chunks ?";
    std::string s = "chunks";
    for (int k = 1; k <= 4; ++k) {
        const Row r = row_of(le<uint64_t>(pool.data() + 16 + k * 8)), nx = row_of(le<uint64_t>(pool.data() + 16 + (k + 1) * 8));
        s += k == 1 ? " " : "/";
        s += r.codec == 0 ? std::string("raw") : std::to_string(nx.off - r.off - r.pad);
    }
    return s + " of 8192/16384/65536/262144 bytes";
}
inline uint32_t crc32(const uint8_t* p, size_t n)
{
    uint32_t crc = ~0u;
    for (size_t i = 0; i < n; ++i) {
        crc ^= p[i];
        for (int j = 0; j < 8; ++j)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc;
}
// a key of our own for (who, colour, try): low two bits 0 (shard 0), never 0
inline uint64_t make_key(uint32_t who, uint32_t rgb, uint32_t salt)
{
    uint64_t x = 0x9e3779b97f4a7c15ULL ^ (uint64_t(who) << 32 | rgb) ^ (uint64_t(salt) * 0xbf58476d1ce4e5b9ULL);
    x ^= x >> 30;
    x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 27;
    x *= 0x94d049bb133111ebULL;
    x ^= x >> 31;
    x &= ~3ULL;
    return x ? x : 0x4d4f444d45450000ULL;
}

// Catalogue dimensions for reading the equipped eye state. Never insert or replace an item.
constexpr size_t ITEM = 0x58, STATE = 0xB8;
constexpr uint32_t MAX_STATES = 8;
inline uint32_t joaat(const char* s)
{
    uint32_t h = 0;
    for (; *s; ++s) {
        h += uint8_t(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
// Give each character, source, variant and colour a stable cache identity.
inline uint32_t item_hash(uint32_t who, uint32_t source, uint32_t variant, uint32_t rgb)
{
    char b[64];
    snprintf(b, sizeof b, "modmee_iris_%08x_%08x_%08x_%06x", who, source, variant, rgb & 0xffffff);
    const uint32_t h = joaat(b);
    return h ? h : 0x1215a1u;
}

// ------------------------------------------------------------------------------------------------ saved colours
// modmee_iris.tsv: "<who hex8>\t<RRGGBB>" per line; a character without a line has the stock iris.
struct Saved {
    uint32_t who = 0, rgb = 0;
};
inline std::vector<Saved> saved_parse(const std::string& text)
{
    std::vector<Saved> out;
    size_t at = 0;
    while (at < text.size() && out.size() < 16) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.size() != 15 || line[8] != '\t' || line.find_first_not_of("0123456789abcdefABCDEF") != 8 ||
            line.find_first_not_of("0123456789abcdefABCDEF", 9) != std::string::npos)
            continue;
        Saved s;
        s.who = uint32_t(strtoul(line.substr(0, 8).c_str(), nullptr, 16));
        s.rgb = uint32_t(strtoul(line.substr(9).c_str(), nullptr, 16));
        bool dup = false;
        for (auto& o : out)
            if (o.who == s.who)
                o = s, dup = true;
        if (!dup && s.who)
            out.push_back(s);
    }
    return out;
}
inline std::string saved_text(const std::vector<Saved>& v)
{
    std::string s;
    for (const auto& e : v) {
        char b[32];
        snprintf(b, sizeof b, "%08x\t%06X\n", e.who, e.rgb & 0xffffff);
        s += b;
    }
    return s;
}
}  // namespace iris_any
