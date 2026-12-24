// SPDX-License-Identifier: GPL-3.0-only
// Contains code adapted from Vice City Studio (DVS-code, https://github.com/DVS-code/Vice-City-Studio, commit
// a4d5a7ef85ecdc10bc4aae551194da0930841b69, backend/src/garment.rs), GPL-3.0. See NOTICE-vicecitystudio.md.
// Modmee Garment Studio: the source's colours gathered into at most eight fabric regions. Ported from Vice City
// Studio's garment.rs (refine, colour_of, seen, paint; DVS-code, GPL-3.0): each triangle gets the colour its picture
// has there, triangles over which the picture changes are split first, and the colours are clustered as the eye
// tells them apart (Oklab). The game paints a garment by up to eight sub-materials, so a region is one colour: no
// texture detail is transferred.
#pragma once
#include "gs_garment.hpp"

namespace mgs::colour {

constexpr size_t MAX_REGIONS = 8;
constexpr float CLOSE = 0.0056f;  // colours nearer than this (squared, Oklab) are the same

inline V3 seen(const std::array<uint8_t, 3>& c)
{
    float l[3];
    for (int k = 0; k < 3; ++k) {
        const float v = c[size_t(k)] / 255.f;
        l[k] = v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
    }
    const float q0 = std::cbrt(0.41222147f * l[0] + 0.53633255f * l[1] + 0.051445995f * l[2]);
    const float q1 = std::cbrt(0.2119035f * l[0] + 0.6806995f * l[1] + 0.10739696f * l[2]);
    const float q2 = std::cbrt(0.08830246f * l[0] + 0.28171885f * l[1] + 0.6299787f * l[2]);
    return {0.21045426f * q0 + 0.7936178f * q1 - 0.004072047f * q2, 1.9779985f * q0 - 2.4285922f * q1 + 0.4505937f * q2,
            0.025904037f * q0 + 0.78277177f * q1 - 0.80867577f * q2};
}

struct Input {
    const std::vector<image::Picture>* pictures = nullptr;
    const std::vector<image::Picture>* large = nullptr;  // the same ones as fine as they are worth keeping (empty: no finer)
    std::vector<int> picture_of_part;                    // part -> picture (-1)
    std::vector<std::array<uint8_t, 3>> colour_of_part;  // part -> sRGB material colour
};

inline const image::Picture* picture(const Work& w, const Input& in, uint32_t v, bool large = false)
{
    const int p = w.part[v] < in.picture_of_part.size() ? in.picture_of_part[w.part[v]] : -1;
    if (large && p >= 0 && w.any_uv && in.large && size_t(p) < in.large->size() && !(*in.large)[size_t(p)].px.empty())
        return &(*in.large)[size_t(p)];
    return p >= 0 && w.any_uv && in.pictures && size_t(p) < in.pictures->size() ? &(*in.pictures)[size_t(p)] : nullptr;
}

// what the points of a triangle are painted, at a place inside it (white: not painted)
inline V3 tint_at(const Work& w, const uint32_t* T, const float* b)
{
    V3 c{0, 0, 0};
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k)
            c[size_t(k)] += b[i] * w.tint[T[i]][size_t(k)] / 255.f;
    return c;
}

// the colour of a triangle from its picture at seven places (with alpha: see-through texels lend no colour)
inline std::array<uint8_t, 3> colour_of(const Work& w, const Input& in, size_t t)
{
    const uint32_t a = w.idx[t * 3];
    auto base = in.colour_of_part[w.part[a]];
    const image::Picture* pic = picture(w, in, a);
    if (!w.tint.empty()) {
        static const float MIDDLE[3] = {1.f / 3, 1.f / 3, 1.f / 3};
        const V3 c = tint_at(w, &w.idx[t * 3], MIDDLE);
        for (int k = 0; k < 3; ++k)
            base[size_t(k)] = uint8_t(std::clamp(int(std::lround(base[size_t(k)] * c[size_t(k)])), 0, 255));
    }
    if (!pic)
        return base;
    static const float AT[7][3] = {{0.34f, 0.33f, 0.33f}, {0.6f, 0.2f, 0.2f}, {0.2f, 0.6f, 0.2f}, {0.2f, 0.2f, 0.6f},
                                   {0.45f, 0.45f, 0.1f}, {0.1f, 0.45f, 0.45f}, {0.45f, 0.1f, 0.45f}};
    double sum[3] = {0, 0, 0}, alpha = 0;
    for (const auto& b : AT) {
        float u = 0, v = 0;
        for (int i = 0; i < 3; ++i)
            u += w.uv[w.idx[t * 3 + size_t(i)]][0] * b[i], v += w.uv[w.idx[t * 3 + size_t(i)]][1] * b[i];
        const auto c = pic->at(u, v);
        for (int k = 0; k < 3; ++k)
            sum[k] += double(c[size_t(k)]) * c[3];
        alpha += c[3];
    }
    if (alpha <= 0)
        return base;
    std::array<uint8_t, 3> r;
    for (int k = 0; k < 3; ++k)
        r[size_t(k)] = uint8_t(std::clamp(int(std::lround(sum[k] / alpha * base[size_t(k)] / 255.0)), 0, 255));
    return r;
}

// Split the triangles over which the picture changes (a colour is a whole triangle's), an edge for both its sides.
inline void refine(Work& w, const Input& in, const Job& job, size_t most = 36000)
{
    if (!w.any_uv && w.tint.empty())
        return;
    const Box b = box_of(w.pos.begin(), w.pos.end());
    const float least = b.most() / 200.f;
    if (!(least > 0))
        return;
    auto key = [&](uint32_t v) {
        std::array<int64_t, 3> k;
        for (int i = 0; i < 3; ++i)
            k[size_t(i)] = int64_t(std::llround(double(w.pos[v][size_t(i)]) / least * 50.0));
        return k;
    };
    using K = std::array<int64_t, 3>;
    auto edge = [&](uint32_t a, uint32_t c) {
        K x = key(a), y = key(c);
        return x < y ? std::make_pair(x, y) : std::make_pair(y, x);
    };
    for (int pass = 0; pass < 3; ++pass) {
        job.check();
        size_t left = most > w.triangles() ? (most - w.triangles()) / 3 : 0;
        std::set<std::pair<K, K>> split;
        for (size_t t = 0; t < w.triangles() && left; ++t) {
            const uint32_t* T = &w.idx[t * 3];
            const image::Picture* pic = picture(w, in, T[0]);
            if (!pic && w.tint.empty())
                continue;
            auto long_edge = [&](int a, int c) { return len(sub(w.pos[T[a]], w.pos[T[c]])) > least; };
            if (!(long_edge(0, 1) || long_edge(1, 2) || long_edge(2, 0)))
                continue;
            static const float AT[7][3] = {{0.34f, 0.33f, 0.33f}, {0.8f, 0.1f, 0.1f}, {0.1f, 0.8f, 0.1f}, {0.1f, 0.1f, 0.8f},
                                           {0.45f, 0.45f, 0.1f}, {0.1f, 0.45f, 0.45f}, {0.45f, 0.1f, 0.45f}};
            V3 some[7];
            for (int s = 0; s < 7; ++s) {
                float u = 0, v = 0;
                for (int i = 0; i < 3; ++i)
                    u += w.uv[T[i]][0] * AT[s][i], v += w.uv[T[i]][1] * AT[s][i];
                auto c = pic ? pic->at(u, v) : std::array<uint8_t, 4>{255, 255, 255, 255};
                if (!w.tint.empty()) {
                    const V3 x = tint_at(w, T, AT[s]);
                    for (int k = 0; k < 3; ++k)
                        c[size_t(k)] = uint8_t(std::clamp(int(std::lround(c[size_t(k)] * x[size_t(k)])), 0, 255));
                }
                some[s] = seen({c[0], c[1], c[2]});
            }
            bool differs = false;
            for (int s = 1; s < 7; ++s)
                differs |= dist2(some[s], some[0]) > 0.02f;
            if (!differs)
                continue;
            --left;
            for (int e = 0; e < 3; ++e)
                split.insert(edge(T[e], T[(e + 1) % 3]));
        }
        if (split.empty())
            return;
        std::map<std::pair<uint32_t, uint32_t>, uint32_t> made;
        auto half = [&](uint32_t a, uint32_t c) -> uint32_t {
            const auto k = std::make_pair(std::min(a, c), std::max(a, c));
            auto it = made.find(k);
            if (it != made.end())
                return it->second;
            const uint32_t n = uint32_t(w.pos.size());
            w.pos.push_back(mid(w.pos[a], w.pos[c]));
            w.nrm.push_back(unit(mid(w.nrm[a], w.nrm[c])));
            w.uv.push_back({(w.uv[a][0] + w.uv[c][0]) / 2, (w.uv[a][1] + w.uv[c][1]) / 2});
            w.part.push_back(w.part[a]);
            if (!w.tint.empty()) {
                std::array<uint8_t, 3> x;
                for (int k = 0; k < 3; ++k)
                    x[size_t(k)] = uint8_t((w.tint[a][size_t(k)] + w.tint[c][size_t(k)] + 1) / 2);
                w.tint.push_back(x);
            }
            if (w.skinned) {
                std::array<uint16_t, 8> j{};
                std::array<float, 8> x{};
                int used = 0;
                for (const uint32_t s : {a, c})
                    for (int i = 0; i < 8; ++i) {
                        const float wt = w.sw[s][size_t(i)] / 2;
                        if (wt <= 0)
                            continue;
                        int at = -1;
                        for (int q = 0; q < used; ++q)
                            if (j[size_t(q)] == w.sj[s][size_t(i)])
                                at = q;
                        if (at < 0 && used < 8)
                            at = used++, j[size_t(at)] = w.sj[s][size_t(i)];
                        if (at >= 0)
                            x[size_t(at)] += wt;
                    }
                w.sj.push_back(j), w.sw.push_back(x);
            }
            if (!w.limb.empty())
                w.limb.push_back(w.limb[a]);
            made[k] = n;
            return n;
        };
        std::vector<uint32_t> idx;
        idx.reserve(w.idx.size() * 2);
        const size_t nt = w.triangles();
        for (size_t t = 0; t < nt; ++t) {
            const uint32_t T[3] = {w.idx[t * 3], w.idx[t * 3 + 1], w.idx[t * 3 + 2]};
            bool m[3];
            int n = 0;
            for (int e = 0; e < 3; ++e)
                n += (m[e] = split.count(edge(T[e], T[(e + 1) % 3])) > 0);
            int k = 0;
            if (n == 1)
                k = m[0] ? 0 : m[1] ? 1 : 2;
            else if (n == 2)
                k = ((!m[0] ? 0 : !m[1] ? 1 : 2) + 1) % 3;
            const uint32_t a = T[k], b2 = T[(k + 1) % 3], c = T[(k + 2) % 3];
            if (n == 0)
                idx.insert(idx.end(), {a, b2, c});
            else if (n == 1) {
                const uint32_t x = half(a, b2);
                idx.insert(idx.end(), {a, x, c, x, b2, c});
            } else if (n == 2) {
                const uint32_t x = half(a, b2), y = half(b2, c);
                idx.insert(idx.end(), {x, b2, y, a, x, y, a, y, c});
            } else {
                const uint32_t x = half(a, b2), y = half(b2, c), z = half(c, a);
                idx.insert(idx.end(), {a, x, z, x, b2, y, z, y, c, x, y, z});
            }
        }
        w.idx = std::move(idx);
    }
}

inline void sample(Work& w, const Input& in)
{
    w.tri_colour.resize(w.triangles());
    for (size_t t = 0; t < w.triangles(); ++t)
        w.tri_colour[t] = colour_of(w, in, t);
}

struct Result {
    std::vector<std::array<uint8_t, 3>> colours;  // region -> sRGB, largest area first
    std::vector<float> area;                      // region -> m^2
};

// Gather the triangles' colours into at most `want` regions, the largest first, and split the vertices by them.
inline Result paint(Work& w, size_t want, const Job& job)
{
    want = std::clamp<size_t>(want, 1, MAX_REGIONS);
    const size_t nt = w.triangles();
    Result res;
    if (!nt)
        return res;
    std::vector<float> area(nt);
    std::vector<V3> lab(nt);
    double total = 0;
    for (size_t t = 0; t < nt; ++t) {
        area[t] = std::max(1e-9f, 2 * tri_area(w.pos[w.idx[t * 3]], w.pos[w.idx[t * 3 + 1]], w.pos[w.idx[t * 3 + 2]]));
        const V3 c = seen(w.tri_colour[t]);
        lab[t] = {c[0] * 0.6f, c[1], c[2]};  // light and shade are not colours of the cloth
        total += area[t];
    }
    std::vector<V3> centres;
    {
        double m[3] = {0, 0, 0};
        for (size_t t = 0; t < nt; ++t)
            for (int k = 0; k < 3; ++k)
                m[k] += double(lab[t][size_t(k)]) * area[t];
        centres.push_back({float(m[0] / total), float(m[1] / total), float(m[2] / total)});
    }
    auto off = [&](const V3& c) {
        float best = std::numeric_limits<float>::max();
        for (const auto& x : centres)
            best = std::min(best, dist2(x, c));
        return best;
    };
    while (centres.size() < want) {
        size_t pick = SIZE_MAX;
        float score = -1;
        for (size_t t = 0; t < nt; ++t) {
            const float s = off(lab[t]) * std::sqrt(area[t]);
            if (s > score)
                score = s, pick = t;
        }
        if (pick == SIZE_MAX || off(lab[pick]) <= CLOSE)
            break;
        centres.push_back(lab[pick]);
    }
    std::vector<size_t> of(nt, 0);
    auto nearest = [&](const V3& c) {
        size_t best = 0;
        float d = std::numeric_limits<float>::max();
        for (size_t i = 0; i < centres.size(); ++i)
            if (const float x = dist2(centres[i], c); x < d)
                d = x, best = i;
        return best;
    };
    for (int round = 1;; ++round) {
        job.check();
        for (size_t t = 0; t < nt; ++t)
            of[t] = nearest(lab[t]);
        for (size_t i = 0; i < centres.size(); ++i) {
            double s = 0, m[3] = {0, 0, 0};
            for (size_t t = 0; t < nt; ++t)
                if (of[t] == i) {
                    s += area[t];
                    for (int k = 0; k < 3; ++k)
                        m[k] += double(lab[t][size_t(k)]) * area[t];
                }
            if (s > 0)
                centres[i] = {float(m[0] / s), float(m[1] / s), float(m[2] / s)};
        }
        if (round < 16)
            continue;
        // two that came to lie beside each other are one
        bool merged = false;
        for (size_t a = 0; a < centres.size() && !merged; ++a)
            for (size_t b = 0; b < a && !merged; ++b)
                if (dist2(centres[a], centres[b]) < CLOSE) {
                    centres.erase(centres.begin() + long(a));
                    merged = true;
                }
        if (!merged || round > 64)
            break;
    }
    for (size_t t = 0; t < nt; ++t)
        of[t] = nearest(lab[t]);
    // a triangle alone among others of one colour takes theirs
    {
        std::map<std::array<int64_t, 3>, uint32_t> spot;
        std::vector<uint32_t> at(w.pos.size());
        for (size_t v = 0; v < w.pos.size(); ++v) {
            std::array<int64_t, 3> k;
            for (int i = 0; i < 3; ++i)
                k[size_t(i)] = int64_t(std::llround(double(w.pos[v][size_t(i)]) * 5000.0));
            auto it = spot.find(k);
            if (it == spot.end())
                it = spot.emplace(k, uint32_t(spot.size())).first;
            at[v] = it->second;
        }
        std::map<std::pair<uint32_t, uint32_t>, std::vector<size_t>> sides;
        for (size_t t = 0; t < nt; ++t)
            for (int e = 0; e < 3; ++e) {
                uint32_t a = at[w.idx[t * 3 + size_t(e)]], c = at[w.idx[t * 3 + size_t((e + 1) % 3)]];
                sides[{std::min(a, c), std::max(a, c)}].push_back(t);
            }
        for (int pass = 0; pass < 2; ++pass) {
            const auto before = of;
            for (size_t t = 0; t < nt; ++t) {
                std::vector<size_t> around;  // (not "near": a Windows macro)
                for (int e = 0; e < 3; ++e) {
                    uint32_t a = at[w.idx[t * 3 + size_t(e)]], c = at[w.idx[t * 3 + size_t((e + 1) % 3)]];
                    for (size_t x : sides[{std::min(a, c), std::max(a, c)}])
                        if (x != t)
                            around.push_back(before[x]);
                }
                if (around.size() >= 2 && std::all_of(around.begin(), around.end(), [&](size_t n) { return n == around[0]; }))
                    of[t] = around[0];
            }
        }
    }
    // the largest first; the colour of each is the area-weighted mean of its triangles'
    std::vector<std::pair<double, size_t>> order;
    for (size_t i = 0; i < centres.size(); ++i) {
        double s = 0;
        for (size_t t = 0; t < nt; ++t)
            if (of[t] == i)
                s += area[t];
        if (s > 0)
            order.push_back({s, i});
    }
    std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return a.first > b.first; });
    std::vector<int> number(centres.size(), 0);
    for (size_t n = 0; n < order.size(); ++n) {
        number[order[n].second] = int(n);
        double m[3] = {0, 0, 0};
        for (size_t t = 0; t < nt; ++t)
            if (of[t] == order[n].second)
                for (int k = 0; k < 3; ++k)
                    m[k] += double(w.tri_colour[t][size_t(k)]) * area[t];
        res.colours.push_back({uint8_t(std::lround(m[0] / order[n].first)), uint8_t(std::lround(m[1] / order[n].first)),
                               uint8_t(std::lround(m[2] / order[n].first))});
        res.area.push_back(float(order[n].first / 2));
    }
    // split the vertices: one per (vertex, region)
    std::map<std::pair<uint32_t, int>, uint32_t> to;
    Work out;
    out.any_uv = w.any_uv, out.skinned = w.skinned;
    for (size_t i = 0; i < w.idx.size(); ++i) {
        const uint32_t v = w.idx[i];
        const int r = number[of[i / 3]];
        auto it = to.find({v, r});
        if (it == to.end()) {
            it = to.emplace(std::make_pair(v, r), uint32_t(out.pos.size())).first;
            out.pos.push_back(w.pos[v]);
            out.nrm.push_back(w.nrm[v]);
            out.uv.push_back(w.uv.empty() ? V2{0, 0} : w.uv[v]);
            out.part.push_back(w.part[v]);
            if (w.skinned)
                out.sj.push_back(w.sj[v]), out.sw.push_back(w.sw[v]);
            out.limb.push_back(w.limb.empty() ? int8_t(-1) : w.limb[v]);
            out.region.push_back(uint8_t(r));
        }
        out.idx.push_back(it->second);
    }
    out.tri_colour = w.tri_colour;
    w = std::move(out);
    return res;
}

}  // namespace mgs::colour
