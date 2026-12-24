// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: the private F5 preview. A small software rasteriser draws the fitted garment in its region
// colours over a grey copy of the body. Nothing in the game world is touched until the player equips it.
#pragma once
#include "gs_fitfile.hpp"

namespace mgs::preview {

struct Image {
    int w = 0, h = 0;
    std::vector<uint32_t> bgra;  // premultiplied, 0 = transparent
};
struct View {
    float yaw = 20;      // degrees: 0 the front
    float pitch = 8;     // degrees: from above
    bool body = true;
    int highlight = -1;  // a region drawn with a light outline tint, -1 none
};

inline void render(const Fitted& f, const std::vector<V3>& garment_pos, const View& view, Image& out, int w = 320, int h = 400)
{
    out.w = w, out.h = h;
    out.bgra.assign(size_t(w) * h, 0);
    std::vector<float> depth(size_t(w) * h, std::numeric_limits<float>::max());
    const float ya = view.yaw * 3.14159265f / 180.f, pa = view.pitch * 3.14159265f / 180.f;
    // camera: looks along +y (at the front of the body, which faces -y), turned about z, then tilted
    auto cam = [&](const V3& p) {
        const float x = p[0] * std::cos(ya) - p[1] * std::sin(ya), y = p[0] * std::sin(ya) + p[1] * std::cos(ya);
        const float z = p[2];
        return V3{x, y * std::cos(pa) + z * std::sin(pa), -y * std::sin(pa) + z * std::cos(pa)};  // (screen x, depth, screen up)
    };
    Box frame;
    for (const auto& p : garment_pos)
        frame.add(cam(p));
    if (frame.empty())
        return;
    // some of the body around the garment
    const V3 grow{std::max(0.08f, frame.size()[0] * 0.25f), 0, std::max(0.10f, frame.size()[2] * 0.20f)};
    frame.lo = sub(frame.lo, grow), frame.hi = add(frame.hi, grow);
    const float scale = std::min(float(w) / std::max(1e-3f, frame.size()[0]), float(h) / std::max(1e-3f, frame.size()[2])) * 0.94f;
    const V3 c = frame.centre();
    auto screen = [&](const V3& p, float& sx, float& sy, float& sz) {
        const V3 q = cam(p);
        sx = float(w) / 2 + (q[0] - c[0]) * scale;
        sy = float(h) / 2 - (q[2] - c[2]) * scale;
        sz = q[1];
    };
    const V3 light = unit(V3{-0.35f, -0.8f, 0.55f});
    auto shade = [&](const V3& a, const V3& b, const V3& cc, const std::array<uint8_t, 3>& rgb, uint8_t alpha) -> uint32_t {
        const V3 n = unit(cross(sub(b, a), sub(cc, a)));  // double sided: either face is lit alike
        const float lit = 0.38f + 0.62f * std::max(0.f, std::fabs(dot(n, light)));
        const uint32_t r = uint32_t(std::clamp(rgb[0] * lit, 0.f, 255.f)), g = uint32_t(std::clamp(rgb[1] * lit, 0.f, 255.f)),
                       bl = uint32_t(std::clamp(rgb[2] * lit, 0.f, 255.f));
        return (uint32_t(alpha) << 24) | (r * alpha / 255) << 16 | (g * alpha / 255) << 8 | (bl * alpha / 255);
    };
    auto tri = [&](const V3& a, const V3& b, const V3& cc, uint32_t colour) {
        float x[3], y[3], z[3];
        screen(a, x[0], y[0], z[0]);
        screen(b, x[1], y[1], z[1]);
        screen(cc, x[2], y[2], z[2]);
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        if (std::fabs(area) < 1e-6f)
            return;
        auto clampx = [&](float v) { return std::isfinite(v) ? std::clamp(v, -1.f, float(w)) : -1.f; };
        auto clampy = [&](float v) { return std::isfinite(v) ? std::clamp(v, -1.f, float(h)) : -1.f; };
        const int x0 = std::max(0, int(std::floor(clampx(std::min({x[0], x[1], x[2]}))))), x1 = std::min(w - 1, int(std::ceil(clampx(std::max({x[0], x[1], x[2]})))));
        const int y0 = std::max(0, int(std::floor(clampy(std::min({y[0], y[1], y[2]}))))), y1 = std::min(h - 1, int(std::ceil(clampy(std::max({y[0], y[1], y[2]})))));
        for (int py = y0; py <= y1; ++py)
            for (int px = x0; px <= x1; ++px) {
                const float fx = float(px) + 0.5f, fy = float(py) + 0.5f;
                const float w0 = ((x[1] - fx) * (y[2] - fy) - (x[2] - fx) * (y[1] - fy)) / area;
                const float w1 = ((x[2] - fx) * (y[0] - fy) - (x[0] - fx) * (y[2] - fy)) / area;
                const float w2 = 1 - w0 - w1;
                if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f)
                    continue;
                const float d = w0 * z[0] + w1 * z[1] + w2 * z[2];
                const size_t at = size_t(py) * w + size_t(px);
                if (d < depth[at]) {
                    depth[at] = d;
                    out.bgra[at] = colour;
                }
            }
    };
    if (view.body && !f.body_pos.empty()) {
        const std::array<uint8_t, 3> grey{150, 146, 142};
        for (size_t t = 0; t + 2 < f.body_idx.size(); t += 3) {
            const V3 &a = f.body_pos[f.body_idx[t]], &b = f.body_pos[f.body_idx[t + 1]], &cc = f.body_pos[f.body_idx[t + 2]];
            tri(a, b, cc, shade(a, b, cc, grey, 255));
        }
    }
    for (size_t t = 0; t + 2 < f.idx.size(); t += 3) {
        const uint32_t ia = f.idx[t], ib = f.idx[t + 1], ic = f.idx[t + 2];
        const uint8_t r = f.region[ia];
        std::array<uint8_t, 3> rgb = r < f.colours.size() ? f.colours[r] : std::array<uint8_t, 3>{200, 200, 200};
        if (view.highlight >= 0 && r == view.highlight)
            for (auto& x : rgb)
                x = uint8_t(std::min(255, x + 60));
        tri(garment_pos[ia], garment_pos[ib], garment_pos[ic], shade(garment_pos[ia], garment_pos[ib], garment_pos[ic], rgb, 255));
    }
}

// BGRA premultiplied -> RGBA for a PNG
inline std::vector<uint8_t> to_png(const Image& im)
{
    std::vector<uint8_t> rgba(size_t(im.w) * im.h * 4);
    for (size_t i = 0; i < im.bgra.size(); ++i) {
        const uint32_t p = im.bgra[i];
        const uint32_t a = p >> 24;
        auto un = [&](uint32_t v) { return uint8_t(a ? std::min<uint32_t>(255, v * 255 / a) : 0); };
        rgba[i * 4] = un((p >> 16) & 255), rgba[i * 4 + 1] = un((p >> 8) & 255), rgba[i * 4 + 2] = un(p & 255), rgba[i * 4 + 3] = uint8_t(a);
    }
    return image::png_write(uint32_t(im.w), uint32_t(im.h), rgba.data());
}

}  // namespace mgs::preview
