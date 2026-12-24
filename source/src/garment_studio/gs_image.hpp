// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: PNG, JPEG, TGA, BMP and DDS decoding for garment textures, a small picture for colour
// sampling (as Vice City Studio's garment_source.rs Picture: only the colours are wanted), and a PNG writer
// for previews. Any other format is reported as unsupported; the caller then uses the material colour and
// says so.
#pragma once
#include "gs_inflate.hpp"

namespace mgs::image {

constexpr uint32_t MAX_SIDE = 16384;
constexpr uint64_t MAX_PIXELS = 8192ull * 8192ull;
constexpr uint64_t MAX_RAW = 420ull << 20;  // the unpacked rows of a PNG (8192 x 8192 in 16 bit colour)

struct Rgba {
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> px;  // RGBA8, rows top to bottom
};

// ---------------------------------------------------------------- PNG
inline uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

inline Rgba png(const uint8_t* p, size_t n)
{
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    if (n < 8 || memcmp(p, sig, 8))
        fail("a texture is not a PNG");
    uint32_t w = 0, h = 0;
    int depth = 0, type = -1, interlace = 0;
    std::vector<uint8_t> idat, plte, trns;
    size_t at = 8;
    bool end = false, head = false;
    while (!end) {
        if (n - at < 12)
            fail("a PNG texture ends early");
        const uint32_t len = be32(p + at);
        if (len > n - at - 12)
            fail("a PNG texture has a damaged chunk");
        const uint8_t* t = p + at + 4;
        const uint8_t* d = t + 4;
        if (crc32(t, size_t(len) + 4) != be32(d + len))
            fail("a PNG texture is damaged (checksum)");
        if (!memcmp(t, "IHDR", 4)) {
            if (len != 13)
                fail("a PNG texture has a bad header");
            w = be32(d), h = be32(d + 4), depth = d[8], type = d[9], interlace = d[12];
            if (d[10] || d[11] || interlace > 1)
                fail("a PNG texture uses an unknown method");
            head = true;
        } else if (!memcmp(t, "PLTE", 4))
            plte.assign(d, d + len);
        else if (!memcmp(t, "tRNS", 4))
            trns.assign(d, d + len);
        else if (!memcmp(t, "IDAT", 4)) {
            if (idat.size() + len > (256u << 20))
                fail("a PNG texture is too large");
            idat.insert(idat.end(), d, d + len);
        } else if (!memcmp(t, "IEND", 4))
            end = true;
        at += size_t(len) + 12;
    }
    if (!head || !w || !h || w > MAX_SIDE || h > MAX_SIDE || uint64_t(w) * h > MAX_PIXELS)
        fail("a PNG texture is too large or empty (at most 8192 x 8192)");
    int channels = 0;
    switch (type) {
    case 0: channels = 1; break;
    case 2: channels = 3; break;
    case 3: channels = 1; break;
    case 4: channels = 2; break;
    case 6: channels = 4; break;
    default: fail("a PNG texture has an unknown colour type");
    }
    const bool ok_depth = type == 0 ? (depth == 1 || depth == 2 || depth == 4 || depth == 8 || depth == 16)
                        : type == 3 ? (depth == 1 || depth == 2 || depth == 4 || depth == 8)
                                    : (depth == 8 || depth == 16);
    if (!ok_depth || (type == 3 && plte.size() < 3))
        fail("a PNG texture has an unsupported bit depth or palette");
    const int bits_px = channels * depth;
    const size_t bpp = std::max<size_t>(1, size_t(bits_px) / 8);
    auto row_bytes = [&](uint32_t pw) { return (uint64_t(pw) * bits_px + 7) / 8; };
    // the size of all scanlines with their filter bytes (both layouts)
    uint64_t raw_size = 0;
    static const int ax[7] = {0, 4, 0, 2, 0, 1, 0}, ay[7] = {0, 0, 4, 0, 2, 0, 1}, sx[7] = {8, 8, 4, 4, 2, 2, 1}, sy[7] = {8, 8, 8, 4, 4, 2, 2};
    if (!interlace)
        raw_size = (row_bytes(w) + 1) * h;
    else
        for (int pass = 0; pass < 7; ++pass) {
            const uint32_t pw = w > uint32_t(ax[pass]) ? (w - ax[pass] + sx[pass] - 1) / sx[pass] : 0;
            const uint32_t ph = h > uint32_t(ay[pass]) ? (h - ay[pass] + sy[pass] - 1) / sy[pass] : 0;
            if (pw && ph)
                raw_size += (row_bytes(pw) + 1) * ph;
        }
    if (raw_size > MAX_RAW)
        fail("a PNG texture is too large (at most 8192 x 8192)");
    auto raw = inflate::zlib(idat.data(), idat.size(), size_t(raw_size));
    if (raw.size() != raw_size)
        fail("a PNG texture has the wrong amount of image data");
    Rgba out;
    out.w = w, out.h = h;
    out.px.assign(size_t(w) * h * 4, 255);
    auto sample = [&](const uint8_t* row, uint32_t x, int c) -> uint32_t {  // one channel, scaled to 8 bits
        if (depth == 8)
            return row[size_t(x) * channels + c];
        if (depth == 16)
            return row[(size_t(x) * channels + c) * 2];
        // (not "byte": a Windows typedef)
        const uint32_t per = 8 / depth, packed = row[x / per], shift = (per - 1 - x % per) * depth;
        const uint32_t v = (packed >> shift) & ((1u << depth) - 1);
        return type == 3 ? v : v * 255 / ((1u << depth) - 1);
    };
    auto put_px = [&](uint32_t x, uint32_t y, const uint8_t* row, uint32_t rx) {
        uint8_t* o = &out.px[(size_t(y) * w + x) * 4];
        switch (type) {
        case 0: {
            const uint8_t g = uint8_t(sample(row, rx, 0));
            o[0] = o[1] = o[2] = g;
            break;
        }
        case 2: o[0] = uint8_t(sample(row, rx, 0)), o[1] = uint8_t(sample(row, rx, 1)), o[2] = uint8_t(sample(row, rx, 2)); break;
        case 3: {
            const uint32_t i = sample(row, rx, 0);
            if (size_t(i) * 3 + 2 < plte.size())
                o[0] = plte[i * 3], o[1] = plte[i * 3 + 1], o[2] = plte[i * 3 + 2];
            o[3] = i < trns.size() ? trns[i] : 255;
            break;
        }
        case 4: o[0] = o[1] = o[2] = uint8_t(sample(row, rx, 0)), o[3] = uint8_t(sample(row, rx, 1)); break;
        case 6:
            o[0] = uint8_t(sample(row, rx, 0)), o[1] = uint8_t(sample(row, rx, 1)), o[2] = uint8_t(sample(row, rx, 2));
            o[3] = uint8_t(sample(row, rx, 3));
            break;
        }
    };
    // unfilter one sub-image in place and write its pixels
    auto image = [&](size_t& pos, uint32_t pw, uint32_t ph, int pass) {
        const size_t rb = size_t(row_bytes(pw));
        std::vector<uint8_t> prev(rb, 0);
        for (uint32_t y = 0; y < ph; ++y) {
            const uint8_t f = raw[pos];
            uint8_t* row = &raw[pos + 1];
            for (size_t i = 0; i < rb; ++i) {
                const int a = i >= bpp ? row[i - bpp] : 0, b = prev[i], c = i >= bpp ? prev[i - bpp] : 0;
                int v = row[i];
                switch (f) {
                case 0: break;
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) / 2; break;
                case 4: {
                    const int pp = a + b - c, pa = std::abs(pp - a), pb = std::abs(pp - b), pc = std::abs(pp - c);
                    v += pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
                    break;
                }
                default: fail("a PNG texture has a bad row filter");
                }
                row[i] = uint8_t(v);
            }
            for (uint32_t x = 0; x < pw; ++x) {
                const uint32_t X = pass < 0 ? x : uint32_t(ax[pass]) + x * sx[pass];
                const uint32_t Y = pass < 0 ? y : uint32_t(ay[pass]) + y * sy[pass];
                put_px(X, Y, row, x);
            }
            memcpy(prev.data(), row, rb);
            pos += rb + 1;
        }
    };
    size_t pos = 0;
    if (!interlace)
        image(pos, w, h, -1);
    else
        for (int pass = 0; pass < 7; ++pass) {
            const uint32_t pw = w > uint32_t(ax[pass]) ? (w - ax[pass] + sx[pass] - 1) / sx[pass] : 0;
            const uint32_t ph = h > uint32_t(ay[pass]) ? (h - ay[pass] + sy[pass] - 1) / sy[pass] : 0;
            if (pw && ph)
                image(pos, pw, ph, pass);
        }
    return out;
}

// RGBA8 -> PNG (stored deflate: these are small previews)
inline std::vector<uint8_t> png_write(uint32_t w, uint32_t h, const uint8_t* rgba)
{
    std::vector<uint8_t> raw;
    raw.reserve((size_t(w) * 4 + 1) * h);
    for (uint32_t y = 0; y < h; ++y) {
        raw.push_back(0);
        raw.insert(raw.end(), rgba + size_t(y) * w * 4, rgba + size_t(y + 1) * w * 4);
    }
    std::vector<uint8_t> out{0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    auto chunk = [&](const char* type, const std::vector<uint8_t>& d) {
        const uint32_t n = uint32_t(d.size());
        for (int s = 24; s >= 0; s -= 8)
            out.push_back(uint8_t(n >> s));
        const size_t at = out.size();
        out.insert(out.end(), type, type + 4);
        out.insert(out.end(), d.begin(), d.end());
        const uint32_t c = crc32(&out[at], d.size() + 4);
        for (int s = 24; s >= 0; s -= 8)
            out.push_back(uint8_t(c >> s));
    };
    std::vector<uint8_t> ih(13, 0);
    for (int s = 0; s < 4; ++s)
        ih[s] = uint8_t(w >> (24 - 8 * s)), ih[4 + s] = uint8_t(h >> (24 - 8 * s));
    ih[8] = 8, ih[9] = 6;
    chunk("IHDR", ih);
    chunk("IDAT", inflate::zlib_stored(raw.data(), raw.size()));
    chunk("IEND", {});
    return out;
}

// ---------------------------------------------------------------- JPEG (Huffman: baseline, progressive, separate scans)
class Jpeg {
public:
    Jpeg(const uint8_t* p, size_t n) : p_(p), n_(n) {}
    Rgba run()
    {
        if (n_ < 4 || p_[0] != 0xFF || p_[1] != 0xD8)
            fail("a texture is not a JPEG");
        at_ = 2;
        for (;;) {
            if (scanned_ && !more())
                break;  // (cut off after the picture: some exporters leave the end mark out)
            const int m = marker();
            if (m == 0xD9)
                break;
            if (m == 0xDA) {
                if (++scans_ > 200)  // (real files have 1 to 20; each one goes over the whole picture)
                    fail("a JPEG texture has too many scans: export it as a usual JPEG or PNG");
                scan();
                continue;
            }
            if (m >= 0xD0 && m <= 0xD7)
                continue;
            const size_t len = u16();
            if (len < 2 || at_ + len - 2 > n_)
                fail("a JPEG texture has a damaged block");
            const size_t end = at_ + len - 2;
            if (m == 0xDB)
                dqt(end);
            else if (m == 0xC4)
                dht(end);
            else if (m == 0xC0 || m == 0xC1 || m == 0xC2)
                progressive_ = m == 0xC2, sof(end);
            else if (m == 0xDD)
                restart_ = u16();
            else if (m == 0xEE && len >= 14 && !memcmp(p_ + at_, "Adobe", 5))
                adobe_ = p_[at_ + 11];
            else if (m == 0xC3 || (m >= 0xC5 && m <= 0xCF && m != 0xC8 && m != 0xCC))
                fail("this JPEG texture is of a rare kind (lossless or arithmetic, unsupported): export it as a usual JPEG or PNG");
            at_ = end;
        }
        if (!frame_)
            fail("a JPEG texture has no image");
        settle();
        return colour();
    }

private:
    struct Comp {
        int id = 0, h = 1, v = 1, tq = 0, td = 0, ta = 0, dc = 0;
        uint32_t bw = 0, bh = 0;  // blocks across/down (padded to the MCU)
        uint32_t cw = 0, ch = 0;  // blocks across/down the component itself fills (a scan of its own holds only these)
        bool have_q = false;
        uint16_t q[64] = {};
        std::vector<uint8_t> data;
        std::vector<int16_t> coef;  // 64 per block, when the scans only add up to the picture
    };
    struct Huff {
        std::array<uint8_t, 17> counts{};
        std::vector<uint8_t> values;
        bool set = false;
    };
    const uint8_t* p_;
    size_t n_, at_ = 0;
    uint16_t q_[4][64] = {};
    Huff dc_[4], ac_[4];
    std::vector<Comp> comp_;
    uint32_t w_ = 0, h_ = 0, mcux_ = 0, mcuy_ = 0;
    int hmax_ = 1, vmax_ = 1, adobe_ = -1, scans_ = 0;
    unsigned restart_ = 0, eobrun_ = 0;
    bool frame_ = false, scanned_ = false, progressive_ = false;
    uint32_t bits_ = 0;
    int nbits_ = 0;

    static const uint8_t* zigzag()
    {
        static const uint8_t zz[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
                                       35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
        return zz;
    }
    uint32_t u16()
    {
        if (at_ + 2 > n_)
            fail("a JPEG texture ends early");
        const uint32_t v = uint32_t(p_[at_]) << 8 | p_[at_ + 1];
        at_ += 2;
        return v;
    }
    bool more() const  // is there another marker
    {
        for (size_t i = at_; i + 1 < n_; ++i)
            if (p_[i] == 0xFF && p_[i + 1] != 0 && p_[i + 1] != 0xFF)
                return true;
        return false;
    }
    int marker()
    {
        for (;;) {
            while (at_ < n_ && p_[at_] != 0xFF)
                ++at_;
            while (at_ < n_ && p_[at_] == 0xFF)
                ++at_;
            if (at_ >= n_)
                fail("a JPEG texture ends early");
            const int m = p_[at_++];
            if (m != 0)  // (0xFF 0x00 is a stuffed byte of scan data, not a marker)
                return m;
        }
    }
    void dqt(size_t end)
    {
        while (at_ < end) {
            const int pq = p_[at_] >> 4, tq = p_[at_] & 15;
            ++at_;
            if (tq > 3 || at_ + (pq ? 128 : 64) > end)
                fail("a JPEG texture has a bad quantisation table");
            for (int i = 0; i < 64; ++i) {
                q_[tq][zigzag()[i]] = pq ? uint16_t(p_[at_] << 8 | p_[at_ + 1]) : p_[at_];
                at_ += pq ? 2 : 1;
            }
        }
    }
    void dht(size_t end)
    {
        while (at_ < end) {
            if (at_ + 17 > end)
                fail("a JPEG texture has a bad code table");
            const int tc = p_[at_] >> 4, th = p_[at_] & 15;
            if (tc > 1 || th > 3)
                fail("a JPEG texture has a bad code table");
            Huff& h = tc ? ac_[th] : dc_[th];
            size_t total = 0;
            h.counts[0] = 0;
            for (int i = 1; i <= 16; ++i)
                h.counts[i] = p_[at_ + i], total += h.counts[i];
            at_ += 17;
            if (total > 256 || at_ + total > end)
                fail("a JPEG texture has a bad code table");
            h.values.assign(p_ + at_, p_ + at_ + total);
            h.set = true;
            at_ += total;
        }
    }
    void sof(size_t end)
    {
        if (frame_ || end - at_ < 6)
            fail("a JPEG texture has a bad frame");
        const int precision = p_[at_];
        h_ = uint32_t(p_[at_ + 1]) << 8 | p_[at_ + 2];
        w_ = uint32_t(p_[at_ + 3]) << 8 | p_[at_ + 4];
        const int nc = p_[at_ + 5];
        at_ += 6;
        if (precision != 8 || !w_ || !h_ || w_ > MAX_SIDE || h_ > MAX_SIDE || uint64_t(w_) * h_ > MAX_PIXELS || (nc != 1 && nc != 3 && nc != 4) ||
            end - at_ < size_t(nc) * 3)
            fail("a JPEG texture is too large or of an unsupported kind (at most 8192 x 8192, 8 bit)");
        comp_.resize(size_t(nc));
        for (auto& c : comp_) {
            c.id = p_[at_], c.h = p_[at_ + 1] >> 4, c.v = p_[at_ + 1] & 15, c.tq = p_[at_ + 2];
            at_ += 3;
            if (c.h < 1 || c.h > 4 || c.v < 1 || c.v > 4 || c.tq > 3)
                fail("a JPEG texture has bad sampling");
            hmax_ = std::max(hmax_, c.h), vmax_ = std::max(vmax_, c.v);
        }
        mcux_ = (w_ + 8 * hmax_ - 1) / (8 * hmax_);
        mcuy_ = (h_ + 8 * vmax_ - 1) / (8 * vmax_);
        for (auto& c : comp_) {
            c.bw = mcux_ * c.h, c.bh = mcuy_ * c.v;
            const uint32_t cw = (w_ * uint32_t(c.h) + uint32_t(hmax_) - 1) / uint32_t(hmax_), ch = (h_ * uint32_t(c.v) + uint32_t(vmax_) - 1) / uint32_t(vmax_);
            c.cw = (cw + 7) / 8, c.ch = (ch + 7) / 8;
        }
        frame_ = true;
    }
    // ---- entropy decoding
    int bit()
    {
        if (!nbits_) {
            if (at_ >= n_)
                fail("a JPEG texture ends early");
            uint8_t b = p_[at_++];
            if (b == 0xFF) {
                if (at_ >= n_)
                    fail("a JPEG texture ends early");
                const uint8_t nx = p_[at_];
                if (nx == 0)
                    ++at_;
                else
                    fail("a JPEG texture has a marker inside its data");
            }
            bits_ = b, nbits_ = 8;
        }
        --nbits_;
        return int((bits_ >> nbits_) & 1);
    }
    int receive(int s)
    {
        int v = 0;
        for (int i = 0; i < s; ++i)
            v = v << 1 | bit();
        return v;
    }
    static int extend(int v, int s) { return s && v < (1 << (s - 1)) ? v - (1 << s) + 1 : v; }
    int decode(const Huff& h)
    {
        if (!h.set)
            fail("a JPEG texture uses a missing code table");
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= 16; ++len) {
            code = code << 1 | bit();
            const int c = h.counts[len];
            if (code - first < c) {
                const size_t k = size_t(index + code - first);
                if (k >= h.values.size())
                    fail("a JPEG texture has a bad code");
                return h.values[k];
            }
            index += c;
            first = (first + c) << 1;
        }
        fail("a JPEG texture has a bad code");
    }
    int dc_step(Comp& c)
    {
        const int t = decode(dc_[c.td]);
        if (t > 11)
            fail("a JPEG texture has a bad value");
        return c.dc += extend(receive(t), t);
    }
    // one block into the picture: a separable float IDCT
    static void place(Comp& c, uint32_t bx, uint32_t by, const float* coef)
    {
        static const auto cosines = [] {
            std::array<float, 64> t{};
            for (int x = 0; x < 8; ++x)
                for (int u = 0; u < 8; ++u)
                    t[x * 8 + u] = (u ? 1.f : 0.70710678f) * std::cos((2 * x + 1) * u * 3.14159265f / 16.f) * 0.5f;
            return t;
        }();
        float tmp[64];
        for (int y = 0; y < 8; ++y)
            for (int u = 0; u < 8; ++u) {
                float s = 0;
                for (int v = 0; v < 8; ++v)
                    s += cosines[y * 8 + v] * coef[v * 8 + u];
                tmp[y * 8 + u] = s;
            }
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x) {
                float s = 0;
                for (int u = 0; u < 8; ++u)
                    s += cosines[x * 8 + u] * tmp[y * 8 + u];
                const int v = int(std::lround(s + 128.f));
                c.data[(size_t(by) * 8 + y) * size_t(c.bw) * 8 + size_t(bx) * 8 + x] = uint8_t(std::clamp(v, 0, 255));
            }
    }
    // a whole block of a scan that holds everything (baseline)
    void block(Comp& c, uint32_t bx, uint32_t by)
    {
        float coef[64] = {};
        coef[0] = float(dc_step(c)) * c.q[0];
        for (int k = 1; k < 64;) {
            const int rs = decode(ac_[c.ta]), r = rs >> 4, s = rs & 15;
            if (!s) {
                if (r != 15)
                    break;
                k += 16;
                continue;
            }
            k += r;
            if (k > 63)
                fail("a JPEG texture has a bad block");
            coef[zigzag()[k]] = float(extend(receive(s), s)) * c.q[zigzag()[k]];
            ++k;
        }
        place(c, bx, by, coef);
    }
    // a part of a block: a baseline scan of some colours, or one step of a progressive picture
    struct Step {
        int ss = 0, se = 63, ah = 0, al = 0;
    };
    void piece(Comp& c, size_t at, const Step& s)
    {
        int16_t* co = &c.coef[at * 64];
        const uint8_t* zz = zigzag();
        if (!progressive_ || (!s.ss && !s.ah))
            co[0] = int16_t(dc_step(c) * (1 << s.al));
        else if (!s.ss) {
            if (bit())
                co[0] = int16_t(co[0] | (1 << s.al));
        }
        if (progressive_ && !s.ss)
            return;
        const int from = std::max(1, s.ss);
        if (!s.ah) {
            if (eobrun_) {
                --eobrun_;
                return;
            }
            for (int k = from; k <= s.se;) {
                const int rs = decode(ac_[c.ta]), r = rs >> 4, n = rs & 15;
                if (!n) {
                    if (r != 15) {
                        eobrun_ = progressive_ ? (1u << r) - 1 + unsigned(r ? receive(r) : 0) : 0;
                        break;
                    }
                    k += 16;
                    continue;
                }
                k += r;
                if (k > 63)
                    fail("a JPEG texture has a bad block");
                co[zz[k]] = int16_t(extend(receive(n), n) * (1 << s.al));
                ++k;
            }
            return;
        }
        const int up = 1 << s.al;
        auto closer = [&](int16_t& v) {  // one more bit of a value that is there already
            if (bit() && !(v & up))
                v = int16_t(v + (v >= 0 ? up : -up));
        };
        int k = from;
        if (!eobrun_)
            for (; k <= s.se; ++k) {
                const int rs = decode(ac_[c.ta]), n = rs & 15;
                int r = rs >> 4, value = 0;
                if (n)
                    value = bit() ? up : -up;
                else if (r != 15) {
                    eobrun_ = (1u << r) + unsigned(r ? receive(r) : 0);
                    break;
                }
                for (; k <= s.se; ++k) {
                    int16_t& v = co[zz[k]];
                    if (v)
                        closer(v);
                    else if (!r--)
                        break;
                }
                if (value && k <= s.se)
                    co[zz[k]] = int16_t(value);
            }
        if (eobrun_) {
            for (; k <= s.se; ++k)
                if (int16_t& v = co[zz[k]]; v)
                    closer(v);
            --eobrun_;
        }
    }
    void scan()
    {
        if (!frame_)
            fail("a JPEG texture has data before its frame");
        const size_t len = u16();
        if (len < 6 || at_ + len - 2 > n_)
            fail("a JPEG texture has a bad scan");
        const int ns = p_[at_];
        if (ns < 1 || ns > int(comp_.size()) || len < 6 + size_t(ns) * 2)
            fail("a JPEG texture has a bad scan");
        std::vector<Comp*> in;
        for (int i = 0; i < ns; ++i) {
            const int id = p_[at_ + 1 + i * 2], tables = p_[at_ + 2 + i * 2];
            auto it = std::find_if(comp_.begin(), comp_.end(), [&](const Comp& c) { return c.id == id; });
            if (it == comp_.end() || (tables >> 4) > 3 || (tables & 15) > 3 || std::find(in.begin(), in.end(), &*it) != in.end())
                fail("a JPEG texture has a bad scan");
            it->td = tables >> 4, it->ta = tables & 15, it->dc = 0;
            if (!it->have_q)
                memcpy(it->q, q_[it->tq], sizeof it->q), it->have_q = true;
            in.push_back(&*it);
        }
        const uint8_t* s = p_ + at_ + 1 + ns * 2;
        Step step;
        if (progressive_) {
            step = {s[0], s[1], s[2] >> 4, s[2] & 15};
            if (step.ss > step.se || step.se > 63 || step.al > 13 || (step.ss && ns != 1) || (!step.ss && step.se))
                fail("a JPEG texture has a bad scan");
        }
        at_ += len - 2;
        bits_ = 0, nbits_ = 0, eobrun_ = 0;
        const bool whole = !progressive_ && ns == int(comp_.size()) && comp_[0].coef.empty() && (ns > 1 || (comp_[0].h == 1 && comp_[0].v == 1));
        for (Comp* c : in) {
            const size_t blocks = size_t(c->bw) * c->bh;
            if (whole)
                c->data.assign(blocks * 64, 128);
            else if (c->coef.empty())
                c->coef.assign(blocks * 64, 0);
        }
        unsigned left = restart_;
        auto next = [&] {  // the next marker must be RSTn: reset the predictors and the bit buffer
            if (!restart_)
                return;
            if (!left) {
                nbits_ = 0;
                while (at_ + 1 < n_ && !(p_[at_] == 0xFF && p_[at_ + 1] >= 0xD0 && p_[at_ + 1] <= 0xD7))
                    ++at_;
                if (at_ + 1 >= n_)
                    fail("a JPEG texture ends early");
                at_ += 2;
                for (auto& c : comp_)
                    c.dc = 0;
                eobrun_ = 0;
                left = restart_;
            }
            --left;
        };
        if (!whole && ns == 1) {
            Comp& c = *in[0];
            for (uint32_t y = 0; y < c.ch; ++y)
                for (uint32_t x = 0; x < c.cw; ++x)
                    next(), piece(c, size_t(y) * c.bw + x, step);
        } else
            for (uint32_t my = 0; my < mcuy_; ++my)
                for (uint32_t mx = 0; mx < mcux_; ++mx) {
                    next();
                    for (Comp* c : in)
                        for (int v = 0; v < c->v; ++v)
                            for (int h = 0; h < c->h; ++h) {
                                const uint32_t bx = mx * c->h + h, by = my * c->v + v;
                                if (whole)
                                    block(*c, bx, by);
                                else
                                    piece(*c, size_t(by) * c->bw + bx, step);
                            }
                }
        scanned_ = true;
        nbits_ = 0;
    }
    // what the scans added up to, as a picture
    void settle()
    {
        if (!scanned_)
            fail("a JPEG texture has no image data");
        for (auto& c : comp_) {
            if (!c.coef.empty()) {
                c.data.assign(size_t(c.bw) * c.bh * 64, 128);
                for (uint32_t y = 0; y < c.bh; ++y)
                    for (uint32_t x = 0; x < c.bw; ++x) {
                        const int16_t* co = &c.coef[(size_t(y) * c.bw + x) * 64];
                        float f[64];
                        for (int k = 0; k < 64; ++k)
                            f[k] = float(co[k]) * c.q[k];
                        place(c, x, y, f);
                    }
                std::vector<int16_t>().swap(c.coef);
            } else if (c.data.empty())
                c.data.assign(size_t(c.bw) * c.bh * 64, 128);  // (its scan is missing)
        }
    }
    Rgba colour()
    {
        Rgba out;
        out.w = w_, out.h = h_;
        out.px.assign(size_t(w_) * h_ * 4, 255);
        const size_t nc = comp_.size();
        const bool plain = nc == 3 && (adobe_ == 0 || (adobe_ < 0 && comp_[0].id == 'R' && comp_[1].id == 'G' && comp_[2].id == 'B'));
        for (uint32_t y = 0; y < h_; ++y)
            for (uint32_t x = 0; x < w_; ++x) {
                float v[4] = {0, 0, 0, 0};
                for (size_t k = 0; k < nc; ++k) {
                    const Comp& c = comp_[k];
                    const uint32_t cx = x * uint32_t(c.h) / uint32_t(hmax_), cy = y * uint32_t(c.v) / uint32_t(vmax_);
                    v[k] = c.data[size_t(cy) * c.bw * 8 + cx];
                }
                uint8_t* o = &out.px[(size_t(y) * w_ + x) * 4];
                if (nc == 1)
                    o[0] = o[1] = o[2] = uint8_t(v[0]);
                else if (plain)
                    o[0] = uint8_t(v[0]), o[1] = uint8_t(v[1]), o[2] = uint8_t(v[2]);
                else {
                    float c[3] = {v[0], v[1], v[2]};
                    if (nc == 3 || adobe_ == 2) {
                        const float Y = v[0], cb = v[1] - 128.f, cr = v[2] - 128.f;
                        c[0] = Y + 1.402f * cr, c[1] = Y - 0.344136f * cb - 0.714136f * cr, c[2] = Y + 1.772f * cb;
                    }
                    if (nc == 4)  // printing colours: Adobe writes them turned round (255 = no ink)
                        for (float& q : c)
                            q = adobe_ >= 0 ? (adobe_ == 2 ? 255.f - std::clamp(q, 0.f, 255.f) : q) * v[3] / 255.f : (255.f - q) * (255.f - v[3]) / 255.f;
                    for (int k = 0; k < 3; ++k)
                        o[k] = uint8_t(std::clamp(int(std::lround(c[k])), 0, 255));
                }
            }
        return out;
    }
};

// ---------------------------------------------------------------- the plain formats older models come with
inline uint32_t le16(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8; }
inline uint32_t le32(const uint8_t* p) { return le16(p) | le16(p + 2) << 16; }
inline Rgba blank(uint32_t w, uint32_t h, const char* what)
{
    if (!w || !h || w > MAX_SIDE || h > MAX_SIDE || uint64_t(w) * h > MAX_PIXELS)
        fail(std::string("a ") + what + " texture is too large or empty (at most 8192 x 8192)");
    Rgba r;
    r.w = w, r.h = h;
    r.px.assign(size_t(w) * h * 4, 255);
    return r;
}

inline Rgba bmp(const uint8_t* p, size_t n)
{
    if (n < 54 || p[0] != 'B' || p[1] != 'M')
        fail("a texture is not a BMP");
    const uint32_t at = le32(p + 10), head = le32(p + 14), bits = le16(p + 28), pack = le32(p + 30);
    const int32_t sw = int32_t(le32(p + 18)), sh = int32_t(le32(p + 22));
    if (head < 40 || sw <= 0 || sh == 0 || sh == INT32_MIN || (bits != 8 && bits != 24 && bits != 32) || !(pack == 0 || (pack == 3 && bits == 32)))
        fail("a BMP texture is of an unsupported kind: export it as PNG");
    const uint32_t w = uint32_t(sw), h = uint32_t(sh < 0 ? -sh : sh);
    Rgba r = blank(w, h, "BMP");
    const uint64_t row = (uint64_t(w) * bits + 31) / 32 * 4;
    const uint32_t table = 14 + head;
    const uint32_t colours = bits == 8 ? (le32(p + 46) ? std::min<uint32_t>(256, le32(p + 46)) : 256) : 0;
    if (at > n || row * h > n - at || uint64_t(table) + uint64_t(colours) * 4 > n)
        fail("a BMP texture ends early");
    bool clear = true;  // (32 bit files often leave the last byte at nought)
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* s = p + at + row * (sh < 0 ? y : h - 1 - y);
        uint8_t* o = &r.px[size_t(y) * w * 4];
        for (uint32_t x = 0; x < w; ++x, o += 4) {
            const uint8_t* c = bits == 8 ? p + table + std::min<uint32_t>(s[x], colours - 1) * 4 : s + size_t(x) * (bits / 8);
            o[0] = c[2], o[1] = c[1], o[2] = c[0];
            if (bits == 32)
                o[3] = c[3], clear &= !c[3];
        }
    }
    if (bits == 32 && clear)
        for (size_t i = 3; i < r.px.size(); i += 4)
            r.px[i] = 255;
    return r;
}

inline bool tga_head(const uint8_t* p, size_t n)  // (a TGA has no mark at its start: is this a head that makes sense)
{
    if (n < 18)
        return false;
    const int map = p[1], type = p[2], bits = p[16];
    if (map > 1 || !(type == 1 || type == 2 || type == 3 || type == 9 || type == 10 || type == 11) || !le16(p + 12) || !le16(p + 14))
        return false;
    if ((type & 7) == 1)
        return map == 1 && bits == 8 && le16(p + 5) && (p[7] == 24 || p[7] == 32);
    return (type & 7) == 3 ? bits == 8 : bits == 24 || bits == 32 || bits == 16 || bits == 15;
}
inline Rgba tga(const uint8_t* p, size_t n)
{
    if (!tga_head(p, n))
        fail("a texture is not a TGA");
    const uint32_t w = le16(p + 12), h = le16(p + 14), bits = p[16], type = p[2], first = le16(p + 3), colours = le16(p + 5), deep = p[7] / 8;
    Rgba r = blank(w, h, "TGA");
    const size_t bpp = (bits + 7) / 8, table = 18 + size_t(p[0]);
    size_t at = table + (p[1] ? size_t(colours) * ((p[7] + 7u) / 8u) : 0);
    if (at > n)
        fail("a TGA texture ends early");
    const bool down = p[17] & 0x20, left = p[17] & 0x10;
    bool clear = true;
    auto put = [&](uint64_t i, const uint8_t* s) {
        const uint32_t x = uint32_t(i % w), y = uint32_t(i / w);
        uint8_t* o = &r.px[(size_t(down ? y : h - 1 - y) * w + (left ? w - 1 - x : x)) * 4];
        if ((type & 7) == 1) {
            const uint32_t k = s[0];
            if (k < first || k - first >= colours)
                return;
            s = p + table + size_t(k - first) * deep;
            o[0] = s[2], o[1] = s[1], o[2] = s[0];
            if (deep == 4)
                o[3] = s[3], clear &= !s[3];
        } else if (bpp == 1)
            o[0] = o[1] = o[2] = s[0];
        else if (bpp == 2) {
            const uint32_t v = le16(s);
            o[0] = uint8_t((v >> 10 & 31) * 255 / 31), o[1] = uint8_t((v >> 5 & 31) * 255 / 31), o[2] = uint8_t((v & 31) * 255 / 31);
        } else {
            o[0] = s[2], o[1] = s[1], o[2] = s[0];
            if (bpp == 4)
                o[3] = s[3], clear &= !s[3];
        }
    };
    const uint64_t total = uint64_t(w) * h;
    if (!(type & 8)) {
        if (total * bpp > n - at)
            fail("a TGA texture ends early");
        for (uint64_t i = 0; i < total; ++i)
            put(i, p + at + i * bpp);
    } else
        for (uint64_t i = 0; i < total;) {
            if (at >= n)
                fail("a TGA texture ends early");
            const uint32_t c = p[at++], many = (c & 127) + 1, read = c & 128 ? 1 : many;
            if (uint64_t(read) * bpp > n - at)
                fail("a TGA texture ends early");
            for (uint32_t k = 0; k < many && i < total; ++k, ++i)
                put(i, p + at + (c & 128 ? 0 : k * bpp));
            at += read * bpp;
        }
    if ((bpp == 4 || ((type & 7) == 1 && deep == 4)) && clear)
        for (size_t i = 3; i < r.px.size(); i += 4)
            r.px[i] = 255;
    return r;
}

// DDS as other games keep their textures: plain, or in blocks (BC1 to BC3, once DXT1 to DXT5)
inline Rgba dds(const uint8_t* p, size_t n)
{
    if (n < 128 || memcmp(p, "DDS ", 4))
        fail("a texture is not a DDS");
    const uint32_t h = le32(p + 12), w = le32(p + 16), flags = le32(p + 80), bits = le32(p + 88);
    size_t at = 128;
    int bc = 0;
    if (flags & 4) {
        const uint32_t four = le32(p + 84);
        auto is = [&](const char* s) { return !memcmp(p + 84, s, 4); };
        bc = is("DXT1") ? 1 : is("DXT2") || is("DXT3") ? 2 : is("DXT4") || is("DXT5") ? 3 : 0;
        if (four == 0x30315844 && n >= 148) {  // "DX10"
            const uint32_t f = le32(p + 128);
            bc = f >= 70 && f <= 72 ? 1 : f >= 73 && f <= 75 ? 2 : f >= 76 && f <= 78 ? 3 : 0;
            at = 148;
        }
        if (!bc)
            fail("a DDS texture is packed in a newer way (unsupported): save it as PNG");
    } else if (!(flags & 0x40) || (bits != 24 && bits != 32))
        fail("a DDS texture is of an unsupported kind: save it as PNG");
    Rgba r = blank(w, h, "DDS");
    if (!bc) {
        const uint32_t mask[4] = {le32(p + 92), le32(p + 96), le32(p + 100), flags & 1 ? le32(p + 104) : 0};
        const size_t bpp = bits / 8;
        if (uint64_t(w) * h * bpp > n - at)
            fail("a DDS texture ends early");
        auto shift = [](uint32_t m) {
            int s = 0;
            while (s < 24 && m && !(m >> s & 1))
                ++s;
            return s;
        };
        const int sh[4] = {shift(mask[0]), shift(mask[1]), shift(mask[2]), shift(mask[3])};
        for (size_t i = 0; i < size_t(w) * h; ++i) {
            const uint8_t* s = p + at + i * bpp;
            const uint32_t v = le16(s) | uint32_t(s[2]) << 16 | (bpp == 4 ? uint32_t(s[3]) << 24 : 0);
            for (int k = 0; k < 4; ++k)
                if (mask[k])
                    r.px[i * 4 + size_t(k)] = uint8_t((v & mask[k]) >> sh[k]);
        }
        return r;
    }
    const size_t size = bc == 1 ? 8 : 16, across = (w + 3) / 4, down = (h + 3) / 4;
    if (uint64_t(across) * down * size > n - at)
        fail("a DDS texture ends early");
    for (size_t by = 0; by < down; ++by)
        for (size_t bx = 0; bx < across; ++bx) {
            const uint8_t* b = p + at + (by * across + bx) * size;
            const uint8_t* c = bc == 1 ? b : b + 8;
            const uint32_t c0 = le16(c), c1 = le16(c + 2), pick = le32(c + 4);
            uint8_t col[4][4] = {};
            for (int e = 0; e < 2; ++e) {
                const uint32_t v = e ? c1 : c0;
                col[e][0] = uint8_t((v >> 11 & 31) * 255 / 31), col[e][1] = uint8_t((v >> 5 & 63) * 255 / 63), col[e][2] = uint8_t((v & 31) * 255 / 31);
                col[e][3] = 255;
            }
            const bool four = bc != 1 || c0 > c1;
            for (int k = 0; k < 3; ++k) {
                const int a = col[0][k], z = col[1][k];
                col[2][k] = uint8_t(four ? (2 * a + z) / 3 : (a + z) / 2);
                col[3][k] = uint8_t(four ? (a + 2 * z) / 3 : 0);
            }
            col[2][3] = 255, col[3][3] = uint8_t(four ? 255 : 0);
            uint8_t alpha[8] = {b[0], b[1]};
            uint64_t ab = 0;
            if (bc == 3) {
                for (int k = 2; k < 8; ++k)
                    ab |= uint64_t(b[k]) << (8 * (k - 2));
                for (int k = 1; k < (b[0] > b[1] ? 7 : 5); ++k)
                    alpha[k + 1] = uint8_t(b[0] > b[1] ? ((7 - k) * b[0] + k * b[1]) / 7 : ((5 - k) * b[0] + k * b[1]) / 5);
                if (b[0] <= b[1])
                    alpha[6] = 0, alpha[7] = 255;
            }
            for (int i = 0; i < 16; ++i) {
                const size_t x = bx * 4 + size_t(i & 3), y = by * 4 + size_t(i >> 2);
                if (x >= w || y >= h)
                    continue;
                uint8_t* o = &r.px[(y * w + x) * 4];
                memcpy(o, col[pick >> (2 * i) & 3], 4);
                if (bc == 2)
                    o[3] = uint8_t((b[i / 2] >> (i & 1 ? 4 : 0) & 15) * 17);
                else if (bc == 3)
                    o[3] = alpha[ab >> (3 * i) & 7];
            }
        }
    return r;
}

inline Rgba decode(const uint8_t* p, size_t n)
{
    if (n >= 8 && p[0] == 0x89 && p[1] == 'P')
        return png(p, n);
    if (n >= 3 && p[0] == 0xFF && p[1] == 0xD8)
        return Jpeg(p, n).run();
    if (n >= 12 && !memcmp(p, "RIFF", 4) && !memcmp(p + 8, "WEBP", 4))
        fail("a WebP picture (unsupported): export the model with PNG or JPEG textures");
    if (n >= 4 && !memcmp(p, "DDS ", 4))
        return dds(p, n);
    if (n >= 54 && p[0] == 'B' && p[1] == 'M')
        return bmp(p, n);
    if (tga_head(p, n))
        return tga(p, n);
    fail("a texture is of a kind Modmee cannot read (PNG, JPEG, TGA, BMP and DDS work)");
}

// ---------------------------------------------------------------- the small picture
struct Picture {
    uint32_t w = 0, h = 0;
    std::vector<std::array<uint8_t, 4>> px;  // RGBA, box-averaged
    static Picture from(const Rgba& im, uint32_t most = 512)
    {
        Picture r;
        const uint32_t step = std::max<uint32_t>(1, (std::max(im.w, im.h) + most - 1) / most);
        r.w = std::max<uint32_t>(1, im.w / step), r.h = std::max<uint32_t>(1, im.h / step);
        r.px.resize(size_t(r.w) * r.h);
        for (uint32_t y = 0; y < r.h; ++y)
            for (uint32_t x = 0; x < r.w; ++x) {
                uint32_t sum[4] = {}, n = 0;
                for (uint32_t dy = 0; dy < step; ++dy)
                    for (uint32_t dx = 0; dx < step; ++dx) {
                        const uint32_t sx = std::min(im.w - 1, x * step + dx), sy = std::min(im.h - 1, y * step + dy);
                        const uint8_t* q = &im.px[(size_t(sy) * im.w + sx) * 4];
                        // premultiplied sum: transparent pixels do not lend their colour
                        for (int k = 0; k < 3; ++k)
                            sum[k] += uint32_t(q[k]) * q[3];
                        sum[3] += q[3];
                        ++n;
                    }
                auto& o = r.px[size_t(y) * r.w + x];
                for (int k = 0; k < 3; ++k)
                    o[k] = uint8_t(sum[3] ? (sum[k] + sum[3] / 2) / sum[3] : 0);
                o[3] = uint8_t(sum[3] / n);
            }
        return r;
    }
    // glTF UV: (0,0) the top left of the image; repeat wrapping
    std::array<uint8_t, 4> at(float u, float v) const
    {
        if (px.empty() || !std::isfinite(u) || !std::isfinite(v))
            return {0, 0, 0, 0};
        auto of = [](float t, uint32_t n) {
            const float f = t - std::floor(t);
            return std::min<uint32_t>(n - 1, uint32_t(std::max(0.f, f * float(n))));
        };
        return px[size_t(of(v, h)) * w + of(u, w)];
    }
};

}  // namespace mgs::image
