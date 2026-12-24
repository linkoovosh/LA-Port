// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: a garment that is already finished (plan line "finished 1"). It was fitted to the body in
// another program, so its shape and normals stay as they are. Nothing is moved, turned, scaled or pushed; the
// distance to the body is only measured. Bones with the game's names keep their weights, all other points take the
// body's own weights like any other garment.
#pragma once
#include "gs_fit.hpp"

namespace mgs::finished {

// Where the main joints of the two bodies rest in the clothing space, in metres (the wearer's left side, the right
// one mirrors x). The same numbers as REST in tools/characters/tools/finished.py; tests/garment_finished.py compares them.
struct Rest {
    const char* stem;
    float fr1[3], mr1[3];
};
constexpr Rest REST[] = {
    {"pelvis", {0.f, 0.f, -.032f}, {0.f, .012f, .056f}},
    {"spine0", {0.f, 0.f, -.020f}, {0.f, .024f, .059f}},
    {"spine5", {0.f, .044f, .321f}, {0.f, .074f, .421f}},
    {"neck1", {0.f, .008f, .461f}, {0.f, .012f, .564f}},
    {"head", {0.f, -.016f, .555f}, {0.f, -.015f, .649f}},
    {"upperarm", {.157f, .015f, .376f}, {.186f, .038f, .451f}},
    {"forearm", {.361f, -.013f, .198f}, {.410f, .007f, .255f}},
    {"hand", {.516f, -.161f, .046f}, {.563f, -.139f, .106f}},
    {"thigh", {.096f, -.001f, -.097f}, {.093f, -.008f, -.038f}},
    {"calf", {.121f, .009f, -.510f}, {.128f, .006f, -.482f}},
    {"foot", {.149f, .064f, -.920f}, {.159f, .063f, -.902f}},
};
constexpr float SOLES = -1.006f;  // the floor in the clothing space

// "Armature|SKEL_L_Hand" -> "skel_l_hand"
inline std::string game_name(const std::string& full)
{
    const auto at = full.find_last_of(":|");
    return lower(trim(at == std::string::npos ? full : full.substr(at + 1)));
}
// the rest place of a main joint, by its SKEL_ or BM_ name
inline std::optional<V3> rest(const std::string& full, int sex)
{
    std::string n = game_name(full);
    if (n.rfind("skel_", 0) == 0)
        n = n.substr(5);
    else if (n.rfind("bm_", 0) == 0)
        n = n.substr(3);
    else
        return std::nullopt;
    float side = 0;
    if (n.rfind("l_", 0) == 0 || n.rfind("r_", 0) == 0)
        side = n[0] == 'l' ? 1.f : -1.f, n = n.substr(2);
    for (const auto& r : REST)
        if (n == r.stem && (r.fr1[0] != 0) == (side != 0)) {
            const float* p = sex == 1 ? r.mr1 : r.fr1;
            return V3{side == 0 ? 0.f : side * p[0], p[1], p[2]};
        }
    return std::nullopt;
}

struct Place {
    float lift = 0;   // 0: the game's origin, SOLES: the file stands on its soles
    int joints = 0;   // main joints the file names
};
// Is it on the body? By the game's bone names, else by its size and its distance to the body.
inline Place place(const Work& w, const src::Source& s, const body::Body& b, const body::Grid& grid, Kind kind)
{
    const char* rule = "a finished garment must be in metres, Y up, facing +Z, on the game's body in its rest pose";
    Place out;
    // main joints: distance to both bodies, on the game's origin and standing on the soles
    float off[2][2] = {};
    for (const auto& bone : s.bones) {
        const auto one = rest(bone.name, 1), two = rest(bone.name, 2);
        if (!one || !two)
            continue;
        ++out.joints;
        for (int lift = 0; lift < 2; ++lift) {
            V3 at = fit::to_clothing(bone.at);
            at[2] += lift ? SOLES : 0.f;
            off[lift][0] += len(sub(at, *one)), off[lift][1] += len(sub(at, *two));
        }
    }
    if (out.joints) {
        const int mine = b.sex == 1 ? 0 : 1, lift = off[1][mine] < off[0][mine] ? 1 : 0;
        const float n = float(out.joints), own = off[lift][mine] / n, other = std::min(off[0][1 - mine], off[1][1 - mine]) / n;
        if (own > 0.03f && other < 0.03f)
            fail(std::string("this garment was finished on ") + lead_name(b.sex == 1 ? 2 : 1) + "'s body, not on " + lead_name(b.sex) + "'s");
        if (own > 0.05f)
            fail(rule);
        out.lift = lift ? SOLES : 0.f;
    } else {
        // no game bones: the origin that puts it nearer to where this kind of garment sits
        const float middle = box_of(w.pos.begin(), w.pos.end()).centre()[2], want = fit::target(kind, b).box.centre()[2];
        out.lift = std::fabs(middle + SOLES - want) < std::fabs(middle - want) ? SOLES : 0.f;
    }
    Box box;
    for (V3 p : w.pos)
        p[2] += out.lift, box.add(p);
    const V3 size = box.size();
    if (box.lo[0] < -1.3f || box.hi[0] > 1.3f || box.lo[1] < -1.3f || box.hi[1] > 1.3f || box.lo[2] < -1.4f || box.hi[2] > 1.4f || std::max({size[0], size[1], size[2]}) < 0.04f)
        fail(rule);
    // half of it must be near the body (a wide skirt or a cape may stand off)
    std::vector<float> away;
    for (size_t v = 0; v < w.pos.size(); v += 1 + w.pos.size() / 4000) {
        V3 p = w.pos[v];
        p[2] += out.lift;
        const auto h = grid.closest(p, 0.25f);
        away.push_back(h.tri < 0 ? 0.25f : std::fabs(h.sd));
    }
    std::nth_element(away.begin(), away.begin() + ptrdiff_t(away.size() / 2), away.end());
    if (away[away.size() / 2] >= 0.2f)
        fail("a finished garment must already sit on the body: more than half of this one is over 20 cm away");
    return out;
}

// The file's own weights, by the game's bone names. A bone the body does not list gives its share to its twin (SKEL_ and
// BM_) or to the nearest bone above it. Points without a known bone are listed in "open".
inline fit::Skin own_skin(const Work& w, const src::Source& s, const body::Body& b, std::vector<uint32_t>& open)
{
    std::vector<uint32_t> known(s.bones.size(), 0);
    auto has = [&](const std::string& n) { const uint32_t h = joaat(n); return std::binary_search(b.known.begin(), b.known.end(), h) ? h : 0u; };
    auto lookup = [&](const std::string& full) -> uint32_t {
        const std::string n = game_name(full);
        if (const uint32_t h = has(n))
            return h;
        if (n.rfind("skel_", 0) == 0)
            return has("bm_" + n.substr(5));
        return n.rfind("bm_", 0) == 0 ? has("skel_" + n.substr(3)) : 0u;
    };
    for (size_t i = 0; i < s.bones.size(); ++i)
        for (int at = int(i), guard = 0; at >= 0 && guard < 5000 && !known[i]; at = s.bones[size_t(at)].parent, ++guard)
            known[i] = lookup(s.bones[size_t(at)].name);
    fit::Skin skin;
    skin.joint.resize(w.pos.size()), skin.weight.resize(w.pos.size());
    for (size_t v = 0; v < w.pos.size(); ++v) {
        std::map<uint32_t, float> sum;
        float all = 0, found = 0;
        for (int k = 0; w.skinned && k < 8; ++k) {
            const float x = w.sw[v][size_t(k)];
            if (!(x > 0))
                continue;
            all += x;
            const size_t bone = w.sj[v][size_t(k)];
            if (bone < known.size() && known[bone])
                sum[known[bone]] += x, found += x;
        }
        if (!(all > 0) || found < 0.5f * all) {
            open.push_back(uint32_t(v));
            continue;
        }
        std::vector<std::pair<uint32_t, float>> best(sum.begin(), sum.end());
        std::sort(best.begin(), best.end(), [](auto& x, auto& y) { return x.second != y.second ? x.second > y.second : x.first < y.first; });
        if (const size_t most = b.muscles ? body::INFLUENCES : 4; best.size() > most)
            best.resize(most);
        float total = 0;
        for (const auto& x : best)
            total += x.second;
        for (size_t k = 0; k < best.size(); ++k)
            skin.joint[v][k] = best[k].first, skin.weight[v][k] = best[k].second / total;
    }
    return skin;
}

// the distance to the body, measured only
inline fit::Clearance clearance(const Work& w, const body::Grid& grid)
{
    fit::Clearance c;
    std::vector<char> seen(w.nweld, 0);
    for (size_t v = 0; v < w.pos.size(); ++v) {
        if (seen[w.weld[v]]++)
            continue;
        const auto h = grid.closest(w.pos[v], 0.1f);
        if (h.tri >= 0)
            c.min_gap = std::min(c.min_gap, h.sd), c.inside_after += h.sd < 0;
    }
    return c;
}

}  // namespace mgs::finished
