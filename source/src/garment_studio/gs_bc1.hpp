// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: a picture as BC1 blocks with its smaller copies, the form the game keeps ped pictures in.
// The end colours come from the block's main axis and are then fitted by least squares; the smaller copies average light
// (linear), not the stored numbers, as the character importer does (tools/characters/pack.py).
#pragma once
#include "gs_util.hpp"

namespace mgs::bc1 {

constexpr uint32_t SIDE = 2048;  // the only size used: the one the game shows for imported characters
constexpr int LEVELS = 10;       // 2048 ... 4
using Texel = std::array<uint8_t, 3>;
using Picture = std::vector<Texel>;  // a square, row by row, the top row first
using Block = std::array<uint8_t, 8>;

inline float linear(uint8_t c)
{
    static const auto T = [] {
        std::array<float, 256> t{};
        for (int i = 0; i < 256; ++i) {
            const float v = float(i) / 255.f;
            t[size_t(i)] = v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
        }
        return t;
    }();
    return T[c];
}
inline uint8_t stored(float light)
{
    static const auto T = [] {
        std::vector<uint8_t> t(65536);
        for (size_t i = 0; i < t.size(); ++i) {
            const float v = float(i) / 65535.f;
            t[i] = uint8_t(std::lround(255.f * (v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f)));
        }
        return t;
    }();
    return T[size_t(std::clamp(light, 0.f, 1.f) * 65535.f + 0.5f)];
}

inline std::array<int, 3> open565(uint16_t c)
{
    const int r = c >> 11, g = c >> 5 & 63, b = c & 31;
    return {r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2};
}
inline uint16_t to565(const float* c)
{
    const int r = std::clamp(int(std::lround(c[0] * 31.f / 255.f)), 0, 31), g = std::clamp(int(std::lround(c[1] * 63.f / 255.f)), 0, 63),
              b = std::clamp(int(std::lround(c[2] * 31.f / 255.f)), 0, 31);
    return uint16_t(r << 11 | g << 5 | b);
}
// the four colours of a block whose first end colour is the larger number
inline std::array<std::array<int, 3>, 4> four(uint16_t a, uint16_t b)
{
    std::array<std::array<int, 3>, 4> p{open565(a), open565(b), {}, {}};
    for (size_t k = 0; k < 3; ++k)
        p[2][k] = (2 * p[0][k] + p[1][k]) / 3, p[3][k] = (p[0][k] + 2 * p[1][k]) / 3;
    return p;
}
inline Block pack(uint16_t a, uint16_t b, uint32_t pick)
{
    return {uint8_t(a), uint8_t(a >> 8), uint8_t(b), uint8_t(b >> 8), uint8_t(pick), uint8_t(pick >> 8), uint8_t(pick >> 16), uint8_t(pick >> 24)};
}

// for one shade: the two end values whose first third lies nearest to it
inline const std::array<uint8_t, 2>& ends_for(int value, bool green)
{
    static const auto T = [] {
        std::array<std::array<std::array<uint8_t, 2>, 256>, 2> t{};
        for (int six = 0; six < 2; ++six) {
            const int n = six ? 64 : 32;
            auto full = [&](int v) { return six ? v << 2 | v >> 4 : v << 3 | v >> 2; };
            for (int v = 0; v < 256; ++v) {
                int best = 1 << 30;
                for (int a = 0; a < n; ++a)
                    for (int b = std::max(0, a - 3); b <= std::min(n - 1, a + 3); ++b) {
                        const int off = std::abs((2 * full(a) + full(b)) / 3 - v) * 16 + std::abs(a - b);
                        if (off < best)
                            best = off, t[size_t(six)][size_t(v)] = {uint8_t(a), uint8_t(b)};
                    }
            }
        }
        return t;
    }();
    return T[green ? 1 : 0][size_t(value)];
}

inline Block encode(const std::array<Texel, 16>& px)
{
    bool one = true;
    for (int i = 1; i < 16 && one; ++i)
        one = px[size_t(i)] == px[0];
    if (one) {
        const auto r = ends_for(px[0][0], false), g = ends_for(px[0][1], true), b = ends_for(px[0][2], false);
        uint16_t a = uint16_t(r[0] << 11 | g[0] << 5 | b[0]), c = uint16_t(r[1] << 11 | g[1] << 5 | b[1]);
        if (a == c)
            return pack(a, c, 0);
        return a > c ? pack(a, c, 0xAAAAAAAAu) : pack(c, a, 0xFFFFFFFFu);
    }
    float mean[3] = {0, 0, 0}, cov[6] = {0, 0, 0, 0, 0, 0}, lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0};
    for (const auto& p : px)
        for (int k = 0; k < 3; ++k) {
            const float v = p[size_t(k)];
            mean[k] += v / 16, lo[k] = std::min(lo[k], v), hi[k] = std::max(hi[k], v);
        }
    for (const auto& p : px) {
        const float d[3] = {float(p[0]) - mean[0], float(p[1]) - mean[1], float(p[2]) - mean[2]};
        cov[0] += d[0] * d[0], cov[1] += d[0] * d[1], cov[2] += d[0] * d[2], cov[3] += d[1] * d[1], cov[4] += d[1] * d[2], cov[5] += d[2] * d[2];
    }
    // the main axis: start on the row of the largest spread, so that an axis falling in one channel is found too
    float axis[3];
    if (cov[0] >= cov[3] && cov[0] >= cov[5])
        axis[0] = cov[0], axis[1] = cov[1], axis[2] = cov[2];
    else if (cov[3] >= cov[5])
        axis[0] = cov[1], axis[1] = cov[3], axis[2] = cov[4];
    else
        axis[0] = cov[2], axis[1] = cov[4], axis[2] = cov[5];
    for (int round = 0; round < 6; ++round) {
        const float x = cov[0] * axis[0] + cov[1] * axis[1] + cov[2] * axis[2], y = cov[1] * axis[0] + cov[3] * axis[1] + cov[4] * axis[2],
                    z = cov[2] * axis[0] + cov[4] * axis[1] + cov[5] * axis[2];
        const float m = std::max({std::fabs(x), std::fabs(y), std::fabs(z), 1e-12f});
        axis[0] = x / m, axis[1] = y / m, axis[2] = z / m;
    }
    const float norm = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    float near_end = 1e9f, far_end = -1e9f;
    for (const auto& p : px) {
        float t = 0;
        for (int k = 0; k < 3; ++k)
            t += (float(p[size_t(k)]) - mean[k]) * axis[k] / norm;
        near_end = std::min(near_end, t), far_end = std::max(far_end, t);
    }
    float a[3], b[3];
    const float inset = (far_end - near_end) / 32;
    for (int k = 0; k < 3; ++k)
        a[k] = std::clamp(mean[k] + axis[k] / norm * (far_end - inset), 0.f, 255.f),
        b[k] = std::clamp(mean[k] + axis[k] / norm * (near_end + inset), 0.f, 255.f);
    Block best = pack(to565(mean), to565(mean), 0);
    int least = 0;
    {
        const auto flat = open565(to565(mean));
        for (const auto& p : px)
            for (size_t k = 0; k < 3; ++k)
                least += (int(p[k]) - flat[k]) * (int(p[k]) - flat[k]);
    }
    for (int round = 0; round < 3; ++round) {
        uint16_t x = to565(a), y = to565(b);
        if (x == y)
            break;
        const bool turned = x < y;
        if (turned)
            std::swap(x, y);
        const auto p4 = four(x, y);
        uint32_t pick = 0;
        int off = 0;
        for (int i = 0; i < 16; ++i) {
            int choice = 0, d = 1 << 30;
            for (int c = 0; c < 4; ++c) {
                int e = 0;
                for (size_t k = 0; k < 3; ++k) {
                    const int q = int(px[size_t(i)][k]) - p4[size_t(c)][k];
                    e += q * q;
                }
                if (e < d)
                    d = e, choice = c;
            }
            off += d, pick |= uint32_t(choice) << (2 * i);
        }
        if (off < least)
            least = off, best = pack(x, y, pick);
        else if (round)
            break;
        // least squares: each texel is wa of the first end and 1 - wa of the second
        static const float SHARE[4] = {1.f, 0.f, 2.f / 3, 1.f / 3};
        float aa = 0, ab = 0, bb = 0, ax[3] = {0, 0, 0}, bx[3] = {0, 0, 0};
        for (int i = 0; i < 16; ++i) {
            const float wa = SHARE[pick >> (2 * i) & 3], wb = 1 - wa;
            aa += wa * wa, ab += wa * wb, bb += wb * wb;
            for (int k = 0; k < 3; ++k)
                ax[k] += wa * float(px[size_t(i)][size_t(k)]), bx[k] += wb * float(px[size_t(i)][size_t(k)]);
        }
        const float det = aa * bb - ab * ab;
        if (std::fabs(det) < 1e-4f)
            break;
        for (int k = 0; k < 3; ++k)
            a[k] = std::clamp((ax[k] * bb - bx[k] * ab) / det, 0.f, 255.f), b[k] = std::clamp((bx[k] * aa - ax[k] * ab) / det, 0.f, 255.f);
    }
    return best;
}

inline std::array<Texel, 16> decode(const uint8_t* q)
{
    const uint16_t a = uint16_t(q[0] | q[1] << 8), b = uint16_t(q[2] | q[3] << 8);
    auto p = four(a, b);
    if (a <= b)
        for (size_t k = 0; k < 3; ++k)
            p[2][k] = (p[0][k] + p[1][k]) / 2, p[3][k] = 0;
    std::array<Texel, 16> out;
    for (int i = 0; i < 16; ++i)
        for (size_t k = 0; k < 3; ++k)
            out[size_t(i)][k] = uint8_t(p[size_t(q[4 + i / 4] >> (2 * (i % 4)) & 3)][k]);
    return out;
}

// all blocks of a square picture, row by row
inline std::vector<uint8_t> encode(const Picture& im, uint32_t side)
{
    std::vector<uint8_t> out;
    const uint32_t n = (side + 3) / 4;
    out.reserve(size_t(n) * n * 8);
    std::array<Texel, 16> px;
    for (uint32_t by = 0; by < n; ++by)
        for (uint32_t bx = 0; bx < n; ++bx) {
            for (uint32_t i = 0; i < 16; ++i)
                px[i] = im[size_t(std::min(side - 1, by * 4 + i / 4)) * side + std::min(side - 1, bx * 4 + i % 4)];
            const Block b = encode(px);
            out.insert(out.end(), b.begin(), b.end());
        }
    return out;
}
inline Picture decode(const std::vector<uint8_t>& blocks, uint32_t side)
{
    const uint32_t n = (side + 3) / 4;
    if (blocks.size() != size_t(n) * n * 8)
        fail("internal: the picture's size");
    Picture im(size_t(side) * side);
    for (uint32_t by = 0; by < n; ++by)
        for (uint32_t bx = 0; bx < n; ++bx) {
            const auto px = decode(&blocks[(size_t(by) * n + bx) * 8]);
            for (uint32_t i = 0; i < 16; ++i)
                if (by * 4 + i / 4 < side && bx * 4 + i % 4 < side)
                    im[size_t(by * 4 + i / 4) * side + bx * 4 + i % 4] = px[i];
        }
    return im;
}

// the picture and its nine smaller copies
inline std::vector<std::vector<uint8_t>> levels(const Picture& im, const Job& job)
{
    if (im.size() != size_t(SIDE) * SIDE)
        fail("internal: the picture's size");
    std::vector<std::vector<uint8_t>> out;
    out.push_back(encode(im, SIDE));
    std::vector<std::array<float, 3>> light;
    uint32_t side = SIDE;
    for (int l = 1; l < LEVELS; ++l) {
        job.check();
        const uint32_t half = side / 2;
        std::vector<std::array<float, 3>> next(size_t(half) * half);
        Picture reduced(next.size());
        for (uint32_t y = 0; y < half; ++y)
            for (uint32_t x = 0; x < half; ++x) {
                auto& o = next[size_t(y) * half + x];
                for (uint32_t k = 0; k < 4; ++k) {
                    const size_t at = size_t(y * 2 + k / 2) * side + x * 2 + k % 2;
                    for (size_t c = 0; c < 3; ++c)
                        o[c] += (l == 1 ? linear(im[at][c]) : light[at][c]) / 4;
                }
                for (size_t c = 0; c < 3; ++c)
                    reduced[size_t(y) * half + x][c] = stored(o[c]);
            }
        out.push_back(encode(reduced, half));
        light = std::move(next), side = half;
    }
    return out;
}

}  // namespace mgs::bc1
