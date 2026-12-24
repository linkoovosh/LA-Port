// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: one picture of the garment's own, made from everything its file paints it with (pictures,
// material colours, colours on the points), and the place of every point in it. The game's clothing material shows one
// picture without repeating; a file may bring forty, small tiles repeated over a sleeve, or none at all.
//   A garment with one picture whose layout stays inside it keeps that layout. Otherwise the parts of the pictures that are
// used lie side by side, at the same number of texels per metre, and what repeats is laid out as often as it is seen.
#pragma once
#include "gs_bc1.hpp"
#include "gs_colour.hpp"
#include "gs_fitfile.hpp"
#include <unordered_set>

namespace mgs::atlas {

constexpr uint32_t SIDE = bc1::SIDE, GUTTER = 8;  // the gutter on each side of a rectangle holds what the picture goes on with
constexpr float LOOSE = 0.02f;                    // a layout this far outside its picture still counts as inside

// The part of the picture that is looked at for a triangle (its corners in texels): `beside` texels more on each side.
struct Frame {
    std::array<int, 2> from, to;
    double size() const { return double(std::max(0, to[0] - from[0] + 1)) * double(std::max(0, to[1] - from[1] + 1)); }
};
inline Frame frame_of(const std::array<V2, 3>& p, float beside)
{
    Frame f;
    for (size_t k = 0; k < 2; ++k) {
        const float lo = std::min({p[0][k], p[1][k], p[2][k]}) - beside, hi = std::max({p[0][k], p[1][k], p[2][k]}) + beside;
        f.from[k] = std::max(0, int(std::floor(std::clamp(lo, 0.f, float(SIDE)))));
        f.to[k] = std::min(int(SIDE) - 1, int(std::floor(std::clamp(hi, -1.f, float(SIDE)))));
    }
    return f;
}
// The triangles to go through, in their order. Where many faces lie over each other in the picture (in some files every one shows all
// of it) that would take minutes: then only what about a second allows, the smallest first, and `all` is false.
constexpr double MOST_LOOKS = 4e8;  // texels looked at (a hundred times the picture)
template <class Corners>
inline std::vector<uint32_t> in_time(size_t count, float beside, Corners&& corners, bool& all)
{
    std::vector<uint32_t> order;
    std::vector<double> looks(count, 0);
    std::array<V2, 3> p{};
    double sum = 0;
    for (size_t t = 0; t < count; ++t)
        if (corners(t, p))
            order.push_back(uint32_t(t)), sum += looks[t] = frame_of(p, beside).size();
    all = sum <= MOST_LOOKS;
    if (all)
        return order;
    std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return looks[a] < looks[b]; });
    size_t n = 0;
    for (double have = 0; n < order.size() && (have += looks[order[n]]) <= MOST_LOOKS;)
        ++n;
    order.resize(n);
    return order;
}
// Every texel whose middle lies in the triangle (its corners in texels) or at most `beside` texels from its edges:
// take(texel, is it inside, the corners' shares).
template <class F>
inline void texels(const std::array<V2, 3>& p, float beside, F&& take)
{
    const auto [from, to] = frame_of(p, beside);
    const float twice = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (p[1][1] - p[0][1]);
    const bool line = std::fabs(twice) < 1e-3f;
    std::array<V3, 3> edge{};  // the distance from the side opposite a corner, as nx, ny, c
    float high[3] = {1, 1, 1};
    if (!line)
        for (size_t i = 0; i < 3; ++i) {
            const V2 &a = p[(i + 1) % 3], &b = p[(i + 2) % 3];
            const float ex = b[0] - a[0], ey = b[1] - a[1], l = std::hypot(ex, ey), s = twice > 0 ? 1.f : -1.f;
            edge[i] = {-ey * s / l, ex * s / l, (ey * a[0] - ex * a[1]) * s / l};
            high[i] = std::fabs(twice) / l;
        }
    for (int y = from[1]; y <= to[1]; ++y)
        for (int x = from[0]; x <= to[0]; ++x) {
            V3 share{1, 0, 0};
            float least = line ? -1e-6f : std::numeric_limits<float>::max();
            if (!line)
                for (size_t i = 0; i < 3; ++i) {
                    const float d = edge[i][0] * (float(x) + 0.5f) + edge[i][1] * (float(y) + 0.5f) + edge[i][2];
                    least = std::min(least, d), share[i] = d / high[i];
                }
            if (least >= -beside)
                take(size_t(y) * SIDE + size_t(x), least >= 0, share);
        }
}

// What no triangle shows takes the colour of what lies nearest, so that the smaller copies of the picture do not draw a
// foreign background into the seams (pull-push, Gortler et al. 1996).
inline void fill(bc1::Picture& im, const std::vector<uint8_t>& have)
{
    struct Level {
        uint32_t side;
        std::vector<std::array<float, 4>> at;  // the mean colour of what is there and how much is there
    };
    std::vector<Level> level;
    level.push_back({SIDE / 2, {}});
    level[0].at.assign(size_t(SIDE / 2) * (SIDE / 2), {0, 0, 0, 0});
    for (size_t i = 0; i < im.size(); ++i)
        if (have[i]) {
            auto& o = level[0].at[i / SIDE / 2 * (SIDE / 2) + i % SIDE / 2];
            for (size_t k = 0; k < 3; ++k)
                o[k] += float(im[i][k]);
            o[3] += 1;
        }
    while (level.back().side > 1) {
        const Level& a = level.back();
        Level b{a.side / 2, {}};
        b.at.assign(size_t(b.side) * b.side, {0, 0, 0, 0});
        for (size_t i = 0; i < a.at.size(); ++i)
            if (a.at[i][3] > 0) {
                auto& o = b.at[i / a.side / 2 * b.side + i % a.side / 2];
                for (size_t k = 0; k < 3; ++k)
                    o[k] += a.at[i][k] / a.at[i][3];
                o[3] += 1;
            }
        level.push_back(std::move(b));
    }
    for (size_t l = level.size() - 1; l-- > 0;) {
        Level& a = level[l];
        const Level& b = level[l + 1];
        for (size_t i = 0; i < a.at.size(); ++i)
            if (!(a.at[i][3] > 0))
                a.at[i] = b.at[i / a.side / 2 * b.side + i % a.side / 2];
    }
    for (size_t i = 0; i < im.size(); ++i)
        if (!have[i]) {
            const auto& o = level[0].at[i / SIDE / 2 * (SIDE / 2) + i % SIDE / 2];
            for (size_t k = 0; k < 3 && o[3] > 0; ++k)
                im[i][k] = uint8_t(std::clamp(o[k] / o[3] + 0.5f, 0.f, 255.f));
        }
}

// A rectangle of one source picture and the rectangle of ours that shows it. In the source: 1 is the whole picture.
struct Rect {
    int group = 0;
    V2 lo{0, 0}, hi{1, 1};
    double seen = 0, texels = 0;      // the surface that shows it, and the source texels on that surface
    uint32_t x = 0, y = 0, w = 0, h = 0;
};

// Lay the rectangles (with their gutters) into a field SIDE wide and `tall` high: the tallest first, each as low as it
// goes (skyline). false: they do not fit.
inline bool pack(std::vector<Rect>& rect, uint32_t tall)
{
    std::vector<size_t> order(rect.size());
    std::iota(order.begin(), order.end(), size_t(0));
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return rect[a].h != rect[b].h ? rect[a].h > rect[b].h : rect[a].w > rect[b].w;
    });
    struct Step {
        uint32_t x, y, w;
    };
    std::vector<Step> line{{0, 0, SIDE}};
    for (size_t i : order) {
        Rect& r = rect[i];
        const uint32_t w = r.w + 2 * GUTTER, h = r.h + 2 * GUTTER;
        uint32_t best_y = UINT32_MAX, best_x = 0;
        for (size_t a = 0; a < line.size(); ++a) {
            const uint32_t x = line[a].x;
            if (x + w > SIDE)
                break;
            uint32_t y = 0;
            for (size_t b = a; b < line.size() && line[b].x < x + w; ++b)
                y = std::max(y, line[b].y);
            if (y + h <= tall && y < best_y)
                best_y = y, best_x = x;
        }
        if (best_y == UINT32_MAX)
            return false;
        r.x = best_x + GUTTER, r.y = best_y + GUTTER;
        std::vector<Step> next;
        for (const Step& s : line) {  // what the new one covers goes, what sticks out beside it stays
            if (s.x < best_x)
                next.push_back({s.x, s.y, std::min(s.w, best_x - s.x)});
            if (s.x <= best_x && best_x < s.x + s.w)
                next.push_back({best_x, best_y + h, w});
            if (s.x + s.w > best_x + w)
                next.push_back({std::max(s.x, best_x + w), s.y, s.x + s.w - std::max(s.x, best_x + w)});
        }
        line = std::move(next);
    }
    return true;
}

// For each of `count` texels in a row of ours: the texels of the source it covers and their shares.
struct Reach {
    std::vector<int> first;
    std::vector<std::vector<float>> part;
    Reach(double start, double step, uint32_t count)
    {
        for (uint32_t i = 0; i < count; ++i) {
            const double middle = start + (double(i) + 0.5) * step;
            std::vector<float> p;
            if (step >= 1) {  // smaller than the source: all that lies under the texel
                const double a = middle - step / 2, b = middle + step / 2;
                const int j = int(std::floor(a + 1e-6));
                for (int k = j; k < b - 1e-6; ++k)
                    p.push_back(float((std::min(b, k + 1.0) - std::max(a, double(k))) / step));
                first.push_back(j);
            } else {  // larger: between two texels
                const double at = middle - 0.5;
                const int j = int(std::floor(at + 1e-6));
                const float f = std::max(0.f, float(at - j));
                p.push_back(1 - f);
                if (f > 1e-5f)
                    p.push_back(f);
                first.push_back(j);
            }
            part.push_back(std::move(p));
        }
    }
};

struct Group {  // triangles that show the same picture through the same colour
    const image::Picture* picture;
    std::array<uint8_t, 3> colour;
};

// A picture of half the size, in linear light (both sides even)
inline image::Picture halved(const image::Picture& s)
{
    image::Picture o;
    o.w = s.w / 2, o.h = s.h / 2;
    o.px.resize(size_t(o.w) * o.h);
    for (uint32_t y = 0; y < o.h; ++y)
        for (uint32_t x = 0; x < o.w; ++x) {
            float sum[4] = {0, 0, 0, 0};
            for (uint32_t i = 0; i < 4; ++i) {
                const auto& c = s.px[size_t(y * 2 + i / 2) * s.w + x * 2 + i % 2];
                for (size_t k = 0; k < 3; ++k)
                    sum[k] += bc1::linear(c[k]) * float(c[3]);
                sum[3] += float(c[3]);
            }
            auto& c = o.px[size_t(y) * o.w + x];
            for (size_t k = 0; k < 3; ++k)
                c[k] = sum[3] > 0 ? bc1::stored(sum[k] / sum[3]) : uint8_t(0);
            c[3] = uint8_t(sum[3] / 4 + 0.5f);
        }
    return o;
}

// Draw a rectangle's part of its source, `edge` texels further on each side.
inline void draw(bc1::Picture& im, std::vector<uint8_t>& have, const Rect& r, const Group& g, uint32_t edge)
{
    // a source much larger than its place (cloth repeated many times): from a smaller copy, or this takes minutes
    image::Picture reduced;
    const image::Picture* from = g.picture;
    while (from->w % 2 == 0 && from->h % 2 == 0 && double(r.hi[0] - r.lo[0]) * from->w >= 3.0 * r.w && double(r.hi[1] - r.lo[1]) * from->h >= 3.0 * r.h)
        reduced = halved(*from), from = &reduced;
    const image::Picture& s = *from;
    const double sx = double(r.hi[0] - r.lo[0]) * s.w / r.w, sy = double(r.hi[1] - r.lo[1]) * s.h / r.h;  // source texels per texel
    const uint32_t w = r.w + 2 * edge, h = r.h + 2 * edge;
    const Reach across(double(r.lo[0]) * s.w - edge * sx, sx, w), down(double(r.lo[1]) * s.h - edge * sy, sy, h);
    std::array<std::array<float, 256>, 3> light;
    for (size_t k = 0; k < 3; ++k)
        for (size_t v = 0; v < 256; ++v)
            light[k][v] = bc1::linear(uint8_t(v)) * bc1::linear(g.colour[k]);
    auto around = [](int v, uint32_t n) { const int m = v % int(n); return size_t(m < 0 ? m + int(n) : m); };
    const bool repeats = r.hi[1] - r.lo[1] > 1.25f;  // (then its rows are needed again)
    std::map<int, std::vector<std::array<float, 4>>> row;  // rows of the source, already as wide as ours
    for (uint32_t y = 0; y < h; ++y) {
        const int top = down.first[y];
        if (!repeats)
            row.erase(row.begin(), row.lower_bound(top));
        std::vector<std::array<float, 4>> sum(w, {0, 0, 0, 0});
        for (size_t j = 0; j < down.part[y].size(); ++j) {
            auto& line = row[repeats ? int(around(top + int(j), s.h)) : top + int(j)];
            if (line.empty()) {
                line.assign(w, {0, 0, 0, 0});
                const std::array<uint8_t, 4>* px = &s.px[around(top + int(j), s.h) * s.w];
                for (uint32_t x = 0; x < w; ++x)
                    for (size_t i = 0; i < across.part[x].size(); ++i) {
                        const auto& c = px[around(across.first[x] + int(i), s.w)];
                        const float a = across.part[x][i] * float(c[3]) / 255.f;
                        for (size_t k = 0; k < 3; ++k)
                            line[x][k] += a * light[k][c[k]];
                        line[x][3] += a;
                    }
            }
            const float share = down.part[y][j];
            for (uint32_t x = 0; x < w; ++x)
                for (size_t k = 0; k < 4; ++k)
                    sum[x][k] += share * line[x][k];
        }
        for (uint32_t x = 0; x < w; ++x)
            if (sum[x][3] > 0.03f) {  // (a hole in lace takes the colour round it: the game's clothing material has no holes)
                const size_t at = size_t(r.y - edge + y) * SIDE + r.x - edge + x;
                for (size_t k = 0; k < 3; ++k)
                    im[at][k] = bc1::stored(sum[x][k] / sum[x][3]);
                have[at] = 1;
            }
    }
}

// At most `most` colours that stand for these (with their weights), and which one stands for each.
inline std::vector<std::array<uint8_t, 3>> palette(const std::vector<std::array<uint8_t, 3>>& colour, const std::vector<double>& weight, size_t most,
                                                   std::vector<int>& of)
{
    of.assign(colour.size(), 0);
    if (colour.size() <= most) {
        std::iota(of.begin(), of.end(), 0);
        return colour;
    }
    std::vector<V3> lab, middle;
    for (const auto& c : colour)
        lab.push_back(colour::seen(c));
    std::vector<float> off(colour.size(), std::numeric_limits<float>::max());
    size_t pick = size_t(std::max_element(weight.begin(), weight.end()) - weight.begin());
    while (middle.size() < most) {
        middle.push_back(lab[pick]);
        for (size_t i = 0; i < lab.size(); ++i)
            off[i] = std::min(off[i], dist2(lab[i], middle.back()));
        pick = size_t(std::max_element(off.begin(), off.end()) - off.begin());
    }
    std::vector<std::array<uint8_t, 3>> out(most);
    for (int round = 0; round < 8; ++round) {
        std::vector<std::array<double, 7>> sum(most);
        for (size_t i = 0; i < lab.size(); ++i) {
            size_t best = 0;
            for (size_t m = 1; m < most; ++m)
                if (dist2(lab[i], middle[m]) < dist2(lab[i], middle[best]))
                    best = m;
            of[i] = int(best);
            const double n = weight[i] + 1e-12;
            for (size_t k = 0; k < 3; ++k)
                sum[best][k] += n * double(lab[i][k]), sum[best][3 + k] += n * double(bc1::linear(colour[i][k]));
            sum[best][6] += n;
        }
        for (size_t m = 0; m < most; ++m)
            if (sum[m][6] > 0)
                for (size_t k = 0; k < 3; ++k)
                    middle[m][k] = float(sum[m][k] / sum[m][6]), out[m][k] = bc1::stored(float(sum[m][3 + k] / sum[m][6]));
    }
    return out;
}

inline uint32_t copy_point(Work& w, uint32_t v)
{
    auto again = [&](auto& list) {
        if (!list.empty()) {
            const auto one = list[v];
            list.push_back(one);
        }
    };
    again(w.pos), again(w.nrm), again(w.uv), again(w.part), again(w.tint), again(w.sj), again(w.sw), again(w.limb), again(w.region), again(w.weld);
    return uint32_t(w.pos.size() - 1);
}

// Make the picture and give every point its place in it. An empty picture and a reason: it could not be made, and
// nothing was changed.
inline bc1::Picture bake(Work& w, const colour::Input& in, const Job& job, std::string& how)
{
    constexpr float FAR_OFF = 64;  // a layout repeated more often than this is damaged
    constexpr uint32_t CELL = 32;  // a plain colour's square beside pictures
    const size_t nt = w.triangles();
    if (w.tri_colour.size() != nt || w.uv.size() != w.pos.size())
        fail("internal: the garment's colours are not read");
    // which triangles show a picture, and the islands of their layout
    std::vector<Group> group;
    std::map<std::pair<const image::Picture*, std::array<uint8_t, 3>>, int> known;
    std::vector<int> of(nt, -1);
    std::vector<uint32_t> up(w.pos.size());
    std::iota(up.begin(), up.end(), 0u);
    auto root = [](std::vector<uint32_t>& u, uint32_t v) {
        while (u[v] != v)
            v = u[v] = u[u[v]];
        return v;
    };
    auto place = [&](size_t t) { return std::array<V2, 3>{w.uv[w.idx[t * 3]], w.uv[w.idx[t * 3 + 1]], w.uv[w.idx[t * 3 + 2]]}; };
    for (size_t t = 0; t < nt; ++t) {
        const uint32_t v = w.idx[t * 3];
        const image::Picture* pic = colour::picture(w, in, v, true);
        const auto p = place(t);
        for (size_t k = 0; k < 2 && pic; ++k) {
            const float lo = std::min({p[0][k], p[1][k], p[2][k]}), hi = std::max({p[0][k], p[1][k], p[2][k]});
            if (!std::isfinite(p[0][k] + p[1][k] + p[2][k]) || std::fabs(lo) > 1e5f || hi - lo > FAR_OFF)
                pic = nullptr;
        }
        if (!pic)
            continue;
        const auto [it, fresh] = known.emplace(std::make_pair(pic, in.colour_of_part[w.part[v]]), int(group.size()));
        if (fresh)
            group.push_back({pic, it->first.second});
        of[t] = it->second;
        for (size_t i = 1; i < 3; ++i)
            up[root(up, w.idx[t * 3 + i])] = root(up, v);
    }
    job.check();
    struct Island {
        int group;
        V2 lo{1e9f, 1e9f}, hi{-1e9f, -1e9f}, shift{0, 0};
        double seen = 0, texels = 0;
        int rect = -1;
        bool broken() const { return hi[0] - lo[0] > FAR_OFF || hi[1] - lo[1] > FAR_OFF; }
    };
    std::vector<Island> island;
    std::vector<int> island_of(w.pos.size(), -1);  // (by its first point)
    for (size_t t = 0; t < nt; ++t) {
        if (of[t] < 0)
            continue;
        int& at = island_of[root(up, w.idx[t * 3])];
        if (at < 0)
            at = int(island.size()), island.push_back({of[t], {1e9f, 1e9f}, {-1e9f, -1e9f}, {0, 0}, 0, 0, -1});
        Island& s = island[size_t(at)];
        const auto p = place(t);
        for (const auto& q : p)
            for (size_t k = 0; k < 2; ++k)
                s.lo[k] = std::min(s.lo[k], q[k]), s.hi[k] = std::max(s.hi[k], q[k]);
        const auto& pic = *group[size_t(of[t])].picture;
        s.seen += double(tri_area(w.pos[w.idx[t * 3]], w.pos[w.idx[t * 3 + 1]], w.pos[w.idx[t * 3 + 2]]));
        s.texels += std::fabs(double(p[1][0] - p[0][0]) * double(p[2][1] - p[0][1]) - double(p[2][0] - p[0][0]) * double(p[1][1] - p[0][1])) / 2 * pic.w * pic.h;
    }
    for (uint32_t v = 0; v < w.pos.size(); ++v)
        island_of[v] = island_of[root(up, v)];
    // a picture repeats: an island may move by whole pictures
    bool as_it_is = group.size() == 1;
    for (auto& s : island)
        for (size_t k = 0; k < 2; ++k) {
            s.shift[k] = std::floor(s.lo[k] + LOOSE), s.lo[k] -= s.shift[k], s.hi[k] -= s.shift[k];
            as_it_is &= s.hi[k] <= 1 + LOOSE;
        }
    // the triangles without a picture (or with a damaged layout): each shows one colour
    std::vector<size_t> plain;
    std::vector<std::array<uint8_t, 3>> shade, cell;
    std::vector<int> shade_of(nt, -1), cell_of;
    {
        std::map<std::array<uint8_t, 3>, int> have;
        std::vector<double> weight;
        for (size_t t = 0; t < nt; ++t) {
            if (of[t] >= 0 && !island[size_t(island_of[w.idx[t * 3]])].broken())
                continue;
            of[t] = -1, plain.push_back(t);
            const auto [it, fresh] = have.emplace(w.tri_colour[t], int(shade.size()));
            if (fresh)
                shade.push_back(it->first), weight.push_back(0);
            shade_of[t] = it->second;
            weight[size_t(it->second)] += double(tri_area(w.pos[w.idx[t * 3]], w.pos[w.idx[t * 3 + 1]], w.pos[w.idx[t * 3 + 2]]));
        }
        // a point has one place in the picture: fewer shades where too many points had to be doubled
        for (size_t most = 64; !plain.empty(); most /= 4) {
            cell = palette(shade, weight, most, cell_of);
            std::unordered_set<uint64_t> need;
            for (size_t t : plain)
                for (size_t i = 0; i < 3; ++i)
                    need.insert(uint64_t(w.idx[t * 3 + i]) << 8 | uint64_t(cell_of[size_t(shade_of[t])]));
            std::unordered_set<uint32_t> points;
            for (size_t t : plain)
                points.insert({w.idx[t * 3], w.idx[t * 3 + 1], w.idx[t * 3 + 2]});
            if (most == 1 || w.pos.size() + need.size() - points.size() <= std::max<size_t>(52000, w.pos.size() + w.pos.size() / 10))
                break;
        }
    }
    as_it_is &= plain.empty() && !island.empty();
    // the rectangles of the pictures that are used
    std::vector<Rect> rect;
    uint32_t rows = 0;  // texels at the bottom for the plain colours
    if (as_it_is) {
        rect.push_back({});
        rect[0].w = rect[0].h = SIDE;
        for (auto& s : island)
            s.rect = 0;
    } else {
        rows = island.empty() ? SIDE : uint32_t((cell.size() + SIDE / CELL - 1) / (SIDE / CELL)) * CELL;
        for (size_t g = 0; g < group.size(); ++g) {
            // islands that share a 64th of the picture belong together, those larger than the picture stand alone
            constexpr int N = 134;
            std::vector<int> owner(size_t(N) * N, -1);
            std::vector<uint32_t> with(island.size());
            std::iota(with.begin(), with.end(), 0u);
            for (size_t i = 0; i < island.size(); ++i) {
                const Island& s = island[i];
                if (s.group != int(g) || std::max(s.hi[0] - s.lo[0], s.hi[1] - s.lo[1]) > 1 + 2 * LOOSE)
                    continue;
                auto cell_at = [](float v) { return std::clamp(int(std::floor(v * 64)) + 2, 0, N - 1); };
                for (int y = cell_at(s.lo[1]); y <= cell_at(s.hi[1]); ++y)
                    for (int x = cell_at(s.lo[0]); x <= cell_at(s.hi[0]); ++x) {
                        int& o = owner[size_t(y) * N + size_t(x)];
                        if (o < 0)
                            o = int(i);
                        else
                            with[root(with, uint32_t(i))] = root(with, uint32_t(o));
                    }
            }
            std::vector<Rect> mine;
            std::vector<int> made(island.size(), -1);
            auto join = [](Rect& a, const Rect& b) {
                for (size_t k = 0; k < 2; ++k)
                    a.lo[k] = std::min(a.lo[k], b.lo[k]), a.hi[k] = std::max(a.hi[k], b.hi[k]);
                a.seen += b.seen, a.texels += b.texels;
            };
            const float pw = float(group[g].picture->w), ph = float(group[g].picture->h);
            for (size_t i = 0; i < island.size(); ++i) {
                if (island[i].group != int(g) || island[i].broken())
                    continue;
                const Island& s = island[i];
                Rect r;  // (whole texels of the source)
                r.group = int(g), r.seen = s.seen, r.texels = s.texels;
                r.lo = {std::floor(s.lo[0] * pw) / pw, std::floor(s.lo[1] * ph) / ph};
                r.hi = {std::max(std::ceil(s.hi[0] * pw), std::floor(s.lo[0] * pw) + 1) / pw, std::max(std::ceil(s.hi[1] * ph), std::floor(s.lo[1] * ph) + 1) / ph};
                int& m = made[root(with, uint32_t(i))];
                if (m < 0)
                    m = int(mine.size()), mine.push_back(r);
                else
                    join(mine[size_t(m)], r);
            }
            if (mine.size() > 256) {  // too many to weigh each against each: one rectangle for all that lie within one picture
                std::vector<Rect> few;
                int first = -1;
                for (const auto& r : mine)
                    if (std::max(r.hi[0] - r.lo[0], r.hi[1] - r.lo[1]) > 2)
                        few.push_back(r);
                    else if (first < 0)
                        first = int(few.size()), few.push_back(r);
                    else
                        join(few[size_t(first)], r);
                mine = std::move(few);
            }
            auto room = [&](const Rect& r) { return (double(r.hi[0] - r.lo[0]) * pw + 2 * GUTTER) * (double(r.hi[1] - r.lo[1]) * ph + 2 * GUTTER); };
            for (bool again = mine.size() <= 256; again;) {  // two join when that takes no more room
                again = false;
                for (size_t a = 0; a < mine.size(); ++a)
                    for (size_t b = mine.size(); b-- > a + 1;) {
                        Rect both = mine[a];
                        join(both, mine[b]);
                        if (room(both) <= room(mine[a]) + room(mine[b]))
                            mine[a] = both, mine.erase(mine.begin() + long(b)), again = true;
                    }
            }
            for (auto& s : island)
                if (s.group == int(g) && !s.broken())
                    for (size_t m = 0; m < mine.size() && s.rect < 0; ++m)
                        if (s.lo[0] >= mine[m].lo[0] - 1e-5f && s.lo[1] >= mine[m].lo[1] - 1e-5f && s.hi[0] <= mine[m].hi[0] + 1e-5f && s.hi[1] <= mine[m].hi[1] + 1e-5f)
                            s.rect = int(rect.size() + m);
            rect.insert(rect.end(), mine.begin(), mine.end());
            job.check();
        }
        if (!rect.empty()) {
            // as many texels per metre as fit, the same everywhere; never more than four for one of the source
            auto sized = [&](double dense) {
                for (auto& r : rect) {
                    const auto& pic = *group[size_t(r.group)].picture;
                    const double native = r.seen > 0 ? std::sqrt(r.texels / r.seen) : 1e30, s = std::min(4.0, dense / std::max(native, 1e-30));
                    auto side = [&](double n) { return (uint32_t(std::clamp(std::ceil(n * s - 1e-6), 4.0, double(SIDE - 2 * GUTTER))) + 3) / 4 * 4; };
                    r.w = side(double(r.hi[0] - r.lo[0]) * pic.w), r.h = side(double(r.hi[1] - r.lo[1]) * pic.h);
                }
                return pack(rect, SIDE - rows);
            };
            double most = 0;
            for (const auto& r : rect)
                if (r.seen > 0)
                    most = std::max(most, 4 * std::sqrt(r.texels / r.seen));
            double fits = 0, lo = std::log(std::max(most, 1e-20) * 1e-5), hi = std::log(std::max(most, 1e-20));
            if (sized(most))
                fits = most;
            else
                for (int round = 0; round < 24; ++round) {
                    const double m = (lo + hi) / 2;
                    if (sized(std::exp(m)))
                        fits = std::exp(m), lo = m;
                    else
                        hi = m;
                }
            if (!(fits > 0) || !sized(fits)) {
                how = "its pictures are in too many pieces for one picture";
                return {};
            }
        }
        for (const auto& s : island)
            if (s.rect < 0 && !s.broken())
                fail("internal: a part of the layout has no place");
    }
    // draw it
    bc1::Picture im(size_t(SIDE) * SIDE, bc1::Texel{128, 128, 128});
    std::vector<uint8_t> have(im.size(), 0), shown(im.size(), 0);
    for (const auto& r : rect)
        draw(im, have, r, group[size_t(r.group)], as_it_is ? 0 : GUTTER);
    job.check();
    std::vector<V2> middle(cell.size());
    if (!cell.empty()) {
        const uint32_t across = island.empty() ? uint32_t(std::ceil(std::sqrt(double(cell.size())))) : SIDE / CELL, side = SIDE / across;
        for (size_t c = 0; c < cell.size(); ++c) {
            const uint32_t x = uint32_t(c) % across * side, y = SIDE - rows + uint32_t(c) / across * side;
            middle[c] = {(float(x) + float(side) / 2) / float(SIDE), (float(y) + float(side) / 2) / float(SIDE)};
            for (uint32_t j = y; j < y + side; ++j)
                for (uint32_t i = x; i < x + side; ++i)
                    im[size_t(j) * SIDE + i] = cell[c], have[size_t(j) * SIDE + i] = shown[size_t(j) * SIDE + i] = 1;
        }
    }
    // the points' places
    std::vector<char> done(w.pos.size(), 0);
    for (size_t t = 0; t < nt; ++t)
        for (size_t i = 0; i < 3 && of[t] >= 0; ++i) {
            const uint32_t v = w.idx[t * 3 + i];
            if (done[v])
                continue;
            done[v] = 1;
            const Island& s = island[size_t(island_of[v])];
            const Rect& r = rect[size_t(s.rect)];
            const uint32_t at[2] = {r.x, r.y}, size[2] = {r.w, r.h};
            for (size_t k = 0; k < 2; ++k)
                w.uv[v][k] = (float(at[k]) + (w.uv[v][k] - s.shift[k] - r.lo[k]) / (r.hi[k] - r.lo[k]) * float(size[k])) / float(SIDE);
        }
    {
        std::vector<int> mine(w.pos.size(), -1);
        std::unordered_map<uint64_t, uint32_t> twin;
        for (size_t t : plain) {
            const int c = cell_of[size_t(shade_of[t])];
            for (size_t i = 0; i < 3; ++i) {
                uint32_t& v = w.idx[t * 3 + i];
                const uint32_t was = v;
                if (!done[was])
                    done[was] = 1, mine[was] = c;
                else if (mine[was] != c) {
                    const auto [it, fresh] = twin.emplace(uint64_t(was) << 8 | uint64_t(c), 0u);
                    if (fresh)
                        it->second = copy_point(w, was);
                    v = it->second;
                }
                w.uv[v] = middle[size_t(c)];
            }
        }
    }
    auto on_ours = [&](size_t t) {
        auto p = place(t);
        for (auto& q : p)
            q = {q[0] * float(SIDE), q[1] * float(SIDE)};
        return p;
    };
    // colours painted onto the points of a mesh with a picture
    bool all = true;
    if (!w.tint.empty()) {
        std::vector<uint8_t> painted(im.size(), 0);
        const std::array<uint8_t, 3> white{255, 255, 255};
        auto coloured = [&](size_t t, std::array<V2, 3>& p) {
            if (of[t] < 0 || (w.tint[w.idx[t * 3]] == white && w.tint[w.idx[t * 3 + 1]] == white && w.tint[w.idx[t * 3 + 2]] == white))
                return false;
            p = on_ours(t);
            return true;
        };
        for (const float beside : {0.f, 2.f}) {
            job.check();
            for (const size_t t : in_time(nt, beside, coloured, all)) {
                const auto &a = w.tint[w.idx[t * 3]], &b = w.tint[w.idx[t * 3 + 1]], &c = w.tint[w.idx[t * 3 + 2]];
                texels(on_ours(t), beside, [&](size_t at, bool, const V3& share) {
                    if (painted[at])
                        return;
                    painted[at] = 1;
                    for (size_t k = 0; k < 3; ++k) {
                        const float v = std::clamp(share[0], 0.f, 1.f) * float(a[k]) + std::clamp(share[1], 0.f, 1.f) * float(b[k]) + std::clamp(share[2], 0.f, 1.f) * float(c[k]);
                        im[at][k] = bc1::stored(bc1::linear(im[at][k]) * bc1::linear(uint8_t(std::clamp(v + 0.5f, 0.f, 255.f))));
                    }
                });
            }
        }
    }
    job.check();
    const auto pictured = in_time(nt, 3, [&](size_t t, std::array<V2, 3>& p) { return of[t] >= 0 && (p = on_ours(t), true); }, all);
    if (!all)
        shown = have;  // (faces over faces: what was drawn is taken as shown)
    else
        for (const size_t t : pictured)
            texels(on_ours(t), 3, [&](size_t at, bool, const V3&) { shown[at] = have[at]; });
    fill(im, shown);
    how = as_it_is ? "the file's own picture" : std::to_string(group.size()) + " picture" + (group.size() == 1 ? "" : "s") + " in " + std::to_string(rect.size()) +
                                                     " piece" + (rect.size() == 1 ? "" : "s") + ", " + std::to_string(cell.size()) + " plain colour" + (cell.size() == 1 ? "" : "s");
    return im;
}

// Oklab back to sRGB
inline std::array<uint8_t, 3> from_seen(const V3& c)
{
    const float a = c[0] + 0.39633778f * c[1] + 0.21580376f * c[2], b = c[0] - 0.10556135f * c[1] - 0.063854173f * c[2],
                d = c[0] - 0.089484178f * c[1] - 1.2914855f * c[2];
    const float l = a * a * a, m = b * b * b, s = d * d * d;
    return {bc1::stored(4.0767417f * l - 3.3077116f * m + 0.23096993f * s), bc1::stored(-1.268438f * l + 2.6097574f * m - 0.3413194f * s),
            bc1::stored(-0.0041960863f * l - 0.70341861f * m + 1.7076147f * s)};
}

// The regions the player gave another colour: every texel under them moves by the difference, so folds and stitches stay.
// false: no region was changed.
inline bool recolour(bc1::Picture& im, const Fitted& f)
{
    std::array<V3, 8> by{};
    std::array<bool, 8> changed{};
    bool any = false;
    for (size_t r = 0; r < f.colours.size() && r < 8; ++r)
        if (f.colours[r] != f.auto_colours[r])
            by[r] = sub(colour::seen(f.colours[r]), colour::seen(f.auto_colours[r])), changed[r] = any = true;
    if (!any)
        return false;
    std::vector<uint8_t> at(im.size(), 0);
    auto corners = [&](size_t t, std::array<V2, 3>& p) {
        for (size_t i = 0; i < 3; ++i)
            p[i] = {f.uv[f.idx[t * 3 + i]][0] * float(SIDE), f.uv[f.idx[t * 3 + i]][1] * float(SIDE)};
        return true;
    };
    bool all = true;
    for (const float beside : {0.f, 3.f})
        for (const size_t t : in_time(f.triangles(), beside, corners, all)) {
            std::array<V2, 3> p;
            corners(t, p);
            const uint8_t mine = uint8_t(f.region[f.idx[t * 3]] + 1);
            texels(p, beside, [&](size_t i, bool, const V3&) {
                if (!at[i])
                    at[i] = mine;
            });
        }
    for (size_t i = 0; i < im.size(); ++i)
        if (at[i] && at[i] <= 8 && changed[at[i] - 1u])
            im[i] = from_seen(add(colour::seen(im[i]), by[at[i] - 1u]));
    if (all)  // (else some of what is seen was left out and keeps its colour)
        fill(im, at);
    return true;
}

}  // namespace mgs::atlas
