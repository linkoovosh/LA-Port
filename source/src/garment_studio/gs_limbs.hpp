// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: sleeves and trouser legs found by the garment's own shape, for files without bones.
//
// Lengths measured ALONG the cloth do not change when a sleeve hangs down, sticks out or is bent. So every point gets its distance
// along the cloth from the middle of the trunk (a sleeve) or from the waistband (a leg). Coming back from the far end, the cloth at
// one distance is a small ring round the limb; where the ring suddenly becomes as long as the trunk is the armhole (the crotch).
// The middles of the rings are the limb's own middle line, which is then laid onto the body's arm or leg.
#pragma once
#include "gs_body.hpp"
#include "gs_garment.hpp"

#include <optional>
#include <queue>

namespace mgs::limbs {
using namespace mgs::body;

// ---------------------------------------------------------------- the cloth as a net
struct Net {
    std::vector<V3> at;                         // welded points
    std::vector<std::array<uint32_t, 3>> tri;   // triangles between welded points
    std::vector<uint32_t> first;                // neighbours of point i: link[first[i]] .. link[first[i + 1]]
    std::vector<std::pair<uint32_t, float>> link;
    std::vector<float> area;                    // per point: a third of its triangles
};
struct Groups {  // union-find
    std::vector<uint32_t> up;
    explicit Groups(size_t n) : up(n)
    {
        for (size_t i = 0; i < n; ++i)
            up[i] = uint32_t(i);
    }
    uint32_t of(uint32_t i)
    {
        while (up[i] != i)
            i = up[i] = up[up[i]];
        return i;
    }
    void join(uint32_t a, uint32_t b)
    {
        a = of(a), b = of(b);
        if (a != b)
            up[std::max(a, b)] = std::min(a, b);
    }
};
// Loose pieces (panels that only touch, buttons, zips, lining) are tied to what lies next to them: `touch` for a seam between two
// panels, else at the nearest place up to `loose` away. A piece farther from everything stays on its own.
inline Net net_of(const Work& w, float touch = 0.003f, float loose = 0.06f)
{
    Net n;
    n.at.assign(w.nweld, V3{0, 0, 0});
    for (size_t v = 0; v < w.pos.size(); ++v)
        n.at[w.weld[v]] = w.pos[v];
    n.area.assign(w.nweld, 0.f);
    Groups g(w.nweld);
    std::vector<std::pair<uint32_t, uint32_t>> e = welded_edges(w);
    for (const auto& x : e)
        g.join(x.first, x.second);
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3) {
        const std::array<uint32_t, 3> q{w.weld[w.idx[t]], w.weld[w.idx[t + 1]], w.weld[w.idx[t + 2]]};
        if (q[0] == q[1] || q[1] == q[2] || q[0] == q[2])
            continue;
        n.tri.push_back(q);
        const float a = tri_area(n.at[q[0]], n.at[q[1]], n.at[q[2]]) / 3;
        for (uint32_t i : q)
            n.area[i] += a;
    }
    std::vector<char> used(w.nweld, 0);
    for (const auto& q : n.tri)
        for (uint32_t i : q)
            used[i] = 1;
    // pairs of points of different pieces within reach, by a grid of that cell size
    auto pairs = [&](float reach, auto&& take) {
        std::unordered_map<uint64_t, std::vector<uint32_t>> cell;
        auto key = [&](const V3& p, int dx, int dy, int dz) {
            const auto c = [&](int k, int d) { return uint64_t(int64_t(std::floor(double(p[size_t(k)]) / double(reach))) + d + (1 << 20)) & 0x1fffff; };
            return c(0, dx) << 42 | c(1, dy) << 21 | c(2, dz);
        };
        for (uint32_t i = 0; i < n.at.size(); ++i)
            if (used[i])
                cell[key(n.at[i], 0, 0, 0)].push_back(i);
        for (uint32_t i = 0; i < n.at.size(); ++i) {
            if (!used[i])
                continue;
            for (int x = -1; x <= 1; ++x)
                for (int y = -1; y <= 1; ++y)
                    for (int z = -1; z <= 1; ++z) {
                        const auto it = cell.find(key(n.at[i], x, y, z));
                        if (it == cell.end())
                            continue;
                        for (uint32_t q : it->second)
                            if (q > i && g.of(q) != g.of(i)) {
                                const float d2 = dist2(n.at[i], n.at[q]);
                                if (d2 <= reach * reach)
                                    take(i, q, std::sqrt(d2));
                            }
                    }
        }
    };
    {
        std::vector<std::pair<uint32_t, uint32_t>> seam;
        pairs(touch, [&](uint32_t a, uint32_t b, float) { seam.push_back({a, b}); });
        for (const auto& x : seam)
            e.push_back(x), g.join(x.first, x.second);
    }
    for (float reach = 0.01f; reach <= loose * 1.01f; reach *= 2.45f) {
        // the nearest pair of every two pieces, and what lies hardly farther apart
        std::map<std::pair<uint32_t, uint32_t>, float> least;
        std::vector<std::pair<uint32_t, uint32_t>> got;
        pairs(reach, [&](uint32_t a, uint32_t b, float d) {
            const uint32_t x = g.of(a), y = g.of(b);
            auto it = least.emplace(std::make_pair(std::min(x, y), std::max(x, y)), d).first;
            it->second = std::min(it->second, d);
            got.push_back({a, b});
        });
        std::vector<std::pair<uint32_t, uint32_t>> keep;
        for (const auto& x : got) {
            const uint32_t p = g.of(x.first), q = g.of(x.second);
            if (std::sqrt(dist2(n.at[x.first], n.at[x.second])) <= least[{std::min(p, q), std::max(p, q)}] + 0.002f)
                keep.push_back(x);
        }
        for (const auto& x : keep)
            e.push_back(x), g.join(x.first, x.second);
    }
    n.first.assign(n.at.size() + 1, 0);
    for (const auto& x : e)
        ++n.first[x.first + 1], ++n.first[x.second + 1];
    for (size_t i = 1; i < n.first.size(); ++i)
        n.first[i] += n.first[i - 1];
    n.link.resize(e.size() * 2);
    std::vector<uint32_t> fill(n.first.begin(), n.first.end() - 1);
    for (const auto& x : e) {
        const float d = std::sqrt(dist2(n.at[x.first], n.at[x.second]));
        n.link[fill[x.first]++] = {x.second, d}, n.link[fill[x.second]++] = {x.first, d};
    }
    return n;
}
// Shoes that are one piece with the trousers hide the end of the legs: the net without everything below z (its points keep their
// numbers), or nothing when no two feet stand there. (A foot: at its lower end closed, and longer than wide. A hem is a ring.)
inline std::optional<Net> without_feet(const Net& n, float z)
{
    float lowest = z;
    for (const auto& t : n.tri)
        for (uint32_t i : t)
            lowest = std::min(lowest, n.at[i][2]);
    for (const float side : {1.f, -1.f}) {
        Box b;
        float flat = 0;
        for (const auto& t : n.tri) {
            const V3 &p = n.at[t[0]], &q = n.at[t[1]], &r = n.at[t[2]];
            if (std::max({p[2], q[2], r[2]}) > lowest + 0.06f || (p[0] + q[0] + r[0]) * side < 0)
                continue;
            b.add(p), b.add(q), b.add(r);
            flat += 0.5f * std::fabs((q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0]));
        }
        const V3 s = b.size();
        if (!(s[1] > 0.15f && s[1] > 1.25f * s[0] && flat > 0.6f * s[0] * s[1]))
            return std::nullopt;
    }
    Net r;
    r.at = n.at, r.area.assign(n.at.size(), 0.f), r.first.assign(n.first.size(), 0);
    for (const auto& t : n.tri) {
        if (std::min({n.at[t[0]][2], n.at[t[1]][2], n.at[t[2]][2]}) <= z)
            continue;
        r.tri.push_back(t);
        for (uint32_t i : t)
            r.area[i] += tri_area(n.at[t[0]], n.at[t[1]], n.at[t[2]]) / 3;
    }
    for (size_t i = 0; i < n.at.size(); ++i) {
        for (uint32_t k = n.first[i]; k < n.first[i + 1]; ++k)
            if (r.area[i] > 0 && r.area[n.link[k].first] > 0)
                r.link.push_back(n.link[k]);
        r.first[i + 1] = uint32_t(r.link.size());
    }
    return r;
}
// distance along the cloth from the given points (1e9: not connected)
inline std::vector<float> along_cloth(const Net& n, const std::vector<uint32_t>& from)
{
    std::vector<float> d(n.at.size(), 1e9f);
    std::priority_queue<std::pair<float, uint32_t>, std::vector<std::pair<float, uint32_t>>, std::greater<>> q;
    for (uint32_t i : from)
        d[i] = 0, q.push({0.f, i});
    while (!q.empty()) {
        const auto [x, i] = q.top();
        q.pop();
        if (x > d[i])
            continue;
        for (uint32_t k = n.first[i]; k < n.first[i + 1]; ++k) {
            const auto [o, l] = n.link[k];
            if (x + l < d[o])
                d[o] = x + l, q.push({d[o], o});
        }
    }
    return d;
}

// ---------------------------------------------------------------- rings
struct Ring {
    float d = 0;         // distance along the cloth
    float length = 0;    // of the cut
    float spread = 0;    // root mean square distance of the cut from its middle
    float facing = 1;    // |mean outward direction|: about 0 round a tube, 1 on a flat piece
    float area = 0;      // cloth up to the cut
    V3 c{0, 0, 0};       // middle
};
// the cuts through the cloth at every `step` of the distance d, as far as `most`
inline std::vector<Ring> rings(const Net& n, const std::vector<float>& d, float step = 0.01f, float most = 1.2f)
{
    const size_t count = size_t(most / step);
    std::vector<Ring> r(count);
    std::vector<V3> face(count, V3{0, 0, 0});
    std::vector<double> square(count, 0);
    std::vector<std::vector<std::pair<V3, float>>> cut(count);
    float far_end = 0;
    for (size_t i = 0; i < d.size(); ++i)
        if (d[i] < 1e8f) {
            far_end = std::max(far_end, d[i]);
            const size_t k = size_t(std::max(0.f, std::ceil(d[i] / step - 1)));
            if (k < count)
                r[k].area += n.area[i];
        }
    for (const auto& t : n.tri) {
        const float a = d[t[0]], b = d[t[1]], c = d[t[2]], lo = std::min({a, b, c}), hi = std::max({a, b, c});
        if (hi > 1e8f)
            continue;
        const V3 f = unit(cross(sub(n.at[t[1]], n.at[t[0]]), sub(n.at[t[2]], n.at[t[0]])));
        for (size_t k = size_t(std::max(0.f, std::floor(lo / step))); k < count; ++k) {
            const float at = float(k + 1) * step;
            if (at > hi)
                break;
            if (at <= lo)
                continue;
            V3 p[2];
            int have = 0;
            for (int e = 0; e < 3 && have < 2; ++e) {
                const uint32_t i = t[size_t(e)], j = t[size_t((e + 1) % 3)];
                if ((d[i] >= at) != (d[j] >= at))
                    p[have++] = add(n.at[i], mul(sub(n.at[j], n.at[i]), (at - d[i]) / (d[j] - d[i])));
            }
            if (have < 2)
                continue;
            const float l = std::sqrt(dist2(p[0], p[1]));
            const V3 m = mid(p[0], p[1]);
            r[k].length += l, r[k].c = add(r[k].c, mul(m, l)), face[k] = add(face[k], mul(f, l));
            cut[k].push_back({m, l});
        }
    }
    for (size_t k = 0; k < count; ++k) {
        r[k].d = float(k + 1) * step;
        if (k)
            r[k].area += r[k - 1].area;
        if (!(r[k].length > 0))
            continue;
        r[k].c = mul(r[k].c, 1 / r[k].length), r[k].facing = len(face[k]) / r[k].length;
        for (const auto& [m, l] : cut[k])
            square[k] += double(dist2(m, r[k].c)) * l;
        r[k].spread = float(std::sqrt(square[k] / r[k].length));
    }
    while (!r.empty() && !(r.back().length > 0))
        r.pop_back();
    return r;
}

// ---------------------------------------------------------------- tubes
// A sleeve or a trouser leg: the cloth round one middle line, from its far end up to the armpit (the crotch).
struct Tube {
    bool found = false;
    std::vector<V3> line;    // the middle line, from the armpit outwards
    float radius = 0;        // usual distance of the cloth from the line
    float pit = 0, end = 0;  // where the tube starts and ends along the line
    std::vector<char> in;    // which points of the net belong to it
};
// where p lies along a line that goes on straight at both ends; `at` gets the nearest point of the line
inline float along(const std::vector<V3>& line, const V3& p, V3* at = nullptr)
{
    float best = 1e18f, t = 0, run = 0;
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        const V3 d = sub(line[i + 1], line[i]);
        const float l = len(d);
        if (!(l > 1e-6f))
            continue;
        float u = dot(sub(p, line[i]), d) / (l * l);
        if (i > 0)
            u = std::max(u, 0.f);
        if (i + 2 < line.size())
            u = std::min(u, 1.f);
        const V3 q = add(line[i], mul(d, u));
        const float e = dist2(p, q);
        if (e < best) {
            best = e, t = run + u * l;
            if (at)
                *at = q;
        }
        run += l;
    }
    return t;
}
inline V3 point_at(const std::vector<V3>& line, float t)
{
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        const V3 d = sub(line[i + 1], line[i]);
        const float l = len(d);
        if (t <= l || i + 2 == line.size())
            return add(line[i], mul(d, t / std::max(l, 1e-6f)));
        t -= l;
    }
    return line.empty() ? V3{0, 0, 0} : line.back();
}
// Follow the cloth from the far point `tip` back to the body. `centre` says how far from the body's joint the tube may start.
inline Tube tube_from(const Net& n, uint32_t tip, float widest)
{
    Tube t;
    const auto r = rings(n, along_cloth(n, {tip}), 0.01f, 1.3f);
    // the first stretch of closed small rings
    size_t a = 0, z = 0;
    for (size_t i = 0; i < r.size(); ++i) {
        const bool closed = r[i].facing < 0.25f && r[i].spread < widest && r[i].length > 0.05f;
        if (!closed) {
            if (z > a && i - z >= 2)  // (one stray ring is no end)
                break;
            continue;
        }
        if (z == a)
            a = i;
        else {
            std::vector<float> m;
            for (size_t k = a; k < z; ++k)
                m.push_back(r[k].spread);
            std::nth_element(m.begin(), m.begin() + long(m.size() / 2), m.end());
            const float usual = m[m.size() / 2];
            if (r[i].spread > std::max(usual * 1.45f, usual + 0.02f))
                break;
        }
        z = i + 1;
    }
    if (z < a + 4)
        return t;
    // a first middle line from the ring centres, body end first: straight when it is short
    std::vector<V3> c;
    for (size_t i = z; i-- > a;)
        c.push_back(r[i].c);
    float length = 0;
    for (size_t i = 1; i < c.size(); ++i)
        length += std::sqrt(dist2(c[i], c[i - 1]));
    auto smooth_line = [](std::vector<V3> q, float piece) {
        // points about `piece` apart, each the mean of what lies near it
        std::vector<V3> o;
        std::vector<float> run{0};
        for (size_t i = 1; i < q.size(); ++i)
            run.push_back(run.back() + std::sqrt(dist2(q[i], q[i - 1])));
        const int parts = std::max(1, int(run.back() / piece));
        for (int k = 0; k <= parts; ++k) {
            const float at = run.back() * float(k) / float(parts), reach = std::max(run.back() / float(parts) * 0.75f, 0.01f);
            V3 m{0, 0, 0};
            float w = 0;
            for (size_t i = 0; i < q.size(); ++i) {
                const float x = 1 - std::fabs(run[i] - at) / reach;
                if (x > 0)
                    m = add(m, mul(q[i], x)), w += x;
            }
            if (w > 0)
                o.push_back(mul(m, 1 / w));
        }
        return o;
    };
    std::vector<V3> line = smooth_line(c, std::max(length / 6, 0.05f));
    if (line.size() < 2)
        return t;
    float radius = 0;
    {
        std::vector<float> m;
        for (size_t i = a; i < z; ++i)
            m.push_back(r[i].spread);
        std::nth_element(m.begin(), m.begin() + long(m.size() / 2), m.end());
        radius = m[m.size() / 2];
    }
    // Sweep a cut across the line from the far end towards the body and keep what hangs together with the tip: where the cloth
    // suddenly reaches far away from the line, sleeve and trunk have met.
    std::vector<uint32_t> order;
    std::vector<float> at(n.at.size(), -1e9f), off(n.at.size(), 0);
    float pit = 0;
    std::vector<char> in;
    for (int round = 0; round < 3; ++round) {
        order.clear();
        for (uint32_t i = 0; i < n.at.size(); ++i) {
            if (!(n.area[i] > 0))
                continue;
            V3 q;
            at[i] = along(line, n.at[i], &q), off[i] = std::sqrt(dist2(q, n.at[i]));
            order.push_back(i);
        }
        std::sort(order.begin(), order.end(), [&](uint32_t x, uint32_t y) { return at[x] != at[y] ? at[x] > at[y] : x < y; });
        const float limit = std::max(radius * 1.8f, radius + 0.035f);
        auto grow = [&](float stop, float* where) {
            Groups g(n.at.size());
            std::vector<float> beyond(n.at.size(), 0);
            std::vector<char> there(n.at.size(), 0);
            for (uint32_t i : order) {
                if (at[i] < stop)
                    break;
                there[i] = 1, beyond[i] = off[i] > limit ? n.area[i] : 0;
                for (uint32_t k = n.first[i]; k < n.first[i + 1]; ++k) {
                    const uint32_t o = n.link[k].first;
                    if (!there[o] || g.of(o) == g.of(i))
                        continue;
                    const float sum = beyond[g.of(o)] + beyond[g.of(i)];
                    g.join(o, i), beyond[g.of(i)] = sum;
                }
                if (where && there[tip] && beyond[g.of(tip)] > 0.0015f) {
                    *where = at[i];
                    break;
                }
            }
            std::vector<char> own(n.at.size(), 0);
            for (uint32_t i : order)
                own[i] = there[i] && there[tip] && g.of(i) == g.of(tip);
            return own;
        };
        pit = at[order.back()];
        grow(-1e9f, &pit);
        in = grow(pit + 0.004f, nullptr);
        // the middle line again, now from cuts straight across it
        std::vector<float> far_first(n.at.size(), 1e9f);
        float end = -1e9f;
        for (uint32_t i : order)
            if (in[i])
                end = std::max(end, at[i]);
        for (uint32_t i : order)
            if (in[i])
                far_first[i] = end - at[i];
        const auto cut = rings(n, far_first, 0.01f, 1.3f);
        std::vector<V3> middle;
        std::vector<float> wide;
        for (size_t i = cut.size(); i-- > 0;)
            if (cut[i].facing < 0.35f && cut[i].spread < widest * 1.2f && cut[i].length > 0.05f)
                middle.push_back(cut[i].c), wide.push_back(cut[i].spread);
        if (middle.size() < 3)
            break;
        float l = 0;
        for (size_t i = 1; i < middle.size(); ++i)
            l += std::sqrt(dist2(middle[i], middle[i - 1]));
        const auto next = smooth_line(middle, std::max(l / 6, 0.05f));
        if (next.size() < 2)
            break;
        line = next;
        std::nth_element(wide.begin(), wide.begin() + long(wide.size() / 2), wide.end());
        radius = wide[wide.size() / 2];
    }
    if (in.empty())
        return t;
    t.line = line, t.radius = radius, t.in = in;
    t.pit = 1e9f, t.end = -1e9f;
    for (uint32_t i : order)
        if (in[i]) {
            const float x = along(line, n.at[i]);
            t.pit = std::min(t.pit, x), t.end = std::max(t.end, x);
        }
    t.found = t.end - t.pit > 0.03f;
    return t;
}
// The sleeve of one side (leg = false) or the trouser leg. `core` = the cloth it is measured from.
inline Tube find_tube(const Net& n, const std::vector<float>& core, const Body& b, int side, bool leg)
{
    const float sx = side == 1 ? 1.f : -1.f, widest = leg ? 0.17f : 0.125f;
    const V3 joint = b.joints.at({leg ? Thigh : Arm, side}), next = b.joints.at({leg ? Calf : Forearm, side});
    const float reach = std::sqrt(dist2(joint, next));
    std::vector<char> skip(n.at.size(), 0);
    for (int attempt = 0; attempt < 8; ++attempt) {
        uint32_t tip = 0;
        float most = 0.08f;
        for (uint32_t i = 0; i < n.at.size(); ++i)
            if (!skip[i] && core[i] < 1e8f && core[i] > most && n.at[i][0] * sx > 0.02f && n.area[i] > 0)
                most = core[i], tip = i;
        if (most <= 0.08f)
            break;
        Tube t = tube_from(n, tip, widest);
        if (t.found) {
            // does it belong to this limb? The line starts near the joint, passes by it and leads away from it
            const V3 start = point_at(t.line, t.pit), stop = point_at(t.line, t.end);
            const V3 dir = unit(sub(point_at(t.line, t.pit + 0.05f), start));
            const float back = dot(sub(joint, start), dir);
            const float miss = std::sqrt(dist2(joint, add(start, mul(dir, std::min(back, 0.f)))));
            const bool away = dist2(stop, joint) > dist2(start, joint) * 0.8f;
            const bool right_way = leg ? dir[2] < -0.6f && start[2] < joint[2] + 0.1f : dir[2] < 0.5f && start[2] > joint[2] - reach * 1.45f;
            // (a skirt narrows to one tube round both legs: it lies on both sides of the middle)
            float all = 0, over = 0;
            for (uint32_t i = 0; i < n.at.size(); ++i)
                if (t.in[i])
                    all += n.area[i], over += n.at[i][0] * sx < -0.03f ? n.area[i] : 0;
            const bool one = over < all * 0.1f && t.radius < (leg ? 0.135f : 0.11f) && t.end - t.pit > t.radius * 0.5f;
            if (one && away && right_way && miss < (leg ? 0.16f : 0.15f) && std::sqrt(dist2(start, joint)) < reach * 1.45f)
                return t;
        }
        // not this one: leave out what lies round this tip and look for the next far end
        const auto d = along_cloth(n, {tip});
        for (uint32_t i = 0; i < n.at.size(); ++i)
            if (d[i] < 0.15f)
                skip[i] = 1;
    }
    return {};
}

// Two legs found in the net without its feet: what was left out below belongs to the leg it stands under.
inline void with_feet(const Net& whole, const Net& found_in, Tube& left, Tube& right)
{
    for (uint32_t i = 0; i < whole.at.size(); ++i) {
        if (!(whole.area[i] > 0) || found_in.area[i] > 0)
            continue;
        Tube& t = dist2(whole.at[i], point_at(left.line, left.end)) < dist2(whole.at[i], point_at(right.line, right.end)) ? left : right;
        t.in[i] = 1;
    }
}

// ---------------------------------------------------------------- the body's limb in the garment's pose
struct Affine {
    M3 m = straight();
    V3 t{0, 0, 0};
    V3 at(const V3& p) const { return add(turned(m, p), t); }
};
inline M3 times(const M3& a, const M3& b)
{
    M3 r;
    for (size_t i = 0; i < 3; ++i)
        for (size_t j = 0; j < 3; ++j)
            r[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
    return r;
}
inline M3 flipped(const M3& a)  // rows and columns
{
    return M3{V3{a[0][0], a[1][0], a[2][0]}, V3{a[0][1], a[1][1], a[2][1]}, V3{a[0][2], a[1][2], a[2][2]}};
}
inline bool inverse(const M3& a, M3& out)
{
    const V3 x = cross(a[1], a[2]), y = cross(a[2], a[0]), z = cross(a[0], a[1]);
    const float d = dot(a[0], x);
    if (!(std::fabs(d) > 1e-3f))
        return false;
    out = flipped(M3{mul(x, 1 / d), mul(y, 1 / d), mul(z, 1 / d)});
    return true;
}
// How the body's arm (leg) has to turn to lie in the sleeve as the file has it.
struct Bend {
    bool on = false;
    Affine upper, lower;  // from the rest pose into the garment's: upper arm (thigh); forearm and hand (calf and foot)
    float turn = 0;       // degrees between the two poses, upper part
    float longer = 1;     // a long sleeve becomes this much longer on the body, so that it ends at the wrist
};
inline Bend bend_into(const Tube& t, const Body& b, int side, bool leg)
{
    Bend r;
    const V3 root = b.rest.at({leg ? Thigh : Arm, side}), middle = b.rest.at({leg ? Calf : Forearm, side}), last = b.rest.at({leg ? Foot : Hand, side});
    const float upper = len(sub(middle, root)), lower = len(sub(last, middle));
    const float from = along(t.line, root), cuff = t.end - from;
    if (!leg && cuff > (upper + lower) * 0.78f && cuff < (upper + lower) * 1.4f)
        r.longer = std::clamp((upper + lower + 0.005f) / cuff, 0.78f, 1.3f);
    // the place on the middle line that is one bone's length away from the joint above
    auto next = [&](const V3& at, float bone, float start) {
        float lo = start, hi = start + bone * 2 + 0.3f;
        for (int i = 0; i < 24; ++i) {
            const float x = (lo + hi) / 2;
            (dist2(point_at(t.line, x), at) < bone * bone ? lo : hi) = x;
        }
        return lo;
    };
    const float bent = next(root, upper / r.longer, from), wrist = next(point_at(t.line, bent), lower / r.longer, bent);
    const V3 to_middle = sub(point_at(t.line, bent), root), to_last = sub(point_at(t.line, wrist), point_at(t.line, bent));
    const auto part = [&](const M3& turn, const V3& axis) {  // turned, and shorter along the bone
        const V3 a = unit(axis);
        M3 s = straight();
        for (size_t i = 0; i < 3; ++i)
            for (size_t j = 0; j < 3; ++j)
                s[i][j] += (1 / r.longer - 1) * a[i] * a[j];
        return times(turn, s);
    };
    const M3 first = turn_to(sub(middle, root), to_middle);
    r.turn = std::acos(std::clamp(dot(unit(sub(middle, root)), unit(to_middle)), -1.f, 1.f)) * 57.29578f;
    r.upper.m = part(first, sub(middle, root)), r.upper.t = sub(root, turned(r.upper.m, root));
    // (the cloth has to reach well past the elbow to tell how the forearm lies)
    M3 second = first;
    if (t.end > bent + 0.08f)
        second = times(turn_to(turned(first, sub(last, middle)), to_last), first);
    r.lower.m = part(second, sub(last, middle)), r.lower.t = sub(r.upper.at(middle), turned(r.lower.m, middle));
    r.on = true;
    return r;
}
using Bends = std::array<Bend, 5>;  // by limb: 1/2 arms, 3/4 legs
// The move of one point by its weights. `gone(limb)` may say how much of it belongs to that arm (below 0: the weights say it); the
// weights still tell the upper from the lower part.
struct ByWeight {
    float operator()(int) const { return -1; }
};
template <class Joints4, class Weights4, class Gone = ByWeight>
inline void blend(const Bends& bends, const Joints4& joint, const Weights4& weight, M3& m, V3& t, Gone gone = {})
{
    float upper[5] = {0, 0, 0, 0, 0}, lower[5] = {0, 0, 0, 0, 0}, sum = 0;
    for (size_t k = 0; k < 4; ++k) {
        const float w = weight[k];
        if (!(w > 0))
            continue;
        const LimbPart p = limb_part(joint[k]);
        (p.lower ? lower : upper)[bends[size_t(p.limb)].on ? p.limb : 0] += w, sum += w;
    }
    m = M3{V3{0, 0, 0}, V3{0, 0, 0}, V3{0, 0, 0}}, t = {0, 0, 0};
    float rest = sum;
    auto add_part = [&](const Affine& a, float w) {
        if (!(w > 0))
            return;
        for (size_t i = 0; i < 3; ++i)
            m[i] = add(m[i], mul(a.m[i], w));
        t = add(t, mul(a.t, w)), rest -= w;
    };
    for (int l = 1; l < 5; ++l) {
        if (!bends[size_t(l)].on)
            continue;
        const float own = upper[l] + lower[l], part = gone(l), all = part < 0 ? own : std::min(part * sum, std::max(0.f, rest));
        const float low = own > 0 ? all * lower[l] / own : 0.f;
        add_part(bends[size_t(l)].upper, all - low), add_part(bends[size_t(l)].lower, low);
    }
    add_part({}, rest);
}
inline Body posed(const Body& b, const Bends& bends)
{
    Body r = b;
    for (size_t v = 0; v < b.pos.size(); ++v) {
        M3 m, back;
        V3 t;
        blend(bends, b.joint[v], b.weight[v], m, t);
        r.pos[v] = add(turned(m, b.pos[v]), t);
        if (inverse(m, back))
            r.nrm[v] = unit(turned(flipped(back), b.nrm[v]));
    }
    r.box = box_of(r.pos.begin(), r.pos.end());
    return r;
}

// Does a point of cloth lie on the sleeve's inner side, towards the trunk? (On the outer side the cloth goes over from the shoulder into
// the sleeve, there is nothing of the trunk.)
inline bool inner(const Tube& t, const V3& p)
{
    if (t.line.size() < 2)
        return false;
    const V3 &a = t.line[0], way = unit(sub(t.line[1], a));
    V3 trunk = sub(V3{0, a[1], a[2] - 0.2f}, a);
    trunk = unit(sub(trunk, mul(way, dot(trunk, way))));
    return dot(sub(p, a), trunk) > -0.25f * t.radius;
}
// Is it trunk beside the sleeve: there, and farther along than the armpit?
inline bool beside(const Tube& t, const V3& p, float below = -0.01f) { return along(t.line, p) > t.pit + below && inner(t, p); }

// How far each point of the cloth goes over from the trunk (0) to the arm (1) when both are laid back into the rest pose. The skin
// goes over within four centimetres; cloth that lies ten centimetres off the joint would fold over itself on such a short way. So the
// share by the skin's weights is averaged over the cloth round each point: on the outer side of the shoulder as widely as the turn
// (`turn`, radians) takes cloth away there, hardly in the armpit, and never across the slit between sleeve and trunk. Layers that lie
// on each other get the same value.
inline std::vector<float> gone_over(const Net& n, const Tube& t, const std::vector<float>& share, const V3& root, const V3& trunk_way, const V3& arm_way, float turn)
{
    constexpr float CELL = 0.01f;
    std::vector<char> side(n.at.size(), 0);  // 0 above the armpit, 1 sleeve, 2 the trunk beside it
    for (uint32_t i = 0; i < n.at.size(); ++i)
        side[i] = t.in[i] ? 1 : beside(t, n.at[i]) ? 2 : 0;
    struct Bit {
        V3 at{0, 0, 0};
        float area = 0, share = 0;
        char side = 0;
    };
    std::unordered_map<uint64_t, Bit> bits;
    for (uint32_t i = 0; i < n.at.size(); ++i) {
        if (!(n.area[i] > 0) || dist2(n.at[i], root) > 0.5f * 0.5f)
            continue;
        const auto c = [&](size_t k) { return uint64_t(int64_t(std::floor(n.at[i][k] / CELL)) + (1 << 18)) & 0xfffff; };
        Bit& b = bits[(c(0) << 40 | c(1) << 20 | c(2)) * 4 + uint64_t(side[i])];
        b.at = add(b.at, mul(n.at[i], n.area[i])), b.area += n.area[i], b.share += n.area[i] * share[i], b.side = side[i];
    }
    std::vector<Bit> all;
    for (auto& [k, b] : bits)
        b.at = mul(b.at, 1 / b.area), all.push_back(b);
    // the outer side: away from the trunk and from the arm
    const V3 outer = unit(mul(add(unit(trunk_way), unit(arm_way)), -1));
    std::vector<float> r(share);
    for (uint32_t i = 0; i < r.size(); ++i) {
        const V3 off = sub(n.at[i], root);
        if (len(off) > 0.3f)
            continue;
        const float up = std::clamp(0.5f + 0.7f * dot(off, outer) / std::max(len(off), 1e-4f), 0.f, 1.f);
        const float reach = 0.02f + (std::clamp(2.2f * turn * len(off), 0.03f, 0.2f) - 0.02f) * up;
        float sum = 0, got = 0;
        for (const Bit& b : all) {
            const float d = dist2(b.at, n.at[i]) / (reach * reach);
            if (d >= 1 || (b.side && side[i] && b.side != side[i]))
                continue;
            const float k = (1 - d) * (1 - d) * b.area;
            sum += k, got += k * b.share / b.area;
        }
        if (sum > 0)
            r[i] = got / sum;
    }
    return r;
}

// ---------------------------------------------------------------- which limb the cloth belongs to
// Work::limb per point: -1 the body decides, 0 trunk, 1/2 arms, 3/4 legs as told by bones or by the place (a strong hint);
// ONLY + those: nothing else is allowed; WEB: the cloth round the armpit (the crotch), which goes over from one to the other.
constexpr int ONLY = 10, WEB = 20;
struct Web {
    int limb = 0;       // the limb it leads into
    int other = -1;     // what it comes from: 0 no arm, -1 the body decides
    float part = 0;     // how far it has gone over
};
inline int8_t web_code(const Web& w) { return int8_t(WEB + (w.limb - 1) * 20 + (w.other < 0 ? 10 : 0) + std::clamp(int(w.part * 10), 0, 9)); }
inline bool is_web(int code) { return code >= WEB; }
inline Web web_of(int code)
{
    const int c = code - WEB;
    return {c / 20 + 1, c / 10 % 2 ? -1 : 0, (float(c % 10) + 0.5f) / 10};
}
// the marks of one found tube, over what was there before
inline void mark(Work& w, const Net& n, const Tube& t, int limb, float web = 0.06f)
{
    const bool leg = limb > 2;
    std::vector<uint32_t> border;
    for (uint32_t i = 0; i < n.at.size(); ++i)
        if (t.in[i])
            for (uint32_t k = n.first[i]; k < n.first[i + 1]; ++k)
                if (!t.in[n.link[k].first]) {
                    border.push_back(i);
                    break;
                }
    const auto d = along_cloth(n, border);
    const float sx = limb % 2 ? 1.f : -1.f;
    std::vector<int8_t> code(n.at.size(), -2);
    for (uint32_t i = 0; i < n.at.size(); ++i) {
        const int other = !leg && beside(t, n.at[i]) ? 0 : -1;
        if (d[i] < web)
            code[i] = web_code({limb, other, t.in[i] ? 0.5f + 0.5f * d[i] / web : 0.5f - 0.5f * d[i] / web});
        else if (t.in[i])
            code[i] = int8_t(ONLY + limb);
        else if (other == 0 && n.at[i][0] * sx > -0.02f)
            code[i] = ONLY;
        // on the outer side of the shoulder the nearest skin is the right one, and it is shared between shoulder and arm
        if (!leg && code[i] != -2 && !inner(t, n.at[i]) && along(t.line, n.at[i]) < t.pit + 0.08f)
            code[i] = -1;
    }
    for (size_t v = 0; v < w.pos.size(); ++v) {
        const int8_t c = code[w.weld[v]];
        // (a sleeve that hung down was taken for trunk up to the shoulder)
        const V3& p = n.at[w.weld[v]];
        const bool shoulder = !leg && w.limb[v] == 0 && p[0] * sx > 0.06f && !beside(t, p);
        if (c != -2)
            w.limb[v] = c;
        else if (w.limb[v] == limb || shoulder)
            w.limb[v] = -1;
    }
}

}  // namespace mgs::limbs
