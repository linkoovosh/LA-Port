// Harness of tests/iris_any.py: builds source/src/iris_any.hpp as it is (no game, no Windows).
#include "iris_any.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
using namespace iris_any;

static int fails = 0;
#define CHECK(c, ...) \
    do { \
        if (!(c)) { \
            ++fails; \
            printf("FAIL %s:%d %s | ", __FILE__, __LINE__, #c); \
            printf(__VA_ARGS__); \
            printf("\n"); \
        } \
    } while (0)

static Bytes slurp(const char* p)
{
    std::ifstream f(p, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(f), {});
}
static void spit(const std::string& p, const Bytes& b)
{
    std::ofstream f(p, std::ios::binary);
    f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
}
static ReadAt mem(const Bytes& b)
{
    return [&b](uint64_t off, void* dst, size_t n) {
        if (off + n > b.size())
            return false;
        memcpy(dst, b.data() + off, n);
        return true;
    };
}

// ---- a synthetic eye: white of the eye with veins, a brown fibrous iris, a black pupil; alpha = cornea
struct Img {
    int n;
    Bytes px;  // rgba
};
static Img eye(int level)
{
    // the shape of the real story eye maps (12-15 radial profile): pupil core < 32, iris from 40, limbus blend 98-106
    Img im{SIDE >> level, {}};
    im.px.resize(size_t(im.n) * im.n * 4);
    for (int y = 0; y < im.n; ++y)
        for (int x = 0; x < im.n; ++x) {
            const float k = float(1 << level), sx = (x + .5f) * k - .5f, sy = (y + .5f) * k - .5f;
            const float r = std::hypot(sx - CENTRE, sy - CENTRE), ang = std::atan2(sy - CENTRE, sx - CENTRE);
            const float fib = .5f + .5f * std::sin(ang * 40 + r * .3f), ring = r > 92 ? .7f : 1.f;
            const float iris[3] = {(70 + 80 * fib) * ring, (40 + 50 * fib) * ring, (20 + 25 * fib) * ring};
            const float vein = std::max(0.f, std::sin(ang * 9 + r * .05f) - .9f) * 10;
            const float white[3] = {200 - 20 * vein, 195 - 120 * vein, 190 - 120 * vein};
            const float dark = 6 + 3 * std::sin(r);
            float c[3];
            for (int i = 0; i < 3; ++i) {
                const float a = std::clamp((r - 33) / 7, 0.f, 1.f), b = std::clamp((r - 99) / 7, 0.f, 1.f);
                c[i] = (dark + (iris[i] - dark) * a) * (1 - b) + white[i] * b;
            }
            const float a = r < 80 ? 245 - r * .4f : std::max(0.f, 213 - (r - 80) * 7.6f);
            uint8_t* p = &im.px[(size_t(y) * im.n + x) * 4];
            for (int i = 0; i < 3; ++i)
                p[i] = uint8_t(std::clamp(c[i], 0.f, 255.f));
            p[3] = uint8_t(std::clamp(a, 0.f, 255.f));
        }
    return im;
}
// test-only encoders (single subset): mode 6, mode 5 (with a rotation), mode 4
static void enc6(const uint8_t px[16][4], uint8_t* b)
{
    int lo[4] = {255, 255, 255, 255}, hi[4] = {0, 0, 0, 0};
    for (int k = 0; k < 16; ++k)
        for (int c = 0; c < 4; ++c)
            lo[c] = std::min<int>(lo[c], px[k][c]), hi[c] = std::max<int>(hi[c], px[k][c]);
    static const int W4[] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
    int idx[16];
    auto pick = [&](int* e0, int* e1) {
        for (int k = 0; k < 16; ++k) {
            int best = 0, err = 1 << 30;
            for (int i = 0; i < 16; ++i) {
                int e = 0;
                for (int c = 0; c < 4; ++c) {
                    const int v = ((64 - W4[i]) * e0[c] + W4[i] * e1[c] + 32) >> 6;
                    e += (v - px[k][c]) * (v - px[k][c]);
                }
                if (e < err)
                    err = e, best = i;
            }
            idx[k] = best;
        }
    };
    int p0 = lo[3] & 1, p1 = hi[3] & 1, q0[4], q1[4], e0[4], e1[4];
    for (int c = 0; c < 4; ++c) {
        q0[c] = int(bc7_nearest(lo[c], 7, p0));
        q1[c] = int(bc7_nearest(hi[c], 7, p1));
        e0[c] = bc7_expand(uint32_t(q0[c]), 7, p0);
        e1[c] = bc7_expand(uint32_t(q1[c]), 7, p1);
    }
    pick(e0, e1);
    if (idx[0] >= 8) {
        std::swap(p0, p1);
        for (int c = 0; c < 4; ++c)
            std::swap(q0[c], q1[c]), std::swap(e0[c], e1[c]);
        pick(e0, e1);
        if (idx[0] >= 8)
            idx[0] = 7;
    }
    memset(b, 0, 16);
    b[0] = 0x40;
    int pos = 7;
    for (int c = 0; c < 4; ++c) {
        bits_set(b, pos, 7, uint32_t(q0[c]));
        bits_set(b, pos + 7, 7, uint32_t(q1[c]));
        pos += 14;
    }
    bits_set(b, pos++, 1, uint32_t(p0));
    bits_set(b, pos++, 1, uint32_t(p1));
    for (int k = 0; k < 16; ++k) {
        const int nb = k ? 4 : 3;
        bits_set(b, pos, nb, uint32_t(idx[k]));
        pos += nb;
    }
}
// mode 5 with rotation `rot`: flat colour blocks are enough here (endpoints equal, every index 0)
static void enc5_flat(const uint8_t c[4], int rot, uint8_t* b)
{
    int v[4] = {c[0], c[1], c[2], c[3]};
    if (rot)
        std::swap(v[3], v[rot - 1]);
    memset(b, 0, 16);
    b[0] = 0x20;
    bits_set(b, 6, 2, uint32_t(rot));
    int pos = 8;
    for (int k = 0; k < 3; ++k) {
        bits_set(b, pos, 7, uint32_t(v[k] >> 1));
        bits_set(b, pos + 7, 7, uint32_t(v[k] >> 1));
        pos += 14;
    }
    bits_set(b, pos, 8, uint32_t(v[3]));
    bits_set(b, pos + 8, 8, uint32_t(v[3]));
}
static Bytes encode_eye(int rot_every = 0)
{
    Bytes data(DATA_SIZE);
    for (int level = 0; level < MIPS; ++level) {
        const Img im = eye(level);
        const int nb = mip_blocks(level);
        for (int by = 0; by < nb; ++by)
            for (int bx = 0; bx < nb; ++bx) {
                uint8_t px[16][4];
                for (int k = 0; k < 16; ++k) {
                    const int x = std::min(bx * 4 + k % 4, im.n - 1), y = std::min(by * 4 + k / 4, im.n - 1);
                    memcpy(px[k], &im.px[(size_t(y) * im.n + x) * 4], 4);
                }
                uint8_t* b = data.data() + block_offset(level, bx, by);
                if (rot_every && (bx + by * 3) % rot_every == 0)
                    enc5_flat(px[5], 1 + (bx + by) % 3, b);
                else
                    enc6(px, b);
            }
    }
    return data;
}
static Img decode_level(const Bytes& data, int level)
{
    Img im{std::max(4, SIDE >> level), {}};
    im.px.assign(size_t(im.n) * im.n * 4, 0);
    const int nb = mip_blocks(level);
    for (int by = 0; by < nb; ++by)
        for (int bx = 0; bx < nb; ++bx) {
            uint8_t px[16][4];
            if (!bc7_decode_single(data.data() + block_offset(level, bx, by), px)) {
                ++fails;
                printf("FAIL decode level %d block %d,%d\n", level, bx, by);
                continue;
            }
            for (int k = 0; k < 16; ++k)
                memcpy(&im.px[(size_t(by * 4 + k / 4) * im.n + bx * 4 + k % 4) * 4], px[k], 4);
        }
    return im;
}
static float hue(float r, float g, float b)
{
    const float mx = std::max({r, g, b}), d = mx - std::min({r, g, b});
    if (d <= 0)
        return -1;
    float h = mx == r ? (g - b) / d : mx == g ? 2 + (b - r) / d : 4 + (r - g) / d;
    h *= 60;
    return h < 0 ? h + 360 : h;
}

static void synthetic(const std::string& dir)
{
    // layout: every block of every mip has its own 16 bytes
    {
        std::vector<uint8_t> seen(DATA_SIZE / 16);
        size_t n = 0;
        Bytes dump;
        for (int level = 0; level < MIPS; ++level)
            for (int by = 0; by < mip_blocks(level); ++by)
                for (int bx = 0; bx < mip_blocks(level); ++bx) {
                    const uint32_t o = block_offset(level, bx, by);
                    CHECK(o % 16 == 0 && o + 16 <= DATA_SIZE, "level %d %d,%d -> %u", level, bx, by, o);
                    if (o + 16 <= DATA_SIZE) {
                        CHECK(!seen[o / 16], "offset %u twice", o);
                        seen[o / 16] = 1;
                    }
                    ++n;
                    for (int s = 0; s < 32; s += 8)
                        dump.push_back(uint8_t(o >> s));
                }
        CHECK(n == 128 * 128 + 64 * 64 + 32 * 32 + 16 * 16 + 64 + 16 + 4 + 1, "%zu blocks", n);
        spit(dir + "/offsets.bin", dump);
        printf("OK layout %zu blocks\n", n);
    }
    // weights: nothing in the pupil or outside the ring
    for (int level = 0; level < MIPS; ++level)
        for (int y = 0; y < (SIDE >> level); ++y)
            for (int x = 0; x < (SIDE >> level); ++x) {
                const float r = radius_of(level, x, y), w = pixel_weight(level, x, y);
                CHECK((r > PUPIL && r < LIMBUS) || w == 0, "weight %f at r %f", w, r);
                CHECK(w >= 0 && w <= 1, "weight range");
            }
    const Bytes stock = encode_eye();
    spit(dir + "/stock.bin", stock);
    const uint32_t colours[] = {0x2060E0, 0x18C040, 0xE02020, 0x9030D0, 0x000000, 0xFFFFFF, 0x808080, 0x13A7D5, 0xFFD000};
    for (uint32_t rgb : colours) {
        Bytes data = stock;
        Stats st;
        CHECK(recolour(data, rgb, &st), "recolour");
        CHECK(st.bad == 0 && st.changed > 1500, "%06x: changed %d bad %d", rgb, st.changed, st.bad);
        long protected_px = 0, iris_px = 0, moved = 0;
        for (int level = 0; level < MIPS; ++level) {
            const Img a = decode_level(stock, level), b = decode_level(data, level);
            const int n = SIDE >> level;
            double sum[3] = {0, 0, 0};
            long full = 0;
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const uint8_t* p = &a.px[(size_t(y) * a.n + x) * 4];
                    const uint8_t* q = &b.px[(size_t(y) * b.n + x) * 4];
                    const float r = radius_of(level, x, y);
                    CHECK(p[3] == q[3], "%06x: alpha changed at mip %d %d,%d", rgb, level, x, y);
                    if (r >= LIMBUS) {  // the white of the eye: every mip
                        ++protected_px;
                        CHECK(!memcmp(p, q, 4), "%06x: sclera pixel changed at mip %d %d,%d (r %.1f)", rgb, level, x, y, r);
                    } else if (r <= PUPIL) {
                        ++protected_px;
                        if (level < 2)  // byte-identical at mip 0 and 1
                            CHECK(!memcmp(p, q, 4), "%06x: pupil pixel changed at mip %d %d,%d", rgb, level, x, y);
                        else if (std::max({p[0], p[1], p[2]}) <= 40)  // from mip 2: what was dark stays dark
                            CHECK(q[0] <= 48 && q[1] <= 48 && q[2] <= 48, "%06x: pupil not dark at mip %d %d,%d: %d %d %d", rgb, level, x, y, q[0], q[1], q[2]);
                    } else if (level == 0 && r > PUPIL + IN_RAMP + 6 && r < LIMBUS - OUT_RAMP - 12) {
                        ++iris_px;
                        ++full;
                        for (int c = 0; c < 3; ++c)
                            sum[c] += q[c];
                        if (memcmp(p, q, 3))
                            ++moved;
                    }
                }
            if (level == 0) {
                const float mr = float(sum[0] / full), mg = float(sum[1] / full), mb = float(sum[2] / full);
                const float want = hue(float(rgb >> 16 & 255), float(rgb >> 8 & 255), float(rgb & 255)), got = hue(mr, mg, mb);
                if (want >= 0) {
                    const float d = std::fabs(std::fmod(got - want + 540.f, 360.f) - 180.f);
                    CHECK(got >= 0 && d < 12, "%06x: iris hue %.1f, wanted %.1f (mean %.0f %.0f %.0f)", rgb, got, want, mr, mg, mb);
                } else {
                    CHECK(std::max({mr, mg, mb}) - std::min({mr, mg, mb}) < 10, "%06x: grey iris has a tint %.0f %.0f %.0f", rgb, mr, mg, mb);
                }
                if (rgb == 0x000000)
                    CHECK(mr < 60, "black iris too bright %.0f", mr);
                if (rgb == 0xFFFFFF)
                    CHECK(mr > 200, "white iris too dark %.0f", mr);
                CHECK(moved * 10 > iris_px * 9, "%06x: only %ld of %ld iris pixels moved", rgb, moved, iris_px);
            }
        }
        // blocks wholly outside the ring: the very bytes
        long same = 0;
        for (int level = 0; level < MIPS; ++level)
            for (int by = 0; by < mip_blocks(level); ++by)
                for (int bx = 0; bx < mip_blocks(level); ++bx)
                    if (block_weight(level, bx, by) == 0) {
                        const uint32_t o = block_offset(level, bx, by);
                        CHECK(!memcmp(&stock[o], &data[o], 16), "%06x: block outside the ring changed (mip %d %d,%d)", rgb, level, bx, by);
                        ++same;
                    }
        printf("OK colour %06x: %d blocks changed, %ld blocks byte-identical, %ld protected pixels, pivot %.4f\n", rgb, st.changed, same, protected_px, st.pivot);
    }
    // the tint colour itself lands at the middle brightness; brightness order is kept
    {
        const Tint t = tint_of(0x2060E0, .08f);
        int r = srgb_encode(.08f), g = r, b = r;
        shade(t, 1, r, g, b);
        CHECK(std::abs(r - 0x20) <= 1 && std::abs(g - 0x60) <= 1 && std::abs(b - 0xE0) <= 1, "pivot -> %d %d %d", r, g, b);
        int last = -1;
        for (int v = 0; v < 256; v += 5) {
            int x = v, y = v, z = v;
            shade(t, 1, x, y, z);
            const int l = x * 2 + y * 7 + z;
            CHECK(l >= last, "brightness order at %d", v);
            last = l;
        }
        int k = 0, k2 = 0, k3 = 0;
        shade(t, 1, k, k2, k3);
        CHECK(k == 0 && k2 == 0 && k3 == 0, "black -> %d %d %d", k, k2, k3);
        k = k2 = k3 = 255;
        shade(t, 1, k, k2, k3);
        CHECK(k == 255 && k2 == 255 && k3 == 255, "white -> %d %d %d", k, k2, k3);
        k = 10, k2 = 200, k3 = 30;
        shade(t, 0, k, k2, k3);
        CHECK(k == 10 && k2 == 200 && k3 == 30, "weight 0 changes");
        printf("OK shade\n");
    }
    // rotated mode 5 blocks: the pixels' alpha stays, the colour moves
    {
        const Bytes rot = encode_eye(5);
        Bytes data = rot;
        Stats st;
        CHECK(recolour(data, 0x18C040, &st) && st.bad == 0 && st.modes[5] > 1000, "mode 5: %d", st.modes[5]);
        const Img a = decode_level(rot, 0), b = decode_level(data, 0);
        long changed = 0;
        for (size_t i = 0; i < a.px.size(); i += 4) {
            CHECK(a.px[i + 3] == b.px[i + 3], "rotated: alpha changed at %zu", i / 4);
            const int x = int(i / 4 % 512), y = int(i / 4 / 512);
            const float r = radius_of(0, x, y);
            if (r <= PUPIL || r >= LIMBUS)
                CHECK(!memcmp(&a.px[i], &b.px[i], 4), "rotated: protected pixel changed %d,%d", x, y);
            else if (r > 62 && r < 80) {
                if (memcmp(&a.px[i], &b.px[i], 3))
                    ++changed;
                CHECK(b.px[i + 1] >= b.px[i] && b.px[i + 1] >= b.px[i + 2], "rotated: not green at %d,%d: %d %d %d", x, y, b.px[i], b.px[i + 1], b.px[i + 2]);
            }
        }
        CHECK(changed > 5000, "rotated: %ld changed", changed);
        printf("OK rotation (%d mode-5 blocks)\n", st.modes[5]);
    }
    // every mode: only endpoint colour bits move; mode bits, partition, rotation, p-bits and index bits stay
    {
        uint32_t seed = 12345;
        auto rnd = [&] { return seed = seed * 1664525u + 1013904223u, seed >> 8; };
        int per_mode[8]{};
        const Tint t = tint_of(0xC03090, .08f);
        for (int it = 0; it < 40000; ++it) {
            uint8_t b[16], o[16];
            for (auto& x : b)
                x = uint8_t(rnd());
            const int mode = int(rnd() % 8);
            b[0] = uint8_t((b[0] & ~((2u << mode) - 1)) | (1u << mode));
            memcpy(o, b, 16);
            Bc7Ends e0, e1;
            CHECK(bc7_ends(b, e0) && e0.mode == mode, "mode");
            const int r = tint_block(b, t, 1);
            CHECK(r >= 0, "tint");
            CHECK(bc7_ends(b, e1), "ends after");
            const Bc7Mode& m = BC7[mode];
            const int first = e0.at, colour_end = first + 3 * e0.n * m.cb, alpha_end = colour_end + e0.n * m.ab;
            for (int bit = 0; bit < 128; ++bit) {
                const bool same = bits_get(o, bit, 1) == bits_get(b, bit, 1);
                const bool may = bit >= first && bit < (e0.rot ? alpha_end : colour_end);
                CHECK(same || may, "mode %d: bit %d changed outside the endpoints", mode, bit);
            }
            for (int i = 0; i < e0.n; ++i)
                CHECK(e0.c[i][3] == e1.c[i][3], "mode %d: endpoint alpha %d -> %d (rot %d)", mode, e0.c[i][3], e1.c[i][3], e0.rot);
            ++per_mode[mode];
        }
        uint8_t zero[16]{};
        CHECK(tint_block(zero, t, 1) == -1, "reserved block");
        printf("OK modes %d %d %d %d %d %d %d %d\n", per_mode[0], per_mode[1], per_mode[2], per_mode[3], per_mode[4], per_mode[5], per_mode[6], per_mode[7]);
    }
    // zlib + pool file round trip
    {
        Bytes data = stock;
        recolour(data, 0x2060E0);
        const Bytes z = zlib_store(data.data(), 70000);
        Bytes back;
        CHECK(zlib_inflate(z.data(), z.size(), 70000, back) && !memcmp(back.data(), data.data(), 70000), "stored round trip");
        CHECK(!zlib_inflate(z.data(), z.size(), 69999, back), "size guard");
        Bytes z2 = z;
        z2[z2.size() / 2] ^= 1;
        CHECK(!zlib_inflate(z2.data(), z2.size(), 70000, back), "checksum guard");
        const uint64_t key = make_key(0xd058819f, 0x2060E0, 0);
        CHECK(key && !(key & 3) && key != make_key(0xd058819f, 0x2060E0, 1) && key != make_key(0x072b3ff4, 0x2060E0, 0), "keys");
        const Bytes pool = build_pool(data, key);
        CHECK(pool.size() % 256 == 0 && pool.size() < DATA_SIZE, "pool size %zu (round 4: compressed chunks)", pool.size());
        // round 4 (GUESS G-Z): every chunk a real zlib stream smaller than the chunk (78 DA, as the game's), or raw (codec 0)
        for (int k = 1; k <= 4; ++k) {
            const Row r = row_of(le<uint64_t>(pool.data() + 16 + k * 8)), nx = row_of(le<uint64_t>(pool.data() + 16 + (k + 1) * 8));
            const uint64_t len = nx.start - r.start, zl = nx.off - r.off - r.pad;
            CHECK(r.codec == 8 && zl < len && pool[r.off] == 0x78 && pool[r.off + 1] == 0xDA, "chunk %d: codec %u, %llu of %llu bytes", k, r.codec,
                  (unsigned long long)zl, (unsigned long long)len);
        }
        {
            // fixed-Huffman stream: round trip on every chunk of the map, on runs, on short tails; incompressible -> empty
            size_t at = 0;
            for (int k = 0; k < 4; ++k) {
                const size_t len = size_t(CHUNK_PAGES[k]) * PAGE;
                const Bytes zf = zlib_fixed(data.data() + at, len);
                Bytes back2;
                CHECK(!zf.empty() && zf.size() < len && zlib_inflate(zf.data(), zf.size(), len, back2) && !memcmp(back2.data(), data.data() + at, len),
                      "fixed round trip chunk %d (%zu -> %zu)", k, len, zf.size());
                at += len;
            }
            Bytes noise(32768);
            uint32_t x = 12345;
            for (auto& b : noise)
                x = x * 1103515245u + 12345u, b = uint8_t(x >> 16);
            // runs: noise, the same noise again (matches at the window's far end, 32768), a constant run (distance 1, 258
            // long), a shifted copy (distance 5000) and a short tail
            Bytes runs = noise;
            runs.insert(runs.end(), noise.begin(), noise.end());
            runs.insert(runs.end(), 3000, uint8_t(0xAB));
            runs.insert(runs.end(), runs.end() - 5000, runs.end() - 5000 + 4000);
            runs.insert(runs.end(), noise.begin(), noise.begin() + 2);
            const Bytes zr = zlib_fixed(runs.data(), runs.size());
            Bytes back3;
            CHECK(!zr.empty() && zr.size() < runs.size() * 3 / 5 && zlib_inflate(zr.data(), zr.size(), runs.size(), back3) && back3 == runs,
                  "fixed round trip, runs (%zu -> %zu)", runs.size(), zr.size());
            noise.resize(8192);
            CHECK(zlib_fixed(noise.data(), noise.size()).empty(), "noise does not get smaller: empty (stored raw)");
            Bytes noisy = data;  // a map whose first chunk does not compress: that chunk raw (codec 0), still read back
            memcpy(noisy.data(), noise.data(), noise.size());
            const Bytes pn = build_pool(noisy, key);
            Bytes gn;
            std::string wn;
            CHECK(row_of(le<uint64_t>(pn.data() + 16 + 8)).codec == 0 && row_of(le<uint64_t>(pn.data() + 16 + 16)).codec == 8 && load_eye(mem(pn), key, gn, wn) &&
                      gn == noisy,
                  "a raw chunk (codec 0) reads back: %s", wn.c_str());
            CHECK(chunks_note(pool).find("of 8192/16384/65536/262144 bytes") != std::string::npos && chunks_note(pn).rfind("chunks raw/", 0) == 0,
                  "chunks note: %s | %s", chunks_note(pool).c_str(), chunks_note(pn).c_str());
            spit(dir + "/noisy_pool.bin", pn);
        }
        Bytes got;
        std::string why;
        CHECK(pool_has(mem(pool), key) && !pool_has(mem(pool), key + 4), "pool_has");
        CHECK(load_eye(mem(pool), key, got, why) && got == data, "pool round trip: %s", why.c_str());
        CHECK(!load_eye(mem(pool), key + 4, got, why), "other key");
        Bytes bad = pool;
        bad[256 + 16] ^= 1;  // another record layout: refused
        CHECK(!load_eye(mem(bad), key, got, why) && why.find("eye map layout") != std::string::npos, "layout guard: %s", why.c_str());
        Bytes cut(pool.begin(), pool.begin() + long(pool.size() / 2));
        CHECK(!load_eye(mem(cut), key, got, why), "short file");
        spit(dir + "/pool.bin", pool);
        spit(dir + "/data.bin", data);
        printf("KEY %016llx\n", (unsigned long long)key);
        printf("OK pool %zu bytes crc %08x\n", pool.size(), crc32(pool.data(), pool.size()));
    }
    // saved colours
    {
        auto v = saved_parse("d058819f\t2060E0\n072b3ff4\tffd000\r\nbroken\n072b3ff4\t000001\n\nzz58819f\t2060E0\nd058819f\t2060E\n");
        CHECK(v.size() == 2 && v[0].who == 0xd058819f && v[0].rgb == 0x2060E0 && v[1].who == 0x072b3ff4 && v[1].rgb == 1, "saved_parse %zu", v.size());
        CHECK(saved_text(v) == "d058819f\t2060E0\n072b3ff4\t000001\n", "saved_text");
        CHECK(saved_parse(saved_text(v)).size() == 2, "saved round trip");
        printf("OK saved\n");
    }
}

int main(int argc, char** argv)
{
    const std::string cmd = argc > 1 ? argv[1] : "";
    if (cmd == "synthetic" && argc == 3) {
        synthetic(argv[2]);
    } else if (cmd == "readpool" && argc == 5) {  // a pool written by someone else (python zlib level 9)
        const Bytes pool = slurp(argv[2]), want = slurp(argv[4]);
        Bytes got;
        std::string why;
        CHECK(load_eye(mem(pool), strtoull(argv[3], nullptr, 16), got, why) && got == want, "readpool: %s", why.c_str());
        printf("OK readpool\n");
    } else {
        printf("usage: iris_any synthetic <dir> | readpool <pool> <keyhex> <data>\n");
        return 2;
    }
    if (fails)
        printf("%d FAILED\n", fails);
    return fails ? 1 : 0;
}
