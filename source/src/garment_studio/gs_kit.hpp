// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: the fitted garment written as an additem kit (the format local_garment.inc adds as a NEW
// wardrobe piece). A port of tools/clothing/app/gta6imp/autokit.py encode/write and cleanvest.py frames/swatch onto
// the carrier drawable, plus:
//  - the region of each vertex in the second byte of its first colour (4 * region + 2, as Vice City Studio's
//    garment.rs marks materials for garments that tell their materials by vertex). GUESS: whether the carrier's
//    shader reads it needs an in-game check; with one region the carrier's own value is kept (AutoFit's behaviour);
//  - joaat_at in manifest.txt, which the host route checks (additem_host_joaat=1).
// Every written file is read back and compared before the kit is reported.
#pragma once
#include "gs_material.hpp"
#include "gs_picnote.hpp"
#include "gs_pool.hpp"
#include "gs_reference.hpp"
#include <unordered_set>

namespace mgs::kit {

struct Lanes {
    std::vector<std::array<uint8_t, 8>> ids, weights;    // per final vertex: the near and middle levels of a carrier have 8 lanes a point,
    std::vector<std::array<uint8_t, 4>> ids4, weights4;  // the farthest has 4: the strongest four, together all of the weight again
};

// the nearest of a set of points (a uniform grid; exact)
class Nearest {
public:
    explicit Nearest(const std::vector<V3>& pts) : p_(pts)
    {
        box_ = box_of(pts.begin(), pts.end());
        const float vol = std::max(1e-9f, box_.size()[0] * box_.size()[1] * box_.size()[2]);
        cell_ = std::max(1e-4f, std::cbrt(vol / std::max<size_t>(1, pts.size()) * 4.f));
        for (int k = 0; k < 3; ++k)
            dim_[k] = std::clamp(int(box_.size()[size_t(k)] / cell_) + 1, 1, 256);
        cells_.assign(size_t(dim_[0]) * dim_[1] * dim_[2], {});
        for (size_t i = 0; i < pts.size(); ++i)
            cells_[index(coord(pts[i], 0), coord(pts[i], 1), coord(pts[i], 2))].push_back(uint32_t(i));
    }
    size_t find(const V3& q) const
    {
        if (p_.empty())
            return 0;
        const int c[3] = {coord(q, 0), coord(q, 1), coord(q, 2)};
        size_t best = 0;
        float bd = std::numeric_limits<float>::max();
        const int most = std::max({dim_[0], dim_[1], dim_[2]});
        for (int r = 0; r <= most; ++r) {
            if (bd < std::numeric_limits<float>::max() && float(r - 1) * cell_ > std::sqrt(bd))
                break;
            for (int x = c[0] - r; x <= c[0] + r; ++x)
                for (int y = c[1] - r; y <= c[1] + r; ++y)
                    for (int z = c[2] - r; z <= c[2] + r; ++z) {
                        if (std::max({std::abs(x - c[0]), std::abs(y - c[1]), std::abs(z - c[2])}) != r)
                            continue;
                        if (x < 0 || y < 0 || z < 0 || x >= dim_[0] || y >= dim_[1] || z >= dim_[2])
                            continue;
                        for (uint32_t i : cells_[index(x, y, z)])
                            if (const float d = dist2(p_[i], q); d < bd)
                                bd = d, best = i;
                    }
        }
        return best;
    }

private:
    const std::vector<V3>& p_;
    Box box_;
    float cell_ = 0.01f;
    int dim_[3] = {1, 1, 1};
    std::vector<std::vector<uint32_t>> cells_;
    int coord(const V3& v, int k) const
    {
        const float c = (v[size_t(k)] - box_.lo[size_t(k)]) / cell_;
        return std::isfinite(c) ? int(std::clamp(std::floor(c), 0.f, float(dim_[k] - 1))) : 0;
    }
    size_t index(int x, int y, int z) const { return (size_t(z) * size_t(dim_[1]) + size_t(y)) * size_t(dim_[0]) + size_t(x); }
};

// the joint table: the joints the garment uses most, padded from the body's or the carrier's own (autokit.skinning)
inline std::vector<uint32_t> table(const Fitted& f, const std::vector<uint32_t>& pad, size_t n)
{
    std::map<uint32_t, std::pair<float, double>> score;  // joint -> (most, sum)
    for (size_t v = 0; v < f.pos.size(); ++v)
        for (size_t k = 0; k < body::INFLUENCES; ++k)
            if (f.weight[v][size_t(k)] > 0) {
                auto& s = score[f.joint[v][size_t(k)]];
                s.first = std::max(s.first, f.weight[v][size_t(k)]);
                s.second += f.weight[v][size_t(k)];
            }
    std::vector<std::pair<double, uint32_t>> order;
    for (const auto& [j, s] : score)
        order.push_back({double(s.first) + 20.0 * s.second / std::max<size_t>(1, f.pos.size()), j});
    std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    std::vector<uint32_t> t;
    for (size_t i = 0; i < order.size() && t.size() < n; ++i)
        t.push_back(order[i].second);
    std::vector<uint32_t> p = pad;
    std::sort(p.begin(), p.end());
    for (uint32_t j : p) {
        if (t.size() >= n)
            break;
        if (j && std::find(t.begin(), t.end(), j) == t.end())
            t.push_back(j);
    }
    if (t.size() != n)
        fail("the body's joints do not fill the garment's joint table");
    std::sort(t.begin(), t.end());
    if (std::adjacent_find(t.begin(), t.end()) != t.end())
        fail("internal: joint table");
    return t;
}
// How long the table of this garment is: the carrier's own 72 joints are far too few for a sleeve, a shoulder and a back (131 to 152
// joints), and what is left out stands still while the muscle under it grows. The game's own clothes list up to 153, no garment here
// more. GUESS until it was seen in the game: that a carrier with a longer table shows like they do (Fitted::every_joint).
constexpr size_t MOST_JOINTS = 153;
inline size_t table_size(const Fitted& f, size_t carrier, bool may_grow)
{
    if (!f.every_joint || !may_grow)
        return carrier;
    std::unordered_set<uint32_t> used;
    for (size_t v = 0; v < f.pos.size(); ++v)
        for (size_t k = 0; k < body::INFLUENCES; ++k)
            if (f.weight[v][k] > 0)
                used.insert(f.joint[v][k]);
    return std::max(carrier, std::min(used.size(), MOST_JOINTS));
}
// A garment over arms, trunk and legs follows more joints than the table has room for. Each one left out is replaced by the joint of
// the table that moves the same cloth and turns with the same limb: small muscle joints hand over to the large one beside them, but
// the front of the shoulder never to the upper arm.
inline std::map<uint32_t, uint32_t> stand_ins(const Fitted& f, const std::vector<uint32_t>& t)
{
    const auto listed = [&](uint32_t j) { return std::binary_search(t.begin(), t.end(), j); };
    std::map<uint32_t, std::map<uint32_t, double>> beside;
    for (size_t v = 0; v < f.pos.size(); ++v)
        for (size_t a = 0; a < body::INFLUENCES; ++a)
            if (f.weight[v][a] > 0 && !listed(f.joint[v][a])) {
                auto& b = beside[f.joint[v][a]];
                for (size_t k = 0; k < body::INFLUENCES; ++k)
                    if (k != a && f.weight[v][k] > 0)
                        b[f.joint[v][k]] += double(f.weight[v][a]) * f.weight[v][k];
            }
    const auto together = [](uint32_t a, uint32_t b) {
        const body::LimbPart x = body::limb_part(a), y = body::limb_part(b);
        return x.limb == y.limb && x.lower == y.lower;
    };
    std::map<uint32_t, uint32_t> out;
    for (const bool any : {false, true})
        for (bool more = true; more;) {  // (a second and third step: through one that is left out itself)
            more = false;
            auto now = out;
            for (const auto& [j, b] : beside) {
                if (out.count(j))
                    continue;
                double best = 0;
                for (const auto& [k, x] : b) {
                    const auto via = out.find(k);
                    if (!(x > best) || !(listed(k) || via != out.end()))
                        continue;
                    const uint32_t to = listed(k) ? k : via->second;
                    if (any || together(j, to))
                        best = x, now[j] = to, more = true;
                }
            }
            out = now;
        }
    return out;
}
// weights to 255 by the largest remainder, strongest first (autokit.skinning rows)
inline std::vector<std::pair<int, uint32_t>> to_255(const std::vector<std::pair<float, uint32_t>>& w)
{
    float sum = 0;
    for (const auto& x : w)
        sum += x.first;
    std::vector<int> q(w.size());
    std::vector<double> rem(w.size());
    int total = 0;
    for (size_t k = 0; k < w.size(); ++k) {
        const double exact = w[k].first / sum * 255.0;
        q[k] = int(std::floor(exact));
        rem[k] = exact - q[k];
        total += q[k];
    }
    std::vector<size_t> by(w.size());
    std::iota(by.begin(), by.end(), size_t(0));
    std::stable_sort(by.begin(), by.end(), [&](size_t a, size_t b) { return rem[a] > rem[b]; });
    for (size_t k = 0; total < 255 && k < by.size(); ++k)
        ++q[by[k]], ++total;
    std::vector<size_t> rank(w.size());
    std::iota(rank.begin(), rank.end(), size_t(0));
    std::stable_sort(rank.begin(), rank.end(), [&](size_t a, size_t b) { return q[a] > q[b]; });
    std::vector<std::pair<int, uint32_t>> out;
    for (size_t k : rank)
        if (q[k] > 0)
            out.push_back({q[k], w[k].second});
    return out;
}
// each point's joints as table positions
inline Lanes lanes(const Fitted& f, const std::vector<uint32_t>& t, const std::map<uint32_t, uint32_t>& instead, const std::vector<uint32_t>& ids)
{
    Lanes L;
    L.ids.resize(ids.size()), L.weights.resize(ids.size()), L.ids4.resize(ids.size()), L.weights4.resize(ids.size());
    const auto put_lanes = [](const std::vector<std::pair<int, uint32_t>>& w, auto& joint, auto& weight) {
        for (size_t k = 0; k < joint.size(); ++k)
            joint[k] = uint8_t(k < w.size() ? w[k].second : w.empty() ? 0 : w.back().second), weight[k] = uint8_t(k < w.size() ? w[k].first : 0);
    };
    for (size_t i = 0; i < ids.size(); ++i) {
        const uint32_t v = ids[i];
        std::vector<std::pair<float, uint32_t>> w;
        for (size_t k = 0; k < body::INFLUENCES; ++k) {
            const uint32_t j = f.joint[v][k];
            const float x = f.weight[v][k];
            if (x <= 0)
                continue;
            auto it = std::lower_bound(t.begin(), t.end(), j);
            if (it == t.end() || *it != j) {
                const auto other = instead.find(j);
                if (other == instead.end())
                    continue;  // (nothing beside it: its share goes to the others)
                it = std::lower_bound(t.begin(), t.end(), other->second);
            }
            const uint32_t at = uint32_t(it - t.begin());
            const auto same = std::find_if(w.begin(), w.end(), [&](auto& q) { return q.second == at; });
            if (same != w.end())
                same->first += x;
            else
                w.push_back({x, at});
        }
        if (w.empty())
            w.push_back({1.f, uint32_t(std::lower_bound(t.begin(), t.end(), joaat("SKEL_Pelvis")) - t.begin()) % uint32_t(t.size())});
        put_lanes(to_255(w), L.ids[i], L.weights[i]);
        if (w.size() > 4) {
            std::stable_sort(w.begin(), w.end(), [](auto& a, auto& b) { return a.first > b.first; });
            w.resize(4);
        }
        put_lanes(to_255(w), L.ids4[i], L.weights4[i]);
    }
    return L;
}

// the carrier's sample vertex and the garment's UVs packed inside one large fabric triangle (cleanvest.swatch)
inline std::pair<uint32_t, std::vector<V2>> swatch(const zdd::Geometry& G, const std::vector<V2>& uv)
{
    if (G.uv0.size() != G.nv || G.tris.empty())
        fail("the carrier has no texture coordinates");
    size_t best = 0;
    double score = -1, plain = -1;
    size_t best_plain = 0;
    for (size_t t = 0; t < G.tris.size(); ++t) {
        const auto& T = G.tris[t];
        const V3 a = G.pos[T[0]], b = G.pos[T[1]], c = G.pos[T[2]];
        const double area = len(cross(sub(b, a), sub(c, a)));
        const V2 u0 = G.uv0[T[0]], u1 = G.uv0[T[1]], u2 = G.uv0[T[2]];
        const double det = std::fabs(double(u1[0] - u0[0]) * (u2[1] - u0[1]) - double(u1[1] - u0[1]) * (u2[0] - u0[0]));
        const V3 ctr = mul(add(add(a, b), c), 1.f / 3);
        const bool back = ctr[1] > 0.05f && ctr[2] > 0.08f && ctr[2] < 0.35f && std::fabs(ctr[0]) < 0.14f;
        if (area * det > plain)
            plain = area * det, best_plain = t;
        if (back && area * det > score)
            score = area * det, best = t;
    }
    const auto& T = G.tris[score > 0 ? best : best_plain];
    V2 lo{1e30f, 1e30f}, hi{-1e30f, -1e30f};
    for (const auto& u : uv)
        for (int k = 0; k < 2; ++k)
            lo[size_t(k)] = std::min(lo[size_t(k)], u[size_t(k)]), hi[size_t(k)] = std::max(hi[size_t(k)], u[size_t(k)]);
    std::vector<V2> mapped(uv.size());
    const V2 s0 = G.uv0[T[0]], s1 = G.uv0[T[1]], s2 = G.uv0[T[2]];
    for (size_t i = 0; i < uv.size(); ++i) {
        float t[2];
        for (int k = 0; k < 2; ++k)
            t[k] = (uv[i][size_t(k)] - lo[size_t(k)]) / std::max(hi[size_t(k)] - lo[size_t(k)], 1e-9f);
        const float b0 = 0.16f + 0.30f * t[0], b1 = 0.16f + 0.30f * t[1];
        mapped[i] = {s0[0] + b0 * (s1[0] - s0[0]) + b1 * (s2[0] - s0[0]), s0[1] + b0 * (s1[1] - s0[1]) + b1 * (s2[1] - s0[1])};
    }
    return {T[0], mapped};
}

struct Frames {
    std::vector<uint32_t> ids;                    // final vertex -> fitted vertex
    std::vector<std::array<uint32_t, 3>> tri;     // over final vertices
    std::vector<V3> N;
    std::vector<uint32_t> tangent;
};
// angle-weighted normals, rare folded corners split off, tangents from the mapped UVs (cleanvest.frames). `weld`: points
// that lie on each other (a border of the picture or of a colour) share their light, or every such border shows as a crease.
inline Frames frames(const std::vector<V3>& P, const std::vector<uint32_t>& F, const std::vector<V2>& uv, const std::vector<uint32_t>& weld = {})
{
    Frames r;
    const size_t nt = F.size() / 3, nv = P.size();
    std::vector<V3> fn(nt), N(nv, V3{0, 0, 0});
    for (size_t t = 0; t < nt; ++t) {
        const V3 p[3] = {P[F[t * 3]], P[F[t * 3 + 1]], P[F[t * 3 + 2]]};
        fn[t] = unit(cross(sub(p[1], p[0]), sub(p[2], p[0])));
        for (int i = 0; i < 3; ++i) {
            const V3 a = unit(sub(p[(i + 1) % 3], p[i])), b = unit(sub(p[(i + 2) % 3], p[i]));
            const float ang = std::acos(std::clamp(dot(a, b), -1.f, 1.f));
            N[F[t * 3 + size_t(i)]] = add(N[F[t * 3 + size_t(i)]], mul(fn[t], ang));
        }
    }
    if (weld.size() == nv) {
        std::vector<uint32_t> order(nv);
        std::iota(order.begin(), order.end(), 0u);
        std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return weld[a] < weld[b]; });
        const std::vector<V3> own = N;
        for (size_t i = 0, e = 0; i < nv; i = e) {
            while (e < nv && weld[order[e]] == weld[order[i]])
                ++e;
            if (e - i < 2 || e - i > 64)
                continue;
            for (size_t a = i; a < e; ++a)
                for (size_t b = i; b < e; ++b)  // (not where the cloth folds: a hem, the two sides of a lining)
                    if (a != b && dot(own[order[a]], own[order[b]]) > 0.5f * len(own[order[a]]) * len(own[order[b]]))
                        N[order[a]] = add(N[order[a]], own[order[b]]);
        }
    }
    for (auto& n : N)
        n = len(n) > 1e-20f ? unit(n) : V3{0, 0, 0};
    r.ids.resize(nv);
    std::iota(r.ids.begin(), r.ids.end(), 0u);
    r.N = N;
    r.tri.resize(nt);
    for (size_t t = 0; t < nt; ++t) {
        const uint32_t a = F[t * 3], b = F[t * 3 + 1], c = F[t * 3 + 2];
        const V3 s = add(add(N[a], N[b]), N[c]);
        if (dot(fn[t], s) < 0.1f) {
            const uint32_t base = uint32_t(r.ids.size());
            for (uint32_t v : {a, b, c})
                r.ids.push_back(v), r.N.push_back(fn[t]);
            r.tri[t] = {base, base + 1, base + 2};
        } else
            r.tri[t] = {a, b, c};
    }
    for (auto& n : r.N)
        if (len(n) < 0.5f)
            n = {0, 0, 1};
    std::vector<V3> T(r.ids.size(), V3{0, 0, 0}), B(r.ids.size(), V3{0, 0, 0});
    for (size_t t = 0; t < nt; ++t) {
        const uint32_t a = F[t * 3], b = F[t * 3 + 1], c = F[t * 3 + 2];
        const V3 e0 = sub(P[b], P[a]), e1 = sub(P[c], P[a]);
        const float d00 = uv[b][0] - uv[a][0], d01 = uv[b][1] - uv[a][1], d10 = uv[c][0] - uv[a][0], d11 = uv[c][1] - uv[a][1];
        const float det = d00 * d11 - d01 * d10;
        const float s = det > 0 ? 1.f : det < 0 ? -1.f : 0.f;
        const V3 U = unit(mul(sub(mul(e0, d11), mul(e1, d01)), s));
        const V3 V = unit(mul(sub(mul(e1, d00), mul(e0, d10)), s));
        for (int i = 0; i < 3; ++i) {
            T[r.tri[t][size_t(i)]] = add(T[r.tri[t][size_t(i)]], s != 0 ? U : V3{0, 0, 0});
            B[r.tri[t][size_t(i)]] = add(B[r.tri[t][size_t(i)]], s != 0 ? V : V3{0, 0, 0});
        }
    }
    r.tangent.resize(r.ids.size());
    for (size_t i = 0; i < r.ids.size(); ++i) {
        const V3 n = r.N[i];
        V3 t = sub(T[i], mul(n, dot(T[i], n)));
        if (len(t) < 1e-7f) {
            const int k = std::fabs(n[0]) <= std::fabs(n[1]) && std::fabs(n[0]) <= std::fabs(n[2]) ? 0 : std::fabs(n[1]) <= std::fabs(n[2]) ? 1 : 2;
            V3 e{0, 0, 0};
            e[size_t(k)] = 1;
            t = cross(n, e);
        }
        t = unit(t);
        const float hand = dot(cross(n, t), B[i]);
        r.tangent[i] = zdd::tangent_encode(t, hand);
    }
    return r;
}

/// Triangles that touch have to share a group, or the groups name the same points too often: a file may name 65,535. Only
/// a mesh above that is put in order, along a Morton curve through its box, as the character importer does.
inline void neighbours_together(std::vector<std::array<uint32_t, 3>>& tris, const std::vector<V3>& pos)
{
    size_t names = 0;
    std::unordered_set<uint32_t> seen;
    size_t in = 0;
    for (const auto& t : tris) {
        size_t fresh = 0;
        for (size_t k = 0; k < 3; ++k)
            fresh += !seen.count(t[k]) && std::find(t.begin(), t.begin() + long(k), t[k]) == t.begin() + long(k);
        if (seen.size() + fresh > 128 || in == 128)
            names += seen.size(), seen.clear(), in = 0;
        seen.insert(t.begin(), t.end()), ++in;
    }
    if (names + seen.size() <= 65535)
        return;
    const Box b = box_of(pos.begin(), pos.end());
    const V3 size = b.size();
    std::vector<std::pair<uint32_t, uint32_t>> order(tris.size());
    for (size_t i = 0; i < tris.size(); ++i) {
        uint32_t code = 0;
        for (size_t k = 0; k < 3; ++k) {
            const float mid = (pos[tris[i][0]][k] + pos[tris[i][1]][k] + pos[tris[i][2]][k]) / 3 - b.lo[k];
            const uint32_t at = uint32_t(std::clamp(mid / std::max(size[k], 1e-9f) * 1023.f, 0.f, 1023.f));
            for (uint32_t bit = 0; bit < 10; ++bit)
                code |= (at >> bit & 1) << (3 * bit + uint32_t(k));
        }
        order[i] = {code, uint32_t(i)};
    }
    std::sort(order.begin(), order.end());
    std::vector<std::array<uint32_t, 3>> out(tris.size());
    for (size_t i = 0; i < tris.size(); ++i)
        out[i] = tris[order[i].second];
    tris = std::move(out);
}

/// What the game asks before it draws a group of triangles: the sphere around it and the way it faces. The centre lies in
/// a cell of 1/16 m (c bits 0-11 = X, 12-23 = Y, d bits 0-11 = Z, each + 2048), at the middle of the cell. d bits 14-31
/// are the facing; 0 = every way, as in the game's own groups that do. Found by VicePeds (MIT, NOTICE-vicepeds.md); it
/// holds for all 563 groups of the reference files. Up to 0.41.2 both were copied from the nearest group of the vest:
/// shoes lay outside their own sphere, and a sleeve could be told it faces forward. The radius holds the whole mesh, so
/// nothing is dropped too early.
struct Culling {
    uint16_t radius = 0;
    uint32_t c = 0, d = 0;
};
inline Culling culling(const std::vector<V3>& pos, const std::vector<uint32_t>& verts, float whole)
{
    Box b;
    for (uint32_t v : verts)
        b.add(pos[v]);
    const V3 mid = b.centre();
    V3 at{0, 0, 0};
    std::array<uint32_t, 3> cell{};
    for (size_t k = 0; k < 3; ++k) {
        const float x = std::clamp(std::floor(mid[k] * 16.f), -2048.f, 2047.f);
        cell[k] = uint32_t(int(x) + 2048);
        at[k] = (x + 0.5f) / 16.f;
    }
    float need = whole;
    for (uint32_t v : verts)
        need = std::max(need, len(sub(pos[v], at)));
    need = std::min(need, 60000.f);
    Culling r;
    r.radius = zdd::float_to_half(need);
    if (zdd::half_to_float(r.radius) < need)
        ++r.radius;
    r.c = cell[0] | cell[1] << 12, r.d = cell[2];
    return r;
}

// the meshlet index buffer for new triangles (writer.build_ib)
inline std::vector<uint8_t> build_ib(const zdd::Geometry& G, const std::vector<std::array<uint32_t, 3>>& tris, const std::vector<V3>& pos, uint16_t& n,
                                     uint32_t& ntri, uint32_t& nremap)
{
    const auto built = zdd::build_meshlets(tris);
    const float whole = len(box_of(pos.begin(), pos.end()).size());
    if (built.meshlets.size() >= (1u << 16))
        fail("too many meshlets");
    std::vector<uint8_t> out;
    push<uint16_t>(out, uint16_t(built.meshlets.size()));
    push<uint16_t>(out, G.meshlets.unk2);
    push<uint32_t>(out, uint32_t(built.words.size()));
    push<uint32_t>(out, uint32_t(built.remap.size()));
    for (const auto& m : built.meshlets) {
        const Culling cull = culling(pos, m.verts, whole);
        const uint32_t count = uint32_t((m.verts.size() - 1) & 0x7F) | (uint32_t((m.ntri - 1) & 0x7F) << 7);
        push<uint32_t>(out, uint32_t(cull.radius) << 16 | count);
        push<uint16_t>(out, uint16_t(m.remap_start & 0xFFFF));
        push<uint16_t>(out, uint16_t(m.tri_start & 0xFFFF));
        push<uint32_t>(out, cull.c);
        push<uint32_t>(out, cull.d);
    }
    for (uint32_t w : built.words)
        push<uint32_t>(out, w);
    for (uint16_t r : built.remap)
        push<uint16_t>(out, r);
    while (out.size() % 16)
        out.push_back(0);
    n = uint16_t(built.meshlets.size()), ntri = uint32_t(built.words.size()), nremap = uint32_t(built.remap.size());
    if (nremap > 65535)
        fail("the garment needs too many meshlet entries: choose fewer meshes");
    return out;
}

// a 0x4042 blob with the original's slots in their original order (writer.encode_blob)
inline std::vector<uint8_t> encode_blob(const std::vector<uint8_t>& orig, size_t nv, const std::map<int, std::vector<uint8_t>>& rows,
                                        const std::vector<uint64_t>& posq, const zdd::Quant& q)
{
    const zdd::Blob h = zdd::parse_blob(Bytes(orig));
    if (!h.ok)
        fail("the carrier's mesh block is damaged");
    std::vector<zdd::Section> secs = h.sections;
    std::stable_sort(secs.begin(), secs.end(), [](auto& a, auto& b) { return a.off < b.off; });
    std::vector<uint8_t> out(orig.begin(), orig.begin() + 0x80);
    size_t pos = 0x80;
    std::vector<uint8_t> body;
    for (const auto& s : secs) {
        std::vector<uint8_t> b;
        if (s.slot == 0) {
            for (uint64_t w : posq)
                push<uint64_t>(b, w);
        } else {
            auto it = rows.find(s.slot);
            if (it == rows.end())
                fail("internal: a stream was not made");
            b = it->second;
        }
        const size_t bpv = s.slot == 0 ? 8 : size_t(zdd::fmt_size(s.fmt));
        if (b.size() != bpv * nv || pos % 2 || pos / 2 >= (1u << 24))
            fail("internal: stream size");
        put<uint32_t>(out, size_t(s.slot) * 4, uint32_t((pos / 2) << 8) | uint32_t(s.fmt));
        body.insert(body.end(), b.begin(), b.end());
        pos += b.size();
    }
    for (int k = 0; k < 3; ++k)
        put<float>(out, 0x60 + size_t(k) * 4, q.base[k]), put<float>(out, 0x70 + size_t(k) * 4, q.step[k]);
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

struct Result {
    fs::path dir;
    std::string name, garment, label;
    std::vector<std::string> files;
    std::string manifest_sha256;
    std::vector<std::string> notes;
};

// What the point streams of the carrier's material hold when it shows a picture of ours (0.42.0's imported characters).
inline const uint8_t* plain_stream(int slot)
{
    static const std::map<int, std::array<uint8_t, 4>> K = {{1, {0x5b, 0x5b, 0x10, 0xff}}, {4, {0x63, 0x16, 0x5f, 0x16}}, {12, {0x10, 0x10, 0x10, 0xc8}},
                                                            {13, {0x7e, 0, 0, 0}},          {15, {0xa7, 0x1d, 0xb6, 0x16}}};
    const auto it = K.find(slot);
    return it == K.end() ? nullptr : it->second.data();
}

// Build the kit for a fitted garment into dest/additem-<name> (a new folder).
// picture: the garment's own picture, which f.uv lies in. The material then names it and the file lies in the kit. Without
// one the garment shows one spot of a picture that is not its own (as 0.42.0: the game draws the picture its wardrobe entry
// names, which comes from the piece of the game the import copies), and the region codes for Garment RGB are written.
inline Result build(const Fitted& f, const ref::Set& refs, const std::vector<uint32_t>& body_palette, const std::string& name, const std::string& label,
                    const fs::path& dest, const Job& job, const pool::File* picture = nullptr)
{
    if (!refs.has_carrier())
        fail("the garment carrier files are missing (game reference data)");
    if (name.size() < 3 || name.size() > 24 || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") != std::string::npos)
        fail("internal: kit name");
    Result R;
    R.name = name;
    const char tag = f.sex == 2 ? 'f' : 'm';
    R.garment = "modmee_imp_" + name + "_" + tag;
    R.label = label_text(label, 35) + " (import)";
    const Donor& donor = donor_of(f.kind);
    const int si = f.sex == 2 ? 1 : 0;
    const std::string base = std::string(donor.host) + "_" + sex_tag(f.sex) + "_" + donor.suffix[si];
    std::vector<std::string> parts;
    if (donor.parts == 4)
        parts = {"c_full", "c_alt_00", "o_full", "o_alt_00"};
    else
        parts = {"full"};
    // the carriers
    std::vector<zdd::Drawable> car;
    for (int i = 0; i < 3; ++i)
        car.emplace_back(refs.carrier[i]->data, refs.carrier[i]->virt, std::string(ref::CARRIER) + ref::LODS[i]);
    for (int i = 0; i < 3; ++i)
        if (car[size_t(i)].geos.size() != (i == 1 ? 2u : 1u))
            fail("the carrier has an unknown layout of detail levels");
    const auto ref_pal = car[0].palettes();
    const size_t tsize = ref_pal.at(0).n;
    for (const auto& d : car)
        for (const auto& p : d.palettes())
            if (p.n != tsize)
                fail("the carrier's joint tables differ in size");
    std::vector<uint32_t> pad = body_palette;
    for (const auto& p : ref_pal)
        for (uint32_t j : car[0].palette_values(p))
            pad.push_back(j);
    job.step(20, "choosing joints");
    const auto T = table(f, pad, table_size(f, tsize, std::all_of(car.begin(), car.end(), [](const auto& d) { return d.may_grow(); })));
    // quantised positions (the decoded values the game will see)
    Box box = box_of(f.pos.begin(), f.pos.end());
    std::vector<V3> corners = {zdd::model_to_slots(sub(box.lo, V3{1e-5f, 1e-5f, 1e-5f}), 1), zdd::model_to_slots(add(box.hi, V3{1e-5f, 1e-5f, 1e-5f}), 1)};
    const zdd::Quant Q = zdd::fit_quantiser(corners);
    std::vector<V3> quant(f.pos.size());
    std::vector<uint64_t> qword(f.pos.size());
    for (size_t v = 0; v < f.pos.size(); ++v) {
        qword[v] = zdd::encode_position(zdd::model_to_slots(f.pos[v], 1), Q);
        quant[v] = zdd::slots_to_model(zdd::decode_position(qword[v], Q.base, Q.step), 1);
    }
    const zdd::Geometry ref = car[0].geometry(0);
    auto [sample, mapped] = swatch(ref, f.uv);
    if (picture) {
        mapped = f.uv;
        for (const V2& u : mapped)
            if (!(u[0] > -4 && u[0] < 4 && u[1] > -4 && u[1] < 4))
                fail("the garment's picture is laid out too far out");
    }
    job.step(30, "normals and tangents");
    Frames fr = frames(quant, f.idx, mapped, f.weld);
    if (fr.ids.size() > 65535 || fr.tri.size() > 65535)
        fail("the garment has too many points after splitting its corners: choose fewer meshes");
    const Lanes L = lanes(f, T, stand_ins(f, T), fr.ids);
    std::vector<V3> pos(fr.ids.size());
    std::vector<uint64_t> posq(fr.ids.size());
    for (size_t i = 0; i < fr.ids.size(); ++i)
        pos[i] = quant[fr.ids[i]], posq[i] = qword[fr.ids[i]];
    neighbours_together(fr.tri, pos);
    const bool regions = f.colours.size() > 1 && !picture;
    // each carrier file, each of its meshes
    std::vector<std::pair<std::vector<uint8_t>, size_t>> decoded(3);
    for (int li = 0; li < 3; ++li) {
        job.step(40 + li * 15, std::string("writing the detail level ") + (li == 0 ? "high" : li == 1 ? "middle" : "low"));
        zdd::Drawable& d = car[size_t(li)];
        d.set_palettes(T);
        for (size_t gi = 0; gi < d.geos.size(); ++gi) {
            const zdd::Geometry G = d.geometry(gi);
            if (G.header.mode != 1 || G.fmt(8) != 0x25 || !G.stream(6))
                fail("the carrier's mesh is of an unexpected format");
            const bool eight = G.stream(7) != nullptr;
            std::map<int, std::vector<uint8_t>> rows;
            for (const auto& [slot, fd] : G.raw) {
                const int fmt = fd.first;
                std::vector<uint8_t> a;
                const size_t n = fr.ids.size();
                if (slot >= 6 && slot <= 9) {
                    const size_t lane = (slot % 2) * 4;
                    if (lane && !eight)
                        fail("the carrier's weights are of an unexpected format");
                    for (size_t i = 0; i < n; ++i)
                        for (size_t k = 0; k < 4; ++k)
                            a.push_back(eight ? (slot <= 7 ? L.weights : L.ids)[i][lane + k] : (slot <= 7 ? L.weights4 : L.ids4)[i][k]);
                } else if (slot == 2) {
                    const uint32_t keep = ref.stream(2) ? Bytes(*ref.stream(2)).u32(size_t(sample) * 4) : 0;
                    for (size_t i = 0; i < n; ++i)
                        push<uint32_t>(a, zdd::octa_encode(fr.N[i], keep));
                } else if (slot == 11 || slot == 19) {
                    if (zdd::fmt_size(fmt) != 4)
                        fail("the carrier's tangents are of an unexpected format");
                    for (size_t i = 0; i < n; ++i)
                        push<uint32_t>(a, fr.tangent[i]);
                } else if (picture && plain_stream(slot) && zdd::fmt_size(fmt) == 4) {
                    for (size_t i = 0; i < n; ++i)
                        a.insert(a.end(), plain_stream(slot), plain_stream(slot) + 4);
                } else if (slot == 3 && fmt == 0x28) {
                    for (size_t i = 0; i < n; ++i)
                        for (int k = 0; k < 2; ++k)
                            push<int16_t>(a, int16_t(std::clamp<long>(std::lround(mapped[fr.ids[i]][size_t(k)] * 8192.f), -32768, 32767)));
                } else if (slot == 17) {
                    // GUESS (autokit): opaque per-level words, taken from the nearest carrier point of this level
                    const size_t bpv = size_t(zdd::fmt_size(fmt));
                    const Nearest closest(G.pos);
                    for (size_t i = 0; i < n; ++i) {
                        const size_t best = closest.find(pos[i]);
                        a.insert(a.end(), fd.second.begin() + long(best * bpv), fd.second.begin() + long((best + 1) * bpv));
                    }
                } else {
                    if (ref.fmt(slot) != fmt)
                        fail("the carrier's material streams differ between detail levels");
                    const size_t bpv = size_t(zdd::fmt_size(fmt));
                    const auto& src = *ref.stream(slot);
                    for (size_t i = 0; i < n; ++i) {
                        a.insert(a.end(), src.begin() + long(size_t(sample) * bpv), src.begin() + long((size_t(sample) + 1) * bpv));
                        if (slot == 1 && bpv == 4 && regions)
                            a[a.size() - 3] = uint8_t(4 * f.region[fr.ids[i]] + 2);
                    }
                }
                if (picture && ((slot == 3 && fmt != 0x28) || (plain_stream(slot) && zdd::fmt_size(fmt) != 4)))
                    fail("the carrier's points have no room for a picture");
                rows[slot] = std::move(a);
            }
            zdd::Drawable::Change c;
            c.vb = encode_blob(d.buf_bytes(d.geos[gi].vb), fr.ids.size(), rows, posq, Q);
            c.ib = build_ib(G, fr.tri, pos, c.n, c.ntri, c.nremap);
            c.nv = fr.ids.size();
            c.box = box_of(pos.begin(), pos.end());
            d.changes[gi] = std::move(c);
        }
        decoded[size_t(li)] = d.write();
        if (picture)
            material::own_picture(decoded[size_t(li)].first, decoded[size_t(li)].second, picture->keys[picture->own]);
    }
    // the files: each donor part gets the three levels under its own name
    job.step(88, "writing the kit");
    std::error_code ec;
    R.dir = dest / ("additem-" + name);
    if (fs::exists(R.dir, ec))
        fail("internal: the kit folder exists already");
    fs::create_directories(R.dir, ec);
    if (ec)
        fail("the kit folder could not be made");
    std::string plan = "item " + std::string(1, tag) + "\nlabel " + R.label + "\nkit " + hex32(joaat(R.garment)) + " " + R.garment + "\ndonor " + donor.kit[si] +
                       "\nsex " + std::to_string(f.sex) + "\n";
    std::string manifest = "{";
    std::vector<std::string> maps;
    for (const auto& part : parts) {
        const std::string destname = R.garment + "_" + part;
        for (int li = 0; li < 3; ++li) {
            auto data = decoded[size_t(li)].first;
            const size_t virt = decoded[size_t(li)].second;
            zdd::rename(data, virt, ref::CARRIER, destname);
            const auto file = zdd::loose_file(data, virt);
            const std::string stem = destname + ref::LODS[li];
            const long long at = zdd::base_offset(file, stem);
            if (at < 0)
                fail("internal: the kit's embedded name");
            write_file_atomic(R.dir / (stem + ".zdd"), file);
            plan += "file " + stem + ".zdd " + std::to_string(file.size()) + "\n";
            std::string hdr;
            for (int k = 0; k < 16; ++k) {
                char hb[4];
                snprintf(hb, sizeof hb, "%02x", unsigned(file[size_t(k)]));
                hdr += hb;
            }
            manifest += std::string(manifest.size() > 1 ? ",\n" : "\n") + " \"" + stem + "\": {\"sha256\": \"" + sha256_hex(file) + "\", \"bytes\": " +
                        std::to_string(file.size()) + ", \"header\": \"" + hdr + "\", \"joaat_at\": " + std::to_string(at) + "}";
            R.files.push_back(stem + ".zdd");
        }
        maps.push_back("map " + hex64(name64(base + "_" + part)) + " " + destname + " " + hex64(name64(destname)) + "\n");
    }
    for (const auto& m : maps)
        plan += m;
    plan += "end\n";
    manifest += "\n}\n";
    if (picture) {
        write_file_atomic(R.dir / picnote::PICTURE_NAME, picture->bytes);
        write_text_atomic(R.dir / picnote::NOTE_NAME, picnote::text(picnote::of(picture->bytes, picture->keys, picture->own)));
    }
    write_text_atomic(R.dir / "additem.txt", plan);
    write_text_atomic(R.dir / "manifest.txt", manifest);
    R.manifest_sha256 = sha256_hex(manifest);
    // read every file back
    job.step(94, "checking the kit");
    for (const auto& part : parts) {
        const std::string destname = R.garment + "_" + part;
        for (int li = 0; li < 3; ++li) {
            const std::string stem = destname + ref::LODS[li];
            const auto file = read_file(R.dir / (stem + ".zdd"), 64 << 20, "kit file");
            const Bytes b(file);
            const size_t v = b.u32(8) & 0x7ffffff0u, p = b.u32(12) & 0x7ffffff0u;
            if (file.size() != 16 + v + p || zdd::rsc8_header(v, p) != std::vector<uint8_t>(file.begin(), file.begin() + 16))
                fail("kit check: a file header is wrong");
            zdd::Drawable back(std::vector<uint8_t>(file.begin() + 16, file.end()), v, stem);
            if (picture && material::picture_of(std::vector<uint8_t>(file.begin() + 16, file.begin() + 16 + long(v)), v) != picture->keys[picture->own])
                fail("kit check: the material does not name the garment's picture");
            if (back.geos.size() != (li == 1 ? 2u : 1u))
                fail("kit check: the levels of detail changed");
            for (const auto& pal : back.palettes())
                if (back.palette_values(pal) != T || (T.size() != tsize && !back.may_grow()))
                    fail("kit check: a joint table changed");
            const auto tilted = back.tilted_boxes();
            if (tilted.size() != car[size_t(li)].tilted_boxes().size())
                fail("kit check: the far-away boxes are gone");
            for (const auto& [gi, at] : tilted) {
                float have[20];
                memcpy(have, back.r.sys.data() + at, sizeof have);
                const Box want = box_of(pos.begin(), pos.end());
                for (size_t k = 0; k < 3; ++k)
                    if (std::fabs(have[k] - want.lo[k]) > 1e-4f || std::fabs(have[4 + k] - want.hi[k]) > 1e-4f || have[8 + 5 * k] != 1)
                        fail("kit check: a far-away box does not hold the garment");
            }
            for (size_t gi = 0; gi < back.geos.size(); ++gi) {
                const auto G = back.geometry(gi);
                if (G.nv != pos.size() || G.tris.size() != fr.tri.size())
                    fail("kit check: a mesh changed size");
                for (size_t t = 0; t < fr.tri.size(); ++t) {
                    const auto& g = G.meshlets.desc[G.meshlets.words[t] >> 21];
                    const V3 at{(float(g.c & 0xFFF) - 2047.5f) / 16, (float(g.c >> 12 & 0xFFF) - 2047.5f) / 16, (float(g.d & 0xFFF) - 2047.5f) / 16};
                    for (uint32_t v : fr.tri[t])
                        if (g.d >> 12 || len(sub(pos[v], at)) > zdd::half_to_float(uint16_t(g.a >> 16)))
                            fail("kit check: a group of triangles lies outside its own sphere");
                }
                for (size_t t = 0; t < fr.tri.size(); ++t)
                    if (G.tris[t] != fr.tri[t])
                        fail("kit check: a triangle changed");
                for (size_t i = 0; i < pos.size(); ++i)
                    if (G.pos[i] != pos[i])
                        fail("kit check: a point moved");
                const bool eight = G.stream(7) != nullptr;
                for (size_t i = 0; i < pos.size(); ++i) {
                    int sum = 0;
                    bool listed = true;
                    for (int set = 0; set < (eight ? 2 : 1); ++set)
                        for (size_t k = 0; k < 4; ++k)
                            sum += (*G.stream(6 + set))[i * 4 + k], listed &= (*G.stream(8 + set))[i * 4 + k] < T.size();
                    if (sum != 255 || !listed)
                        fail("kit check: a weight row is wrong");
                }
                if (picture)
                    for (size_t i = 0; i < pos.size(); ++i)
                        for (size_t k = 0; k < 2; ++k)
                            if (std::fabs(G.uv0[i][k] - f.uv[fr.ids[i]][k]) > 1.f / 8192)
                                fail("kit check: the picture's layout changed");
            }
        }
    }
    if (picture) {
        const auto kept = read_file(R.dir / picnote::PICTURE_NAME, pool::MOST, "picture file");
        const auto note = picnote::parse(read_text(R.dir / picnote::NOTE_NAME, 4096));
        if (!picnote::wrong(note, kept).empty() || note.key() != picture->keys[picture->own])
            fail("kit check: the picture file is wrong");
        (void)pool::read(kept);
    }
    R.notes.push_back(std::to_string(pos.size()) + " points, " + std::to_string(fr.tri.size()) + " triangles, " + std::to_string(T.size()) + " joints, " +
                      std::to_string(f.colours.size()) + " regions");
    return R;
}

}  // namespace mgs::kit
