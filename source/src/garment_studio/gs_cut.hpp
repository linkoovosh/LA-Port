// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: sleeves that are one piece with the trunk.
//
// Many files have the arms hanging beside the trunk, and where the two touch they are joined: one outline round both, without the
// sleeve's inner side and without the side of the trunk. The armpit of such a file lies 15 cm too low, and lifting the arm would
// stretch a wing between them. So sleeve and trunk are cut apart along the crease between them, up to where a sewn armpit lies.
// What the file does not have (the cloth between arm and trunk) is made from the body's own skin there, lifted off a little.
#pragma once
#include "gs_limbs.hpp"
#include "gs_rays.hpp"

namespace mgs::limbs {

// along the upper arm, from the shoulder joint: the body's own armpit (the same on both leads), a sewn one a little below it, and
// from where on it is no cut of the garment any more but a join
constexpr float SEWN_PIT = 0.095f, LOW_PIT = 0.135f;

// ---------------------------------------------------------------- cutting triangles
// a new point between two others, with everything a point carries (its weld id is the caller's)
inline uint32_t between(Work& w, uint32_t a, uint32_t b, float t)
{
    const uint32_t n = uint32_t(w.pos.size());
    auto part = [&](float x, float y) { return x + (y - x) * t; };
    w.pos.push_back(add(w.pos[a], mul(sub(w.pos[b], w.pos[a]), t)));
    w.nrm.push_back(unit(add(mul(w.nrm[a], 1 - t), mul(w.nrm[b], t))));
    if (!w.uv.empty())
        w.uv.push_back({part(w.uv[a][0], w.uv[b][0]), part(w.uv[a][1], w.uv[b][1])});
    w.part.push_back(w.part[a]);
    if (!w.tint.empty()) {
        std::array<uint8_t, 3> x;
        for (size_t k = 0; k < 3; ++k)
            x[k] = uint8_t(std::clamp(int(std::lround(part(w.tint[a][k], w.tint[b][k]))), 0, 255));
        w.tint.push_back(x);
    }
    if (w.skinned)
        w.sj.push_back(w.sj[t < 0.5f ? a : b]), w.sw.push_back(w.sw[t < 0.5f ? a : b]);
    if (!w.limb.empty())
        w.limb.push_back(w.limb[t < 0.5f ? a : b]);
    if (!w.region.empty())
        w.region.push_back(w.region[a]);
    w.weld.push_back(0);
    return n;
}
// a second one at the same place
inline uint32_t again(Work& w, uint32_t v) { return between(w, v, v, 0); }

using Edge = std::pair<uint32_t, uint32_t>;  // of welded ids, the smaller first
inline Edge edge_of(uint32_t a, uint32_t b) { return {std::min(a, b), std::max(a, b)}; }
// Put a point on each of these edges (how far from the smaller id: 0..1), in every triangle that has it.
// `new_id` gets the welded id of each new point, `from` the old triangle of each new one.
inline void split_edges(Work& w, const std::map<Edge, float>& at, std::map<Edge, uint32_t>& new_id, std::vector<uint32_t>* from = nullptr)
{
    std::map<Edge, uint32_t> made;  // by unwelded points: seams keep their two sides
    auto on = [&](uint32_t a, uint32_t b) -> int64_t {
        const Edge e = edge_of(w.weld[a], w.weld[b]);
        const auto it = at.find(e);
        if (it == at.end() || e.first == e.second)
            return -1;
        const Edge own = edge_of(a, b);
        const auto have = made.find(own);
        if (have != made.end())
            return have->second;
        const uint32_t n = w.weld[a] == e.first ? between(w, a, b, it->second) : between(w, b, a, it->second);
        const auto id = new_id.emplace(e, w.nweld);
        w.nweld += id.second;
        w.weld[n] = id.first->second;
        made[own] = n;
        return n;
    };
    std::vector<uint32_t> idx;
    std::vector<std::array<uint8_t, 3>> colour;
    idx.reserve(w.idx.size() * 3 / 2), colour.reserve(w.tri_colour.size() * 3 / 2);
    if (from)
        from->clear();
    auto give = [&](size_t t, std::initializer_list<uint32_t> list) {
        idx.insert(idx.end(), list);
        for (size_t i = 0; i < list.size() / 3; ++i) {
            if (t < w.tri_colour.size())
                colour.push_back(w.tri_colour[t]);
            if (from)
                from->push_back(uint32_t(t));
        }
    };
    const size_t nt = w.triangles();
    for (size_t t = 0; t < nt; ++t) {
        const uint32_t T[3] = {w.idx[t * 3], w.idx[t * 3 + 1], w.idx[t * 3 + 2]};
        const int64_t m[3] = {on(T[0], T[1]), on(T[1], T[2]), on(T[2], T[0])};
        const int n = (m[0] >= 0) + (m[1] >= 0) + (m[2] >= 0);
        size_t k = 0;
        if (n == 1)
            k = m[0] >= 0 ? 0 : m[1] >= 0 ? 1 : 2;
        else if (n == 2)
            k = ((m[0] < 0 ? 0 : m[1] < 0 ? 1 : 2) + 1) % 3;
        const uint32_t a = T[k], b = T[(k + 1) % 3], c = T[(k + 2) % 3];
        const uint32_t x = uint32_t(m[k]), y = uint32_t(m[(k + 1) % 3]), z = uint32_t(m[(k + 2) % 3]);
        if (n == 0)
            give(t, {a, b, c});
        else if (n == 1)
            give(t, {a, x, c, x, b, c});
        else if (n == 2)
            give(t, {x, b, y, a, x, y, a, y, c});
        else
            give(t, {a, x, z, x, b, y, z, y, c, x, y, z});
    }
    w.idx = std::move(idx);
    if (!w.tri_colour.empty())
        w.tri_colour = std::move(colour);
}
// Split the edges that are longer than `most`, where `here` says so (by welded id), as long as the triangles stay below `budget`.
template <class Here>
inline void refine_long(Work& w, float most, size_t budget, Here&& here)
{
    for (int round = 0; round < 4; ++round) {
        std::vector<V3> P(w.nweld);
        for (size_t v = 0; v < w.pos.size(); ++v)
            P[w.weld[v]] = w.pos[v];
        std::vector<std::pair<float, Edge>> all;
        for (const auto& e : welded_edges(w)) {
            const float l = dist2(P[e.first], P[e.second]);
            if (l > most * most && here(P[e.first], P[e.second]))
                all.push_back({l, e});
        }
        if (all.empty() || w.triangles() >= budget)
            return;
        const size_t left = (budget - w.triangles()) / 2;
        if (all.size() > left) {
            std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
            all.resize(left);
        }
        std::map<Edge, float> at;
        for (const auto& [l, e] : all)
            at[e] = 0.5f;
        std::map<Edge, uint32_t> id;
        split_edges(w, at, id);
    }
}

// ---------------------------------------------------------------- the cut
struct Cut {
    bool on = false;
    float pit = 0;                                  // the file's own armpit, along the arm from the shoulder joint
    std::vector<uint32_t> sleeve_edge, trunk_edge;  // welded ids of the two new borders
    std::vector<float> below;                       // for each: how far below the end of the cut, along the arm
};
// the bones of the arm as the garment holds it: shoulder, elbow, wrist
inline std::vector<V3> bones_of(const Body& b, const Bend& bend, int side)
{
    return {bend.upper.at(b.rest.at({Arm, side})), bend.upper.at(b.rest.at({Forearm, side})), bend.lower.at(b.rest.at({Hand, side}))};
}
inline Cut cut_free(Work& w, Net& n, Tube& t, const Grid& grid, const std::vector<V3>& bone, int limb)
{
    Cut c;
    c.pit = t.pit - along(t.line, bone[0]);
    if (c.pit < LOW_PIT)
        return c;
    const float sx = limb == 1 ? 1.f : -1.f;
    const size_t count = n.at.size();
    std::vector<float> x(count), f(count, 0.02f);
    std::vector<char> fixed(count, 1);
    std::vector<uint32_t> own;
    for (uint32_t i = 0; i < count; ++i)
        if (t.in[i])
            own.push_back(i);
    const auto next_to = along_cloth(n, own);
    for (uint32_t i = 0; i < count; ++i) {
        const V3& p = n.at[i];
        x[i] = along(bone, p);
        if (t.in[i]) {
            f[i] = -0.02f;
            continue;
        }
        // (the tube starts on a ring that may lie askew: what is close to it is asked like the rest)
        if (p[0] * sx < 0.03f || (beside(t, p, 0.004f) && next_to[i] > 0.03f) || x[i] < SEWN_PIT - 0.05f)
            continue;
        const auto arm = grid.closest(p, 0.16f, limb), trunk = grid.closest(p, 0.16f, 0);
        if (arm.tri < 0)
            continue;
        f[i] = trunk.tri < 0 ? -0.02f : std::clamp(arm.sd - trunk.sd, -0.02f, 0.02f), fixed[i] = 0;
    }
    for (int pass = 0; pass < 3; ++pass) {
        const auto was = f;
        for (uint32_t i = 0; i < count; ++i) {
            if (fixed[i] || n.first[i] == n.first[i + 1])
                continue;
            float s = 0;
            for (uint32_t k = n.first[i]; k < n.first[i + 1]; ++k)
                s += was[n.link[k].first];
            f[i] = 0.5f * was[i] + 0.5f * s / float(n.first[i + 1] - n.first[i]);
        }
    }
    // no islands: the sleeve is what hangs together with its far end, the rest is trunk; and the other way round
    for (const bool sleeve : {true, false}) {
        Groups g(count);
        auto mine = [&](uint32_t i) { return sleeve ? f[i] < 0 && x[i] > SEWN_PIT - 0.02f : f[i] >= 0; };
        for (uint32_t i = 0; i < count; ++i)
            if (mine(i))
                for (uint32_t k = n.first[i]; k < n.first[i + 1]; ++k)
                    if (mine(n.link[k].first))
                        g.join(i, n.link[k].first);
        std::vector<char> whole(count, 0);
        for (uint32_t i = 0; i < count; ++i)
            if (mine(i) && (sleeve ? t.in[i] != 0 : n.at[i][0] * sx < 0.02f))
                whole[g.of(i)] = 1;
        for (uint32_t i = 0; i < count; ++i)
            if (mine(i) && !whole[g.of(i)])
                f[i] = sleeve ? 0.001f : -0.001f;
    }
    for (auto& v : f)  // (no point right on the line)
        if (std::fabs(v) < 5e-4f)
            v = v < 0 ? -5e-4f : 5e-4f;
    // which triangles the line may cut: below where the armpit is to be, on the side of the trunk
    const size_t nt = w.triangles();
    std::map<Edge, float> at;
    auto ids = [&](size_t q) { return std::array<uint32_t, 3>{w.weld[w.idx[q * 3]], w.weld[w.idx[q * 3 + 1]], w.weld[w.idx[q * 3 + 2]]}; };
    std::vector<char> may(nt, 0);
    for (size_t q = 0; q < nt; ++q) {
        const auto T = ids(q);
        const int below = (f[T[0]] < 0) + (f[T[1]] < 0) + (f[T[2]] < 0);
        if (below == 0 || below == 3 || std::min({x[T[0]], x[T[1]], x[T[2]]}) < SEWN_PIT)
            continue;
        if (!inner(t, n.at[T[0]]) || !inner(t, n.at[T[1]]) || !inner(t, n.at[T[2]]))
            continue;
        may[q] = 1;
        for (size_t e = 0; e < 3; ++e) {
            const Edge k = edge_of(T[e], T[(e + 1) % 3]);
            if (k.first != k.second && (f[k.first] < 0) != (f[k.second] < 0))
                at[k] = std::clamp(f[k.first] / (f[k.first] - f[k.second]), 0.05f, 0.95f);
        }
    }
    if (at.size() < 4)
        return c;
    std::map<Edge, uint32_t> id;
    std::vector<uint32_t> from;
    split_edges(w, at, id, &from);
    // the line's points: the trunk's side gets its own, except where the line ends inside the cloth
    f.resize(w.nweld, 0.f);
    const std::vector<float> side = f;  // (0 on the line)
    std::vector<char> line(w.nweld, 0), end(w.nweld, 0);
    for (const auto& [e, i] : id)
        line[i] = 1;
    for (size_t q = 0; q < w.triangles(); ++q)
        if (!may[from[q]])
            for (uint32_t i : ids(q))
                end[i] = 1;
    std::map<uint32_t, uint32_t> copy, second;  // point -> its copy, welded id -> the copy's
    for (size_t q = 0; q < w.triangles(); ++q) {
        const auto T = ids(q);
        if (!may[from[q]] || !(side[T[0]] + side[T[1]] + side[T[2]] > 0))
            continue;
        for (size_t k = 0; k < 3; ++k) {
            if (!line[T[k]] || end[T[k]])
                continue;
            const uint32_t v = w.idx[q * 3 + k];
            auto it = copy.find(v);
            if (it == copy.end()) {
                it = copy.emplace(v, again(w, v)).first;
                const auto s = second.emplace(T[k], w.nweld);
                w.nweld += s.second;
                w.weld[it->second] = s.first->second;
            }
            w.idx[q * 3 + k] = it->second;
        }
    }
    f.resize(w.nweld, 0.f);
    for (const auto& [a, b] : second)
        c.sleeve_edge.push_back(a), c.trunk_edge.push_back(b), f[a] = -0.001f, f[b] = 0.001f;
    for (uint32_t i = 0; i < c.sleeve_edge.size(); ++i)
        for (size_t v = 0; v < w.pos.size(); ++v)
            if (w.weld[v] == c.sleeve_edge[i]) {
                c.below.push_back(std::max(0.f, along(bone, w.pos[v]) - SEWN_PIT));
                break;
            }
    // the sleeve as it is now
    n = net_of(w);
    std::vector<char> in(n.at.size(), 0);
    {
        std::vector<uint32_t> todo;
        for (uint32_t i = 0; i < t.in.size(); ++i)
            if (t.in[i])
                in[i] = 1, todo.push_back(i);
        while (!todo.empty()) {
            const uint32_t i = todo.back();
            todo.pop_back();
            for (uint32_t k = n.first[i]; k < n.first[i + 1]; ++k) {
                const uint32_t o = n.link[k].first;
                if (!in[o] && f[o] < 0 && along(bone, n.at[o]) > SEWN_PIT)
                    in[o] = 1, todo.push_back(o);
            }
        }
    }
    float all = 0, over = 0;
    for (uint32_t i = 0; i < n.at.size(); ++i)
        if (in[i])
            all += n.area[i], over += n.at[i][0] * sx < 0.02f ? n.area[i] : 0;
    if (over > all * 0.02f) {  // (it did not come apart: as before)
        t.in.resize(n.at.size(), 0);
        return c;
    }
    t.in = in, t.pit = along(t.line, bone[0]) + SEWN_PIT;
    c.on = true;
    return c;
}

// ---------------------------------------------------------------- closing what the cut left open
// The two new borders lie on the skin of their side, and the cloth next to them comes along. Towards the end of the cut they stay where
// they are: there the cloth is whole, and pulling it would fold the shoulder.
inline void pull_in(Work& w, const std::vector<uint32_t>& edge, const std::vector<float>& below, const Grid& grid, int limb, float gap = 0.0065f)
{
    if (edge.empty() || below.size() != edge.size())
        return;
    const Net n = net_of(w);
    std::vector<V3> way;
    std::vector<uint32_t> from;
    for (size_t e = 0; e < edge.size(); ++e) {
        const uint32_t i = edge[e];
        const auto h = grid.closest(n.at[i], 0.2f, limb);
        const float x = std::clamp(below[e] / 0.07f, 0.f, 1.f);
        from.push_back(i), way.push_back(h.tri < 0 ? V3{0, 0, 0} : mul(sub(add(h.q, mul(h.n, gap)), n.at[i]), x * x * (3 - 2 * x)));
    }
    const auto d = along_cloth(n, from);
    std::vector<V3> move(n.at.size(), V3{0, 0, 0});
    for (uint32_t i = 0; i < n.at.size(); ++i) {
        if (d[i] > 0.12f)
            continue;
        V3 m{0, 0, 0};
        float sum = 0;
        for (size_t e = 0; e < from.size(); ++e) {
            const float a = dist2(n.at[i], n.at[from[e]]) + 1e-6f;
            m = add(m, mul(way[e], 1 / (a * a))), sum += 1 / (a * a);
        }
        m = mul(m, 1 / sum);
        const float r = 1 - d[i] / std::clamp(len(m) * 2.2f, 0.03f, 0.12f);
        if (r > 0)
            move[i] = mul(m, r * r * (3 - 2 * r));
    }
    for (size_t v = 0; v < w.pos.size(); ++v)
        w.pos[v] = add(w.pos[v], move[w.weld[v]]);
}

// The cloth the file does not have: the skin that lies open beside the slit, lifted off by `gap`.
// `side_of` = the garment's own cloth next to it, whose colour it takes (triangles).
struct Lining {
    size_t triangles = 0;
};
inline Lining line_open(Work& w, const Body& b, const Cut& c, int limb, float longer, float gap = 0.004f)
{
    Lining out;
    const int side = limb;
    const float sx = limb == 1 ? 1.f : -1.f;
    // cloth of either side, for the question what is open
    std::vector<V3> P = w.pos;
    std::vector<Rays::Tri> sleeve, trunk;
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3) {
        const Rays::Tri T{w.idx[t], w.idx[t + 1], w.idx[t + 2]};
        int arm = 0, body = 0;
        for (uint32_t v : T)
            arm += w.limb[v] == ONLY + limb || (is_web(w.limb[v]) && web_of(w.limb[v]).part > 0.4f), body += w.limb[v] == ONLY || w.limb[v] <= 0 || is_web(w.limb[v]);
        if (arm >= 2)
            sleeve.push_back(T);
        if (body >= 2)
            trunk.push_back(T);
    }
    Rays on_arm, on_trunk;
    on_arm.build(P, sleeve), on_trunk.build(P, trunk);
    // the skin as one surface, finer beside the slit: the body's own points lie up to 5 cm apart
    std::vector<V3> at(w.nweld);
    for (size_t v = 0; v < w.pos.size(); ++v)
        at[w.weld[v]] = w.pos[v];
    Box beside;
    for (const auto* list : {&c.sleeve_edge, &c.trunk_edge})
        for (uint32_t i : *list)
            beside.add(at[i]);
    auto inside = [&](const V3& p, float more) {
        for (size_t k = 0; k < 3; ++k)
            if (p[k] < beside.lo[k] - more || p[k] > beside.hi[k] + more)
                return false;
        return true;
    };
    Work skin;
    skin.pos = b.pos, skin.nrm = b.nrm, skin.skinned = true;
    skin.part.assign(b.pos.size(), 0);
    skin.sj.assign(b.pos.size(), {}), skin.sw.assign(b.pos.size(), {});
    for (uint32_t v = 0; v < b.pos.size(); ++v)
        skin.sj[v][0] = v;  // (whose limb it is: a new point takes it from the nearer end)
    for (const auto& t : b.tris)
        skin.idx.insert(skin.idx.end(), {t[0], t[1], t[2]});
    weld(skin);
    refine_long(skin, 0.014f, skin.triangles() + 12000, [&](const V3& p, const V3& q) { return inside(p, 0.05f) && inside(q, 0.05f); });
    std::vector<uint32_t> one(skin.nweld, 0);
    std::vector<V3> N(skin.nweld, V3{0, 0, 0}), S(skin.nweld);
    for (uint32_t v = 0; v < skin.pos.size(); ++v)
        one[skin.weld[v]] = skin.sj[v][0], S[skin.weld[v]] = skin.pos[v], N[skin.weld[v]] = add(N[skin.weld[v]], skin.nrm[v]);
    for (auto& v : N)
        v = unit(v);
    const std::vector<V3> bone{b.rest.at({Arm, side}), b.rest.at({Forearm, side}), b.rest.at({Hand, side})};
    const float low = c.pit * longer;
    float bottom = bone[0][2] - low;  // (the trunk's side reaches down as far as the slit)
    for (uint32_t i : c.trunk_edge)
        bottom = std::min(bottom, at[i][2]);
    const Net s = net_of(skin, 0.0002f, 0.0004f);
    std::vector<char> arm_open(skin.nweld, 0), trunk_open(skin.nweld, 0);
    for (const bool on_the_arm : {true, false}) {
        auto& open = on_the_arm ? arm_open : trunk_open;
        const auto& edge = on_the_arm ? c.sleeve_edge : c.trunk_edge;
        // the skin beside the slit that no cloth of its side covers
        std::vector<char> may(skin.nweld, 0);
        for (uint32_t i = 0; i < skin.nweld; ++i) {
            const uint32_t v = one[i];
            const V3& p = S[i];
            if (p[0] * sx < 0.02f || !inside(p, 0.04f) || (b.share[v][size_t(limb)] > 0.5f) != on_the_arm)
                continue;
            const float x = along(bone, p);
            if (on_the_arm ? x > low + 0.03f || x < 0.03f : p[2] < bottom - 0.012f || p[2] > bone[0][2] - 0.02f || N[i][0] * sx < -0.2f)
                continue;
            bool covered = false;
            (on_the_arm ? on_arm : on_trunk).through(sub(p, mul(N[i], 0.02f)), add(p, mul(N[i], 0.08f)), [&](float, uint32_t) { covered = true; });
            may[i] = !covered;
        }
        std::vector<float> d(skin.nweld, 1e9f);
        std::priority_queue<std::pair<float, uint32_t>, std::vector<std::pair<float, uint32_t>>, std::greater<>> q;
        for (uint32_t i = 0; i < skin.nweld; ++i) {
            if (!may[i])
                continue;
            for (uint32_t k : edge)
                if (dist2(at[k], S[i]) < 0.04f * 0.04f) {
                    d[i] = 0, q.push({0.f, i});
                    break;
                }
        }
        while (!q.empty()) {
            const auto [x, i] = q.top();
            q.pop();
            if (x > d[i])
                continue;
            open[i] = 1;
            for (uint32_t k = s.first[i]; k < s.first[i + 1]; ++k) {
                const auto [o, l] = s.link[k];
                if (may[o] && x + l < d[o] && x + l < 0.10f)
                    d[o] = x + l, q.push({d[o], o});
            }
        }
    }
    // (sum of the garment's colours near the cut: the triangle nearest to it lends its place in the picture)
    uint32_t lend = UINT32_MAX;
    std::array<uint8_t, 3> colour{160, 160, 160};
    {
        std::vector<char> edge(w.nweld, 0);
        for (uint32_t i : c.sleeve_edge)
            edge[i] = 1;
        for (uint32_t i : c.trunk_edge)
            edge[i] = 1;
        V3 sum{0, 0, 0};
        float area = 0;
        std::vector<uint32_t> list;
        for (uint32_t t = 0; t < w.triangles(); ++t) {
            if (!(edge[w.weld[w.idx[t * 3]]] || edge[w.weld[w.idx[t * 3 + 1]]] || edge[w.weld[w.idx[t * 3 + 2]]]))
                continue;
            const float a = tri_area(w.pos[w.idx[t * 3]], w.pos[w.idx[t * 3 + 1]], w.pos[w.idx[t * 3 + 2]]);
            const auto q = t < w.tri_colour.size() ? w.tri_colour[t] : colour;
            sum = add(sum, mul(V3{float(q[0]), float(q[1]), float(q[2])}, a)), area += a;
            list.push_back(t);
        }
        if (area > 0)
            sum = mul(sum, 1 / area);
        float best = 1e18f;
        for (uint32_t t : list) {
            const auto q = t < w.tri_colour.size() ? w.tri_colour[t] : colour;
            const float d = dist2(sum, V3{float(q[0]), float(q[1]), float(q[2])});
            if (d < best)
                best = d, lend = t;
        }
        if (lend != UINT32_MAX && lend < w.tri_colour.size())
            colour = w.tri_colour[lend];
    }
    if (lend == UINT32_MAX)
        return out;
    const uint32_t like = w.idx[size_t(lend) * 3];
    V2 uv{0, 0};
    if (!w.uv.empty())
        for (size_t k = 0; k < 3; ++k)
            uv[0] += w.uv[w.idx[size_t(lend) * 3 + k]][0] / 3, uv[1] += w.uv[w.idx[size_t(lend) * 3 + k]][1] / 3;
    // a little farther than what is open, so that it reaches under the cloth beside it
    for (const bool on_the_arm : {true, false}) {
        auto& open = on_the_arm ? arm_open : trunk_open;
        std::vector<uint32_t> start;
        for (uint32_t i = 0; i < open.size(); ++i)
            if (open[i])
                start.push_back(i);
        if (start.empty())
            continue;
        // 2 cm everywhere; beside the trunk up to 6 cm where the cloth stands off the skin, there one can look in from the side
        std::vector<float> d(s.at.size(), 1e9f);
        std::priority_queue<std::pair<float, uint32_t>, std::vector<std::pair<float, uint32_t>>, std::greater<>> q;
        for (uint32_t i : start)
            d[i] = 0, q.push({0.f, i});
        while (!q.empty()) {
            const auto [x, i] = q.top();
            q.pop();
            if (x > d[i])
                continue;
            for (uint32_t k = s.first[i]; k < s.first[i + 1]; ++k) {
                const auto [o, l] = s.link[k];
                if (x + l >= d[o] || x + l > (on_the_arm ? 0.02f : 0.06f))
                    continue;
                if (x + l > 0.02f) {
                    float high = 1;
                    if (S[o][2] > bone[0][2] - 0.02f || b.share[one[o]][size_t(limb)] > 0.5f)
                        continue;
                    on_trunk.through(S[o], add(S[o], mul(N[o], 0.08f)), [&](float where, uint32_t) { high = std::min(high, where * 0.08f); });
                    if (high < 0.009f)
                        continue;
                }
                d[o] = x + l, q.push({d[o], o});
            }
        }
        std::map<uint32_t, uint32_t> made;
        for (const auto& T : s.tri) {
            if (std::max({d[T[0]], d[T[1]], d[T[2]]}) > 0.06f)
                continue;
            for (uint32_t i : T) {
                auto it = made.find(i);
                if (it == made.end()) {
                    const uint32_t v = again(w, like);
                    w.pos[v] = add(S[i], mul(N[i], gap)), w.nrm[v] = N[i];
                    if (!w.uv.empty())
                        w.uv[v] = uv;
                    w.limb[v] = int8_t(on_the_arm ? ONLY + limb : ONLY);
                    w.weld[v] = w.nweld++;
                    it = made.emplace(i, v).first;
                }
                w.idx.push_back(it->second);
            }
            if (!w.tri_colour.empty())
                w.tri_colour.push_back(colour);
            ++out.triangles;
        }
    }
    return out;
}

}  // namespace mgs::limbs
