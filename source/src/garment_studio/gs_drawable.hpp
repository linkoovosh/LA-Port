// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: the clothing drawable (.zdd, game build 1.0.2.1) codec. A C++ port of the layouts proven in
// tools/clothing/app/gta6imp (drawable.py, writer.py, autokit.py, cleanvest.py), which follow SixNG's drawable.rs
// (holdmysocks, GPL-3.0) and the vicerpf format notes. Only decoded resources (system block + graphics block, no
// RSC8 header) are read; loose RSC8 files are written. GUESS marks follow the Python originals.
#pragma once
#include "gs_util.hpp"
#include <optional>
#include <set>

namespace mgs::zdd {

constexpr uint64_t SYS_BASE = 0x50000000ull, GFX_BASE = 0x60000000ull;
constexpr size_t DECL_TAIL = 0x138;

inline int fmt_size(int fmt)
{
    switch (fmt) {
    case 0x21: case 0x25: case 0x26: case 0x27: case 0x28: return 4;
    case 0x42: case 0x4A: case 0x4B: return 8;
    case 0x8C: case 0x84: return 16;
    }
    return 0;
}
// blob stream slot -> vertex declaration slot (writer.py DECL_SLOT)
inline int decl_slot(int slot)
{
    switch (slot) {
    case 0: return 0;
    case 2: return 4;
    case 11: return 9;
    case 19: return 11;
    case 6: return 16;
    case 7: return 17;
    case 8: return 20;
    case 9: return 21;
    case 1: return 24;
    case 12: return 25;
    case 13: return 26;
    case 3: return 28;
    case 4: return 29;
    case 14: return 30;
    case 15: return 31;
    case 17: return 33;
    case 18: return 10;
    }
    return -1;
}

// ---------------------------------------------------------------- half floats
inline float half_to_float(uint16_t h)
{
    const uint32_t s = uint32_t(h >> 15) << 31, e = (h >> 10) & 31, m = h & 1023;
    uint32_t bits;
    if (e == 0) {
        if (!m)
            bits = s;
        else {
            float f = std::ldexp(float(m), -24);
            return s ? -f : f;
        }
    } else if (e == 31)
        bits = s | 0x7f800000u | (m << 13);
    else
        bits = s | ((e + 112) << 23) | (m << 13);
    float f;
    memcpy(&f, &bits, 4);
    return f;
}
inline uint16_t float_to_half(float f)
{
    if (!std::isfinite(f))
        return 0x7c00;
    if (f >= 65504.f)
        return 0x7bff;
    if (f <= 0)
        return 0;  // radii are positive
    int e = 0;
    const float m = std::frexp(f, &e);  // f = m * 2^e, m in [0.5, 1)
    int exp = e + 14;                   // half exponent field for 1.x * 2^(e-1)
    if (exp <= 0) {
        const int sub = int(std::lround(std::ldexp(f, 24)));
        return uint16_t(std::min(sub, 1023));
    }
    int mant = int(std::lround((m * 2.f - 1.f) * 1024.f));
    if (mant == 1024)
        mant = 0, ++exp;
    if (exp >= 31)
        return 0x7bff;
    return uint16_t((exp << 10) | mant);
}

// ---------------------------------------------------------------- the resource
struct Section {
    int slot = 0, fmt = 0;
    size_t off = 0;
};
struct Blob {
    bool ok = false;
    std::vector<Section> sections;
    float base[3] = {}, step[3] = {};
    uint32_t mode = 0;
    size_t nv = 0;
    const Section* find(int slot) const
    {
        for (const auto& s : sections)
            if (s.slot == slot)
                return &s;
        return nullptr;
    }
};
inline Blob parse_blob(Bytes b)
{
    Blob h;
    if (b.n < 0x80 || b.u32(0) != 0x4042)
        return h;
    size_t least = SIZE_MAX;
    for (int slot = 0; slot < 23; ++slot) {
        const uint32_t v = b.u32(size_t(slot) * 4);
        if (!v)
            continue;
        Section s;
        s.slot = slot, s.off = size_t(v >> 8) * 2, s.fmt = int(v & 0xff);
        h.sections.push_back(s);
        if (s.off > 0x80 && s.off <= b.n)
            least = std::min(least, s.off);
    }
    for (int k = 0; k < 3; ++k)
        h.base[k] = b.f32(0x60 + size_t(k) * 4), h.step[k] = b.f32(0x70 + size_t(k) * 4);
    h.mode = b.u32(0x6C);
    h.nv = least == SIZE_MAX ? 0 : (least - 0x80) / 8;
    h.ok = true;
    return h;
}

struct Buffer {
    size_t struct_off = 0, gfx_off = 0, bytes = 0;
    uint32_t flags = 0;
    int kind = 0;
    Blob blob;
};
struct GeomRef {
    int vb = -1, ib = -1;
    size_t record = 0, holder = 0;
};
struct Palette {
    size_t at = 0, n = 0;  // in the system block
};

struct Resource {
    std::vector<uint8_t> sys, gfx;
    std::optional<size_t> sys_off(uint64_t p) const
    {
        if ((p >> 28) == 5) {
            const size_t o = size_t(p & 0x0FFFFFFF);
            if (o < sys.size())
                return o;
        }
        return std::nullopt;
    }
    std::optional<size_t> gfx_off(uint64_t p) const
    {
        if ((p >> 28) == 6) {
            const size_t o = size_t(p & 0x0FFFFFFF);
            if (o <= gfx.size())
                return o;
        }
        return std::nullopt;
    }
    Bytes S() const { return Bytes(sys); }
    Bytes G() const { return Bytes(gfx); }
};

struct Geometry {
    size_t nv = 0;
    Blob header;
    std::vector<V3> pos;                    // model space (Z up)
    std::vector<std::array<uint32_t, 3>> fields;  // quantised position fields (slot order)
    std::map<int, std::pair<int, std::vector<uint8_t>>> raw;  // slot -> (fmt, bytes)
    std::vector<V3> normal;
    std::vector<V2> uv0;
    std::vector<std::array<uint32_t, 3>> tris;
    struct Meshlets {
        uint16_t n = 0, unk2 = 0;
        uint32_t ntri = 0, nremap = 0;
        struct Desc {
            uint32_t a = 0;
            uint16_t remap = 0, tri = 0;
            uint32_t c = 0, d = 0;
        };
        std::vector<Desc> desc;
        std::vector<uint32_t> words;
        std::vector<uint16_t> remap;
    } meshlets;
    const std::vector<uint8_t>* stream(int slot) const
    {
        auto it = raw.find(slot);
        return it == raw.end() ? nullptr : &it->second.second;
    }
    int fmt(int slot) const
    {
        auto it = raw.find(slot);
        return it == raw.end() ? -1 : it->second.first;
    }
};

// quantiser slot k holds model axis order[k] (drawable.py AXIS_ORDERS)
inline std::array<int, 3> axis_order(uint32_t mode)
{
    switch (mode) {
    case 2: return {0, 1, 2};
    case 1: return {2, 0, 1};
    case 0: return {2, 1, 0};
    }
    return {0, 1, 2};
}
inline V3 slots_to_model(const V3& s, uint32_t mode)
{
    const auto o = axis_order(mode);
    V3 m{};
    for (int k = 0; k < 3; ++k)
        m[size_t(o[size_t(k)])] = s[size_t(k)];
    return m;
}
inline V3 model_to_slots(const V3& m, uint32_t mode)
{
    const auto o = axis_order(mode);
    return {m[size_t(o[0])], m[size_t(o[1])], m[size_t(o[2])]};
}
inline uint64_t pack_fields(uint64_t x, uint64_t y, uint64_t z)
{
    return (x & 0xFF) | ((y & 0xFF) << 8) | ((x >> 8) << 16) | ((y >> 8) << 32) | (z << 48);
}
inline std::array<uint32_t, 3> unpack_fields(uint64_t q)
{
    return {uint32_t((((q >> 16) & 0xFFFF) << 8) | (q & 0xFF)), uint32_t((((q >> 32) & 0xFFFF) << 8) | ((q >> 8) & 0xFF)), uint32_t(q >> 48)};
}
struct Quant {
    float base[3] = {}, step[3] = {};
};
// base = box min, step = extent / (2^bits - 1), nudged so every point fits after float32 rounding (drawable.py fit_quantiser)
inline Quant fit_quantiser(const std::vector<V3>& slots)
{
    const double lim[3] = {double((1 << 24) - 1), double((1 << 24) - 1), double((1 << 16) - 1)};
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (const auto& s : slots)
        for (int k = 0; k < 3; ++k)
            lo[k] = std::min(lo[k], double(s[size_t(k)])), hi[k] = std::max(hi[k], double(s[size_t(k)]));
    Quant q;
    auto fits = [&](const Quant& t) {
        for (const auto& s : slots)
            for (int k = 0; k < 3; ++k) {
                const double f = std::nearbyint((double(s[size_t(k)]) - double(t.base[k])) / double(t.step[k]));
                if (f < 0 || f > lim[k])
                    return false;
            }
        return true;
    };
    for (int k = 0; k < 3; ++k) {
        const double ext = std::max(hi[k] - lo[k], 1e-6);
        float st = float(ext / lim[k]);
        st = std::nextafter(st, std::numeric_limits<float>::infinity());
        q.base[k] = float(lo[k]);
        q.step[k] = st;
    }
    if (fits(q))
        return q;
    for (int k = 0; k < 3; ++k) {
        if (double(q.base[k]) > lo[k])
            q.base[k] = std::nextafter(q.base[k], -std::numeric_limits<float>::infinity());
        const double ext = std::max(hi[k] - double(q.base[k]), 1e-6);
        q.step[k] = std::nextafter(float(ext / lim[k]), std::numeric_limits<float>::infinity());
    }
    if (!fits(q))
        fail("the garment's size cannot be stored (position range)");
    return q;
}
inline uint64_t encode_position(const V3& slots, const Quant& q)
{
    const double lim[3] = {double((1 << 24) - 1), double((1 << 24) - 1), double((1 << 16) - 1)};
    uint64_t f[3];
    for (int k = 0; k < 3; ++k) {
        const double v = std::nearbyint((double(slots[size_t(k)]) - double(q.base[k])) / double(q.step[k]));
        if (!(v >= 0 && v <= lim[k]))
            fail("a garment point lies outside the stored range");
        f[k] = uint64_t(v);
    }
    return pack_fields(f[0], f[1], f[2]);
}
inline V3 decode_position(uint64_t w, const float base[3], const float step[3])
{
    const auto f = unpack_fields(w);
    // float32 arithmetic as the Python reference (raw * step(f32) + base(f32), then to f32)
    return {float(double(f[0]) * double(step[0]) + double(base[0])), float(double(f[1]) * double(step[1]) + double(base[1])),
            float(double(f[2]) * double(step[2]) + double(base[2]))};
}

// ---- normals and tangents
inline V3 octa_decode(uint32_t w, bool* valid = nullptr)
{
    float x = float(w & 1023) / 1023.f * 2.f - 1.f, y = float((w >> 10) & 1023) / 1023.f * 2.f - 1.f;
    const float z = 1.f - std::fabs(x) - std::fabs(y), t = std::max(-z, 0.f);
    x += x >= 0 ? -t : t;
    y += y >= 0 ? -t : t;
    if (valid)
        *valid = (w >> 31) == 1;
    return unit(V3{x, y, z});
}
inline uint32_t octa_encode(V3 n, uint32_t keep = 0)
{
    const float s = std::fabs(n[0]) + std::fabs(n[1]) + std::fabs(n[2]);
    if (s > 1e-12f)
        n = mul(n, 1.f / s);
    float ox = n[0], oy = n[1];
    if (n[2] < 0) {
        ox = (1.f - std::fabs(n[1])) * (n[0] >= 0 ? 1.f : -1.f);
        oy = (1.f - std::fabs(n[0])) * (n[1] >= 0 ? 1.f : -1.f);
    }
    const uint32_t qx = uint32_t(std::clamp(std::nearbyint((ox + 1) / 2 * 1023), 0.f, 1023.f));
    const uint32_t qy = uint32_t(std::clamp(std::nearbyint((oy + 1) / 2 * 1023), 0.f, 1023.f));
    return qx | (qy << 10) | (1u << 31) | (keep & 0x7FF00000u);
}
inline uint32_t tangent_encode(const V3& t, float sign)
{
    uint32_t q[3];
    for (int k = 0; k < 3; ++k)
        q[k] = uint32_t(std::clamp(std::nearbyint((t[size_t(k)] + 1) / 2 * 1023), 0.f, 1023.f));
    return q[0] | (q[1] << 10) | (q[2] << 20) | ((sign < 0 ? 3u : 0u) << 30);
}

// ---- meshlets
inline Geometry::Meshlets parse_meshlets(Bytes ib)
{
    Geometry::Meshlets m;
    m.n = ib.u16(0), m.unk2 = ib.u16(2), m.ntri = ib.u32(4), m.nremap = ib.u32(8);
    if (m.ntri > 4'000'000 || m.nremap > 4'000'000)
        fail("a mesh of the reference has a damaged index buffer");
    for (size_t k = 0; k < m.n; ++k) {
        const size_t at = 0x0C + 16 * k;
        Geometry::Meshlets::Desc d;
        d.a = ib.u32(at), d.remap = ib.u16(at + 4), d.tri = ib.u16(at + 6), d.c = ib.u32(at + 8), d.d = ib.u32(at + 12);
        m.desc.push_back(d);
    }
    const size_t t0 = 0x0C + 16 * size_t(m.n);
    m.words.resize(m.ntri);
    for (size_t i = 0; i < m.ntri; ++i)
        m.words[i] = ib.u32(t0 + 4 * i);
    const size_t r0 = t0 + 4 * size_t(m.ntri);
    m.remap.resize(m.nremap);
    for (size_t i = 0; i < m.nremap; ++i)
        m.remap[i] = ib.u16(r0 + 2 * i);
    return m;
}
inline std::vector<std::array<uint32_t, 3>> decode_meshlets(const Geometry::Meshlets& m, size_t nv)
{
    std::vector<size_t> starts;
    size_t wrap = 0;
    uint16_t prev = 0;
    for (const auto& d : m.desc) {
        if (d.remap < prev)
            wrap += 0x10000;
        prev = d.remap;
        starts.push_back(size_t(d.remap) + wrap);
    }
    std::vector<std::array<uint32_t, 3>> out(m.words.size());
    for (size_t i = 0; i < m.words.size(); ++i) {
        const uint32_t w = m.words[i], ml = w >> 21;
        if (ml >= starts.size())
            fail("a mesh of the reference has a damaged meshlet");
        for (int k = 0; k < 3; ++k) {
            const size_t at = starts[ml] + ((w >> (7 * k)) & 0x7F);
            if (at >= m.remap.size() || m.remap[at] >= nv)
                fail("a mesh of the reference has a damaged meshlet");
            out[i][size_t(k)] = m.remap[at];
        }
    }
    return out;
}
struct Built {
    struct M {
        size_t tri_start = 0, ntri = 0, remap_start = 0;
        std::vector<uint32_t> verts;
    };
    std::vector<M> meshlets;
    std::vector<uint32_t> words;
    std::vector<uint16_t> remap;
};
// greedy: triangles in order, a new meshlet when 128 local vertices or triangles would be passed (drawable.py)
inline Built build_meshlets(const std::vector<std::array<uint32_t, 3>>& tris, size_t max_verts = 128, size_t max_tris = 128)
{
    Built b;
    std::unordered_map<uint32_t, uint32_t> local;
    std::vector<uint32_t> list;
    size_t start = 0, ntri = 0;
    auto flush = [&] {
        if (ntri) {
            Built::M m;
            m.tri_start = start, m.ntri = ntri, m.remap_start = b.remap.size(), m.verts = list;
            for (uint32_t v : list)
                b.remap.push_back(uint16_t(v));
            b.meshlets.push_back(std::move(m));
        }
        local.clear(), list.clear(), ntri = 0;
        start = b.words.size();
    };
    for (const auto& t : tris) {
        for (uint32_t v : t)
            if (v > 0xFFFF)
                fail("a garment level has more than 65,535 vertices");
        size_t fresh = 0;
        for (int k = 0; k < 3; ++k) {
            bool dup = false;
            for (int j = 0; j < k; ++j)
                dup |= t[size_t(j)] == t[size_t(k)];
            if (!dup && !local.count(t[size_t(k)]))
                ++fresh;
        }
        if (list.size() + fresh > max_verts || ntri >= max_tris)
            flush();
        for (uint32_t v : t)
            if (!local.count(v))
                local[v] = uint32_t(list.size()), list.push_back(v);
        const size_t ml = b.meshlets.size();
        if (ml >= (1u << 11))
            fail("the garment needs more than 2048 meshlets: choose fewer meshes");
        b.words.push_back(local[t[0]] | (local[t[1]] << 7) | (local[t[2]] << 14) | uint32_t(ml << 21));
        ++ntri;
    }
    flush();
    return b;
}

// ---------------------------------------------------------------- a drawable to read and edit
class Drawable {
public:
    std::string name;
    Resource r;
    std::vector<Buffer> bufs;
    std::vector<GeomRef> geos;

    Drawable(const std::vector<uint8_t>& decoded, size_t virtual_size, std::string nm) : name(std::move(nm))
    {
        if (virtual_size < 0x40 || virtual_size > decoded.size() || virtual_size % 16)
            fail("a reference file has the wrong size (" + name + ")");
        r.sys.assign(decoded.begin(), decoded.begin() + long(virtual_size));
        r.gfx.assign(decoded.begin() + long(virtual_size), decoded.end());
        find_buffers();
        find_geometries();
        if (geos.empty())
            fail("a reference file has no meshes (" + name + ")");
    }
    std::vector<uint8_t> buf_bytes(int i) const
    {
        const auto& b = bufs[size_t(i)];
        const size_t end = std::min(r.gfx.size(), b.gfx_off + b.bytes);
        return std::vector<uint8_t>(r.gfx.begin() + long(b.gfx_off), r.gfx.begin() + long(end));
    }
    Geometry geometry(size_t gi) const
    {
        const auto& g = geos.at(gi);
        const auto vb = buf_bytes(g.vb), ib = buf_bytes(g.ib);
        Geometry G;
        G.header = parse_blob(Bytes(vb));
        if (!G.header.ok)
            fail("a reference mesh is damaged (" + name + ")");
        G.nv = G.header.nv;
        const Bytes b(vb);
        G.pos.resize(G.nv);
        G.fields.resize(G.nv);
        for (size_t i = 0; i < G.nv; ++i) {
            const uint64_t w = b.u64(0x80 + 8 * i);
            G.fields[i] = unpack_fields(w);
            G.pos[i] = slots_to_model(decode_position(w, G.header.base, G.header.step), G.header.mode);
        }
        for (const auto& s : G.header.sections) {
            if (s.slot == 0)
                continue;
            const int bpv = fmt_size(s.fmt);
            if (!bpv)
                fail("a reference mesh has an unknown stream format (" + name + ")");
            const Bytes part = b.sub(s.off, size_t(bpv) * G.nv);
            G.raw[s.slot] = {s.fmt, std::vector<uint8_t>(part.p, part.p + part.n)};
        }
        if (auto n = G.stream(2)) {
            G.normal.resize(G.nv);
            for (size_t i = 0; i < G.nv; ++i)
                G.normal[i] = octa_decode(Bytes(*n).u32(4 * i));
        }
        if (auto u = G.stream(3)) {
            G.uv0.resize(G.nv);
            const int f = G.fmt(3);
            for (size_t i = 0; i < G.nv; ++i)
                if (f == 0x28)
                    G.uv0[i] = {float(int16_t(Bytes(*u).u16(4 * i))) / 8192.f, float(int16_t(Bytes(*u).u16(4 * i + 2))) / 8192.f};
                else if (f == 0x42)
                    G.uv0[i] = {Bytes(*u).f32(8 * i), Bytes(*u).f32(8 * i + 4)};
        }
        G.meshlets = parse_meshlets(Bytes(ib));
        G.tris = decode_meshlets(G.meshlets, G.nv);
        return G;
    }
    // the sorted joint tables, one per geometry in order (autokit.palettes)
    std::vector<Palette> palettes() const
    {
        const Bytes s = r.S();
        std::vector<size_t> sizes;
        for (const auto& g : geos)
            sizes.push_back(s.u16(g.record + 36));
        std::vector<Palette> rows;
        for (size_t off = 4; off + 28 < r.sys.size(); off += 8) {
            const size_t n = s.u16(off);
            if (std::find(sizes.begin(), sizes.end(), n) == sizes.end() || s.u32(off - 4) != 0x10001u || s.u16(off + 2) != 1)
                continue;
            const auto a = r.sys_off(s.u64(off + 20));
            if (!a || *a + 4 * n > r.sys.size() || !r.sys_off(s.u64(off + 4)) || !r.sys_off(s.u64(off + 12)))
                continue;
            bool sorted = n > 0;
            for (size_t i = 1; i < n && sorted; ++i)
                sorted = s.u32(*a + 4 * i) > s.u32(*a + 4 * (i - 1));
            if (sorted)
                rows.push_back({*a, n});
        }
        if (rows.size() != sizes.size())
            fail("the reference's joint tables have an unknown layout (" + name + ")");
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].n != sizes[i])
                fail("the reference's joint tables have an unknown layout (" + name + ")");
        return rows;
    }
    std::vector<uint32_t> palette_values(const Palette& p) const
    {
        std::vector<uint32_t> v(p.n);
        for (size_t i = 0; i < p.n; ++i)
            v[i] = r.S().u32(p.at + 4 * i);
        return v;
    }
    // A joint table may be longer than the reference's when everything that names its size is where it is in the game's own files. They
    // have tables of 1 to 199 joints (the clothes up to 153) in one layout: the number at +4 of the table's record and again in the low
    // byte of +32, the list at +24, and the number at +36 of the mesh. A joint is one byte in a point, so 255 is the end.
    bool is_record(size_t off, const Palette& p) const
    {
        const Bytes s = r.S();
        return off + 40 <= r.sys.size() && s.u32(off) == 0x10001u && s.u16(off + 4) == p.n && s.u16(off + 6) == 1 && r.sys_off(s.u64(off + 24)) == p.at &&
               r.sys[off + 32] == uint8_t(p.n);
    }
    bool may_grow() const
    {
        const auto rows = palettes();
        for (const auto& p : rows) {
            size_t named = 0;
            for (size_t off = 0; off + 40 <= r.sys.size(); off += 8)
                named += is_record(off, p);
            if (named != 1)
                return false;
        }
        return true;
    }
    // the same table for every mesh; a longer one gets a list of its own for each at the end of the system part
    void set_palettes(const std::vector<uint32_t>& table)
    {
        const auto rows = palettes();
        for (size_t i = 0; i < rows.size(); ++i) {
            const Palette& p = rows[i];
            size_t at = p.at;
            if (table.size() != p.n) {
                if (table.empty() || table.size() > 255 || !may_grow())
                    fail("internal: joint table size");
                size_t record = 0;
                while (!is_record(record, p))
                    record += 8;
                at = r.sys.size();
                r.sys.resize(at + align(4 * table.size(), 16), 0);
                put<uint16_t>(r.sys, record + 4, uint16_t(table.size()));
                put<uint64_t>(r.sys, record + 24, SYS_BASE + at);
                r.sys[record + 32] = uint8_t(table.size());
                put<uint16_t>(r.sys, geos[i].record + 36, uint16_t(table.size()));
            }
            for (size_t k = 0; k < table.size(); ++k)
                put<uint32_t>(r.sys, at + 4 * k, table[k]);
        }
    }
    // ---- edits
    struct Change {
        std::vector<uint8_t> vb, ib;
        size_t nv = 0;
        uint16_t n = 0;
        uint32_t ntri = 0, nremap = 0;
        Box box;
    };
    std::map<size_t, Change> changes;  // geometry -> new buffers

    // Serialise: decoded bytes (system + graphics) and the virtual size (writer.py Drawable.write)
    std::pair<std::vector<uint8_t>, size_t> write() const
    {
        std::vector<uint8_t> sys = r.sys;
        std::vector<int> items(bufs.size());
        std::iota(items.begin(), items.end(), 0);
        std::stable_sort(items.begin(), items.end(), [&](int a, int b) { return bufs[size_t(a)].gfx_off < bufs[size_t(b)].gfx_off; });
        std::map<int, std::vector<uint8_t>> data;
        for (int i : items)
            data[i] = buf_bytes(i);
        for (const auto& [gi, c] : changes) {
            data[geos[gi].vb] = c.vb;
            data[geos[gi].ib] = c.ib;
        }
        std::vector<size_t> sizes, hint;
        for (int i : items)
            sizes.push_back(data[i].size()), hint.push_back(bufs[size_t(i)].gfx_off);
        auto [offs, total] = pack_layout(sizes, hint);
        const auto pm = r.sys_off(Bytes(sys).u64(8));
        if (!pm || *pm + 10 > sys.size())
            fail("the reference has no page map (" + name + ")");
        const uint8_t orig_np = sys[*pm + 9];
        if (block_count(total) > orig_np)
            total = (total + 0xFFFF) & ~size_t(0xFFFF);
        sys[*pm + 9] = uint8_t(block_count(total));
        std::vector<uint8_t> gfx(total, 0);
        for (size_t k = 0; k < items.size(); ++k) {
            const auto& d = data[items[k]];
            if (offs[k] + d.size() > gfx.size())
                fail("internal: graphics layout");
            std::copy(d.begin(), d.end(), gfx.begin() + long(offs[k]));
            const size_t st = bufs[size_t(items[k])].struct_off;
            put<uint32_t>(sys, st + 0x08, uint32_t(d.size() / 4));
            put<uint64_t>(sys, st + 0x18, GFX_BASE + offs[k]);
        }
        std::vector<std::pair<Box, Box>> boxes;  // (old, new) per changed geometry
        std::vector<Box> old_boxes;
        for (size_t gi = 0; gi < geos.size(); ++gi) {
            const Geometry G = geometry(gi);
            old_boxes.push_back(box_of(G.pos.begin(), G.pos.end()));
        }
        for (const auto& [gi, c] : changes) {
            const auto& g = geos[gi];
            const Blob h = parse_blob(Bytes(c.vb));
            const auto decl = r.sys_off(Bytes(sys).u64(bufs[size_t(g.vb)].struct_off + 0x40));
            if (!decl || *decl + DECL_TAIL + 4 > sys.size())
                fail("the reference has no vertex declaration (" + name + ")");
            for (const auto& s : h.sections) {
                const int d = decl_slot(s.slot);
                if (d < 0)
                    fail("the reference uses an unknown vertex stream (" + name + ")");
                put<uint32_t>(sys, *decl + 4 * size_t(d), uint32_t(s.off));
            }
            const uint32_t tail = Bytes(sys).u32(*decl + DECL_TAIL);
            put<uint32_t>(sys, *decl + DECL_TAIL, uint32_t(c.nv << 10) | (tail & 0x3FF));
            if (c.ntri > 0xFFFF || c.n > 0xFFFF)
                fail("a garment level has more than 65,535 triangles: choose fewer meshes");
            put<uint16_t>(sys, g.holder + 0x08, c.n);
            put<uint16_t>(sys, g.holder + 0x0A, uint16_t(c.ntri));
            put<uint32_t>(sys, g.holder + 0x0C, c.nremap << 8);
        }
        if (!changes.empty()) {
            update_bounds(sys, old_boxes);
            write_tilted(sys);
        }
        std::vector<uint8_t> out = std::move(sys);
        const size_t virt = out.size();
        out.insert(out.end(), gfx.begin(), gfx.end());
        return {out, virt};
    }

    static size_t align(size_t x, size_t a) { return (x + a - 1) / a * a; }
    static int block_count(size_t n) { return int(bool(n & 0x7FFF0000)) + int(bool(n & 0xFFF0)); }
    // the game's own packer order (writer.py pack_layout)
    static std::pair<std::vector<size_t>, size_t> pack_layout(const std::vector<size_t>& sizes, const std::vector<size_t>& hint)
    {
        const size_t n = sizes.size();
        std::vector<size_t> order(n);
        std::iota(order.begin(), order.end(), size_t(0));
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            const size_t sa = align(sizes[a], 16), sb = align(sizes[b], 16);
            return sa != sb ? sa > sb : hint[a] < hint[b];
        });
        std::vector<size_t> seq(n, 0);
        size_t pos = 0;
        for (size_t i : order)
            seq[i] = align(pos, 16), pos = seq[i] + sizes[i];
        const size_t T = align(pos, 16), B = T & 0xFFFF0000u;
        bool crossing = false;
        for (size_t i : order)
            crossing |= B && seq[i] < B && B < seq[i] + sizes[i];
        if (!crossing)
            return {seq, T};
        std::vector<size_t> offs(n, SIZE_MAX);
        std::vector<size_t> pending(order.begin(), order.end());
        pos = 0;
        while (!pending.empty()) {
            const size_t i = pending.front();
            const size_t start = align(pos, 16);
            if (start < B && B < start + sizes[i]) {
                for (size_t k = 1; k < pending.size();) {
                    const size_t j = pending[k];
                    const size_t s2 = align(pos, 16);
                    if (s2 + sizes[j] <= B) {
                        offs[j] = s2;
                        pos = s2 + sizes[j];
                        pending.erase(pending.begin() + long(k));
                    } else
                        ++k;
                }
                pos = B;
                continue;
            }
            offs[i] = start;
            pos = start + sizes[i];
            pending.erase(pending.begin());
        }
        const size_t T2 = align(pos, 16);
        if ((T2 & 0xFFFF0000u) == B)
            return {offs, T2};
        return {seq, align(T, 0x10000)};
    }
    // Mesh -> where its tilted box lies: {low x y z 0, high x y z 0, three axes x y z 0}, 0x50 bytes. The drawable's
    // extension (+0xB0) points at them (+0x40) and holds their number (u16 +0x48), in the order of the levels and their
    // models. A corner is the least or greatest of axis . point. From about 15 m on the game draws a mesh squeezed into
    // its box, so the carrier's own box would fold up sleeves and skirts. Layout and the effect in game: VicePeds (MIT,
    // NOTICE-vicepeds.md); the rule holds on our carrier and body files within 0.01 mm.
    std::map<size_t, size_t> tilted_boxes() const
    {
        const Bytes s = r.S();
        using Spot = std::optional<size_t>;
        auto at = [&](Spot o) -> Spot {
            if (!o || *o + 8 > r.sys.size())
                return {};
            return r.sys_off(s.u64(*o));
        };
        auto plus = [](Spot o, size_t n) { return o ? Spot(*o + n) : o; };
        auto u16 = [&](size_t o) { return o + 2 <= r.sys.size() ? size_t(s.u16(o)) : size_t(0); };
        const Spot root = at(at(size_t(0x30))), ext = at(plus(root, 0xB0)), first = at(plus(ext, 0x40));
        if (!first)
            return {};
        const size_t many = u16(*ext + 0x48);
        if (*first + many * 0x50 > r.sys.size())
            return {};
        std::map<size_t, size_t> out;
        size_t k = 0;
        for (size_t lod = 0x50; lod < 0x70; lod += 8) {
            const Spot level = at(*root + lod), models = at(level);
            for (size_t i = 0; models && i < u16(*level + 8); ++i) {
                const Spot model = at(*models + 8 * i), table = at(plus(model, 8));
                if (!table)
                    return {};
                for (size_t j = 0; j < u16(*model + 0x10); ++j, ++k) {
                    const Spot g = at(*table + 8 * j);
                    size_t gi = 0;
                    while (gi < geos.size() && !(g && geos[gi].record == *g + 8))
                        ++gi;
                    if (gi == geos.size())
                        return {};
                    out[gi] = *first + 0x50 * k;
                }
            }
        }
        return k == many ? out : std::map<size_t, size_t>{};
    }
    void write_tilted(std::vector<uint8_t>& sys) const
    {
        const auto where = tilted_boxes();
        for (const auto& [gi, c] : changes)
            if (const auto it = where.find(gi); it != where.end()) {
                const float box[20] = {c.box.lo[0], c.box.lo[1], c.box.lo[2], 0, c.box.hi[0], c.box.hi[1], c.box.hi[2], 0,
                                       1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
                memcpy(&sys[it->second], box, sizeof box);
            }
    }
    // grow (never shrink) every stored box covering a changed geometry; also the drawable record (writer.py update_bounds)
    void update_bounds(std::vector<uint8_t>& sys, const std::vector<Box>& old) const
    {
        const double tol = 2e-4;
        std::map<size_t, Box> nw;
        for (const auto& [gi, c] : changes)
            nw[gi] = c.box;
        auto rf = [&](size_t o) {
            float f;
            memcpy(&f, &sys[o], 4);
            return double(f);
        };
        for (size_t o = 0; o + 32 <= sys.size(); o += 16) {
            double v[8];
            bool fin = true;
            for (int k = 0; k < 8; ++k)
                v[k] = rf(o + 4 * size_t(k)), fin &= std::isfinite(v[k]);
            if (!fin || !(v[3] == v[0] && v[7] == v[4]) || !(v[0] < v[4] && v[1] < v[5] && v[2] < v[6]))
                continue;
            std::vector<size_t> S;
            for (size_t g = 0; g < old.size(); ++g) {
                bool in = true;
                for (int k = 0; k < 3; ++k)
                    in &= double(old[g].lo[size_t(k)]) >= v[k] - tol && double(old[g].hi[size_t(k)]) <= v[4 + k] + tol;
                if (in)
                    S.push_back(g);
            }
            if (S.empty())
                continue;
            double ulo[3] = {1e30, 1e30, 1e30}, uhi[3] = {-1e30, -1e30, -1e30};
            for (size_t g : S)
                for (int k = 0; k < 3; ++k)
                    ulo[k] = std::min(ulo[k], double(old[g].lo[size_t(k)])), uhi[k] = std::max(uhi[k], double(old[g].hi[size_t(k)]));
            bool same = true;
            for (int k = 0; k < 3; ++k)
                same &= std::fabs(ulo[k] - v[k]) < tol && std::fabs(uhi[k] - v[4 + k]) < tol;
            if (!same)
                continue;
            bool any = false;
            double nlo[3] = {v[0], v[1], v[2]}, nhi[3] = {v[4], v[5], v[6]};
            for (size_t g : S)
                if (auto it = nw.find(g); it != nw.end()) {
                    any = true;
                    for (int k = 0; k < 3; ++k)
                        nlo[k] = std::min(nlo[k], double(it->second.lo[size_t(k)])), nhi[k] = std::max(nhi[k], double(it->second.hi[size_t(k)]));
                }
            if (!any)
                continue;
            const float out[8] = {float(nlo[0]), float(nlo[1]), float(nlo[2]), float(nlo[0]), float(nhi[0]), float(nhi[1]), float(nhi[2]), float(nhi[0])};
            memcpy(&sys[o], out, 32);
        }
        if (nw.empty())
            return;
        double alo[3] = {1e30, 1e30, 1e30}, ahi[3] = {-1e30, -1e30, -1e30}, olo[3] = {1e30, 1e30, 1e30}, ohi[3] = {-1e30, -1e30, -1e30};
        for (size_t g = 0; g < old.size(); ++g) {
            const Box& b = nw.count(g) ? nw[g] : old[g];
            for (int k = 0; k < 3; ++k) {
                alo[k] = std::min(alo[k], double(b.lo[size_t(k)])), ahi[k] = std::max(ahi[k], double(b.hi[size_t(k)]));
                olo[k] = std::min(olo[k], double(old[g].lo[size_t(k)])), ohi[k] = std::max(ohi[k], double(old[g].hi[size_t(k)]));
            }
        }
        for (size_t o = 0; o + 48 <= sys.size(); o += 16) {
            double f[12];
            bool fin = true;
            for (int k = 0; k < 12; ++k)
                f[k] = rf(o + 4 * size_t(k)), fin &= std::isfinite(f[k]);
            if (!fin || f[7] != 0 || f[11] != 0 || f[3] <= 0)
                continue;
            for (double dz : {1.0, 0.0}) {
                bool match = true;
                for (int k = 0; k < 3; ++k) {
                    const double sh = k == 2 ? dz : 0;
                    match &= std::fabs(f[4 + k] - (olo[k] + sh)) < 1e-3 && std::fabs(f[8 + k] - (ohi[k] + sh)) < 1e-3;
                }
                if (!match)
                    continue;
                double nlo[3], nhi[3];
                bool unchanged = true;
                for (int k = 0; k < 3; ++k) {
                    const double sh = k == 2 ? dz : 0;
                    nlo[k] = std::min(f[4 + k], alo[k] + sh), nhi[k] = std::max(f[8 + k], ahi[k] + sh);
                    unchanged &= nlo[k] == f[4 + k] && nhi[k] == f[8 + k];
                }
                if (unchanged)
                    break;
                const double cx = (nlo[0] + nhi[0]) / 2, cy = (nlo[1] + nhi[1]) / 2, cz = (nlo[2] + nhi[2]) / 2;
                const double diag = std::sqrt((nhi[0] - nlo[0]) * (nhi[0] - nlo[0]) + (nhi[1] - nlo[1]) * (nhi[1] - nlo[1]) + (nhi[2] - nlo[2]) * (nhi[2] - nlo[2]));
                const double rr = std::max(f[3], diag / 2);
                const float out[12] = {float(cx), float(cy), float(cz), float(rr), float(nlo[0]), float(nlo[1]), float(nlo[2]), 0.f,
                                       float(nhi[0]), float(nhi[1]), float(nhi[2]), 0.f};
                memcpy(&sys[o], out, 48);
                break;
            }
        }
    }

private:
    void find_buffers()
    {
        const Bytes s = r.S();
        size_t p = 0;
        while (p + 0x20 <= r.sys.size()) {
            const uint64_t ptr = s.u64(p + 0x18);
            const uint16_t k = s.u16(p + 0x0E);
            if ((ptr >> 28) == 6 && s.u16(p + 0x0C) == 4 && (k == 8 || k == 9)) {
                if (const auto go = r.gfx_off(ptr)) {
                    Buffer b;
                    b.struct_off = p, b.gfx_off = *go, b.bytes = size_t(s.u32(p + 8)) * 4, b.flags = s.u32(p + 0x10), b.kind = k;
                    const size_t end = std::min(r.gfx.size(), *go + b.bytes);
                    b.blob = parse_blob(Bytes(r.gfx.data() + *go, end - *go));
                    bufs.push_back(b);
                    p += 0x20;
                    continue;
                }
            }
            p += 8;
        }
    }
    void find_geometries()
    {
        const Bytes s = r.S();
        auto target = [&](uint64_t ptr) -> int {
            const auto o = r.sys_off(ptr);
            if (!o)
                return -1;
            for (size_t i = 0; i < bufs.size(); ++i)
                if (bufs[i].struct_off == *o)
                    return int(i);
            return -1;
        };
        std::map<int, GeomRef> out;
        for (size_t o = 0; o + 0x40 <= r.sys.size(); o += 8) {
            const int vb = target(s.u64(o));
            if (vb < 0 || !bufs[size_t(vb)].blob.ok || out.count(vb))
                continue;
            const auto holder = r.sys_off(s.u64(o + 0x38));
            if (!holder || *holder + 0x10 > r.sys.size())
                continue;
            const int ib = target(s.u64(*holder));
            if (ib >= 0 && !bufs[size_t(ib)].blob.ok)
                out[vb] = GeomRef{vb, ib, o, *holder};
        }
        for (auto& [k, g] : out)
            geos.push_back(g);
    }
};

// 16-byte RSC8 header of a loose resource (writer.py rsc8_header: stored raw, version 0x1F..)
inline std::vector<uint8_t> rsc8_header(size_t virt, size_t phys)
{
    if (virt % 16 || phys % 16)
        fail("internal: block sizes");
    const uint32_t w0 = uint32_t(virt) | 0xB, w1 = uint32_t(phys) | 0x1;
    const uint32_t ver = (0x1Fu << 8) | ((w0 & 0xF) << 4) | (w1 & 0xF);
    std::vector<uint8_t> h{'R', 'S', 'C', '8'};
    push<uint32_t>(h, ver);
    push<uint32_t>(h, w0);
    push<uint32_t>(h, w1);
    return h;
}
inline std::vector<uint8_t> loose_file(const std::vector<uint8_t>& decoded, size_t virt)
{
    auto out = rsc8_header(virt, decoded.size() - virt);
    out.insert(out.end(), decoded.begin(), decoded.end());
    return out;
}
// the one embedded base name hash, src -> dst (cleanvest.rename); returns its offset in the system block
inline size_t rename(std::vector<uint8_t>& decoded, size_t virt, const std::string& src, const std::string& dst)
{
    auto key = [](const std::string& n) { return joaat(split(n, '+')[0]); };
    const uint32_t old = key(src), now = key(dst);
    size_t found = SIZE_MAX;
    int count = 0;
    for (size_t o = 0; o + 4 <= virt; ++o)
        if (!memcmp(&decoded[o], &old, 4)) {
            ++count;
            found = o;
        }
    if (count != 1)
        fail("the reference's embedded name is missing or ambiguous (" + src + ")");
    memcpy(&decoded[found], &now, 4);
    return found;
}
// the offset of the base hash in a loose file, header included (autokit.base_offset)
inline long long base_offset(const std::vector<uint8_t>& file, const std::string& stem)
{
    const uint32_t key = joaat(split(stem, '+')[0]);
    long long at = -1;
    int count = 0;
    const size_t virt = file.size() >= 16 ? (Bytes(file).u32(8) & 0x7ffffff0u) : 0;
    for (size_t o = 16; o + 4 <= file.size() && o + 4 <= 16 + virt; ++o)
        if (!memcmp(&file[o], &key, 4))
            ++count, at = (long long)o;
    return count == 1 ? at : -1;
}

}  // namespace mgs::zdd
