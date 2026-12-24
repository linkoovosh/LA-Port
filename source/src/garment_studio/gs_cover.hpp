// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: the garment over the skin, not in it.
//
// Pushing each cloth point off the skin next to it is not enough: a triangle between three points that are all outside can still cut
// through the chest. So the question is asked from the other side. From every place of the skin a line goes outwards; where the
// outermost cloth on it lies under the skin, the cloth has to come out by that much. These needs become one smooth field over the
// body, and all layers of cloth over a place move by the same amount, so that lining, shell and pockets keep their order.
#pragma once
#include "gs_cut.hpp"

namespace mgs::cover {
using namespace mgs::body;

// ---------------------------------------------------------------- the skin as one surface
struct Skin {
    std::vector<V3> at, out;             // welded points; the direction away from the body, smoothed over a few centimetres
    std::vector<uint32_t> one;           // a point of the body for each
    std::vector<float> deep;             // how far inside a line may start without coming out at the other side
    std::vector<std::array<uint32_t, 3>> tri;
    std::vector<uint32_t> first;
    std::vector<std::pair<uint32_t, float>> link;
};
inline Skin skin_of(const Body& b)
{
    Work w;
    w.pos = b.pos, w.nrm = b.nrm;
    for (const auto& t : b.tris)
        w.idx.insert(w.idx.end(), {t[0], t[1], t[2]});
    weld(w);
    Skin s;
    const size_t count = w.nweld;
    s.at.assign(count, V3{0, 0, 0}), s.out.assign(count, V3{0, 0, 0}), s.one.assign(count, 0);
    for (uint32_t v = 0; v < b.pos.size(); ++v)
        s.at[w.weld[v]] = b.pos[v], s.one[w.weld[v]] = v;
    double same = 0;  // (do the triangles turn the way the normals point?)
    std::vector<V3> face;
    for (const auto& t : b.tris) {
        const std::array<uint32_t, 3> T{w.weld[t[0]], w.weld[t[1]], w.weld[t[2]]};
        if (T[0] == T[1] || T[1] == T[2] || T[0] == T[2])
            continue;
        const V3 n = cross(sub(s.at[T[1]], s.at[T[0]]), sub(s.at[T[2]], s.at[T[0]]));
        for (uint32_t v : t)
            same += double(dot(n, b.nrm[v]));
        s.tri.push_back(T), face.push_back(n);
    }
    for (size_t t = 0; t < s.tri.size(); ++t) {
        if (same < 0)
            face[t] = mul(face[t], -1);
        for (uint32_t i : s.tri[t])
            s.out[i] = add(s.out[i], face[t]);
    }
    const auto e = welded_edges(w);
    s.first.assign(count + 1, 0);
    for (const auto& x : e)
        ++s.first[x.first + 1], ++s.first[x.second + 1];
    for (size_t i = 1; i < s.first.size(); ++i)
        s.first[i] += s.first[i - 1];
    s.link.resize(e.size() * 2);
    std::vector<uint32_t> fill(s.first.begin(), s.first.end() - 1);
    for (const auto& x : e) {
        const float d = std::sqrt(dist2(s.at[x.first], s.at[x.second]));
        s.link[fill[x.first]++] = {x.second, d}, s.link[fill[x.second]++] = {x.first, d};
    }
    for (auto& n : s.out)
        n = unit(n);
    const auto raw = s.out;
    for (int pass = 0; pass < 6; ++pass) {
        const auto was = s.out;
        for (uint32_t i = 0; i < count; ++i) {
            V3 m = was[i];
            for (uint32_t k = s.first[i]; k < s.first[i + 1]; ++k)
                m = add(m, was[s.link[k].first]);
            m = unit(m);
            if (dot(m, raw[i]) > 0.35f)
                s.out[i] = m;
        }
    }
    Rays r;
    r.build(s.at, s.tri, 0.03f);
    s.deep.assign(count, 0.f);
    const float arm = b.rest.at({Arm, 1})[2];
    for (uint32_t i = 0; i < count; ++i) {
        // skin inside another part of the body (the end of one piece in the next) is nothing to cover
        float first = 2;
        bool leaves = false;
        r.through(add(s.at[i], mul(raw[i], 0.0015f)), add(s.at[i], mul(raw[i], 0.25f)), [&](float t, uint32_t q) {
            if (t < first)
                first = t, leaves = dot(face[q], raw[i]) > 0;
        });
        if (first < 2 && leaves)
            continue;
        float thick = 0.25f;
        r.through(sub(s.at[i], mul(s.out[i], 0.004f)), sub(s.at[i], mul(s.out[i], 0.25f)), [&](float t, uint32_t) { thick = std::min(thick, 0.004f + t * 0.246f); });
        // how far the cloth may have sunk in: the chest deep, an arm less, the neck and the head hardly
        const auto& share = b.share[s.one[i]];
        const V3& p = s.at[i];
        const bool neck = b.region[s.one[i]] == HeadRegion || (p[2] > arm + 0.045f && std::fabs(p[0]) < 0.085f);
        s.deep[i] = std::min(thick * 0.45f, neck ? 0.02f : share[1] + share[2] > 0.5f ? 0.04f : 0.065f);
    }
    return s;
}

// ---------------------------------------------------------------- cloth over every place of the skin
struct Report {
    int bare = 0;       // places of the skin that showed through, before
    int left = 0;       // and after
    float most = 0;     // the largest move of a cloth point (m)
};
// which limb a piece of cloth belongs to, as far as that is certain: 0 trunk, 1..4, -1 may be any
inline int limb_of_code(int code)
{
    if (limbs::is_web(code) || code < 0)
        return -1;
    return code >= limbs::ONLY ? code - limbs::ONLY : code;
}
// does this place of the skin have to do with cloth of that limb?
inline bool belongs(const Body& b, uint32_t v, int limb, bool strict)
{
    const auto& s = b.share[v];
    if (limb < 0)
        return true;
    if (limb == 0)
        return s[1] + s[2] < (strict ? 0.35f : 0.6f);
    if (limb <= 2)
        return s[size_t(limb)] > 0.25f;
    return s[size_t(7 - limb)] < 0.5f;  // (a trouser leg: not the other leg)
}
// Move the cloth out until none of the skin under it shows. `gap` = how far it lies off the skin at least.
inline Report over_skin(Work& w, const Body& b, Kind kind, const Job& job, float gap = 0.006f)
{
    Report r;
    if (rigid(kind) || kind == Kind::Shoes || w.idx.empty())
        return r;
    const Skin s = skin_of(b);
    const float hip = b.rest.at({Thigh, 1})[2];
    const bool upper = kind == Kind::Top || kind == Kind::Vest || kind == Kind::Bag;
    const float reach = kind == Kind::Bag ? 0.4f : 0.09f, slope = 0.4f, most = 0.07f;
    // finer cloth where it lies near the skin, so that it can follow a curve
    {
        Grid g;
        g.build(b);
        limbs::refine_long(w, 0.03f, 38000, [&](const V3& x, const V3& y) { return std::fabs(g.closest(mid(x, y), 0.05f).sd) < 0.05f; });
    }
    std::vector<V3> P(w.nweld);
    std::vector<int> L(w.nweld, -1);
    for (size_t v = 0; v < w.pos.size(); ++v)
        P[w.weld[v]] = w.pos[v], L[w.weld[v]] = v < w.limb.size() ? limb_of_code(w.limb[v]) : -1;
    const std::vector<V3> start = P;
    std::vector<Rays::Tri> tri;
    std::vector<int> of;  // the limb of each triangle
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3) {
        const Rays::Tri T{w.weld[w.idx[t]], w.weld[w.idx[t + 1]], w.weld[w.idx[t + 2]]};
        if (T[0] == T[1] || T[1] == T[2] || T[0] == T[2])
            continue;
        tri.push_back(T);
        of.push_back(L[T[0]] == L[T[1]] && L[T[1]] == L[T[2]] ? L[T[0]] : -1);
    }
    // the skin points next to each cloth point, of its own limb
    Grid body_grid;
    body_grid.build(b);
    std::vector<uint32_t> to_skin(b.pos.size(), 0);
    {
        Work q;
        q.pos = b.pos;
        weld(q);
        to_skin = q.weld;
    }
    std::vector<std::array<std::pair<uint32_t, float>, 6>> by(P.size());
    auto beside = [&] {
        std::vector<std::pair<float, uint32_t>> found;
        for (uint32_t i = 0; i < P.size(); ++i) {
            body_grid.nearest(P[i], 6, 0.16f, found, L[i] >= 0 ? L[i] : -1);
            float sum = 0;
            by[i].fill({0, 0.f});
            for (size_t k = 0; k < found.size() && k < 6; ++k)
                sum += by[i][k].second = 1 / (found[k].first + 1e-5f), by[i][k].first = to_skin[found[k].second];
            if (sum > 0)
                for (auto& x : by[i])
                    x.second /= sum;
        }
    };
    Rays rays;
    std::vector<float> need(s.at.size(), 0);
    std::vector<uint32_t> hit(s.at.size(), 0);
    Box box;
    std::vector<char> asks(s.at.size(), 0);  // skin that had cloth at the start; the rest is bare because the garment is cut so
    auto ask = [&](bool first_time) {
        rays.build(P, tri);
        box = Box{};
        for (const auto& p : P)
            box.add(p);
        int open = 0;
        for (uint32_t i = 0; i < s.at.size(); ++i) {
            need[i] = 0;
            const V3& p = s.at[i];
            if (s.deep[i] <= 0 || (!first_time && !asks[i]))
                continue;
            if (p[2] < box.lo[2] - 0.02f || p[2] > box.hi[2] + 0.02f)
                continue;
            if (upper && s.out[i][2] < -0.5f && p[2] < hip + 0.03f)
                continue;  // (the underside of the trunk: nothing a top has to cover)
            const float in = s.deep[i];
            float high = 0;
            bool any = false;
            uint32_t which = 0;
            rays.through(sub(p, mul(s.out[i], in)), add(p, mul(s.out[i], reach)), [&](float t, uint32_t q) {
                if (!belongs(b, s.one[i], of[q], true))
                    return;
                const V3 n = unit(cross(sub(P[tri[q][1]], P[tri[q][0]]), sub(P[tri[q][2]], P[tri[q][0]])));
                if (std::fabs(dot(n, s.out[i])) < 0.4f)
                    return;  // (cloth across the body, like the closed end of a neck or a hem)
                const float h = t * (in + reach) - in;
                if (!any || h > high)
                    any = true, high = h, which = q;
            });
            if (!any)
                continue;
            asks[i] = 1;
            open += high < 0.0005f;
            if (high < gap - 0.0008f)
                need[i] = gap - high, hit[i] = which;
        }
        if (first_time)
            r.bare = open;
        r.left = open;
        return open;
    };
    for (int round = 0; round < 7; ++round) {
        job.check();
        ask(round == 0);
        if (round == 6)
            break;
        // the needs as a field that falls off slowly over the skin
        std::vector<float> f = need;
        std::priority_queue<std::pair<float, uint32_t>> q;
        for (uint32_t i = 0; i < f.size(); ++i)
            if (f[i] > 0)
                q.push({f[i], i});
        if (q.empty())
            break;
        while (!q.empty()) {
            const auto [x, i] = q.top();
            q.pop();
            if (x < f[i])
                continue;
            for (uint32_t k = s.first[i]; k < s.first[i + 1]; ++k) {
                const auto [o, l] = s.link[k];
                const float y = x - slope * l;
                if (y > f[o] + 1e-6f)
                    f[o] = y, q.push({y, o});
            }
        }
        beside();
        std::vector<V3> d(P.size(), V3{0, 0, 0});
        for (uint32_t i = 0; i < P.size(); ++i)
            for (const auto& [k, x] : by[i])
                if (x > 0 && f[k] > 0)
                    d[i] = add(d[i], mul(s.out[k], f[k] * x));
        // the triangle that lies too deep comes out by all of it, wherever its corners are
        std::vector<std::pair<float, uint32_t>> order;
        for (uint32_t i = 0; i < need.size(); ++i)
            if (need[i] > 0)
                order.push_back({need[i], i});
        std::sort(order.begin(), order.end());
        for (const auto& [x, i] : order)
            for (uint32_t c : tri[hit[i]]) {
                const float have = dot(d[c], s.out[i]);
                if (have < x && dist2(P[c], s.at[i]) < 0.05f * 0.05f)
                    d[c] = add(d[c], mul(s.out[i], x - have));
            }
        for (uint32_t i = 0; i < P.size(); ++i) {
            P[i] = add(P[i], d[i]);
            const V3 way = sub(P[i], start[i]);  // (cloth that would have to come farther does not fit: that is no question of cover)
            if (len(way) > most)
                P[i] = add(start[i], mul(way, most / len(way)));
        }
    }
    for (uint32_t i = 0; i < P.size(); ++i)
        r.most = std::max(r.most, len(sub(P[i], start[i])));
    for (size_t v = 0; v < w.pos.size(); ++v)
        w.pos[v] = P[w.weld[v]];
    return r;
}

// A hood or a high collar beside the head. The head is full of folds (the ears), and cloth that is pushed out of them point by point
// ends in spikes. So the head counts as a smooth outline here: its largest reach at every height and in every direction. All layers of
// cloth at a place move by the same amount, straight away from the middle, and the cloth around them follows with a slope.
// Returns the largest move (m).
inline float off_head(Work& w, const Body& b, Kind kind, float gap = 0.008f)
{
    if (rigid(kind) || kind == Kind::Shoes || kind == Kind::Bottom)
        return 0;
    constexpr int TURN = 72;
    constexpr float HIGH = 0.01f, SLOPE = 0.55f, MOST = 0.1f, PI = 3.14159265f;
    const auto joint = b.rest.find({Head, 0});
    const float low = joint != b.rest.end() ? joint->second[2] - 0.025f : b.top - 0.19f;
    float front = 1e9f, back = -1e9f;
    for (size_t v = 0; v < b.pos.size(); ++v)
        if (b.region[v] == HeadRegion && b.pos[v][2] > low)
            front = std::min(front, b.pos[v][1]), back = std::max(back, b.pos[v][1]);
    const int rows = int((b.top - low) / HIGH) + 3;
    if (!(front < back) || rows < 5 || rows > 60)
        return 0;
    const float mid_y = (front + back) / 2;
    std::vector<float> wide(size_t(rows) * TURN, 0.f);
    auto place = [&](const V3& p, int& row, int& turn) {
        row = int(std::floor((p[2] - low) / HIGH));
        turn = int(std::floor((std::atan2(p[1] - mid_y, p[0]) / (2 * PI) + 1) * TURN)) % TURN;
        return row >= 0 && row < rows;
    };
    auto far_out = [&](const V3& p) { return std::sqrt(p[0] * p[0] + (p[1] - mid_y) * (p[1] - mid_y)); };
    for (const auto& t : b.tris) {
        const V3 &A = b.pos[t[0]], &B = b.pos[t[1]], &C = b.pos[t[2]];
        if (b.region[t[0]] != HeadRegion || std::max({A[2], B[2], C[2]}) < low)
            continue;
        const int n = 1 + int(std::sqrt(std::max({dist2(A, B), dist2(B, C), dist2(C, A)})) / 0.004f);
        for (int i = 0; i <= n; ++i)
            for (int k = 0; i + k <= n; ++k) {
                const V3 p = add(A, add(mul(sub(B, A), float(i) / float(n)), mul(sub(C, A), float(k) / float(n))));
                int row, turn;
                if (place(p, row, turn))
                    wide[size_t(row * TURN + turn)] = std::max(wide[size_t(row * TURN + turn)], far_out(p));
            }
    }
    // the largest reach within 2 cm and 10 degrees, then even
    for (int pass = 0; pass < 5; ++pass) {
        const auto was = wide;
        for (int r = 0; r < rows; ++r)
            for (int a = 0; a < TURN; ++a) {
                float m = 0, sum = 0;
                int n = 0;
                for (int dr = -1; dr <= 1; ++dr)
                    for (int da = -1; da <= 1; ++da)
                        if (r + dr >= 0 && r + dr < rows) {
                            const float x = was[size_t((r + dr) * TURN + (a + da + TURN) % TURN)];
                            m = std::max(m, x), sum += x, ++n;
                        }
                wide[size_t(r * TURN + a)] = pass < 2 ? m : sum / float(n);
            }
    }
    std::vector<V3> P(w.nweld);
    for (size_t v = 0; v < w.pos.size(); ++v)
        P[w.weld[v]] = w.pos[v];
    struct Need {
        V3 at{0, 0, 0};
        float move = 0;
    };
    std::map<std::pair<int, int>, Need> needs;
    for (const auto& p : P) {
        int row, turn;
        if (!place(p, row, turn))
            continue;
        const float r = far_out(p), need = wide[size_t(row * TURN + turn)] + gap - r;
        if (r < 0.02f || need <= 0 || need > MOST)
            continue;  // (cloth through the middle of the head: that is no question of clearance)
        Need& n = needs[{row, turn}];
        if (need > n.move)
            n = {p, need};
    }
    if (needs.empty())
        return 0;
    float most = 0;
    std::vector<float> move(P.size(), 0.f);
    for (uint32_t i = 0; i < P.size(); ++i) {
        if (P[i][2] < low - MOST / SLOPE)
            continue;
        const float r = far_out(P[i]);
        for (const auto& [k, n] : needs) {
            // (cloth farther out in the same direction moves along with the layer under it)
            const float out = far_out(n.at), dr = std::max(0.f, std::fabs(r - out) - 0.04f);
            const float ax = P[i][0] - n.at[0] * r / out, ay = P[i][1] - mid_y - (n.at[1] - mid_y) * r / out, az = P[i][2] - n.at[2];
            const float x = n.move - SLOPE * std::sqrt(ax * ax + ay * ay + az * az + dr * dr);
            move[i] = std::max(move[i], x);
        }
        most = std::max(most, move[i]);
    }
    for (size_t v = 0; v < w.pos.size(); ++v) {
        const float m = move[w.weld[v]], r = far_out(w.pos[v]);
        if (m > 0 && r > 1e-4f)
            w.pos[v] = add(w.pos[v], V3{w.pos[v][0] / r * m, (w.pos[v][1] - mid_y) / r * m, 0});
    }
    return most;
}

// Which points of the cloth lie under other cloth (by welded id)? They may be inside the body without anybody seeing it.
inline std::vector<char> covered(const Work& w, const Grid& grid, float reach = 0.06f)
{
    std::vector<char> out(w.nweld, 0);
    std::vector<V3> P(w.nweld);
    std::vector<int> L(w.nweld, -1);
    for (size_t v = 0; v < w.pos.size(); ++v)
        P[w.weld[v]] = w.pos[v], L[w.weld[v]] = v < w.limb.size() ? limb_of_code(w.limb[v]) : -1;
    std::vector<Rays::Tri> tri;
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3) {
        const Rays::Tri T{w.weld[w.idx[t]], w.weld[w.idx[t + 1]], w.weld[w.idx[t + 2]]};
        if (T[0] != T[1] && T[1] != T[2] && T[0] != T[2])
            tri.push_back(T);
    }
    Rays rays;
    rays.build(P, tri);
    for (uint32_t i = 0; i < P.size(); ++i) {
        const auto h = grid.closest(P[i], 0.12f, L[i] >= 0 ? L[i] : -1);
        if (h.tri < 0 || h.sd > 0.004f)
            continue;
        const V3 from = add(P[i], mul(h.n, 0.0005f)), to = add(P[i], mul(h.n, std::max(0.f, -h.sd) + reach));
        rays.through(from, to, [&](float t, uint32_t q) {
            const auto& T = tri[q];
            if (T[0] == i || T[1] == i || T[2] == i)
                return;
            if (L[i] >= 0 && L[T[0]] >= 0 && L[T[0]] != L[i])
                return;
            // (above the skin by a little)
            if (t * (std::max(0.f, -h.sd) + reach) + h.sd > 0.003f)
                out[i] = 1;
        });
    }
    return out;
}

}  // namespace mgs::cover
