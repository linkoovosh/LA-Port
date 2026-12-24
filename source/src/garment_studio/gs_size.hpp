// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: how large a garment without bones is and where it sits, measured where it touches the body. Its height
// says little about that: shorts are half as high as trousers and were made twice as wide by it, a hat too tight for the head was
// pushed up until it floated over it. (Not for garment_fit=0.)
#pragma once
#include "gs_body.hpp"
#include "gs_cut.hpp"
#include "gs_fit.hpp"
#include "gs_garment.hpp"
#include "gs_rays.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numeric>
#include <optional>
#include <unordered_map>
#include <vector>

namespace mgs::size {

// ---------------------------------------------------------------- the way round something at one height
struct Ring {
    float round = 0;             // the length of a string pulled tight around it
    float x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    float open = 6.2831853f;     // the widest angle without any of it, seen from its middle (two braces go round nothing)
    float y() const { return (y0 + y1) / 2; }
};
// each(take): calls take(a, b, c) with the corners of every triangle that counts
template <class Each>
inline Ring ring_at(float z, Each&& each)
{
    std::vector<std::array<float, 2>> at;
    each([&](const V3& a, const V3& b, const V3& c) {
        const V3* p[3] = {&a, &b, &c};
        for (int k = 0; k < 3; ++k) {
            const V3 &q = *p[k], &r = *p[(k + 1) % 3];
            if ((q[2] < z) == (r[2] < z))
                continue;
            const float t = (z - q[2]) / (r[2] - q[2]);
            at.push_back({q[0] + (r[0] - q[0]) * t, q[1] + (r[1] - q[1]) * t});
        }
    });
    Ring ring;
    if (at.size() < 3)
        return ring;
    std::sort(at.begin(), at.end());
    at.erase(std::unique(at.begin(), at.end()), at.end());
    auto left = [](const auto& a, const auto& b, const auto& c) { return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]); };
    std::vector<std::array<float, 2>> hull(at.size() * 2);
    size_t n = 0;
    for (size_t i = 0; i < at.size(); ++i) {
        while (n >= 2 && left(hull[n - 2], hull[n - 1], at[i]) <= 0)
            --n;
        hull[n++] = at[i];
    }
    for (size_t i = at.size() - 1, low = n + 1; i-- > 0;) {
        while (n >= low && left(hull[n - 2], hull[n - 1], at[i]) <= 0)
            --n;
        hull[n++] = at[i];
    }
    ring.x0 = ring.y0 = 1e9f, ring.x1 = ring.y1 = -1e9f;
    for (size_t i = 0; i + 1 < n; ++i) {
        ring.round += std::hypot(hull[i + 1][0] - hull[i][0], hull[i + 1][1] - hull[i][1]);
        ring.x0 = std::min(ring.x0, hull[i][0]), ring.x1 = std::max(ring.x1, hull[i][0]);
        ring.y0 = std::min(ring.y0, hull[i][1]), ring.y1 = std::max(ring.y1, hull[i][1]);
    }
    std::vector<float> to;
    for (const auto& p : at)
        to.push_back(std::atan2(p[1] - (ring.y0 + ring.y1) / 2, p[0] - (ring.x0 + ring.x1) / 2));
    std::sort(to.begin(), to.end());
    ring.open = to.front() + 6.2831853f - to.back();
    for (size_t i = 1; i < to.size(); ++i)
        ring.open = std::max(ring.open, to[i] - to[i - 1]);
    return ring;
}
inline Ring of_cloth(const Work& w, float z)
{
    return ring_at(z, [&](auto&& take) {
        for (size_t t = 0; t + 2 < w.idx.size(); t += 3)
            take(w.pos[w.idx[t]], w.pos[w.idx[t + 1]], w.pos[w.idx[t + 2]]);
    });
}
inline Ring of_trunk(const body::Body& b, float z)
{
    return ring_at(z, [&](auto&& take) {
        for (const auto& t : b.tris)
            if (b.region[t[0]] != body::Arms && b.region[t[1]] != body::Arms && b.region[t[2]] != body::Arms)
                take(b.pos[t[0]], b.pos[t[1]], b.pos[t[2]]);
    });
}
inline float middle(std::vector<float> v)
{
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

// ---------------------------------------------------------------- files that lie on their back
// Blender and printing programs have z up. Read as a model file, which has y up, their garment lies on its back and would be sized
// by its depth. A garment is set on its hem when it is clearly less high than deep, when its cloth faces up and down instead of
// forward and back, and when an upright line through its middle meets cloth: through a belt, a ruff or a wide skirt that line
// passes free, the body goes there. (Between the legs of trousers it does too; those are open at the waist, to one side.)
inline bool stand_up(Work& w, Kind kind)
{
    if (kind != Kind::Top && kind != Kind::Vest && kind != Kind::Full && kind != Kind::Bottom)
        return false;
    const Box g = box_of(w.pos.begin(), w.pos.end());
    if (!(g.size()[2] < 0.75f * g.size()[1]))
        return false;
    double up = 0, front = 0;
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3) {
        const V3 n = cross(sub(w.pos[w.idx[t + 1]], w.pos[w.idx[t]]), sub(w.pos[w.idx[t + 2]], w.pos[w.idx[t]]));
        if (const float l = len(n); l > 0)
            up += double(n[2]) * n[2] / l, front += double(n[1]) * n[1] / l;
    }
    if (up < 1.5 * front)
        return false;
    int met = 0;
    for (int i = 0; i < 9; ++i) {
        const float x = g.centre()[0] + g.size()[0] * 0.05f * float(i % 3 - 1), y = g.centre()[1] + g.size()[1] * 0.05f * float(i / 3 - 1);
        for (size_t t = 0; t + 2 < w.idx.size(); t += 3) {
            int left = 0, right = 0;
            for (size_t k = 0; k < 3; ++k) {
                const V3 &a = w.pos[w.idx[t + k]], &b = w.pos[w.idx[t + (k + 1) % 3]];
                const float e = (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]);
                left += e > 0, right += e < 0;
            }
            if ((left == 3 || right == 3) && ++met)
                break;
        }
    }
    if (met < 7 && !(kind == Kind::Bottom && of_cloth(w, g.centre()[2]).open > 0.5f))
        return false;
    for (auto& p : w.pos)
        p = {p[0], p[2], -p[1]};
    for (auto& n : w.nrm)
        n = {n[0], n[2], -n[1]};
    return true;
}

// ---------------------------------------------------------------- trousers, shorts and skirts: by the waistband
// Its upper edge stays where it is; the size is right when the waistband goes round the body there with a finger's room. A size the
// author gave (a plain unit of the file) stays as long as the waistband is neither tight nor clearly too wide. Long trousers have
// the right length already (by_box gave it to them): only their width follows the waist.
inline float waistband(Work& w, const body::Body& b, bool resized)
{
    const auto was = w.pos;
    {   // Its upper edge may dip in front, but soon it goes all round. The top of braces or of a bib does not.
        const Box g = box_of(w.pos.begin(), w.pos.end());
        bool round = false;
        for (float part = 0.01f; part < 0.16f && !round; part += 0.01f)
            round = of_cloth(w, g.hi[2] - g.size()[2] * part).open < 1.3f;
        if (!round)
            return 1;
    }
    float grown = 1;
    bool is_long = false;
    for (int round = 0; round < 4; ++round) {
        const Box g = box_of(w.pos.begin(), w.pos.end());
        std::vector<float> loose, back;
        for (float down = 0.012f; down < 0.065f; down += 0.008f) {
            const Ring cloth = of_cloth(w, g.hi[2] - down), skin = of_trunk(b, g.hi[2] - down);
            if (cloth.round > 0 && skin.round > 0)
                loose.push_back(cloth.round / skin.round), back.push_back(skin.y() - cloth.y());
        }
        if (loose.size() < 4)
            return grown;
        const float have = middle(loose);
        const bool fits = have > 0.98f && have < (resized || grown != 1 ? 1.08f : 1.22f);
        const float k = fits ? 1.f : std::clamp(1.05f / have, 0.2f, 4.f);
        if (round == 0)
            is_long = k > 0.78f && k < 1.3f;
        const V3 about{(g.lo[0] + g.hi[0]) / 2, (g.lo[1] + g.hi[1]) / 2, g.hi[2]};
        for (auto& p : w.pos)
            p = {about[0] + (p[0] - about[0]) * k, about[1] + (p[1] - about[1]) * k, about[2] + (p[2] - about[2]) * (is_long ? 1.f : k)};
        if (fits) {  // round the body, not in front of it
            const float y = std::clamp(middle(back), -0.12f, 0.12f);
            for (auto& p : w.pos)
                p[1] += y;
            return grown;
        }
        grown *= k;
        if (grown < 0.15f || grown > 4)  // (shorts sized as long trousers come out four times too large; more than that is no waistband)
            return w.pos = was, 1.f;
    }
    return grown;
}

// ---------------------------------------------------------------- hats: down onto the head
// A hat is worn at the height of the forehead. How far it comes down depends on how wide it is inside, at every height of its crown,
// against the head there. A hat that is too tight to come down gets larger; it is not lifted off the head.
constexpr int WAYS = 24;                 // directions around the head
constexpr float HAT_LINE = 0.100f;       // so far below the top of the head the edge of its crown lies
constexpr float HAT_GAP = 0.004f;
using Radii = std::array<float, WAYS>;   // (< 0: nothing in this direction)
inline V3 way(int k, float reach) { return {std::cos(0.2617994f * float(k)) * reach, std::sin(0.2617994f * float(k)) * reach, 0}; }
struct Hollow {                          // the inside of a hat's crown or the outside of a head, from the top down
    std::vector<float> z;
    std::vector<Radii> r;
    V3 at{0, 0, 0};                      // (x and y: the axis)
    bool open = false;                   // nothing above it: a king's crown, a head band, a sun visor
};
// The head from its top down to its ears. (Its axis: the middle between forehead and back of the head.)
inline Hollow head_of(const body::Body& b)
{
    std::vector<Rays::Tri> tri;
    for (const auto& t : b.tris)
        if (b.region[t[0]] == body::HeadRegion)
            tri.push_back({t[0], t[1], t[2]});
    Hollow h;
    if (tri.empty())
        return h;
    Rays skin;
    skin.build(b.pos, tri, 0.01f);
    const Ring line = ring_at(b.top - HAT_LINE + 0.02f, [&](auto&& take) {
        for (const auto& t : tri)
            take(b.pos[t[0]], b.pos[t[1]], b.pos[t[2]]);
    });
    h.at = {0, line.y(), 0};
    for (float z = b.top - 0.002f; z > b.top - HAT_LINE - 0.006f; z -= 0.004f) {
        Radii r;
        for (int k = 0; k < WAYS; ++k) {
            float most = -1;
            const V3 from{h.at[0], h.at[1], z};
            skin.through(from, add(from, way(k, 0.25f)), [&](float t, uint32_t) { most = std::max(most, t * 0.25f); });
            r[size_t(k)] = most;
        }
        h.z.push_back(z), h.r.push_back(r);
    }
    return h;
}
// The inside of a hat's crown: the nearest cloth all round its axis. It ends at the brim, or where it is open. Empty: the piece closes
// round nothing (a hair band, horns, a mask).
inline Hollow crown_of(const Work& w)
{
    std::vector<Rays::Tri> tri;
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3)
        tri.push_back({w.idx[t], w.idx[t + 1], w.idx[t + 2]});
    Rays cloth;
    cloth.build(w.pos, tri, 0.01f);
    const Box g = box_of(w.pos.begin(), w.pos.end());
    const float reach = g.most() * 1.5f, high = g.hi[2] - g.lo[2];
    Hollow c;
    c.at = {(g.lo[0] + g.hi[0]) / 2, (g.lo[1] + g.hi[1]) / 2, 0};
    auto look = [&](float z, Radii& r) {
        int n = 0;
        const V3 from{c.at[0], c.at[1], z};
        for (int k = 0; k < WAYS; ++k) {
            float hit = 2;
            cloth.through(from, add(from, way(k, reach)), [&](float t, uint32_t) { hit = std::min(hit, t); });
            r[size_t(k)] = hit <= 1 ? hit * reach : -1.f, n += hit <= 1;
        }
        return n;
    };
    Radii r;
    for (int round = 0; round < 6; ++round) {  // (a visor or a tassel moves the middle of the box off the crown)
        V3 off{0, 0, 0};
        int n = 0;
        for (float part : {0.35f, 0.45f, 0.55f}) {
            look(g.lo[2] + high * part, r);
            for (size_t k = 0; k < WAYS / 2; ++k)
                if (r[k] > 0 && r[k + WAYS / 2] > 0)
                    off = add(off, way(int(k), (r[k] - r[k + WAYS / 2]) / 2)), ++n;
        }
        if (n < WAYS / 2)
            return {};
        c.at = add(c.at, mul(off, 2.f / float(n)));  // (each pair says how far off it is along its own line: half of the sum of squares)
    }
    constexpr int LEVELS = 72;
    std::vector<float> wide;
    bool upright = false;  // its side has been reached
    for (int i = LEVELS; i-- > 0;) {
        const float z = g.lo[2] + high * (float(i) + 0.5f) / LEVELS;
        if (look(z, r) < WAYS * 5 / 6) {
            if (wide.size() > 5)
                break;  // below its edge
            c.z.clear(), c.r.clear(), wide.clear();
            continue;  // above it: a point, a bobble
        }
        std::vector<float> on;
        for (float x : r)
            if (x > 0)
                on.push_back(x);
        const float now = middle(on);
        if (wide.size() > 5) {
            const float slope = (now - wide[wide.size() - 4]) / (4 * high / LEVELS);
            upright |= slope < 0.4f;
            if (now > wide.back() * 1.18f || (upright && slope > 0.75f))
                break;  // the brim
        }
        c.z.push_back(z), c.r.push_back(r), wide.push_back(now);
    }
    if (c.z.size() < 8)
        return {};
    c.open = true;
    for (int k = -1; k < WAYS && c.open; k += 6) {
        const V3 from = add({c.at[0], c.at[1], c.z.front()}, k < 0 ? V3{0, 0, 0} : way(k, wide.front() * 0.4f));
        cloth.through(from, {from[0], from[1], g.hi[2] + 0.01f}, [&](float, uint32_t) { c.open = false; });
    }
    return c;
}
struct Seat {
    bool on = false;
    float grown = 1;
};
inline Seat hat(Work& w, const body::Body& b, bool resized, bool helmet = false)  // helmet: its name says so
{
    Seat s;
    const Hollow head = head_of(b), crown = crown_of(w);
    if (crown.z.empty() || head.z.size() < 20)
        return s;
    const float edge = crown.z.back(), line = b.top - (crown.open ? 0.085f : HAT_LINE);  // (a band goes round the forehead)
    // how far the head stands out of the crown when that has size k and its edge is at height z: cloth gives a little
    auto tight = [&](float k, float z) {
        for (size_t i = 0; i < head.z.size(); ++i) {
            const float up = edge + (head.z[i] - z) / k;  // this height of the head in the hat
            if (up < edge)
                break;
            const auto it = std::lower_bound(crown.z.begin(), crown.z.end(), up, std::greater<float>());  // (from the top down)
            const bool over = it == crown.z.begin();
            if (over && crown.open)
                continue;
            const Radii& c = over ? crown.r.front() : it == crown.z.end() ? crown.r.back() : *(crown.r.begin() + (it - crown.z.begin()));
            float sum = 0, most = 0;
            int n = 0;
            for (size_t a = 0; a < WAYS; ++a)
                if (head.r[i][a] > 0) {
                    const float out = head.r[i][a] + HAT_GAP - (over ? 0.f : c[a] > 0 ? c[a] * k : 1.f);
                    ++n, sum += std::max(0.f, out), most = std::max(most, out);
                }
            if (n && (sum / float(n) > 0.003f || most > 0.012f))
                return true;
        }
        return false;
    };
    auto lowest = [&](float k) {
        float z = b.top - 0.15f;
        while (z < b.top + 0.10f && tight(k, z))
            z += 0.002f;
        return z;
    };
    auto put = [&](float k, float z) {
        for (auto& p : w.pos)
            p = {(p[0] - crown.at[0]) * k + head.at[0], (p[1] - crown.at[1]) * k + head.at[1], (p[2] - edge) * k + z};
        s.on = true, s.grown = k;
        return s;
    };
    // A helmet over the whole head hangs from its top; its edge is at the neck. It is deeper than a hat, has no brim, and it says
    // that it is one or closes again below, as a head does.
    {
        auto widest = [](const Hollow& h) {
            std::vector<float> wide;
            for (const Radii& r : h.r) {
                std::vector<float> on;
                for (float x : r)
                    if (x > 0)
                        on.push_back(x);
                wide.push_back(on.empty() ? 0.f : middle(on));
            }
            return wide;
        };
        const auto wide = widest(crown), skull = widest(head);
        const size_t n = wide.size(), at = size_t(std::max_element(wide.begin(), wide.end()) - wide.begin());
        const float most = wide[at], broad = *std::max_element(skull.begin(), skull.end()), deep = crown.z.front() - edge;
        const Box g = box_of(w.pos.begin(), w.pos.end());
        const float first = resized || most < broad + HAT_GAP || most > broad * 1.7f ? (broad + 0.016f) / most : 1.f;
        const bool closes = wide.back() < most * 0.96f && at > n / 5 && at < n * 4 / 5;
        if (deep * first > 0.19f && g.size()[0] < most * 2.7f && (helmet || closes)) {
            for (float k = first; k < first * 1.5f; k *= 1.01f)
                if (const float z = b.top + 0.012f - deep * k; !tight(k, z))
                    return put(k, z);
            return s;
        }
    }
    // how much wider than the head its edge is
    const Radii& skull = head.r[size_t(std::find_if(head.z.begin(), head.z.end() - 1, [&](float z) { return z <= line; }) - head.z.begin())];
    std::vector<float> ratio;
    for (size_t i = crown.r.size() - std::max<size_t>(3, crown.r.size() / 6); i < crown.r.size(); ++i)
        for (size_t a = 0; a < WAYS; ++a)
            if (crown.r[i][a] > 0 && skull[a] > 0)
                ratio.push_back(crown.r[i][a] / (skull[a] + HAT_GAP));
    if (ratio.empty())
        return s;
    const float room = middle(ratio);
    float k = resized || room > 1.30f ? 1.05f / room : 1.f;  // (its size was a guess, or it would come down to the chin)
    while (k < 8 && lowest(k) > line + 0.010f)
        k *= 1.01f;
    if (!(k < 8))
        return s;
    // a woollen cap or a cloche may come lower than the line; a wide hat is held there
    return put(k, std::max(lowest(k), line - (room * k < 1.15f && !crown.open ? 0.022f : 0.f)));
}

// ---------------------------------------------------------------- glasses: on the nose, their temples along the head
inline Seat glasses(Work& w, const body::Body& b, bool resized)
{
    Seat s;
    std::vector<Rays::Tri> tri;
    for (const auto& t : b.tris)
        if (b.region[t[0]] == body::HeadRegion)
            tri.push_back({t[0], t[1], t[2]});
    if (tri.empty() || w.pos.empty())
        return s;
    Rays skin;
    skin.build(b.pos, tri, 0.01f);
    auto last = [&](const V3& from, const V3& to) {
        float most = -1;
        skin.through(from, to, [&](float t, uint32_t) { most = std::max(most, t); });
        return most;
    };
    // the head is so wide here, to one side; its face reaches so far to the front
    auto beside = [&](float y, float z, float sign) { return last({0, y, z}, {sign * 0.2f, y, z}) * 0.2f; };
    auto before = [&](float x, float z) { const float t = last({x, 0.05f, z}, {x, -0.25f, z}); return t < 0 ? 1.f : 0.05f - 0.30f * t; };
    Box g = box_of(w.pos.begin(), w.pos.end());
    const float deep = g.size()[1];
    const bool temples = deep > 0.35f * g.size()[0];
    const float front = temples ? 0.22f * deep : deep;  // so deep are the lenses with their frame
    // The eyes lie where the face beside the nose is deepest. (The built-in head has no face: there it is a fixed height.)
    float eyes = b.top - 0.115f;
    {
        std::vector<std::pair<float, float>> face;  // height, how far to the front
        for (float z = b.top - 0.075f; z > b.top - 0.165f; z -= 0.003f)
            face.push_back({z, (before(0.03f, z) + before(-0.03f, z)) / 2});
        size_t at = 0;
        for (size_t i = 0; i < face.size(); ++i)
            if (face[i].second > face[at].second)
                at = i;
        const float in = face[at].second;
        if (at > 4 && at + 5 < face.size() && in - face[at - 5].second > 0.003f && in - face[at + 5].second > 0.0015f) {
            float sum = 0;
            int n = 0;
            for (const auto& [z, y] : face)
                if (std::fabs(z - face[at].first) < 0.016f && in - y < 0.0025f)
                    sum += z, ++n;
            eyes = sum / float(n);
        }
    }
    // the lenses, not the ear pieces, belong there
    Box lens;
    for (const auto& p : w.pos)
        if (p[1] <= g.lo[1] + front)  // (glasses drawn on one flat card have no depth at all)
            lens.add(p);
    const V3 c = lens.centre();
    for (auto& p : w.pos)
        p[0] -= c[0], p[2] += eyes - 0.003f - c[2];
    // as wide as the head at the temples: the size of the file counts when it is near that
    float side = 0;
    int n = 0;
    for (float y = -0.05f; y < -0.015f; y += 0.01f)
        for (float sign : {1.f, -1.f})
            if (const float r = beside(y, eyes, sign); r > 0)
                side += r, ++n;
    if (!n || !(lens.size()[0] > 0.001f))
        return s;
    side /= float(n);
    const float half = lens.size()[0] / 2, want = side + 0.003f, k = resized || half < want * 0.86f || half > want * 1.22f ? want / half : 1.f;
    for (auto& p : w.pos)
        p = {p[0] * k, p[1] * k, eyes + (p[2] - eyes) * k};
    g = box_of(w.pos.begin(), w.pos.end());
    // the front stands just before the face, resting on the nose
    float ahead = -1;
    for (const auto& p : w.pos)
        if (p[1] <= g.lo[1] + front * k && std::fabs(p[0]) < 0.6f * half * k)
            ahead = std::max(ahead, p[1] - before(p[0], p[2]) + 0.002f);
    if (ahead <= -1)
        return s;
    for (auto& p : w.pos)
        p[1] -= ahead;
    // each temple turns outwards at its hinge until it runs along the head (its end goes behind the ear)
    const float hinge = g.lo[1] - ahead + 0.12f * deep * k, end = g.hi[1] - ahead - 0.25f * deep * k;
    for (float sign : {1.f, -1.f}) {
        if (!temples)
            break;
        float turn = 0;
        for (const auto& p : w.pos)
            if (p[0] * sign > 0 && p[1] > hinge + 0.02f && p[1] < end)
                if (const float r = beside(p[1], p[2], sign); r > 0)
                    turn = std::max(turn, (r + 0.0015f - p[0] * sign) / (p[1] - hinge));
        turn = std::min(turn, 0.30f);
        for (auto& p : w.pos)
            if (p[0] * sign > 0 && p[1] > hinge)
                p[0] += sign * turn * (p[1] - hinge);
    }
    s.on = true, s.grown = k;
    return s;
}

// ---------------------------------------------------------------- shoes: one on each foot, at least as long as the foot
// only the points with a mark stay, and the triangles between them
inline void only(Work& w, std::vector<uint8_t>& mark)
{
    std::vector<uint32_t> to(w.pos.size(), 0);
    uint32_t n = 0;
    for (size_t v = 0; v < w.pos.size(); ++v)
        if (mark[v])
            to[v] = n++;
    auto take = [&](auto& list) {
        if (list.size() != to.size())
            return;
        for (size_t v = 0; v < to.size(); ++v)
            if (mark[v])
                list[to[v]] = list[v];
        list.resize(n);
    };
    size_t t = 0;
    for (size_t i = 0; i + 2 < w.idx.size(); i += 3)
        if (mark[w.idx[i]] && mark[w.idx[i + 1]] && mark[w.idx[i + 2]]) {
            if (i / 3 < w.tri_colour.size())
                w.tri_colour[t / 3] = w.tri_colour[i / 3];
            for (size_t k = 0; k < 3; ++k)
                w.idx[t++] = to[w.idx[i + k]];
        }
    w.idx.resize(t);
    if (!w.tri_colour.empty())
        w.tri_colour.resize(t / 3);
    take(w.pos), take(w.nrm), take(w.uv), take(w.part), take(w.tint), take(w.sj), take(w.sw), take(w.limb), take(w.region), take(w.weld);
    take(mark);
}
// Two shoes in one piece? (Generated models join what touches.) Between two shoes hardly anything is joined; one shoe is cut along its
// whole length there. -> where to cut
inline std::optional<float> between_two(const Work& w)
{
    const Box g = box_of(w.pos.begin(), w.pos.end());
    float best = 1e9f, at = 0;
    for (float part = 0.42f; part < 0.585f; part += 0.02f) {
        const float x = g.lo[0] + part * g.size()[0];
        float cut = 0;
        for (size_t t = 0; t + 2 < w.idx.size(); t += 3) {
            V3 p[2];
            int n = 0;
            for (size_t k = 0; k < 3 && n < 2; ++k) {
                const V3 &a = w.pos[w.idx[t + k]], &c = w.pos[w.idx[t + (k + 1) % 3]];
                if ((a[0] < x) != (c[0] < x))
                    p[n++] = add(a, mul(sub(c, a), (x - a[0]) / (c[0] - a[0])));
            }
            if (n == 2)
                cut += len(sub(p[0], p[1]));
        }
        if (cut < best)
            best = cut, at = x;
    }
    if (best > 0.9f * g.size()[1])
        return std::nullopt;
    return at;
}
// every triangle to the side its middle lies on, a point that both sides use twice
inline void cut_at(Work& w, float x, std::vector<uint8_t>& of)
{
    of.assign(w.pos.size(), 0);
    std::unordered_map<uint32_t, uint32_t> twin;
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3) {
        const uint8_t side = w.pos[w.idx[t]][0] + w.pos[w.idx[t + 1]][0] + w.pos[w.idx[t + 2]][0] > 3 * x ? 1 : 2;
        for (size_t k = 0; k < 3; ++k) {
            const uint32_t v = w.idx[t + k];
            if (!of[v])
                of[v] = side;
            if (of[v] == side)
                continue;
            const auto [it, fresh] = twin.try_emplace(v, 0u);
            if (fresh)
                it->second = limbs::again(w, v), of.push_back(side);
            w.idx[t + k] = it->second;
        }
    }
}
inline std::string shoes(Work& w, const body::Body& b)
{
    if (w.pos.empty())
        return {};
    std::string said;
    // How many shoes are in the file? Its connected pieces that lie over each other seen from the front are one shoe with its laces.
    // (Two boots that stand close together were taken for one and mirrored into four; two pairs side by side were worn at once.)
    weld(w);
    std::vector<uint32_t> up(w.nweld);
    std::iota(up.begin(), up.end(), 0u);
    auto top = [&](uint32_t i) {
        while (up[i] != i)
            i = up[i] = up[up[i]];
        return i;
    };
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3)
        for (size_t k = 1; k < 3; ++k)
            up[top(w.weld[w.idx[t + k]])] = top(w.weld[w.idx[t]]);
    struct Piece {
        float lo = 1e9f, hi = -1e9f, area = 0;
        uint32_t shoe = 0;
    };
    std::vector<Piece> piece(w.nweld), shoe;
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3) {
        Piece& p = piece[top(w.weld[w.idx[t]])];
        p.area += tri_area(w.pos[w.idx[t]], w.pos[w.idx[t + 1]], w.pos[w.idx[t + 2]]);
        for (size_t k = 0; k < 3; ++k)
            p.lo = std::min(p.lo, w.pos[w.idx[t + k]][0]), p.hi = std::max(p.hi, w.pos[w.idx[t + k]][0]);
    }
    std::vector<uint32_t> order;
    for (uint32_t i = 0; i < w.nweld; ++i)
        if (piece[i].area > 0)
            order.push_back(i);
    std::sort(order.begin(), order.end(), [&](uint32_t i, uint32_t j) { return piece[i].area > piece[j].area; });
    for (uint32_t i : order) {  // (the largest first: what lies over a shoe belongs to it)
        Piece& p = piece[i];
        size_t on = shoe.size();
        float most = 0.3f;
        for (size_t k = 0; k < shoe.size(); ++k) {
            const float over = (std::min(p.hi, shoe[k].hi) - std::max(p.lo, shoe[k].lo)) / std::max(1e-6f, std::min(p.hi - p.lo, shoe[k].hi - shoe[k].lo));
            if (over > most)
                most = over, on = k;
        }
        if (on == shoe.size() && !shoe.empty() && p.area < 0.1f * shoe[0].area) {  // (a buckle beside them: to the nearest)
            on = 0;
            for (size_t k = 1; k < shoe.size(); ++k)
                if (std::fabs(p.lo + p.hi - shoe[k].lo - shoe[k].hi) < std::fabs(p.lo + p.hi - shoe[on].lo - shoe[on].hi))
                    on = k;
        } else if (on == shoe.size())
            shoe.push_back({p.lo, p.hi, 0, 0});
        shoe[on].area += p.area;
        p.shoe = uint32_t(on);
    }
    if (shoe.empty())
        return {};
    // the two that stand next to each other are the pair
    size_t left = 0, right = 0;
    float gap = 1e9f;
    for (size_t i = 0; i < shoe.size(); ++i)
        for (size_t j = 0; j < shoe.size(); ++j)
            if (i != j && shoe[i].lo + shoe[i].hi > shoe[j].lo + shoe[j].hi && std::min(shoe[i].area, shoe[j].area) > 0.7f * std::max(shoe[i].area, shoe[j].area))
                if (const float d = shoe[i].lo - shoe[j].hi; d < gap - 0.001f)
                    gap = d, left = i, right = j;
    std::vector<uint8_t> of(w.pos.size(), 1);
    const Box g = box_of(w.pos.begin(), w.pos.end());
    if (left != right) {
        for (size_t v = 0; v < w.pos.size(); ++v) {
            const uint32_t k = piece[top(w.weld[v])].shoe;
            of[v] = k == left ? 1 : k == right ? 2 : 0;
        }
        if (shoe.size() > 2) {
            only(w, of);
            said = "the file holds " + std::to_string(shoe.size()) + " shoes: two of them are worn";
        }
    } else if (const auto x = between_two(w)) {
        cut_at(w, *x, of);
        said = "two shoes in one piece: cut apart";
    } else if (g.size()[0] < 0.7f * g.size()[1]) {
        fit::mirrored(w, g.centre()[0]);
        of.assign(w.pos.size(), 1);
        std::fill(of.begin() + long(of.size() / 2), of.end(), uint8_t(2));
        said = "one shoe: mirrored into a pair";
    } else
        return {};
    const float at[3] = {0, b.joints.at({body::Foot, 1})[0], b.joints.at({body::Foot, 2})[0]};
    // the foot it goes on
    float longer = 1;
    std::array<Box, 3> foot, box;
    const float ankle = b.joints.at({body::Foot, 1})[2];
    for (size_t v = 0; v < b.pos.size(); ++v)
        if (b.region[v] == body::Legs && b.pos[v][2] < ankle)
            foot[b.pos[v][0] > 0 ? 1 : 2].add(b.pos[v]);
    for (size_t v = 0; v < w.pos.size(); ++v)
        box[of[v]].add(w.pos[v]);
    for (size_t side : {1, 2})
        if (foot[side].size()[1] > 0.1f && box[side].size()[1] > 0.01f)
            longer = std::max(longer, (foot[side].size()[1] + 0.016f) / box[side].size()[1]);
    longer = std::min(longer, 1.6f);
    if (longer > 1.01f)
        said += (said.empty() ? "" : ", ") + std::string("made longer than the foot (") + fmt("%+.0f", double(longer * 100 - 100)) + "%)";
    else
        longer = 1;
    for (size_t v = 0; v < w.pos.size(); ++v) {
        const size_t side = of[v];
        V3& p = w.pos[v];
        const V3 c = box[side].centre();
        p = {at[side] + (p[0] - c[0]) * longer, c[1] + (p[1] - c[1]) * longer, box[side].lo[2] + (p[2] - box[side].lo[2]) * longer};
        if (foot[side].size()[1] > 0.1f) {  // (its heel close behind the foot's)
            const float heel = c[1] + box[side].size()[1] * longer / 2, spare = box[side].size()[1] * longer - foot[side].size()[1];
            p[1] += foot[side].hi[1] + std::min(0.010f, spare * 0.45f) - heel;
        }
    }
    return said;
}

// ---------------------------------------------------------------- shoes in the file of trousers or of a whole outfit
// Left on the garment they hang on its hems: a leg is found by the end that is farthest along the cloth (limbs::find_tube), and that was
// the tip of a shoe. Of a pair of track trousers with their shoes only one leg was found that way, so neither was laid on the body's
// legs, and both shoes stood beside the feet.
// Is it one? Seen from above it is longer than wide and closed (a hem or a cuff is a ring). `flat`: the area of its cloth on the ground.
struct Footprint {
    Box box;
    float flat = 0;
    bool closed(float part) const { return flat > part * std::max(1e-9f, box.size()[0] * box.size()[1]); }
    bool shoe(float height) const  // height: of the whole garment
    {
        const V3 s = box.size();
        return closed(0.8f) && s[1] > 1.25f * s[0] && s[1] > 0.1f * height && s[1] < 0.45f * height;
    }
};
inline float on_ground(const V3& a, const V3& b, const V3& c) { return 0.5f * std::fabs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])); }
inline bool pair_of(const Footprint& a, const Footprint& b, float height)
{
    const auto alike = [](float x, float y) { return std::min(x, y) > 0.7f * std::max(x, y); };
    return a.shoe(height) && b.shoe(height) && alike(a.box.size()[1], b.box.size()[1]) && alike(a.flat, b.flat) && std::fabs(a.box.lo[2] - b.box.lo[2]) < 0.05f * height;
}
// The shoes as a garment of their own, out of `w`; nothing (and `w` as it was) without a pair at its lower end. For any unit of the file.
inline std::optional<Work> take_shoes(Work& w, Kind kind)
{
    if ((kind != Kind::Bottom && kind != Kind::Full) || w.idx.empty())
        return std::nullopt;
    const Box g = box_of(w.pos.begin(), w.pos.end());
    const float height = g.size()[2], knee = g.lo[2] + height * (kind == Kind::Bottom ? 0.42f : 0.30f), middle_x = g.centre()[0];
    weld(w);
    std::vector<uint32_t> up(w.nweld);
    std::iota(up.begin(), up.end(), 0u);
    auto top = [&](uint32_t i) {
        while (up[i] != i)
            i = up[i] = up[up[i]];
        return i;
    };
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3)
        for (size_t k = 1; k < 3; ++k)
            up[top(w.weld[w.idx[t + k]])] = top(w.weld[w.idx[t]]);
    std::vector<Footprint> piece(w.nweld);
    std::vector<uint32_t> all;
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3) {
        const uint32_t i = top(w.weld[w.idx[t]]);
        const V3 &a = w.pos[w.idx[t]], &b = w.pos[w.idx[t + 1]], &c = w.pos[w.idx[t + 2]];
        if (piece[i].box.lo[0] > piece[i].box.hi[0])
            all.push_back(i);
        piece[i].box.add(a), piece[i].box.add(b), piece[i].box.add(c), piece[i].flat += on_ground(a, b, c);
    }
    std::array<Footprint, 2> shoe;
    std::vector<uint8_t> of(w.nweld, 0);
    for (size_t side : {0u, 1u}) {
        // what lies wholly below the knee and on this side; the one that covers the most ground is the shoe or its sole
        std::vector<uint32_t> low;
        for (uint32_t i : all) {
            const Box& b = piece[i].box;
            const float over = side ? b.hi[0] - middle_x : middle_x - b.lo[0];  // (so far across the middle)
            if (b.hi[2] < knee && (side ? b.centre()[0] < middle_x : b.centre()[0] > middle_x) && over < 0.15f * std::max(b.size()[0], 1e-6f))
                low.push_back(i);
        }
        if (low.empty())
            return std::nullopt;
        std::sort(low.begin(), low.end(), [&](uint32_t i, uint32_t j) { return piece[i].flat != piece[j].flat ? piece[i].flat > piece[j].flat : i < j; });
        Footprint& s = shoe[side];
        s = piece[low[0]], of[low[0]] = 1;
        // ... with everything over it: upper, tongue, laces. (A ring above it is the hem of the trousers.)
        for (const bool rings : {false, true})
            for (uint32_t i : low) {
                const Footprint& p = piece[i];
                const float spare = 0.02f * height;
                if (of[i] || (!p.closed(0.35f) && !rings) || (rings && p.box.centre()[2] > s.box.hi[2]) || p.box.lo[0] < s.box.lo[0] - spare || p.box.hi[0] > s.box.hi[0] + spare ||
                    p.box.lo[1] < s.box.lo[1] - spare || p.box.hi[1] > s.box.hi[1] + spare)
                    continue;
                of[i] = 1, s.flat += p.flat, s.box.add(p.box.lo), s.box.add(p.box.hi);
            }
        if (s.box.lo[2] > g.lo[2] + 0.06f * height)
            return std::nullopt;
    }
    if (!pair_of(shoe[0], shoe[1], height))
        return std::nullopt;
    std::vector<uint8_t> mine(w.pos.size(), 0), rest(w.pos.size(), 0);
    size_t n = 0;
    for (size_t v = 0; v < w.pos.size(); ++v)
        mine[v] = of[top(w.weld[v])], rest[v] = !mine[v], n += rest[v];
    if (!n)
        return std::nullopt;
    Work out = w;
    only(out, mine), only(w, rest);
    return out;
}
// ... and back: one garment again
inline void join(Work& w, const Work& o)
{
    const uint32_t n = uint32_t(w.pos.size());
    auto put = [&](auto& to, const auto& from) {
        if (to.size() == n && from.size() == o.pos.size())
            to.insert(to.end(), from.begin(), from.end());
    };
    if (w.tri_colour.size() == w.triangles() && o.tri_colour.size() == o.triangles())
        w.tri_colour.insert(w.tri_colour.end(), o.tri_colour.begin(), o.tri_colour.end());
    for (uint32_t i : o.idx)
        w.idx.push_back(n + i);
    put(w.nrm, o.nrm), put(w.uv, o.uv), put(w.part, o.part), put(w.tint, o.tint), put(w.sj, o.sj), put(w.sw, o.sw), put(w.limb, o.limb), put(w.region, o.region);
    w.pos.insert(w.pos.end(), o.pos.begin(), o.pos.end());
    weld(w);
}

}  // namespace mgs::size
