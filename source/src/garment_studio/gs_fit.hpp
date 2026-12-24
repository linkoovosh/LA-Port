// SPDX-License-Identifier: GPL-3.0-only
// Contains code adapted from Vice City Studio (DVS-code, https://github.com/DVS-code/Vice-City-Studio, commit
// a4d5a7ef85ecdc10bc4aae551194da0930841b69, backend/src/garment.rs), GPL-3.0. See NOTICE-vicecitystudio.md.
// Modmee Garment Studio: fitting a garment to the lead's body.
//  1. Pose: bones of the source are told by their names and every vertex goes with them to where the body has that
//     joint (ported from Vice City Studio's garment.rs joint/ways/make, DVS-code, GPL-3.0). Garments without usable
//     bones are laid over the region of their kind by their boxes, in the file's units or resized, hung on the
//     shoulders and sized by their sleeves. Sleeves and trouser legs are then laid onto the body's own arms and legs,
//     whether they hang down, stick out or are bent (gs_limbs.hpp); a sleeve that is one piece with the trunk beside
//     it is cut free and lined (gs_cut.hpp).
//  2. The player's own adjustments: size, width, depth, length, position and turn, about the garment's middle.
//  3. Clearance: points inside or too near the body are pushed out along its surface normal, the push spread over the
//     garment's surface so it keeps its shape. Then the other way round: cloth that skin shows through is lifted over
//     it (gs_cover.hpp). Hats and glasses move as one piece.
//  4. Weights: each point follows the joints of the nearest body points of the same limb (a sleeve never follows the
//     hip beside it, a cuff no single finger), smoothed over the garment; hats and glasses follow the head only.
#pragma once
#include "gs_colour.hpp"
#include "gs_cover.hpp"
#include "gs_cut.hpp"
#include "gs_limbs.hpp"
#include <bit>

namespace mgs::fit {
using namespace mgs::body;

// ---------------------------------------------------------------- bones by their names
// MikuMikuDance names its bones in Japanese, with the side in front or, out of Blender, behind (the longer names first).
inline std::optional<int> joint_mmd(const std::string& name)
{
    auto has = [&](const char* w) { return name.find(w) != std::string::npos; };
    for (const char* w : {"捩" /* twist */, "ＩＫ", "指" /* finger */})
        if (has(w))
            return std::nullopt;
    static const std::pair<const char*, int> words[] = {
        {"手首", Hand}, {"足首", Foot}, {"足先", Toe}, {"つま先", Toe}, {"下半身", Hips}, {"上半身", Spine}, {"首", Neck}, {"頭", Head},
        {"肩", Clavicle}, {"腕", Arm}, {"ひじ", Forearm}, {"肘", Forearm}, {"ひざ", Calf}, {"膝", Calf}, {"足", Thigh}};
    for (const auto& [w, j] : words)
        if (has(w))
            return j;
    return std::nullopt;
}
// more: also the names that 0.42.0 did not know
inline std::optional<Key> joint(const std::string& full, bool more = true)
{
    std::string name = full;
    const auto cut = name.find_last_of(":|");
    if (cut != std::string::npos)
        name = name.substr(cut + 1);
    std::vector<std::string> ws(1);
    bool low = false;
    for (size_t i = 0; i < name.size(); ++i) {
        const char c = name[i];
        const bool alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        const bool upper = c >= 'A' && c <= 'Z';
        // (LThigh, RUpperArm: the side is a word of its own there too)
        const bool next = more && upper && !ws.back().empty() && i + 1 < name.size() && name[i + 1] >= 'a' && name[i + 1] <= 'z';
        if (!alpha || (upper && low) || next)
            ws.emplace_back();
        if (alpha)
            ws.back() += char(upper ? c - 'A' + 'a' : c);
        low = c >= 'a' && c <= 'z';
    }
    int side = 0;
    static const char* const skip[] = {"skel", "bip", "bone", "def", "mixamorig", "cc", "base", "j", "c", "org", "jnt", "joint"};
    std::vector<std::string> kept;
    bool end_word = false;
    for (const auto& w : ws) {
        if (w == "l" || w == "left" || (more && (w == "lf" || w == "lt"))) {
            side = 1;
            continue;
        }
        if (w == "r" || w == "right" || (more && (w == "rt" || w == "rgt"))) {
            side = 2;
            continue;
        }
        if (w.empty() || std::find_if(std::begin(skip), std::end(skip), [&](const char* s) { return w == s; }) != std::end(skip))
            continue;
        end_word |= w == "ik" || w == "end" || w == "nub";
        kept.push_back(w);
    }
    std::string all;
    for (const auto& w : kept)
        all += w;
    if (side == 0) {
        if (all.rfind("left", 0) == 0)
            side = 1;
        else if (all.rfind("right", 0) == 0)
            side = 2;
    }
    auto has = [&](std::initializer_list<const char*> list) {
        for (const char* w : list)
            if (all.find(w) != std::string::npos)
                return true;
        return false;
    };
    std::optional<int> also;
    if (more && !end_word) {
        if (name.find("左") != std::string::npos)
            side = 1;
        else if (name.find("右") != std::string::npos)
            side = 2;
        also = has({"necktwist"}) ? Neck : joint_mmd(name);  // (Character Creator has no other neck)
    }
    if (end_word || (!also && has({"twist", "corrective", "helper", "cloth", "dress", "skirt", "pole", "target", "prop", "roll", "thumb", "index", "middle", "ring",
                         "pinky", "little", "finger", "eye", "jaw", "breast", "hair", "acromion", "scapula"})))
        return std::nullopt;
    int found;
    if (also)
        found = *also;
    else if (more && has({"shldr"}))
        found = Arm;
    else if (has({"forearm", "lowerarm", "lowarm", "elbow"}) || (more && has({"armlow"})))
        found = Forearm;
    else if (has({"shoulder", "clavicle", "collar"}) || (more && has({"clav"})))
        found = Clavicle;
    else if (has({"arm"}) && !has({"armature"}))
        found = Arm;
    else if (has({"hand", "wrist"}) || (more && has({"fist"})))
        found = Hand;
    else if (has({"thigh", "upleg", "upperleg"}) || (side > 0 && has({"hip"})) || (more && has({"legup"})))
        found = Thigh;
    else if (has({"calf", "shin", "knee", "leg"}))
        found = Calf;
    else if (has({"foot", "ankle"}))
        found = Foot;
    else if (has({"toe", "ball"}))
        found = Toe;
    else if (has({"pelvis", "hips", "hip"}))
        found = Hips;
    else if (has({"spine", "chest", "torso", "abdomen", "waist"}))
        found = Spine;
    else if (has({"neck"}))
        found = Neck;
    else if (has({"head"}))
        found = Head;
    else
        return std::nullopt;
    const bool paired = found == Clavicle || found == Arm || found == Forearm || found == Hand || found == Thigh || found == Calf || found == Foot || found == Toe;
    if (paired != (side > 0))
        return std::nullopt;
    return Key{found, side};
}
// All bones of one skeleton: some names only tell their joint beside the others.
inline std::vector<std::optional<Key>> joints_of(const std::vector<std::string>& names, bool as_0420 = false)
{
    std::vector<std::optional<Key>> r;
    std::vector<std::string> low;
    for (const auto& n : names) {
        r.push_back(joint(n, !as_0420));
        low.push_back(n);
        for (char& c : low.back())
            if (c >= 'A' && c <= 'Z')
                c = char(c - 'A' + 'a');
    }
    if (as_0420)
        return r;
    auto any = [&](int j, int s) { return std::find(r.begin(), r.end(), std::optional<Key>(Key{j, s})) != r.end(); };
    auto says = [&](size_t i, const char* w) { return low[i].find(w) != std::string::npos; };
    for (int s : {1, 2}) {
        // collar bone + shoulder + elbow, as in Maya and SMPL: the shoulder is the upper arm there
        if (!any(Arm, s)) {
            bool beside = any(Forearm, s);
            for (size_t i = 0; i < r.size(); ++i)
                beside |= r[i] == Key{Clavicle, s} && !says(i, "shoulder");
            for (size_t i = 0; beside && i < r.size(); ++i)
                if (r[i] == Key{Clavicle, s} && says(i, "shoulder"))
                    r[i] = Key{Arm, s};
        }
        // leg + knee, as in VRChat's names: the leg is the thigh there
        if (!any(Thigh, s)) {
            auto lower = [&](size_t i) { return says(i, "knee") || says(i, "calf") || says(i, "shin") || says(i, "lower") || says(i, "lowleg"); };
            bool two = false;
            for (size_t i = 0; i < r.size(); ++i)
                two |= r[i] == Key{Calf, s} && lower(i);
            for (size_t i = 0; two && i < r.size(); ++i)
                if (r[i] == Key{Calf, s} && !lower(i))
                    r[i] = Key{Thigh, s};
        }
    }
    // Blender's Rigify numbers one chain from the hips to the head: spine, spine.001 ... spine.006
    if (!any(Neck, 0) && !any(Head, 0)) {
        std::vector<int> at(r.size(), -1);  // 0 for the first, without a number
        bool rigify = false;
        for (size_t i = 0; i < r.size(); ++i) {
            const size_t w = low[i].rfind("spine");
            if (r[i] != Key{Spine, 0} || w == std::string::npos)
                continue;
            const std::string rest = low[i].substr(w + 5);
            at[i] = rest.empty() ? 0 : -1;
            const size_t d = rest.find_first_of("0123456789");
            if (d <= 1 && rest.size() >= d + 3 && rest[d] == '0' && rest[d + 1] == '0' && rest[d + 2] >= '1' && rest[d + 2] <= '6')
                at[i] = rest[d + 2] - '0';
            rigify |= at[i] == 6 || (at[i] >= 4 && says(i, "def"));
        }
        for (size_t i = 0; rigify && i < r.size(); ++i)
            if (at[i] == 6)
                r[i] = Key{Head, 0};
            else if (at[i] >= 4)
                r[i] = Key{Neck, 0};
            else if (at[i] == 0 && !any(Hips, 0))
                r[i] = Key{Hips, 0};
    }
    return r;
}

// ---------------------------------------------------------------- how each bone's part goes onto the body
struct Way {
    bool trunk = false;
    // limb
    V3 from{0, 0, 0}, to{0, 0, 0}, along{0, 0, 1};
    float lng = 1, wide = 1;
    M3 turn = straight();
    // trunk: the middle line from the hips over the shoulders to the neck, here and there; own width and depth
    std::vector<std::pair<V3, V3>> knots;
    float deep = 1;
    V3 place(const V3& v) const
    {
        if (!trunk) {
            const V3 d = sub(v, from);
            const float a = dot(d, along);
            const V3 side = sub(d, mul(along, a));
            const V3 t = turned(turn, add(mul(side, wide), mul(along, a * lng)));
            return add(to, t);
        }
        // (heights go on as they were above the neck and below the hips; the line itself bends no farther there)
        size_t k = 1;
        while (k + 1 < knots.size() && (v[2] - knots[k].first[2]) * (knots.back().first[2] - knots.front().first[2]) > 0)
            ++k;
        const auto &a = knots[k - 1], &b = knots[k];
        const float t = (v[2] - a.first[2]) / (b.first[2] - a.first[2]), tc = std::clamp(t, k == 1 ? -0.3f : 0.f, k + 1 == knots.size() ? 1.2f : 1.f);
        auto on = [&](const V3& x, const V3& y, size_t i) { return x[i] + (y[i] - x[i]) * tc; };
        return {on(a.second, b.second, 0) + (v[0] - on(a.first, b.first, 0)) * wide, on(a.second, b.second, 1) + (v[1] - on(a.first, b.first, 1)) * deep,
                a.second[2] + (b.second[2] - a.second[2]) * t};
    }
    V3 direct(const V3& n) const { return trunk ? n : turned(turn, n); }
};
using Ways = std::map<Key, Way>;

inline std::optional<std::pair<V3, V3>> trunk_of(const Joints& j)
{
    auto get = [&](int a, int s) -> std::optional<V3> {
        auto it = j.find({a, s});
        if (it == j.end())
            return std::nullopt;
        return it->second;
    };
    auto pair = [&](int a) -> std::optional<V3> {
        auto l = get(a, 1), r = get(a, 2);
        if (!l || !r)
            return std::nullopt;
        return mid(*l, *r);
    };
    auto start = pair(Thigh);
    if (!start)
        start = get(Hips, 0);
    auto end = get(Neck, 0);
    if (!end)
        end = pair(Arm);
    if (!end)
        end = get(Head, 0);
    if (!start || !end)
        return std::nullopt;
    return std::make_pair(*start, *end);
}

// shoulders: the trunk goes with the shoulders between hips and neck (0.42.0: with hips and neck only)
inline std::optional<Ways> ways(const Joints& from, const Joints& to, bool shoulders = true)
{
    const auto a = trunk_of(from), b = trunk_of(to);
    if (!a || !b)
        return std::nullopt;
    const float la = a->second[2] - a->first[2], lb = b->second[2] - b->first[2];
    if (std::fabs(la) < 1e-6f)
        return std::nullopt;
    auto get = [](const Joints& j, int x, int s, V3& out) {
        auto it = j.find({x, s});
        if (it == j.end())
            return false;
        out = it->second;
        return true;
    };
    double s0 = std::fabs(la), s1 = lb;
    for (auto [p, q] : {std::pair{Arm, Forearm}, std::pair{Forearm, Hand}, std::pair{Thigh, Calf}, std::pair{Calf, Foot}})
        for (int s : {1, 2}) {
            V3 fp, fq, tp, tq;
            if (get(from, p, s, fp) && get(from, q, s, fq) && get(to, p, s, tp) && get(to, q, s, tq))
                s0 += len(sub(fq, fp)), s1 += len(sub(tq, tp));
        }
    const float whole = float(s1 / s0);
    float wide = whole;
    {
        V3 fl, fr, tl, tr;
        if (get(from, Arm, 1, fl) && get(from, Arm, 2, fr) && get(to, Arm, 1, tl) && get(to, Arm, 2, tr) && len(sub(fl, fr)) > 1e-6f)
            wide = std::clamp(len(sub(tl, tr)) / len(sub(fl, fr)), whole * 0.85f, whole * 1.15f);
    }
    auto still = [&](const V3& at, const V3& there) {
        Way w;
        w.from = at, w.to = there, w.along = {0, 0, 1}, w.lng = whole, w.wide = whole;
        return w;
    };
    Ways out;
    Way middle;
    middle.trunk = true, middle.wide = wide, middle.deep = whole;
    middle.knots.push_back({a->first, b->first});
    {
        // The shoulders lie at another height between hips and neck in every skeleton, and it is them the garment hangs on.
        V3 fl, fr, tl, tr;
        if (shoulders && get(from, Arm, 1, fl) && get(from, Arm, 2, fr) && get(to, Arm, 1, tl) && get(to, Arm, 2, tr)) {
            const V3 f = mid(fl, fr), t = mid(tl, tr);
            const float x = (f[2] - a->first[2]) / la, y = (t[2] - b->first[2]) / lb;
            if (x > 0.5f && x < 0.97f && y > 0.5f && y < 0.97f)
                middle.knots.push_back({f, t});
        }
    }
    middle.knots.push_back({a->second, b->second});
    out[{Hips, 0}] = middle, out[{Spine, 0}] = middle;
    for (int j : {Neck, Head}) {
        V3 x, y;
        if (get(from, j, 0, x) && get(to, j, 0, y))
            out[{j, 0}] = still(x, y);
    }
    for (int s : {1, 2}) {
        V3 x, y;
        if (get(from, Arm, s, x) && get(to, Arm, s, y))
            out[{Clavicle, s}] = still(x, y);
        struct Seg {
            int p, q;
            bool last;
        };
        for (const Seg g : {Seg{Arm, Forearm, false}, Seg{Forearm, Hand, true}, Seg{Thigh, Calf, false}, Seg{Calf, Foot, false}, Seg{Foot, Toe, true}}) {
            V3 xp, yp, xq, yq;
            if (!get(from, g.p, s, xp) || !get(to, g.p, s, yp) || !get(from, g.q, s, xq) || !get(to, g.q, s, yq))
                continue;
            const V3 d = sub(xq, xp), e = sub(yq, yp);
            if (len(d) < 1e-6f)
                continue;
            auto way = [&](const V3& f, const V3& t, float l) {
                Way w;
                w.from = f, w.to = t, w.along = unit(d), w.lng = l, w.wide = whole, w.turn = turn_to(d, e);
                return w;
            };
            out[{g.p, s}] = way(xp, yp, len(e) / len(d));
            if (g.last)
                out[{g.q, s}] = way(xq, yq, whole);
        }
        V3 fx, fy;
        if (!out.count({Foot, s}) && get(from, Foot, s, fx) && get(to, Foot, s, fy))
            out[{Foot, s}] = still(fx, fy);
    }
    return out;
}
inline const Way& way_for(const Ways& ways, Key j)
{
    for (int guard = 0; guard < 8; ++guard) {
        auto it = ways.find(j);
        if (it != ways.end())
            return it->second;
        switch (j.first) {
        case Hand: j = {Forearm, j.second}; break;
        case Forearm: j = {Arm, j.second}; break;
        case Arm: j = {Clavicle, j.second}; break;
        case Toe: j = {Foot, j.second}; break;
        case Foot: j = {Calf, j.second}; break;
        case Calf: j = {Thigh, j.second}; break;
        default: j = {Spine, 0};
        }
    }
    return ways.at({Spine, 0});
}
inline int limb_of_joint(Key j)
{
    switch (j.first) {
    case Arm: case Forearm: case Hand: return j.second;
    case Thigh: case Calf: case Foot: case Toe: return 2 + j.second;
    }
    return 0;
}

// ---------------------------------------------------------------- the plan's adjustments
struct Adjust {
    float size = 1, width = 1, depth = 1, length = 1;  // multipliers
    V3 offset{0, 0, 0};                                // metres: +x the wearer's left, -y forward, +z up
    float yaw = 0, pitch = 0, roll = 0;                // degrees
    bool identity() const
    {
        return size == 1 && width == 1 && depth == 1 && length == 1 && offset == V3{0, 0, 0} && yaw == 0 && pitch == 0 && roll == 0;
    }
};
inline void adjust(std::vector<V3>& pos, std::vector<V3>& nrm, const Adjust& a)
{
    if (a.identity() || pos.empty())
        return;
    const V3 c = box_of(pos.begin(), pos.end()).centre();
    const V3 s{a.size * a.width, a.size * a.depth, a.size * a.length};
    const M3 r = rot_euler(a.yaw, a.pitch, a.roll);
    for (size_t v = 0; v < pos.size(); ++v) {
        const V3 d = sub(pos[v], c);
        pos[v] = add(add(c, turned(r, V3{d[0] * s[0], d[1] * s[1], d[2] * s[2]})), a.offset);
        if (v < nrm.size())
            nrm[v] = unit(turned(r, V3{nrm[v][0] / std::max(1e-3f, s[0]), nrm[v][1] / std::max(1e-3f, s[1]), nrm[v][2] / std::max(1e-3f, s[2])}));
    }
}

// ---------------------------------------------------------------- automatic placement
struct Placement {
    bool posed = false;
    bool resized = false;  // its size was made up from the body's, for want of a unit
    std::vector<std::string> notes;
};
// glTF axes (y up, facing +z) -> the clothing mesh space (z up, facing -y)
inline V3 to_clothing(const V3& v) { return {v[0], -v[2], v[1]}; }

inline Placement pose(Work& w, const src::Source& s, const Body& body)
{
    Placement r;
    if (!w.skinned || s.bones.empty())
        return r;
    std::vector<std::string> names;
    for (const auto& b : s.bones)
        names.push_back(b.name);
    const auto own = joints_of(names, body.as_0420);
    Joints from;
    for (size_t b = 0; b < s.bones.size(); ++b) {
        if (own[b] && !from.count(*own[b]))
            from[*own[b]] = to_clothing(s.bones[b].at);
    }
    // A file with z up, out of Blender say, has its skeleton lying on its back: it stands up together with the cloth.
    if (const auto line = trunk_of(from); line && !body.as_0420) {
        const V3 d = sub(line->second, line->first);
        if (std::fabs(d[1]) > 2 * std::fabs(d[2])) {
            const float s = d[1] < 0 ? 1.f : -1.f;
            auto up = [&](const V3& v) { return V3{v[0], s * v[2], -s * v[1]}; };
            for (auto& [k, at] : from)
                at = up(at);
            for (auto& p : w.pos)
                p = up(p);
            for (auto& n : w.nrm)
                n = up(n);
            r.notes.push_back("set upright: it lies on its back in the file");
        }
    }
    const auto ways_ = body.as_0420 ? ways(from, body.joints, false) : ways(from, body.rest);
    if (!ways_) {
        r.notes.push_back("bones not recognised: fitted by size instead");
        return r;
    }
    std::vector<Key> known(s.bones.size(), Key{Spine, 0});
    for (size_t b = 0; b < s.bones.size(); ++b) {
        int i = int(b);
        for (size_t guard = 0; guard <= s.bones.size() && i >= 0; ++guard) {
            if (own[size_t(i)]) {
                known[b] = *own[size_t(i)];
                break;
            }
            i = s.bones[size_t(i)].parent;
        }
    }
    w.limb.assign(w.pos.size(), -1);
    for (size_t v = 0; v < w.pos.size(); ++v) {
        float sum = 0;
        for (int k = 0; k < 8; ++k)
            sum += w.sw[v][size_t(k)];
        if (sum <= 0) {
            const Way& m = way_for(*ways_, {Spine, 0});
            w.pos[v] = m.place(w.pos[v]);
            w.nrm[v] = m.direct(w.nrm[v]);
            continue;
        }
        V3 q{0, 0, 0}, d{0, 0, 0};
        float votes[5] = {0, 0, 0, 0, 0};
        for (int k = 0; k < 8; ++k) {
            const float wt = w.sw[v][size_t(k)];
            if (wt <= 0 || w.sj[v][size_t(k)] >= known.size())
                continue;
            const Key j = known[w.sj[v][size_t(k)]];
            const Way& m = way_for(*ways_, j);
            q = add(q, mul(m.place(w.pos[v]), wt / sum));
            d = add(d, mul(m.direct(w.nrm[v]), wt / sum));
            votes[limb_of_joint(j)] += wt;
        }
        w.pos[v] = q;
        w.nrm[v] = unit(d);
        w.limb[v] = int8_t(std::max_element(votes, votes + 5) - votes);
    }
    r.posed = true;
    r.notes.push_back("fitted by its bones (" + std::to_string(from.size()) + " joints recognised)");
    return r;
}

// the body's region for a kind: (box the garment should take, the side it hangs from)
struct Target {
    Box box;
    enum Anchor { Top, Bottom, Centre } anchor = Top;
    int axis = 2;  // the extent compared for units: 0 width, 1 depth, 2 height
};
inline Target target(Kind k, const Body& b)
{
    auto j = [&](int a, int s) { auto it = b.joints.find({a, s}); return it == b.joints.end() ? V3{0, 0, 0} : it->second; };
    Target t;
    const float neck = j(Neck, 0)[2], hip = j(Thigh, 1)[2], knee = j(Calf, 1)[2], ankle = j(Foot, 1)[2];
    const float head_top = b.top, head_w = 0.17f * (b.sex == 2 ? 0.93f : 1.f);
    switch (k) {
    case Kind::Top:
    case Kind::Vest:
        t.box.add({-b.chest_hw - 0.04f, -0.15f, hip - 0.02f});
        t.box.add({b.chest_hw + 0.04f, 0.15f, neck + 0.04f});
        break;
    case Kind::Full:
        t.box.add({-b.chest_hw - 0.06f, -0.16f, knee - 0.05f});
        t.box.add({b.chest_hw + 0.06f, 0.16f, neck + 0.04f});
        break;
    case Kind::Bottom:
        t.box.add({-b.hip_hw - 0.04f, -0.14f, ankle});
        t.box.add({b.hip_hw + 0.04f, 0.14f, hip + 0.12f});
        break;
    case Kind::Shoes:
        t.box.add({j(Foot, 2)[0] - 0.06f, -0.20f, b.floor});
        t.box.add({j(Foot, 1)[0] + 0.06f, 0.09f, ankle + 0.06f});
        t.anchor = Target::Bottom;
        t.axis = 1;
        break;
    case Kind::Hat:
        t.box.add({-head_w * 0.62f, -0.14f, head_top - 0.12f});
        t.box.add({head_w * 0.62f, 0.12f, head_top + 0.03f});
        t.anchor = Target::Bottom;
        t.axis = 0;
        break;
    case Kind::Glasses:
        t.box.add({-head_w * 0.55f, -0.13f, j(Head, 0)[2] + 0.045f});
        t.box.add({head_w * 0.55f, -0.06f, j(Head, 0)[2] + 0.095f});
        t.anchor = Target::Centre;
        t.axis = 0;
        break;
    case Kind::Bag:
        t.box.add({-0.17f, 0.10f, j(Spine, 0)[2] - 0.22f});
        t.box.add({0.17f, 0.32f, neck - 0.02f});
        t.anchor = Target::Centre;
        break;
    default: break;
    }
    return t;
}

// one shoe -> two: a copy of everything, mirrored at x = cx
inline void mirrored(Work& w, float cx)
{
    const size_t n = w.pos.size(), nt = w.idx.size();
    for (size_t v = 0; v < n; ++v) {
        V3 m = w.pos[v], nm = w.nrm[v];
        m[0] = 2 * cx - m[0], nm[0] = -nm[0];
        w.pos.push_back(m), w.nrm.push_back(nm);
        if (!w.uv.empty())
            w.uv.push_back(w.uv[v]);
        w.part.push_back(w.part[v]);
        if (w.skinned)
            w.sj.push_back(w.sj[v]), w.sw.push_back(w.sw[v]);
        if (!w.limb.empty())
            w.limb.push_back(w.limb[v]);
        if (!w.tint.empty())
            w.tint.push_back(w.tint[v]);
    }
    for (size_t i = 0; i + 2 < nt; i += 3)
        w.idx.insert(w.idx.end(), {uint32_t(w.idx[i] + n), uint32_t(w.idx[i + 2] + n), uint32_t(w.idx[i + 1] + n)});
    for (size_t i = 0; i < nt / 3; ++i)
        if (i < w.tri_colour.size())
            w.tri_colour.push_back(w.tri_colour[i]);
}
inline Placement by_box(Work& w, Kind kind, const Body& body)
{
    Placement r;
    if (w.pos.empty())
        return r;
    const Target t = target(kind, body);
    const Box g = box_of(w.pos.begin(), w.pos.end());
    const float have = g.size()[size_t(t.axis)], want = t.box.size()[size_t(t.axis)];
    if (!(have > 1e-9f))
        fail("the chosen meshes are flat or empty");
    const float same = want / have;
    float k = same;
    bool unit_found = false;
    for (float u : {1.f, 0.01f, 0.0254f, 0.1f, 0.001f})
        if (same / u >= 0.55f && same / u < 1.8f) {
            k = u, unit_found = true;
            break;
        }
    r.resized = !unit_found;
    r.notes.push_back(unit_found ? (k == 1.f ? "size kept (metres)" : k == 0.01f ? "size kept (centimetres)" : k == 0.0254f ? "size kept (inches)" : "size kept (file units)")
                                 : "resized to the body (" + fmt("%.0f", double(same * 100)) + "%)");
    const V3 a = g.centre(), b = t.box.centre();
    float from = g.hi[2], to = t.box.hi[2];
    if (t.anchor == Target::Bottom)
        from = g.lo[2], to = t.box.lo[2];
    else if (t.anchor == Target::Centre)
        from = a[2], to = b[2];
    for (auto& p : w.pos)
        p = {b[0] + (p[0] - a[0]) * k, b[1] + (p[1] - a[1]) * k, to + (p[2] - from) * k};
    // shoes: one shoe -> a mirrored pair; a pair -> spread to the feet (garment_fit=1: size::shoes)
    if (kind == Kind::Shoes && body.as_0420) {
        const Box s = box_of(w.pos.begin(), w.pos.end());
        std::vector<float> xs;
        for (const auto& p : w.pos)
            xs.push_back(p[0]);
        std::sort(xs.begin(), xs.end());
        float gap = 0;
        for (size_t i = 1; i < xs.size(); ++i)
            if (xs[i - 1] < s.centre()[0] && xs[i] > s.centre()[0])
                gap = std::max(gap, xs[i] - xs[i - 1]);
        const float lx = body.joints.at({Foot, 1})[0], rx = body.joints.at({Foot, 2})[0];
        if (gap < 0.02f && s.size()[0] < 0.7f * s.size()[1]) {
            const float cx = s.centre()[0];
            mirrored(w, cx);
            const size_t n = w.pos.size() / 2;
            for (size_t v = 0; v < n; ++v)
                w.pos[v][0] = lx + (w.pos[v][0] - cx), w.pos[v + n][0] = rx - (w.pos[v][0] - lx);
            r.notes.push_back("one shoe: mirrored into a pair");
        } else if (gap >= 0.02f) {
            const float cx = s.centre()[0];
            float lc = 0, rc = 0;
            int ln = 0, rn = 0;
            for (const auto& p : w.pos)
                (p[0] > cx ? (lc += p[0], ++ln) : (rc += p[0], ++rn));
            lc /= std::max(1, ln), rc /= std::max(1, rn);
            for (auto& p : w.pos)
                p[0] += p[0] > cx ? lx - lc : rx - rc;
        }
    }
    return r;
}

// A long sleeve held out (a T pose) lowered onto the body's arm angle: only where the sleeve itself was not found (see on_limbs).
inline std::string lower_sleeve(Work& w, const Body& body, int side)
{
    const float sx = side == 1 ? 1.f : -1.f;
    const V3 sh = body.joints.at({Arm, side}), el = body.joints.at({Forearm, side});
    const float target_down = std::atan2(sh[2] - el[2], std::fabs(el[0] - sh[0]));
    const float pivot_x = sx * (body.chest_hw + 0.02f);
    double cx = 0, cz = 0;
    int n = 0;
    for (const auto& p : w.pos)
        if (p[0] * sx > std::fabs(pivot_x) + 0.10f && p[2] > sh[2] - 0.25f)
            cx += p[0] * sx, cz += p[2], ++n;
    if (n < 8)
        return {};
    cx /= n, cz /= n;
    const float have_down = std::atan2(float(sh[2] - cz), float(cx - std::fabs(pivot_x)));
    const float turn = target_down - have_down;
    if (turn < 0.17f)  // within 10 degrees: leave it
        return {};
    const V3 pivot{pivot_x, 0, sh[2]};
    for (size_t v = 0; v < w.pos.size(); ++v) {
        const float out = (w.pos[v][0] * sx - std::fabs(pivot_x)) / 0.08f;
        if (out <= 0)
            continue;
        const float a = turn * std::clamp(out, 0.f, 1.f);
        const float dx = (w.pos[v][0] - pivot[0]) * sx, dz = w.pos[v][2] - pivot[2];
        const float c = std::cos(a), sn = std::sin(a);
        w.pos[v][0] = pivot[0] + sx * (dx * c + dz * sn);
        w.pos[v][2] = pivot[2] + (-dx * sn + dz * c);
        const float nx = w.nrm[v][0] * sx, nz = w.nrm[v][2];
        w.nrm[v][0] = sx * (nx * c + nz * sn);
        w.nrm[v][2] = -nx * sn + nz * c;
    }
    return std::string(side == 1 ? "left" : "right") + " sleeve lowered by " + fmt("%.0f", double(turn * 57.2958f)) + " degrees";
}

// limbs for weights when no bones told them: by the kind and where the point lies on the body
inline void limbs_by_place(Work& w, Kind kind, const Body& body)
{
    w.limb.assign(w.pos.size(), int8_t(-1));
    auto j = [&](int a, int s) { return body.joints.at({a, s}); };
    const float hip = j(Thigh, 1)[2];
    for (size_t v = 0; v < w.pos.size(); ++v) {
        const V3& p = w.pos[v];
        const int side = p[0] >= 0 ? 1 : 2;
        switch (kind) {
        case Kind::Top:
        case Kind::Vest:
            w.limb[v] = int8_t(std::fabs(p[0]) > std::max(body.chest_hw, body.shoulder_hw * 0.9f) + 0.03f && p[2] > hip ? side : 0);
            break;
        case Kind::Full: w.limb[v] = int8_t(p[2] > hip ? (std::fabs(p[0]) > body.chest_hw + 0.05f ? side : 0) : -1); break;
        case Kind::Bottom: w.limb[v] = int8_t(p[2] < hip - 0.06f ? 2 + side : 0); break;
        case Kind::Shoes: w.limb[v] = int8_t(2 + side); break;
        case Kind::Bag: w.limb[v] = 0; break;
        default: break;
        }
    }
}

// ---------------------------------------------------------------- clearance
struct Clearance {
    int pushed = 0, inside_after = 0;
    float max_push = 0, min_gap = 1e9f;
};
// `under` (by welded id): cloth that lies under other cloth and may stay in the body
// `worn`: a hat or glasses that sit on the head already. A hat gives way where it is too tight, like other cloth; glasses are left alone.
inline Clearance push_out(Work& w, const Grid& grid, Kind kind, const Job& job, const std::vector<char>& under = {}, bool worn = false, float clear = 0.0035f, float gap = 0.0055f)
{
    Clearance c;
    std::vector<V3> P(w.nweld, V3{0, 0, 0});
    std::vector<V3> N(w.nweld, V3{0, 0, 0});
    for (size_t v = 0; v < w.pos.size(); ++v)
        P[w.weld[v]] = w.pos[v], N[w.weld[v]] = add(N[w.weld[v]], w.nrm[v]);
    const std::vector<V3> start = P;
    if (rigid(kind) && !worn) {
        // one piece: move it up (a hat) or forward (glasses) until nothing is inside
        const V3 dir = kind == Kind::Hat ? V3{0, 0, 1} : V3{0, -1, 0};
        float most = 0;
        for (int round = 0; round < 8; ++round) {
            float need = 0;
            for (const auto& p : P) {
                const auto h = grid.closest(p, 0.08f);
                if (h.tri >= 0 && h.sd < clear)
                    need = std::max(need, (gap - h.sd) / std::max(0.25f, std::fabs(dot(h.n, dir))));
            }
            if (need <= 0)
                break;
            need = std::min(need, 0.05f);
            for (auto& p : P)
                p = add(p, mul(dir, need));
            most += need;
        }
        c.max_push = most;
    } else if (kind != Kind::Glasses) {
        std::vector<std::vector<uint32_t>> nb(w.nweld);
        for (const auto& e : welded_edges(w))
            nb[e.first].push_back(e.second), nb[e.second].push_back(e.first);
        for (int round = 0; round < 8; ++round) {
            job.check();
            std::vector<V3> d(w.nweld, V3{0, 0, 0});
            std::vector<char> fixed(w.nweld, 0);
            int bad = 0;
            for (uint32_t i = 0; i < w.nweld; ++i) {
                if (i < under.size() && under[i])
                    continue;
                const auto h = grid.closest(P[i], 0.15f);
                if (h.tri < 0 || h.sd >= clear)
                    continue;
                // a point deep inside (more than 12 cm) is a wrong placement, not a clearance problem
                if (h.sd < -0.12f)
                    continue;
                d[i] = mul(h.n, gap - h.sd);
                fixed[i] = 1;
                ++bad;
            }
            if (!bad)
                break;
            c.pushed = std::max(c.pushed, bad);
            // spread the push to the neighbours (Jacobi), keeping the pushed points' own moves
            for (int it = 0; it < 10; ++it) {
                std::vector<V3> nd = d;
                for (uint32_t i = 0; i < w.nweld; ++i) {
                    if (fixed[i] || nb[i].empty())
                        continue;
                    V3 s{0, 0, 0};
                    for (uint32_t q : nb[i])
                        s = add(s, d[q]);
                    nd[i] = mul(s, 0.92f / float(nb[i].size()));
                }
                d.swap(nd);
            }
            for (uint32_t i = 0; i < w.nweld; ++i)
                P[i] = add(P[i], d[i]);
        }
    }
    for (uint32_t i = 0; i < w.nweld; ++i) {
        c.max_push = std::max(c.max_push, len(sub(P[i], start[i])));
        const auto h = grid.closest(P[i], 0.1f);
        if (h.tri >= 0 && !(i < under.size() && under[i])) {
            c.min_gap = std::min(c.min_gap, h.sd);
            c.inside_after += h.sd < 0;
        }
    }
    for (size_t v = 0; v < w.pos.size(); ++v)
        w.pos[v] = P[w.weld[v]];
    return c;
}

// ---------------------------------------------------------------- weights
struct Skin {
    std::vector<std::array<uint32_t, INFLUENCES>> joint;  // per vertex, joint ids, the strongest first
    std::vector<std::array<float, INFLUENCES>> weight;    // sum 1
};
inline uint32_t head_joint(const Body& b)
{
    // the joint with the most weight on the back of the crown (autokit.skinning for hats and glasses)
    std::map<uint32_t, double> mass;
    for (size_t v = 0; v < b.pos.size(); ++v)
        if (b.region[v] == HeadRegion && b.pos[v][2] > b.top - 0.075f && b.pos[v][1] > 0)
            for (int k = 0; k < 4; ++k)
                mass[b.joint[v][size_t(k)]] += b.weight[v][size_t(k)];
    uint32_t best = joaat("BM_Head");
    double most = 0;
    for (const auto& [j, m] : mass)
        if (m > most && j)
            most = m, best = j;
    return best;
}
// most: so many joints a point may follow. (Finding the place of sleeves and legs needs the large joints only: 4.)
inline Skin weigh(const Work& w, const Body& body, const Grid& grid, Kind kind, const Job& job, size_t most = 4)
{
    const bool every = most > 4 && body.every_joint.size() == body.pos.size() && !body.as_0420;
    Skin s;
    s.joint.resize(w.pos.size());
    s.weight.resize(w.pos.size());
    if (rigid(kind)) {
        const uint32_t h = head_joint(body);
        for (size_t v = 0; v < w.pos.size(); ++v)
            s.joint[v] = {h}, s.weight[v] = {1.f};
        return s;
    }
    // per welded point: a sparse map joint -> weight
    std::vector<std::vector<std::pair<uint32_t, float>>> field(w.nweld);
    std::vector<V3> P(w.nweld), N(w.nweld, V3{0, 0, 0});
    std::vector<int> L(w.nweld, -1);
    for (size_t v = 0; v < w.pos.size(); ++v) {
        P[w.weld[v]] = w.pos[v];
        N[w.weld[v]] = add(N[w.weld[v]], w.nrm[v]);
        if (v < w.limb.size() && w.limb[v] >= 0)
            L[w.weld[v]] = w.limb[v];
    }
    // (no "near" or "far" names: Windows headers define them as macros)
    std::vector<std::pair<float, uint32_t>> found;
    std::vector<std::pair<float, uint32_t>> best;
    std::map<uint32_t, float> all, sum;
    // the weights of the body points next to this one, `part` of the whole
    auto follow = [&](uint32_t i, int hint, int only, float part) {
        const V3 n = unit(N[i]);
        grid.nearest(P[i], 16, 0.35f, found, only);
        if (found.empty())
            grid.nearest(P[i], 16, 1.5f, found, only);
        best.clear();
        for (const auto& [d2, bv] : found) {
            float cost = d2 + 0.0004f * (1.f - dot(n, body.nrm[bv]));
            const int bl = body.limb(bv);
            if (hint >= 0 && hint != bl)
                cost += (hint == 0 || bl == 0) ? 0.0025f : 0.25f;
            best.push_back({cost, bv});
        }
        std::sort(best.begin(), best.end());
        if (best.size() > 4)
            best.resize(4);
        sum.clear();
        for (const auto& [cost, bv] : best) {
            if (every) {
                for (size_t k = 0; k < INFLUENCES; ++k)
                    if (body.every_weight[bv][k] > 0)
                        sum[cloth_joint(body.every_joint[bv][k])] += body.every_weight[bv][k] / (cost + 1e-5f);
                continue;
            }
            for (int k = 0; k < 4; ++k)
                if (body.weight[bv][size_t(k)] > 0)
                    sum[body.as_0420 ? body.joint[bv][size_t(k)] : cloth_joint(body.joint[bv][size_t(k)])] += body.weight[bv][size_t(k)] / (cost + 1e-5f);
        }
        double total = 0;
        for (const auto& x : sum)
            total += x.second;
        for (const auto& [j, x] : sum)
            if (total > 0)
                all[j] += float(x / total) * part;
    };
    for (uint32_t i = 0; i < w.nweld; ++i) {
        if ((i & 1023) == 0)
            job.check();
        all.clear();
        if (limbs::is_web(L[i]) && every)  // round the armpit: with all its joints the skin itself goes over from the trunk to the arm
            follow(i, -1, -1, 1);
        else if (limbs::is_web(L[i])) {  // with a few of them: step by step
            const auto web = limbs::web_of(L[i]);
            follow(i, -1, web.other, 1 - web.part);
            follow(i, -1, web.limb, web.part);
        } else if (L[i] >= limbs::ONLY)
            follow(i, -1, L[i] - limbs::ONLY, 1);
        else
            follow(i, L[i], -1, 1);
        field[i].assign(all.begin(), all.end());
    }
    // smooth twice over the garment (a seam never gets a step), within one limb
    {
        std::vector<std::vector<uint32_t>> nb(w.nweld);
        auto open = [&](int l) { return l < 0 || limbs::is_web(l); };
        for (const auto& e : welded_edges(w))
            if (L[e.first] == L[e.second] || open(L[e.first]) || open(L[e.second]))
                nb[e.first].push_back(e.second), nb[e.second].push_back(e.first);
        for (int pass = 0; pass < 2; ++pass) {
            auto next = field;
            for (uint32_t i = 0; i < w.nweld; ++i) {
                if (nb[i].empty())
                    continue;
                std::map<uint32_t, float> m;
                for (const auto& [j, x] : field[i])
                    m[j] += 0.5f * x;
                for (uint32_t q : nb[i])
                    for (const auto& [j, x] : field[q])
                        m[j] += 0.5f * x / float(nb[i].size());
                next[i].assign(m.begin(), m.end());
            }
            field.swap(next);
        }
    }
    for (size_t v = 0; v < w.pos.size(); ++v) {
        auto f = field[w.weld[v]];
        std::sort(f.begin(), f.end(), [](auto& a, auto& b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
        if (f.size() > std::min(most, INFLUENCES))
            f.resize(std::min(most, INFLUENCES));
        float t = 0;
        for (const auto& x : f)
            t += x.second;
        for (size_t k = 0; k < f.size(); ++k)
            s.joint[v][k] = f[k].first, s.weight[v][k] = t > 0 ? f[k].second / t : 0;
        if (f.empty())
            s.joint[v] = {joaat("SKEL_Pelvis")}, s.weight[v] = {1.f};
    }
    return s;
}

// How far the garment has to move so that it hangs from the body's shoulders. Its box says little about that: a hood or a high collar
// reaches far above the shoulders, a wide neck ends below them. Compared are the two ridges, the highest skin and the highest cloth
// from front to back, between the neck and the end of the shoulder.
inline std::optional<V3> to_shoulders(const Work& w, const Body& body)
{
    const float arm = body.rest.at({Arm, 1})[0], high = body.rest.at({Arm, 1})[2], low = body.rest.at({Thigh, 1})[2];
    std::vector<V3> cloth(w.nweld);
    for (size_t v = 0; v < w.pos.size(); ++v)
        cloth[w.weld[v]] = w.pos[v];
    std::vector<Rays::Tri> of_cloth, of_body;
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3)
        of_cloth.push_back({w.weld[w.idx[t]], w.weld[w.idx[t + 1]], w.weld[w.idx[t + 2]]});
    for (const auto& t : body.tris)
        of_body.push_back({t[0], t[1], t[2]});
    Rays a, b;
    a.build(cloth, of_cloth, 0.03f), b.build(body.pos, of_body, 0.03f);
    auto ridge = [&](Rays& r, float x) {
        constexpr int N = 33;
        const float from = high + 0.6f, to = low;
        std::array<float, N> top;
        top.fill(-1e9f);
        for (int i = 0; i < N; ++i) {
            const float y = -0.14f + 0.01f * float(i);
            r.through(V3{x, y, from}, V3{x, y, to}, [&](float t, uint32_t) { top[size_t(i)] = std::max(top[size_t(i)], from + (to - from) * t); });
        }
        const int best = int(std::max_element(top.begin(), top.end()) - top.begin());
        // It goes over the shoulder only with more of it just in front and just behind. (The upper edge of a halter neck or of a
        // strapless top is the highest cloth too, but no shoulder.)
        bool front = false, back = false;
        for (int i = 2; i <= 5; ++i) {
            front |= best - i >= 0 && top[size_t(best - i)] > top[size_t(best)] - 0.06f;
            back |= best + i < N && top[size_t(best + i)] > top[size_t(best)] - 0.06f;
        }
        return V3{x, -0.14f + 0.01f * float(best), front && back ? top[size_t(best)] : -1e9f};
    };
    // (near the end of the shoulder there is no hood and no collar; straps lie nearer to the neck)
    for (const auto& [x0, x1] : {std::pair{0.68f, 0.96f}, std::pair{0.42f, 0.7f}}) {
        std::vector<float> dy, dz;
        for (int side : {1, -1})
            for (int i = 0; i < 6; ++i) {
                const float x = float(side) * arm * (x0 + (x1 - x0) * float(i) / 5);
                const V3 skin = ridge(b, x), on = ridge(a, x);
                if (on[2] > -1e8f && skin[2] > -1e8f && std::fabs(on[2] - skin[2]) < 0.3f)
                    dy.push_back(skin[1] - on[1]), dz.push_back(skin[2] + 0.007f - on[2]);
            }
        if (dz.size() < 8)
            continue;
        std::sort(dy.begin(), dy.end()), std::sort(dz.begin(), dz.end());
        if (dz[dz.size() - 2] - dz[1] > 0.06f)
            continue;  // (no shoulder line)
        return V3{0, std::clamp(dy[dy.size() / 2], -0.05f, 0.05f), dz[dz.size() * 7 / 10]};
    }
    return std::nullopt;
}

// ---------------------------------------------------------------- sleeves and trouser legs onto the arms and legs
// A file without bones has its sleeves as its author made them: hanging down, held out or bent. The body the game shows stands with
// its arms 40 degrees down. Moving the sleeve there by its shape alone tears it at the armpit, so the body goes to the garment
// first: its arms are laid into the sleeves (limbs::bend_into), the cloth takes the weights of the body in that pose, and then both
// go back to the rest pose together (linear blend skinning, undone). A sleeve that is one piece with the trunk beside it is cut
// free before (limbs::cut_free).
inline void on_limbs(Work& w, Kind kind, const Body& body, const Job& job, Placement& pl)
{
    limbs_by_place(w, kind, body);
    const bool arms = kind == Kind::Top || kind == Kind::Vest || kind == Kind::Full, legs = kind == Kind::Bottom || kind == Kind::Full;
    if (!arms && !legs)
        return;
    weld(w);
    float moved = 0;
    // (the ridge of a life jacket is a thick cushion, not its shoulders: a vest that ends far below the hips stays where its box puts it)
    const Box whole_piece = box_of(w.pos.begin(), w.pos.end());
    const bool stays = kind == Kind::Vest && whole_piece.lo[2] < body.rest.at({Thigh, 1})[2] - 0.15f;
    auto seat = [&] {
        const auto d = arms && !stays ? to_shoulders(w, body) : std::nullopt;
        if (d)
            for (auto& p : w.pos)
                p = add(p, *d);
        moved += d ? (*d)[2] : 0.f;
        return d ? *d : V3{0, 0, 0};
    };
    seat();
    auto net = limbs::net_of(w);
    std::array<limbs::Tube, 5> tube;
    for (const bool leg : {false, true}) {
        if (leg ? !legs : !arms || kind == Kind::Vest)  // (what hangs down from a vest is a flap or a strap)
            continue;
        const float waist = body.rest.at({Thigh, 1})[2] + 0.06f;
        auto find = [&](const limbs::Net& in) {
            std::vector<uint32_t> core;  // the cloth it is measured from: the middle of the trunk, the waist
            for (uint32_t i = 0; i < in.at.size(); ++i)
                if (in.area[i] > 0 && (leg ? in.at[i][2] > waist : std::fabs(in.at[i][0]) < 0.03f))
                    core.push_back(i);
            const auto away = limbs::along_cloth(in, core);
            for (int side : {1, 2}) {
                job.check();
                tube[size_t(side + (leg ? 2 : 0))] = limbs::find_tube(in, away, body, side, leg);
            }
        };
        find(net);
        if (leg && !(tube[3].found && tube[4].found)) {
            const float shin = (body.rest.at({Calf, 1})[2] + body.rest.at({Foot, 1})[2]) / 2;
            if (const auto high = limbs::without_feet(net, shin)) {
                find(*high);
                if (tube[3].found && tube[4].found)
                    limbs::with_feet(net, *high, tube[3], tube[4]);
            }
        }
        if (leg && tube[3].found != tube[4].found)  // (one leg alone is a fold of a dress or the edge of short trousers)
            tube[3] = tube[4] = {};
    }
    limbs::Bends bends;
    auto lay = [&] {
        for (int l = 1; l <= 4; ++l)
            if (tube[size_t(l)].found)
                bends[size_t(l)] = limbs::bend_into(tube[size_t(l)], body, (l - 1) % 2 + 1, l > 2);
    };
    // Its size was a guess by its height, but a hood or a short cut says nothing about the size: the length of the sleeves does. (A
    // sleeve is a long one when it is nearly as long as the garment from the shoulder to the hem.)
    float grown = 1;
    for (int round = 0; round < 5 && pl.resized && tube[1].found && tube[2].found; ++round) {
        float cuff[3] = {0, 0, 0}, arm = 0;
        for (int side : {1, 2}) {
            const V3 a = body.rest.at({Arm, side}), e = body.rest.at({Forearm, side}), h = body.rest.at({Hand, side});
            cuff[side] = tube[size_t(side)].end - limbs::along(tube[size_t(side)].line, a), arm += (len(sub(e, a)) + len(sub(h, e)) + 0.005f) / 2;
        }
        float hem = 1e9f;
        for (const auto& p : w.pos)
            if (std::fabs(p[0]) < 0.12f)
                hem = std::min(hem, p[2]);
        const float whole = body.rest.at({Arm, 1})[2] + 0.03f - hem, sleeve = (cuff[1] + cuff[2]) / 2;
        if (!(sleeve > 0.1f) || std::fabs(cuff[1] - cuff[2]) > sleeve * 0.12f || !(sleeve > arm * 0.78f || sleeve > whole * 0.75f))
            break;
        const float k = std::clamp(arm / sleeve, 0.75f, 1.35f);
        if (std::fabs(k - 1) < 0.02f || grown * k > 1.8f || grown * k < 0.55f)
            break;
        const Box g = box_of(w.pos.begin(), w.pos.end());
        const V3 about{g.centre()[0], g.centre()[1], g.hi[2]};
        auto grow = [&](V3& p) { p = add(about, mul(sub(p, about), k)); };
        for (auto& p : w.pos)
            grow(p);
        const V3 d = seat();
        for (auto& p : net.at)
            grow(p), p = add(p, d);
        for (auto& a : net.area)
            a *= k * k;
        for (auto& l : net.link)
            l.second *= k;
        for (auto& t : tube) {
            for (auto& p : t.line)
                grow(p), p = add(p, d);
            t.radius *= k, t.pit *= k, t.end *= k;
        }
        grown *= k;
    }
    lay();
    if (grown != 1)
        pl.notes.push_back("sized by its sleeves (" + fmt("%+.0f", double(grown * 100 - 100)) + "%)");
    if (std::fabs(moved) > 0.015f)
        pl.notes.push_back("hung on the shoulders (" + fmt("%.0f", double(std::fabs(moved) * 100)) + (moved > 0 ? " cm up)" : " cm down)"));
    bool any = false, move = false;
    for (int l = 1; l <= 4; ++l)
        any |= tube[size_t(l)].found, move |= bends[size_t(l)].on && (bends[size_t(l)].turn > 2 || std::fabs(bends[size_t(l)].longer - 1) > 0.01f);
    Body there;
    Grid grid;
    std::array<limbs::Cut, 3> cut;
    if (any && move) {
        there = limbs::posed(body, bends), grid.build(there);
        for (int side : {1, 2})
            if (tube[size_t(side)].found) {
                job.check();
                cut[size_t(side)] = limbs::cut_free(w, net, tube[size_t(side)], grid, limbs::bones_of(body, bends[size_t(side)], side), side);
                for (auto& t : tube)
                    if (!t.in.empty())
                        t.in.resize(net.at.size(), 0);
            }
    }
    for (int l = 1; l <= 4; ++l)
        if (tube[size_t(l)].found)
            limbs::mark(w, net, tube[size_t(l)], l);
    if (arms)
        for (int side : {1, 2})
            if (!tube[size_t(side)].found) {
                const std::string said = lower_sleeve(w, body, side);
                if (!said.empty())
                    pl.notes.push_back(said);
            }
    if (!any || !move)
        return;
    const Skin skin = weigh(w, there, grid, kind, job);
    std::array<std::vector<float>, 3> gone;
    for (int side : {1, 2}) {
        const auto& bend = bends[size_t(side)];
        if (!tube[size_t(side)].found || !bend.on || bend.turn < 5)
            continue;
        std::vector<float> share(net.at.size(), 0.f);
        for (size_t v = 0; v < w.pos.size(); ++v) {
            float x = 0;
            for (size_t k = 0; k < 4; ++k)
                if (limb_part(skin.joint[v][k]).limb == side)
                    x += skin.weight[v][k];
            share[w.weld[v]] = x;
        }
        const V3 root = body.rest.at({Arm, side}), arm = sub(bend.upper.at(body.rest.at({Forearm, side})), root), trunk{side == 1 ? -1.f : 1.f, 0, -1.f};
        gone[size_t(side)] = limbs::gone_over(net, tube[size_t(side)], share, root, trunk, arm, bend.turn / 57.29578f);
    }
    for (size_t v = 0; v < w.pos.size(); ++v) {
        M3 m, back;
        V3 t;
        limbs::blend(bends, skin.joint[v], skin.weight[v], m, t, [&](int limb) { return limb && limb < 3 && !gone[size_t(limb)].empty() ? gone[size_t(limb)][w.weld[v]] : -1.f; });
        if (!limbs::inverse(m, back))
            continue;
        w.pos[v] = turned(back, sub(w.pos[v], t));
        w.nrm[v] = unit(turned(limbs::flipped(m), w.nrm[v]));
    }
    if (cut[1].on || cut[2].on) {
        Grid rest;
        rest.build(body);
        std::string low;
        size_t made = 0;
        for (int side : {1, 2})
            if (cut[size_t(side)].on) {
                limbs::pull_in(w, cut[size_t(side)].sleeve_edge, cut[size_t(side)].below, rest, side);
                limbs::pull_in(w, cut[size_t(side)].trunk_edge, cut[size_t(side)].below, rest, 0);
            }
        cover::over_skin(w, body, kind, job);  // (only cloth that lies on the skin shows what is still open)
        for (int side : {1, 2})
            if (cut[size_t(side)].on) {
                made += limbs::line_open(w, body, cut[size_t(side)], side, bends[size_t(side)].longer).triangles;
                low += (low.empty() ? "" : " and ") + fmt("%.0f", double(cut[size_t(side)].pit * 100));
            }
        pl.notes.push_back("sleeves cut free from the trunk (joined " + low + " cm below the shoulder), " + std::to_string(made) + " triangles of lining made");
    }
    for (const bool leg : {false, true}) {
        std::string turn;
        float longer = 0;
        int n = 0;
        for (int side : {1, 2}) {
            const auto& b = bends[size_t(side + (leg ? 2 : 0))];
            if (!b.on)
                continue;
            turn += (n ? " and " : "") + fmt("%.0f", double(b.turn));
            longer += b.longer, ++n;
        }
        if (!n)
            continue;
        const int percent = int(std::lround((longer / float(n) - 1) * 100));
        pl.notes.push_back((leg ? "trouser legs laid on the legs: turned by " : "sleeves laid on the arms: turned by ") + turn + " degrees" +
                           (percent ? ", " + std::to_string(std::abs(percent)) + "% " + (percent > 0 ? "longer" : "shorter") : ""));
    }
}

// ---------------------------------------------------------------- lighter, when too many triangles
// Merge points within a grid cell (same region, same welded side), drop the triangles that collapse.
inline void lighten(Work& w, Skin& skin, size_t most, const Job& job, size_t influences = 4)
{
    if (w.triangles() <= most)
        return;
    const Box b = box_of(w.pos.begin(), w.pos.end());
    if (!(b.most() > 1e-6f) || !std::isfinite(b.most()))
        fail("the garment is flat or empty");
    float lo = b.most() / 2000.f, hi = b.most() / 10.f;
    std::vector<uint32_t> best_map;
    size_t best_count = 0;
    for (int iter = 0; iter < 18; ++iter) {
        job.check();
        const float cell = (lo + hi) / 2;
        std::unordered_map<uint64_t, uint32_t> key;
        std::vector<uint32_t> map(w.pos.size());
        for (size_t v = 0; v < w.pos.size(); ++v) {
            uint64_t k = uint64_t(w.region.empty() ? 0 : w.region[v]) + 1469598103934665603ull;
            for (int a = 0; a < 3; ++a)
                k = (k ^ uint64_t(int64_t(std::floor((w.pos[v][size_t(a)] - b.lo[size_t(a)]) / cell)))) * 1099511628211ull;
            auto it = key.find(k);
            if (it == key.end())
                it = key.emplace(k, uint32_t(key.size())).first;
            map[v] = it->second;
        }
        size_t count = 0;
        for (size_t t = 0; t + 2 < w.idx.size(); t += 3) {
            const uint32_t a = map[w.idx[t]], c = map[w.idx[t + 1]], d = map[w.idx[t + 2]];
            count += a != c && c != d && a != d;
        }
        if (count <= most) {
            best_map = map, best_count = count, hi = cell;
        } else
            lo = cell;
    }
    if (best_map.empty() || !best_count)
        fail("the garment cannot be made light enough: choose fewer meshes");
    const uint32_t n = 1 + *std::max_element(best_map.begin(), best_map.end());
    Work o;
    o.any_uv = w.any_uv, o.skinned = false;
    o.pos.assign(n, V3{0, 0, 0});
    o.nrm.assign(n, V3{0, 0, 0});
    o.uv.assign(n, V2{0, 0});
    o.part.assign(n, 0);
    o.limb.assign(n, -1);
    o.region.assign(n, 0);
    std::vector<int> count(n, 0);
    std::vector<std::map<uint32_t, float>> wmap(n);
    for (size_t v = 0; v < w.pos.size(); ++v) {
        const uint32_t m = best_map[v];
        o.pos[m] = add(o.pos[m], w.pos[v]);
        o.nrm[m] = add(o.nrm[m], w.nrm[v]);
        if (!count[m]) {
            o.uv[m] = w.uv.empty() ? V2{0, 0} : w.uv[v];
            o.part[m] = w.part[v];
            o.limb[m] = v < w.limb.size() ? w.limb[v] : int8_t(-1);
            o.region[m] = w.region.empty() ? 0 : w.region[v];
        }
        ++count[m];
        for (size_t k = 0; k < INFLUENCES; ++k)
            if (skin.weight[v][k] > 0)
                wmap[m][skin.joint[v][k]] += skin.weight[v][k];
    }
    Skin s2;
    s2.joint.resize(n), s2.weight.resize(n);
    for (uint32_t m = 0; m < n; ++m) {
        if (count[m])
            o.pos[m] = mul(o.pos[m], 1.f / float(count[m]));
        o.nrm[m] = unit(o.nrm[m]);
        std::vector<std::pair<uint32_t, float>> f(wmap[m].begin(), wmap[m].end());
        std::sort(f.begin(), f.end(), [](auto& a, auto& b) { return a.second > b.second; });
        if (f.size() > std::min(influences, INFLUENCES))
            f.resize(std::min(influences, INFLUENCES));
        float t = 0;
        for (const auto& x : f)
            t += x.second;
        for (size_t k = 0; k < f.size(); ++k)
            s2.joint[m][k] = f[k].first, s2.weight[m][k] = t > 0 ? f[k].second / t : 0;
    }
    std::set<std::array<uint32_t, 3>> seen;
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3) {
        const uint32_t a = best_map[w.idx[t]], c = best_map[w.idx[t + 1]], d = best_map[w.idx[t + 2]];
        if (a == c || c == d || a == d)
            continue;
        std::array<uint32_t, 3> key{a, c, d};
        std::rotate(key.begin(), std::min_element(key.begin(), key.end()), key.end());
        if (!seen.insert(key).second)
            continue;
        o.idx.insert(o.idx.end(), {a, c, d});
        o.tri_colour.push_back(t / 3 < w.tri_colour.size() ? w.tri_colour[t / 3] : std::array<uint8_t, 3>{160, 160, 160});
    }
    // drop the points no triangle uses
    std::vector<uint32_t> keep(n, UINT32_MAX);
    Work c;
    c.any_uv = o.any_uv, c.weld_0420 = w.weld_0420;
    Skin s3;
    for (auto& i : o.idx) {
        if (keep[i] == UINT32_MAX) {
            keep[i] = uint32_t(c.pos.size());
            c.pos.push_back(o.pos[i]), c.nrm.push_back(o.nrm[i]), c.uv.push_back(o.uv[i]), c.part.push_back(o.part[i]);
            c.limb.push_back(o.limb[i]), c.region.push_back(o.region[i]);
            s3.joint.push_back(s2.joint[i]), s3.weight.push_back(s2.weight[i]);
        }
        c.idx.push_back(keep[i]);
    }
    c.tri_colour = std::move(o.tri_colour);
    w = std::move(c);
    skin = std::move(s3);
    weld(w);
}

// Points that are the same in every way become one (a file may give every triangle three points of its own). layout: they
// also have to lie at the same place of the picture.
inline void same_points(Work& w, Skin& skin, bool layout)
{
    const size_t n = w.pos.size();
    auto same = [&](uint32_t a, uint32_t b) {
        auto one = [&](const auto& list) { return list.empty() || list[a] == list[b]; };
        return w.pos[a] == w.pos[b] && one(w.nrm) && (!layout || one(w.uv)) && one(w.part) && one(w.limb) && one(w.region) && one(w.weld) && one(skin.joint) && one(skin.weight);
    };
    std::unordered_map<uint64_t, std::vector<uint32_t>> at;
    std::vector<uint32_t> to(n), from;
    for (uint32_t v = 0; v < n; ++v) {
        uint64_t k = 1469598103934665603ull;
        for (int a = 0; a < 3; ++a)
            k = (k ^ std::bit_cast<uint32_t>(w.pos[v][size_t(a)] + 0.f)) * 1099511628211ull;
        if (layout && !w.uv.empty())
            for (int a = 0; a < 2; ++a)
                k = (k ^ std::bit_cast<uint32_t>(w.uv[v][size_t(a)] + 0.f)) * 1099511628211ull;
        auto& here = at[k];
        const auto hit = std::find_if(here.begin(), here.end(), [&](uint32_t o) { return same(from[o], v); });
        if (hit == here.end())
            here.push_back(uint32_t(from.size())), to[v] = uint32_t(from.size()), from.push_back(v);
        else
            to[v] = *hit;
    }
    if (from.size() == n)
        return;
    auto thin = [&](auto& list) {
        if (list.empty())
            return;
        for (size_t i = 0; i < from.size(); ++i)
            list[i] = list[from[i]];  // (from[i] >= i)
        list.resize(from.size());
    };
    thin(w.pos), thin(w.nrm), thin(w.uv), thin(w.part), thin(w.tint), thin(w.sj), thin(w.sw), thin(w.limb), thin(w.region), thin(w.weld), thin(skin.joint), thin(skin.weight);
    for (auto& i : w.idx)
        i = to[i];
}

}  // namespace mgs::fit
