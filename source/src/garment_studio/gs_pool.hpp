// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: the garment's own picture as a file the game's picture loader takes (.ttpf). The form is the one
// of the imported characters, which the game is known to show: five pictures of 2048 x 2048 in BC1 with ten sizes each
// (tools/characters/pack.py and pool.py; the tiling after the Xbox path of RageLib and SparkIV, GPL-3.0-or-later). Ours is
// one of the five, the other four are plain grey.
#pragma once
#include "gs_bc1.hpp"
#include "gs_deflate.hpp"
#include "gs_inflate.hpp"
#include "gs_picnote.hpp"

namespace mgs::pool {

constexpr uint32_t RECORD_A = 0x71ffc7ff, RECORD_B = 0x200243;  // 2048 x 2048, BC1 sRGB, 3 + 7 levels, tiles of 64 KiB
constexpr size_t PICTURES = 5, PAGE = 4096, BYTES = 2818048, LEAST = picnote::LEAST, MOST = picnote::MOST;
constexpr std::array<size_t, 4> SPANS = {16, 32, 128, 512};     // the pages the game reads at a time, small levels first

// where each block of a level lies in the picture's bytes
inline std::vector<uint32_t> places(int level)
{
    constexpr uint32_t TILE = 65536 / 8, TW = 128, TH = 64;
    static const int BIT[13] = {1, -1, 2, 3, -2, -3, 4, -4, 5, -5, 6, -6, 7};  // 1: the column's lowest bit, -1: the row's
    static const auto LINE = [] {
        std::pair<std::array<uint32_t, TW>, std::array<uint32_t, TH>> t{};
        for (uint32_t i = 0; i < TW; ++i)
            for (int b = 0; b < 13; ++b)
                if (BIT[b] > 0)
                    t.first[i] |= (i >> (BIT[b] - 1) & 1) << b;
        for (uint32_t i = 0; i < TH; ++i)
            for (int b = 0; b < 13; ++b)
                if (BIT[b] < 0)
                    t.second[i] |= (i >> (-BIT[b] - 1) & 1) << b;
        return t;
    }();
    const uint32_t n = std::max(1u, (bc1::SIDE >> level) / 4);
    uint32_t base = 0, right = 0, down = 0;
    if (level < 3)
        base = level == 0 ? 720896 / 8 : level == 1 ? 196608 / 8 : 65536 / 8;
    else {  // the small ones share the first tile
        const int e = 14 - level;
        const uint32_t pos = e > 6 ? 16u << e : uint32_t(e) << 8;
        for (int k = 0; k < 6; ++k)
            right |= (pos >> (9 + 2 * k) & 1) << k, down |= (pos >> (8 + 2 * k) & 1) << k;
        right *= 8, down *= 4;
    }
    std::vector<uint32_t> out;
    out.reserve(size_t(n) * n);
    for (uint32_t y = 0; y < n; ++y)
        for (uint32_t x = 0; x < n; ++x) {
            const uint32_t X = x + right, Y = y + down;
            out.push_back(base + (Y / TH * (std::max(n, TW) / TW) + X / TW) * TILE + (LINE.first[X % TW] | LINE.second[Y % TH]));
        }
    return out;
}

inline std::vector<uint8_t> tiled(const std::vector<std::vector<uint8_t>>& levels)
{
    if (levels.size() != size_t(bc1::LEVELS))
        fail("internal: the picture's levels");
    std::vector<uint8_t> out(BYTES, 0);
    for (int l = 0; l < bc1::LEVELS; ++l) {
        const auto at = places(l);
        const auto& b = levels[size_t(l)];
        if (b.size() != at.size() * 8)
            fail("internal: a picture level's size");
        for (size_t i = 0; i < at.size(); ++i)
            memcpy(&out[size_t(at[i]) * 8], &b[i * 8], 8);
    }
    return out;
}

inline std::vector<uint8_t> grey()
{
    std::array<bc1::Texel, 16> px;
    px.fill({128, 128, 128});
    const auto b = bc1::encode(px);
    std::vector<uint8_t> out(BYTES, 0);
    for (int l = 0; l < bc1::LEVELS; ++l)
        for (uint32_t at : places(l))
            memcpy(&out[size_t(at) * 8], b.data(), 8);
    return out;
}

struct File {
    std::vector<uint8_t> bytes;
    std::array<uint64_t, PICTURES> keys{};  // as they stand in the file: the smallest first
    size_t own = 0;                         // which of them is the garment's picture
};

// The names come from the picture itself: the game keeps a name for its whole session, so a changed picture needs new ones,
// and two garments with the same picture may share theirs.
inline std::string fingerprint(const std::vector<std::vector<uint8_t>>& levels)
{
    std::string all;
    for (const auto& l : levels)
        all += sha256_hex(l);
    return sha256_hex(all);
}
inline std::array<uint64_t, PICTURES> names(const std::string& print)
{
    std::array<uint64_t, PICTURES> k{};
    for (size_t i = 0; i < PICTURES; ++i) {
        const std::string h = sha256_hex("modmee-garment-picture-1:" + print + ":" + std::to_string(i));
        for (size_t c = 0; c < 16; ++c)
            k[i] = k[i] << 4 | uint64_t(h[c] <= '9' ? h[c] - '0' : h[c] - 'a' + 10);
    }
    return k;
}

inline File write(const std::vector<std::vector<uint8_t>>& levels, const Job& job)
{
    File f;
    const std::string print = fingerprint(levels);
    f.keys = names(print);
    const uint64_t ours = f.keys[0];
    std::sort(f.keys.begin(), f.keys.end());
    if (std::adjacent_find(f.keys.begin(), f.keys.end()) != f.keys.end() || !f.keys[0])
        fail("internal: two pictures of one name");
    f.own = size_t(std::find(f.keys.begin(), f.keys.end(), ours) - f.keys.begin());
    const auto picture = tiled(levels), plain = grey();
    struct Part {
        size_t page, pages;
        std::vector<uint8_t> packed;
        const uint8_t* raw;
    };
    std::vector<Part> part;
    std::vector<uint8_t> index(PAGE, 0);
    memcpy(index.data(), "ETPF", 4);
    put<uint32_t>(index, 4, 634), put<uint32_t>(index, 8, uint32_t(PICTURES)), put<uint32_t>(index, 12, 144);
    size_t page = 1;
    std::map<size_t, std::vector<uint8_t>> done;  // the grey ones are the same four parts each time
    for (size_t i = 0; i < PICTURES; ++i) {
        put<uint32_t>(index, 16 + 16 * i, RECORD_A), put<uint32_t>(index, 20 + 16 * i, RECORD_B), put<uint32_t>(index, 24 + 16 * i, uint32_t(page));
        put<uint64_t>(index, 96 + 8 * i, f.keys[i]);
        const std::string h = i == f.own ? print : sha256_hex(print + ":" + std::to_string(i));  // (a free field: ours finds the picture)
        for (size_t c = 0; c < 32; ++c) {
            auto nib = [&](char x) { return x <= '9' ? x - '0' : x - 'a' + 10; };
            index[160 + 32 * i + c] = uint8_t(nib(h[2 * c]) << 4 | nib(h[2 * c + 1]));
        }
        size_t at = 0;
        for (size_t s = 0; s < SPANS.size(); ++s) {
            job.check();
            const uint8_t* raw = (i == f.own ? picture : plain).data() + at * PAGE;
            const size_t n = SPANS[s] * PAGE;
            Part p{page, SPANS[s], {}, raw};
            if (i == f.own)
                p.packed = deflate::zlib(raw, n);
            else {
                auto& same = done[s];
                if (same.empty())
                    same = deflate::zlib(raw, n);
                p.packed = same;
            }
            part.push_back(std::move(p));
            at += SPANS[s], page += SPANS[s];
        }
        if (at * PAGE != BYTES)
            fail("internal: the picture's parts");
    }
    // the game's loader wants more than 128 KiB: a plain picture is stored instead of packed until there is enough
    auto padded = [](size_t n) { return (n + 255) / 256 * 256; };
    size_t total = 256 + PAGE;
    for (const auto& p : part)
        total += padded(p.packed.size());
    for (auto& p : part) {
        if (total > LEAST)
            break;
        auto kept = inflate::zlib_stored(p.raw, p.pages * PAGE);
        total += padded(kept.size()) - padded(p.packed.size());
        p.packed = std::move(kept);
    }
    auto& b = f.bytes;
    b.assign(256, 0);
    b.insert(b.end(), index.begin(), index.end());
    memcpy(b.data(), "RDS5", 4);
    put<uint32_t>(b, 4, uint32_t(part.size() + 2)), put<uint64_t>(b, 8, uint64_t(22) << 56 | uint64_t(page) * PAGE), put<uint64_t>(b, 16, 1);
    size_t pad = 0, row = 24;
    for (const auto& p : part) {
        pad = padded(p.packed.size()) - p.packed.size();
        put<uint64_t>(b, row, uint64_t(b.size() / 256) | uint64_t(8) << 26 | uint64_t(p.page) << 30 | uint64_t(pad) << 52);
        row += 8;
        b.insert(b.end(), p.packed.begin(), p.packed.end());
        b.resize(b.size() + pad, 0);
    }
    put<uint64_t>(b, row, uint64_t(b.size() / 256) | uint64_t(page) << 30 | uint64_t(pad) << 52);
    if (b.size() <= LEAST || b.size() >= MOST)
        fail("the garment's picture file has a size the game does not take");
    return f;
}

// The head of a file of this form: its names, and which one is the garment's picture.
inline File head(const std::vector<uint8_t>& b)
{
    auto bad = [](const char* why) { fail(std::string("the garment's picture file is damaged (") + why + ")"); };
    const Bytes q(b);
    if (b.size() <= LEAST || b.size() >= MOST || b.size() % 256 || memcmp(b.data(), "RDS5", 4) || memcmp(b.data() + 256, "ETPF", 4))
        bad("head");
    if (q.u32(4) != PICTURES * SPANS.size() + 2 || q.u32(260) != 634 || q.u32(264) != PICTURES || q.u32(268) != 144)
        bad("index");
    File f;
    f.own = PICTURES;
    for (size_t i = 0; i < PICTURES; ++i) {
        const size_t pages = std::accumulate(SPANS.begin(), SPANS.end(), size_t(0));
        if (q.u32(256 + 16 + 16 * i) != RECORD_A || q.u32(256 + 20 + 16 * i) != RECORD_B || q.u32(256 + 24 + 16 * i) != 1 + i * pages || q.u32(256 + 28 + 16 * i))
            bad("record");
        f.keys[i] = q.u64(256 + 96 + 8 * i);
        if (i && f.keys[i] <= f.keys[i - 1])
            bad("names");
        std::string print;
        for (size_t c = 0; c < 32; ++c) {
            const uint8_t x = b[256 + 160 + 32 * i + c];
            print += "0123456789abcdef"[x >> 4], print += "0123456789abcdef"[x & 15];
        }
        if (names(print)[0] == f.keys[i])
            f.own = i;
    }
    if (f.own == PICTURES)
        bad("none of its names is the garment's");
    return f;
}

// Read a file of this form back: the garment's picture with its levels. Every part, size and checksum is checked, and
// that the picture is the one the names were made from.
inline std::vector<std::vector<uint8_t>> read(const std::vector<uint8_t>& b)
{
    auto bad = [](const char* why) { fail(std::string("the garment's picture file is damaged (") + why + ")"); };
    const File f = head(b);
    const Bytes q(b);
    std::vector<uint8_t> raw;
    size_t page = 1;
    for (size_t i = 0; i < PICTURES; ++i)
        for (size_t s = 0; s < SPANS.size(); ++s) {
            const size_t r = 24 + 8 * (i * SPANS.size() + s);
            const uint64_t row = q.u64(r), next = q.u64(r + 8);
            const size_t at = size_t(row & 0x3ffffff) * 256, end = size_t(next & 0x3ffffff) * 256, pad = size_t(row >> 52);
            if ((row >> 30 & 0x3fffff) != page || (row >> 26 & 15) != 8 || at > end || end > b.size() || pad > 255 || at + pad >= end)
                bad("part");
            const auto part = inflate::zlib(b.data() + at, end - at - pad, SPANS[s] * PAGE);
            if (part.size() != SPANS[s] * PAGE)
                bad("part size");
            if (i == f.own)
                raw.insert(raw.end(), part.begin(), part.end());
            page += SPANS[s];
        }
    std::vector<std::vector<uint8_t>> out;
    for (int l = 0; l < bc1::LEVELS; ++l) {
        const auto at = places(l);
        std::vector<uint8_t> v(at.size() * 8);
        for (size_t i = 0; i < at.size(); ++i)
            memcpy(&v[i * 8], &raw[size_t(at[i]) * 8], 8);
        out.push_back(std::move(v));
    }
    if (names(fingerprint(out))[0] != f.keys[f.own])
        bad("another picture than its name says");
    return out;
}

}  // namespace mgs::pool
