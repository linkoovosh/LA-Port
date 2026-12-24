#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>

namespace clothing_rgb
{
struct Parameter
{
    uint32_t key, value;
    uint8_t layer, part;
    uint16_t reserved;
    bool operator==(const Parameter &) const = default;
};
static_assert(sizeof(Parameter) == 12);
constexpr uint32_t tile = 0xf574261b;
inline bool usable(const Parameter &p)
{
    return p.key == tile && (p.value >> 24) && (p.layer <= 3 || p.layer == 255) && (p.part < 8 || p.part == 255);
}
inline uint32_t unpack(uint32_t v)
{
    return ((v & 255) << 16) | (v & 0xff00) | ((v >> 16) & 255);
}
// garment_any (modmee.ini, off by default): colour for worn pieces without a live tile colour.
// routeLayered is the proven path (0.35.0). routeForced is the same per-piece request with a
// tile colour switched on or added in our private copy of the parameters. routeBare (bit 4) is
// the same request for a piece with no preset at all, with a preset of our own.
constexpr uint8_t routeLayered = 0, routeForced = 1, routeBare = 2;
// Entries the forced route writes: tile colour 0..3 for each of the 8 sub-materials.
constexpr size_t forcedSlots = 32;
// A tile colour entry in a place the builder reads, whatever its strength byte.
inline bool tileSlot(const Parameter &p)
{
    return p.key == tile && (p.layer <= 3 || p.layer == 255) && (p.part < 8 || p.part == 255);
}
struct Garment
{
    uintptr_t actor{}, handler{}, appearance{}, list{}, render{}, piece{}, textureList{}, preset{}, table{}, colours{};
    uint32_t slot{}, size{}, item{}, place{}, flags{};
    uint8_t wear{}, blend{};
    bool operator==(const Garment &) const = default;
};
struct Snapshot
{
    Garment g;
    uint32_t offset{};
    std::vector<Parameter> params;
    uint8_t route{};
    // routeBare with garment_any bit 8: the preset of another piece the same actor wears, whose
    // copy is borrowed (0 = the bare preset). Never part of the design (sameDesign).
    uintptr_t donor{};
    bool operator==(const Snapshot &) const = default;
};
// The colour the wheel starts from: the first live tile colour, on the forced route the first
// switched-off one, or mid grey when the piece names none. -1: no route colours this piece.
inline int baseColour(const Snapshot &s)
{
    auto it = std::find_if(s.params.begin(), s.params.end(), usable);
    if (it != s.params.end())
        return static_cast<int>(unpack(it->value));
    if (s.route != routeForced && s.route != routeBare)
        return -1;
    it = std::find_if(s.params.begin(), s.params.end(), tileSlot);
    return it == s.params.end() ? 0x808080 : static_cast<int>(unpack(it->value));
}
struct Preview
{
    Snapshot base;
    uint32_t offset{}, rgb{};
    bool matches(const Snapshot &s) const { return base.g == s.g && base.params == s.params && offset == s.offset; }
};
// A session entry belongs to a story actor and exactly one combination of
// equipped item, clothing slot and original colours. It cannot follow the list index.
struct Choice
{
    uint32_t who;
    Snapshot source;
    uint32_t rgb;
    bool restore;
    Snapshot world;
    Snapshot doll;
    // Retain the last confirmed world state even while editing another colour.
    // Recolour followed by Restore in one visit must still undo the earlier dye.
    bool pending = true;
    bool dollBack = false;  // LinkoArts (fork): given back on the editor's copy already
    // Avoid fighting rapid, repeated outfit changes. A later F5 visit must still work.
    int retries = 0;
    double since = -1;
    bool allow(double now)
    {
        if (since < 0 || now < since || now - since >= 5)
        {
            since = now;
            retries = 0;
        }
        return retries < 4;
    }
};
inline bool sameDesign(const Snapshot &a, const Snapshot &b)
{
    // The editor and world can stream different meshes and material tables for
    // the same item. Their pointers are checked locally before each request.
    return a.g.item && a.g.item != 0xffffffffu && a.g.item == b.g.item && a.g.place == b.g.place &&
           a.g.flags == b.g.flags && a.params == b.params && a.route == b.route;
}

// The copy and the player can have different slot numbers. Never guess when
// two pieces share the same model and preset.
inline const Snapshot *uniqueMatch(const std::vector<Snapshot> &all, const Snapshot &design)
{
    const Snapshot *result = nullptr;
    for (auto &item : all)
        if (sameDesign(item, design))
        {
            if (result)
                return nullptr;
            result = &item;
        }
    return result;
}
// The forced route's list: every entry of `in` in its place except tile colours, and 32 tile
// entries (sub-material 0..7 x entry 0..3, the builder's order) where tiletint sorts. Copy::prepare
// explains the builder's reading order. False when the result would pass 512 entries.
inline bool withBlock(const std::vector<Parameter> &in, uint32_t rgb, std::vector<Parameter> &out)
{
    out.clear();
    out.reserve(in.size() + forcedSlots);
    size_t at = 0;
    while (at < in.size() && in[at].key < tile)
        out.push_back(in[at++]);
    for (uint8_t part = 0; part < 8; ++part)
        for (uint8_t entry = 0; entry < 4; ++entry)
            out.push_back({tile, 0xff000000 | unpack(rgb), entry, part, 0});
    for (; at < in.size(); ++at)
        if (in[at].key != tile)
            out.push_back(in[at]);
    return out.size() <= 512;
}
// Garment Studio: the same block with a colour of its own for each sub-material (an import's fabric regions are its
// sub-materials 0..7, marked per vertex by the converter). GUESS (T-GS1): the renderer reads the regions this way.
inline bool withRegions(const std::vector<Parameter> &in, const std::array<uint32_t, 8> &rgb, std::vector<Parameter> &out)
{
    out.clear();
    out.reserve(in.size() + forcedSlots);
    size_t at = 0;
    while (at < in.size() && in[at].key < tile)
        out.push_back(in[at++]);
    for (uint8_t part = 0; part < 8; ++part)
        for (uint8_t entry = 0; entry < 4; ++entry)
            out.push_back({tile, 0xff000000 | unpack(rgb[part] & 0xffffff), entry, part, 0});
    for (; at < in.size(); ++at)
        if (in[at].key != tile)
            out.push_back(in[at]);
    return out.size() <= 512;
}
// Only the request argument and its colour array are copied. Never edit the
// original preset, its texture references or a shared renderer allocation.
struct Copy
{
    alignas(16) std::array<uint8_t, 0x1d8> preset{};
    alignas(16) std::array<uint8_t, 0x100> table{};
    std::vector<Parameter> params;
    Copy() = default;
    Copy(const Copy &) = delete;
    Copy &operator=(const Copy &) = delete;
    template <class Read> bool prepare(const Snapshot &s, uint32_t rgb, Read read)
    {
        if (s.route == routeBare)
            return bare(s, rgb, read);
        const bool forced = s.route == routeForced;
        if (rgb > 0xffffff || (!s.g.size && !forced) || s.g.size > 512 || s.params.size() != s.g.size ||
            !read(s.g.preset, preset.data(), preset.size()) || !read(s.g.table, table.data(), table.size()))
            return false;
        auto same = [](const void *a, auto v) { return !memcmp(a, &v, sizeof v); };
        if (!same(preset.data() + 8, s.g.table) || !same(table.data() + 0x7c, s.g.size) ||
            !same(table.data() + 0x80, s.g.colours) || !same(table.data() + 4, s.g.flags))
            return false;
        params = s.params;
        bool found = false;
        for (auto &p : params)
            if (usable(p))
            {
                p.value = (p.value & 0xff000000) | unpack(rgb);
                found = true;
            }
        if (forced)
        {
            // garment_any route 1: the piece has a preset but no live tile colour of its own, so
            // its colour comes from the base material of each sub-material (SixNG matlib.rs
            // Library::colour: "the preset's own, else its base material's"). Our copy gets a
            // complete tile colour block of its own, which the builder prefers.
            //
            // How the builder reads this list (exe 1.0.2.1, disassembly 12-15, not run):
            // 0x17cbb00 walks the preset's colour list ([table+0x7c] count, [table+0x80] entries)
            // with ONE cursor in ascending key order (... dc2f61da, df293ca1, ec2767ca via
            // 0x35afa60, then f574261b tiletint, the last colour key it reads). For tiletint,
            // 0x17d4926..0x17d4a71 loops sub-material 0..7 and inside it entry 0..3; an entry is
            // taken when its key is tiletint, its index (+8) is the wanted entry or 255 and its
            // part (+9) is the sub-material or 255. Only a taken entry moves the cursor, so an
            // entry out of that order (or appended after a later key) is never read, and part
            // 255 serves one slot only, not all sub-materials. Stops are built from an entry
            // only when its alpha byte is >= 1 (colour-material.md 4.1).
            //
            // So: every original entry stays in its place, the piece's own tile entries (all
            // switched off on this route) are replaced by 32 entries, sub-material 0..7 x entry
            // 0..3 in the builder's order, inserted where tiletint belongs in the key order.
            // Entries 0/1 are both ends of colour set A (blended by the variation byte), 2/3 set B
            // (mixed in by speculartex.R): all the wheel colour at full strength, so the piece is
            // one flat colour over its own fabric shading, as on the layered route.
            // GUESS G1 (T-G1): the copied list is honoured like a stock one and every sub-material the
            // mesh draws reads these stops (unused sub-materials are never drawn). Sub-materials
            // the designer left to a different base material (buttons, zips, prints that use
            // the tile colour) take the wheel colour too.
            std::vector<Parameter> out;
            if (!withBlock(s.params, rgb, out))
                return false;
            params = std::move(out);
            found = true;
            const auto size = static_cast<uint32_t>(params.size());
            memcpy(table.data() + 0x7c, &size, sizeof size);
        }
        if (!found)
            return false;
        auto p = table.data();
        auto q = params.data();
        memcpy(preset.data() + 8, &p, sizeof p);
        memcpy(table.data() + 0x80, &q, sizeof q);
        return true;
    }
    // Garment Studio: a private copy of the piece's preset whose tile block gives each sub-material its region colour.
    // The original preset, table and colour list are only read.
    template <class Read> bool prepareRegions(const Snapshot &s, const std::array<uint32_t, 8> &rgb, Read read)
    {
        if (s.route == routeBare || !s.g.preset || !s.g.table || s.g.size > 512 || s.params.size() != s.g.size ||
            !read(s.g.preset, preset.data(), preset.size()) || !read(s.g.table, table.data(), table.size()))
            return false;
        auto same = [](const void *a, auto v) { return !memcmp(a, &v, sizeof v); };
        if (!same(preset.data() + 8, s.g.table) || !same(table.data() + 0x7c, s.g.size) || !same(table.data() + 0x80, s.g.colours) ||
            !same(table.data() + 4, s.g.flags))
            return false;
        if (!withRegions(s.params, rgb, params))
            return false;
        const auto size = static_cast<uint32_t>(params.size());
        memcpy(table.data() + 0x7c, &size, sizeof size);
        auto p = table.data();
        auto q = params.data();
        memcpy(preset.data() + 8, &p, sizeof p);
        memcpy(table.data() + 0x80, &q, sizeof q);
        return true;
    }
    // garment_any route 2 (bit 4): a piece with NO material preset. The game's loop gives such a
    // piece the default block (offset 0, Round 2 exe point 5); we request a block of its
    // own with a preset that only we own.
    //
    // Bare (donor 0): a zeroed preset whose zeroed table names no base material, no tile, flags 0,
    // no float or int list, and whose colour list is the 32-entry tile block. What the builder
    // does with it (exe 1.0.2.1, read 12-15, not run): it starts from the defaults block as for
    // every piece, skips each sub-material whose base hash is not in the base-material map
    // (0x17cca8c, the case of every unused sub-material of a real preset), then reads our tile
    // entries in its preset pass (0x17d4926) and writes the stops of all 8 sub-materials
    // (0x17d57f0..0x17d585c). So the piece keeps today's default surface and takes the colour.
    // Borrow (garment_any bit 8, donor = a preset the same actor wears): the donor's preset and
    // table are copied as on the forced route (its base materials, tiles, flags and other lists
    // come along) and its colour list gets the block. For pieces whose default flag words keep
    // the shader off the stops (T-R1 fail B).
    // GUESS R1 (T-R1): the piece's shader draws from the per-piece block, as the meshes
    // that other items wear WITH a preset do (2,061 of the 3,066 no-preset shop items share such
    // a mesh); a piece whose shader reads a texture or palette only shows no change.
    template <class Read> bool bare(const Snapshot &s, uint32_t rgb, Read read)
    {
        if (rgb > 0xffffff || s.g.preset || s.g.table || s.g.size || !s.params.empty())
            return false;
        std::vector<Parameter> donor;
        preset.fill(0);
        table.fill(0);
        if (s.donor)
        {
            uintptr_t inner = 0, colours = 0;
            uint32_t size = 0;
            if (!read(s.donor, preset.data(), preset.size()))
                return false;
            memcpy(&inner, preset.data() + 8, sizeof inner);
            if (!inner || !read(inner, table.data(), table.size()))
                return false;
            memcpy(&size, table.data() + 0x7c, sizeof size);
            memcpy(&colours, table.data() + 0x80, sizeof colours);
            if (size > 512 || (size && !colours))
                return false;
            donor.resize(size);
            if (size && !read(colours, donor.data(), size * sizeof(Parameter)))
                return false;
        }
        if (!withBlock(donor, rgb, params))
            return false;
        const auto size = static_cast<uint32_t>(params.size());
        auto p = table.data();
        auto q = params.data();
        memcpy(table.data() + 0x7c, &size, sizeof size);
        memcpy(preset.data() + 8, &p, sizeof p);
        memcpy(table.data() + 0x80, &q, sizeof q);
        return true;
    }
};
} // namespace clothing_rgb
