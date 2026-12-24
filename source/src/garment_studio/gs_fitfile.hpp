// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: a fitted garment on disk (fit.mgf). The same file feeds the F5 preview and the kit, so the
// preview shows the geometry and colours that are equipped. Little endian, CRC-32 at the end, every count bounded.
#pragma once
#include "gs_plan.hpp"

namespace mgs {

constexpr uint32_t MGF_VERSION = 2;  // 1: a point follows at most 4 joints (0.42.1 and before, and every garment made without every_joint)
constexpr uint32_t MGF_MAX_VERTICES = 65535, MGF_MAX_TRIANGLES = 65535, MGF_MAX_BODY = 200000;

struct Fitted {
    int sex = 2;
    Kind kind = Kind::Top;
    bool posed = false, real_body = false;
    std::vector<V3> pos, nrm;
    std::vector<V2> uv;
    std::vector<uint8_t> region;
    std::vector<uint32_t> weld;
    bool every_joint = false;  // it follows every joint of the skin under it (body::Body::muscles): up to 8 a point, and its kit lists them all
    std::vector<std::array<uint32_t, body::INFLUENCES>> joint;
    std::vector<std::array<float, body::INFLUENCES>> weight;
    std::vector<uint32_t> idx;
    std::vector<std::array<uint8_t, 3>> auto_colours;  // per region, from the source
    std::vector<std::array<uint8_t, 3>> colours;       // per region, with the player's choices
    std::vector<float> region_area;
    fit::Adjust adjust;                                 // the adjustments in these positions
    V3 centre{0, 0, 0};                                 // the garment's middle before the adjustments
    // a light copy of the body for the preview
    std::vector<V3> body_pos;
    std::vector<uint32_t> body_idx;
    size_t triangles() const { return idx.size() / 3; }
};

inline std::vector<uint8_t> mgf_write(const Fitted& f)
{
    if (f.pos.size() > MGF_MAX_VERTICES || f.triangles() > MGF_MAX_TRIANGLES || f.colours.size() > 8 || f.body_pos.size() > MGF_MAX_BODY)
        fail("internal: fitted garment too large");
    std::vector<uint8_t> d{'M', 'G', 'F', '1'};
    const size_t influences = f.every_joint ? body::INFLUENCES : 4;
    push<uint32_t>(d, f.every_joint ? MGF_VERSION : 1);
    push<uint32_t>(d, uint32_t(f.sex));
    push<uint32_t>(d, uint32_t(f.kind));
    push<uint32_t>(d, uint32_t(f.posed) | uint32_t(f.real_body) << 1);
    push<uint32_t>(d, uint32_t(f.pos.size()));
    push<uint32_t>(d, uint32_t(f.triangles()));
    push<uint32_t>(d, uint32_t(f.colours.size()));
    push<uint32_t>(d, uint32_t(f.body_pos.size()));
    push<uint32_t>(d, uint32_t(f.body_idx.size() / 3));
    for (float v : {f.adjust.size, f.adjust.width, f.adjust.depth, f.adjust.length, f.adjust.offset[0], f.adjust.offset[1], f.adjust.offset[2],
                    f.adjust.yaw, f.adjust.pitch, f.adjust.roll, f.centre[0], f.centre[1], f.centre[2]})
        push<float>(d, v);
    for (size_t v = 0; v < f.pos.size(); ++v) {
        for (int k = 0; k < 3; ++k)
            push<float>(d, f.pos[v][size_t(k)]);
        for (int k = 0; k < 3; ++k)
            push<float>(d, f.nrm[v][size_t(k)]);
        push<float>(d, f.uv[v][0]);
        push<float>(d, f.uv[v][1]);
        push<uint8_t>(d, f.region[v]);
        push<uint32_t>(d, f.weld[v]);
        for (size_t k = 0; k < influences; ++k)
            push<uint32_t>(d, f.joint[v][k]);
        for (size_t k = 0; k < influences; ++k)
            push<float>(d, f.weight[v][k]);
    }
    for (uint32_t i : f.idx)
        push<uint32_t>(d, i);
    for (size_t r = 0; r < f.colours.size(); ++r) {
        for (int k = 0; k < 3; ++k)
            push<uint8_t>(d, f.auto_colours[r][size_t(k)]);
        for (int k = 0; k < 3; ++k)
            push<uint8_t>(d, f.colours[r][size_t(k)]);
        push<float>(d, r < f.region_area.size() ? f.region_area[r] : 0.f);
    }
    for (const auto& p : f.body_pos)
        for (int k = 0; k < 3; ++k)
            push<float>(d, p[size_t(k)]);
    for (uint32_t i : f.body_idx)
        push<uint32_t>(d, i);
    push<uint32_t>(d, crc32(d.data(), d.size()));
    return d;
}

inline Fitted mgf_read(const std::vector<uint8_t>& d)
{
    const Bytes b(d);
    if (d.size() < 16 + 4 || memcmp(d.data(), "MGF1", 4) || b.u32(4) < 1 || b.u32(4) > MGF_VERSION)
        fail("the fitted garment file is not one of this version");
    if (crc32(d.data(), d.size() - 4) != b.u32(d.size() - 4))
        fail("the fitted garment file is damaged");
    Fitted f;
    f.every_joint = b.u32(4) > 1;
    const size_t influences = f.every_joint ? body::INFLUENCES : 4;
    size_t at = 8;
    auto u32 = [&]() { const uint32_t v = b.u32(at); at += 4; return v; };
    auto f32 = [&]() {
        const float v = b.f32(at);
        at += 4;
        if (!std::isfinite(v))
            fail("the fitted garment file is damaged");
        return v;
    };
    f.sex = int(u32());
    const uint32_t kind = u32(), flags = u32(), nv = u32(), nt = u32(), nr = u32(), nbv = u32(), nbt = u32();
    if ((f.sex != 1 && f.sex != 2) || kind >= uint32_t(Kind::Count) || nv > MGF_MAX_VERTICES || nt > MGF_MAX_TRIANGLES || nr > 8 || !nr ||
        nbv > MGF_MAX_BODY || nbt > 2 * MGF_MAX_BODY)
        fail("the fitted garment file is damaged");
    f.kind = Kind(kind);
    f.posed = flags & 1, f.real_body = flags & 2;
    float* adj[] = {&f.adjust.size, &f.adjust.width, &f.adjust.depth, &f.adjust.length, &f.adjust.offset[0], &f.adjust.offset[1], &f.adjust.offset[2],
                    &f.adjust.yaw, &f.adjust.pitch, &f.adjust.roll, &f.centre[0], &f.centre[1], &f.centre[2]};
    for (float* x : adj)
        *x = f32();
    const size_t need = size_t(nv) * (24 + 8 + 1 + 4 + 8 * influences) + size_t(nt) * 12 + size_t(nr) * 10 + size_t(nbv) * 12 + size_t(nbt) * 12 + 4;
    if (d.size() - at != need)
        fail("the fitted garment file is damaged (size)");
    f.pos.resize(nv), f.nrm.resize(nv), f.uv.resize(nv), f.region.resize(nv), f.weld.resize(nv), f.joint.resize(nv), f.weight.resize(nv);
    for (uint32_t v = 0; v < nv; ++v) {
        for (int k = 0; k < 3; ++k)
            f.pos[v][size_t(k)] = f32();
        for (int k = 0; k < 3; ++k)
            f.nrm[v][size_t(k)] = f32();
        f.uv[v][0] = f32(), f.uv[v][1] = f32();
        f.region[v] = b.u8(at++);
        if (f.region[v] >= nr)
            fail("the fitted garment file is damaged (region)");
        f.weld[v] = u32();
        for (size_t k = 0; k < influences; ++k)
            f.joint[v][k] = u32();
        for (size_t k = 0; k < influences; ++k)
            f.weight[v][k] = f32();
    }
    f.idx.resize(size_t(nt) * 3);
    for (auto& i : f.idx) {
        i = u32();
        if (i >= nv)
            fail("the fitted garment file is damaged (triangle)");
    }
    f.colours.resize(nr), f.auto_colours.resize(nr), f.region_area.resize(nr);
    for (uint32_t r = 0; r < nr; ++r) {
        for (int k = 0; k < 3; ++k)
            f.auto_colours[r][size_t(k)] = b.u8(at++);
        for (int k = 0; k < 3; ++k)
            f.colours[r][size_t(k)] = b.u8(at++);
        f.region_area[r] = f32();
    }
    f.body_pos.resize(nbv);
    for (auto& p : f.body_pos)
        for (int k = 0; k < 3; ++k)
            p[size_t(k)] = f32();
    f.body_idx.resize(size_t(nbt) * 3);
    for (auto& i : f.body_idx) {
        i = u32();
        if (i >= nbv)
            fail("the fitted garment file is damaged (body)");
    }
    return f;
}

// The F5 preview while a slider moves: the last exact fit with the new adjustments applied in place of the old.
// Approximate (the clearance push of the old fit stays); the exact fit follows from the converter.
inline void readjust(std::vector<V3>& pos, const V3& centre, const fit::Adjust& from, const fit::Adjust& to)
{
    const V3 s0{from.size * from.width, from.size * from.depth, from.size * from.length};
    const V3 s1{to.size * to.width, to.size * to.depth, to.size * to.length};
    const M3 r0 = rot_euler(from.yaw, from.pitch, from.roll), r1 = rot_euler(to.yaw, to.pitch, to.roll);
    for (auto& p : pos) {
        V3 d = sub(sub(p, from.offset), centre);
        d = {dot(V3{r0[0][0], r0[1][0], r0[2][0]}, d), dot(V3{r0[0][1], r0[1][1], r0[2][1]}, d), dot(V3{r0[0][2], r0[1][2], r0[2][2]}, d)};  // transpose
        for (int k = 0; k < 3; ++k)
            d[size_t(k)] = d[size_t(k)] / std::max(1e-3f, s0[size_t(k)]) * s1[size_t(k)];
        p = add(add(centre, turned(r1, d)), to.offset);
    }
}

}  // namespace mgs
