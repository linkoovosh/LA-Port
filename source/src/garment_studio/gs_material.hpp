// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: the material of a finished drawable shows the garment's own picture. The same edit as the
// imported characters' (tools/characters/pack.py kit() and neutral_surface(), GPL-3.0-or-later), which the game is known
// to show: the material's colour picture points at the name of ours, and the carrier's weave, bumps and most of its gloss
// are switched off, because those pictures were drawn for the vest's layout.
#pragma once
#include "gs_drawable.hpp"

namespace mgs::material {

constexpr uint32_t SHADER = 0x7574b09b, SHADER_FAR = 0x76c45dd8;  // the garment material near and far away
constexpr uint32_t COLOUR_PICTURE = 0xc8e8c282;
constexpr uint64_t CARRIER_PICTURE = 0x614cf4e0a1a4fa8aull;       // the life vest's own
constexpr uint64_t SYSTEM = 0x50000000;                           // a pointer into the file's system block

struct Slot {
    size_t shader = 0, picture = 0;  // offsets of the shader block and of its colour picture's pointer
};

inline size_t target(const std::vector<uint8_t>& f, size_t virt, size_t at)
{
    if (at + 8 > virt)
        fail("the carrier's material is cut off");
    uint64_t p = 0;
    memcpy(&p, &f[at], 8);
    if (p < SYSTEM || p - SYSTEM >= virt)
        fail("the carrier's material points nowhere");
    return size_t(p - SYSTEM);
}
inline uint32_t word(const std::vector<uint8_t>& f, size_t virt, size_t at)
{
    if (at + 4 > virt)
        fail("the carrier's material is cut off");
    uint32_t v = 0;
    memcpy(&v, &f[at], 4);
    return v;
}

// the one material of the file and its colour picture (SixNG drawable.rs, GPL-3.0-or-later)
inline Slot find(const std::vector<uint8_t>& f, size_t virt)
{
    Slot s;
    int materials = 0, pictures = 0;
    for (size_t at = 4; at + 4 <= virt; ++at) {
        if (memcmp(&f[at], "atem", 4))
            continue;
        const uint32_t kind = word(f, virt, at - 4);
        if (kind != SHADER && kind != SHADER_FAR)
            continue;
        ++materials, s.shader = at - 4;
        const size_t fields = target(f, virt, s.shader + 32), table = target(f, virt, s.shader + 16);
        for (size_t i = 0; i < (word(f, virt, fields) >> 8 & 255); ++i)
            if (word(f, virt, fields + 8 + 8 * i) == COLOUR_PICTURE)
                ++pictures, s.picture = table + 8 * i;
    }
    if (materials != 1 || pictures != 1)
        fail("the carrier's material is not the known one (" + std::to_string(materials) + " materials, " + std::to_string(pictures) + " colour pictures)");
    return s;
}

// where the carrier names its own colour picture: once in the whole file, in a block that is used nowhere else
struct Named {
    size_t block = 0, reference = 0;  // the block that holds the name (at +8); the reference to it that the picture's pointer takes
};
inline Named carrier_name(const std::vector<uint8_t>& f, size_t virt)
{
    auto once = [&](uint64_t v) {
        size_t at = SIZE_MAX;
        for (size_t i = 0; i + 8 <= virt; ++i)
            if (!memcmp(&f[i], &v, 8)) {
                if (at != SIZE_MAX)
                    fail("the carrier's picture is named more than once");
                at = i;
            }
        if (at == SIZE_MAX)
            fail("the carrier's picture is not named in it");
        return at;
    };
    Named n;
    const size_t name = once(CARRIER_PICTURE);
    if (name < 24)
        fail("the carrier's picture has no block of its own");
    n.block = name - 8;
    const size_t at = once(SYSTEM + n.block);
    if (word(f, virt, n.block - 16) != 6 || at < 48)
        fail("the carrier's picture block is of an unknown form");
    n.reference = at - 48;
    if (word(f, virt, n.reference + 24) || word(f, virt, n.reference + 28) || word(f, virt, n.reference + 56))
        fail("the carrier's picture reference is of an unknown form");
    return n;
}

// The edit. `f` is the finished drawable without its file header, `virt` the size of its system block.
inline void own_picture(std::vector<uint8_t>& f, size_t virt, uint64_t key)
{
    const Slot s = find(f, virt);
    const Named n = carrier_name(f, virt);
    const size_t fields = target(f, virt, s.shader + 32), values = target(f, virt, target(f, virt, s.shader + 8));
    struct Value {
        uint32_t field;
        std::vector<float> was, now;
    };
    static const std::vector<Value> SURFACE = {
        {0x6022028b, {1.5f, 1.5f, 28.f, 28.f}, {0, 0, 28.f, 28.f}},  // the weave
        {0xf6712b81, {1.f}, {0}},                                   // bumps
        {0x22f30325, {1.f}, {0}},                                   // bumps of the wrinkles
        {0xa98e2243, {1.f}, {.15f}},                                // gloss
    };
    std::vector<std::pair<size_t, const Value*>> put_at;
    const uint32_t counts = word(f, virt, fields);
    for (const auto& v : SURFACE) {
        size_t hits = 0;
        for (size_t i = counts >> 8 & 255; i < word(f, virt, fields + 4) % 256; ++i) {
            if (word(f, virt, fields + 8 + 8 * i) != v.field)
                continue;
            const uint32_t form = word(f, virt, fields + 12 + 8 * i);
            const size_t at = values + (form >> 8 & 0x3fff);
            if ((form & 255) != 3 || form >> 22 != v.was.size() || at + 4 * v.was.size() > virt || memcmp(&f[at], v.was.data(), 4 * v.was.size()))
                fail("the carrier's surface value " + hex32(v.field) + " is not the known one");
            ++hits, put_at.push_back({at, &v});
        }
        if (hits != 1)
            fail("the carrier's surface value " + hex32(v.field) + " is missing");
    }
    for (const auto& [at, v] : put_at)
        memcpy(&f[at], v->now.data(), 4 * v->now.size());
    put<uint64_t>(f, s.picture, SYSTEM + n.reference);
    put<uint64_t>(f, n.block + 8, key);
}

// the picture a finished drawable names, for checks
inline uint64_t picture_of(const std::vector<uint8_t>& f, size_t virt)
{
    const size_t reference = target(f, virt, find(f, virt).picture), block = target(f, virt, reference + 48);
    if (block + 16 > virt)
        fail("the material is cut off");
    uint64_t key = 0;
    memcpy(&key, &f[block + 8], 8);
    return key;
}

}  // namespace mgs::material
