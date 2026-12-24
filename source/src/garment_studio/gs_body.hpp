// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: the body a garment is fitted to, in the clothing mesh space (Z up, the body looks to -y,
// +x is the wearer's left, z = 0 about the waistband).
//  - From the game's own decoded body pieces (upper body "hand", lower body "feet", head) when the player has the
//    reference files: real surface, real skin weights by the game's joint hashes.
//  - Else a built-in mannequin of the lead's proportions (GUESS: approximate measurements, no game data), skinned to
//    joint names the character importer already proves are in the body palettes. Used for the preview and the fit;
//    F5 says when the mannequin is in use.
#pragma once
#include "gs_drawable.hpp"

namespace mgs::body {

enum Joint { Hips, Spine, Neck, Head, Clavicle, Arm, Forearm, Hand, Thigh, Calf, Foot, Toe };
using Key = std::pair<int, int>;  // (joint, side: 0 middle, 1 left (+x), 2 right (-x))
using Joints = std::map<Key, V3>;
enum Region : uint8_t { Torso = 0, Arms = 1, Legs = 2, HeadRegion = 3 };

// limbs for weights (Vice City Studio garment.rs limb()): 0 trunk, 1/2 arms L/R, 3/4 legs L/R
inline int limb_of(int region, float x)
{
    if (region == Arms)
        return x >= 0 ? 1 : 2;
    if (region == Legs)
        return x >= 0 ? 3 : 4;
    return 0;
}

// ---------------------------------------------------------------- which limb a joint turns with
struct LimbPart {
    int8_t limb = 0;     // 0 trunk, 1/2 arms L/R, 3/4 legs L/R
    bool lower = false;  // forearm and hand, calf and foot
};
// The skin follows many small joints (muscles, creases, rolls) that hang on the main ones. A * is the side. What is not listed
// moves with the trunk; so do the shoulder caps (deltoids), which hang on the collar bones.
inline LimbPart limb_part(uint32_t joint)
{
    static const std::unordered_map<uint32_t, LimbPart> all = [] {
        static const struct {
            int limb;
            bool lower;
            const char* names;
        } list[] = {
            {1, false, "SKEL_*_UpperArm BM_*_UpperArm BM_*_UpperArmLo BM_*_Bicep BM_*_BicepDefinition BM_*_Tricep BM_*_DeltoidDefinition MH_*_Bicep "
                       "MH_*_BicepBulge MH_*_TricepLower MH_*_ElbowCrease MH_*_ElbowUpper MH_*_ForearmUpper RB_*_Shoulder01 RB_*_Shoulder02 RB_*_Shoulder03 "
                       "OH_*_Arm_Twist"},
            {1, true, "SKEL_*_Forearm BM_*_Forearm BM_*_Brachioradialis MH_*_ElbowLower MH_*_OuterElbow MH_*_InnerElbow RB_*_Wrist01 RB_*_Wrist02 RB_*_Wrist03 "
                      "MH_*_WristVolumeTop MH_*_WristVolumeLow MH_*_WristVolumeIn MH_*_WristVolumeOut MH_*_WristVolumeSide SKEL_*_Hand SKEL_*_Finger00 "
                      "SKEL_*_Finger01 SKEL_*_Finger02 SKEL_*_Finger10 SKEL_*_Finger11 SKEL_*_Finger12 SKEL_*_Finger13 SKEL_*_Finger20 SKEL_*_Finger21 "
                      "SKEL_*_Finger22 SKEL_*_Finger23 SKEL_*_Finger30 SKEL_*_Finger31 SKEL_*_Finger32 SKEL_*_Finger33 SKEL_*_Finger40 SKEL_*_Finger41 "
                      "SKEL_*_Finger42 SKEL_*_Finger43 MH_*_Finger00 MH_*_Finger01 MH_*_Finger01Bulge MH_*_Finger01Top MH_*_Finger11 MH_*_Finger10Bulge "
                      "MH_*_Finger10Stretch MH_*_Finger10Top MH_*_Finger21 MH_*_Finger20Top MH_*_Finger20Bulge MH_*_Finger31 MH_*_Finger30Bulge "
                      "MH_*_Finger30Top MH_*_Finger41 MH_*_Finger40Top MH_*_Finger40Bulge MH_*_HandSide"},
            {3, false, "SKEL_*_Thigh BM_*_Thigh BM_*_ThighInner MH_*_Thigh RB_*_Thigh01 RB_*_Thigh02 RB_*_Thigh03 RB_*_Hip RB_*_ThighRoll BM_*_Quadriceps "
                       "BM_*_Hamstrings MH_*_KneeRear"},
            {3, true, "SKEL_*_Calf BM_*_Calf BM_*_AnkleCounter MH_*_Knee MH_*_KneeCrease MH_*_Calf MH_*_SockHeight SKEL_*_Foot BM_*_Foot BM_*_Metatarsals "
                      "BM_*_Sole MH_*_HeelFoot BM_*_ToeCrease BM_*_Toe SKEL_*_Toe0 SKEL_*_Toe10 SKEL_*_Toe20"},
        };
        std::unordered_map<uint32_t, LimbPart> m;
        for (const auto& l : list)
            for (const std::string& name : words(l.names))
                for (int side = 0; side < 2; ++side) {
                    std::string n = name;
                    n[n.find('*')] = side ? 'R' : 'L';
                    m[joaat(n)] = {int8_t(l.limb + side), l.lower};
                }
        return m;
    }();
    const auto it = all.find(joint);
    return it == all.end() ? LimbPart{} : it->second;
}
// The joint cloth follows where the skin follows this one: a cuff goes with the hand, not with single fingers, a hood with the head,
// not with an ear or the jaw. (It also leaves room in the garment's joint table, which holds far fewer joints than a body has.)
inline uint32_t cloth_joint(uint32_t joint)
{
    static const std::unordered_map<uint32_t, uint32_t> all = [] {
        std::unordered_map<uint32_t, uint32_t> m;
        for (const std::string side : {"L", "R"}) {
            const uint32_t hand = joaat("SKEL_" + side + "_Hand");
            for (int finger = 0; finger < 5; ++finger)
                for (int bone = 0; bone < 4; ++bone) {
                    const std::string n = "_" + side + "_Finger" + std::to_string(finger) + std::to_string(bone);
                    for (const char* kind : {"", "Top", "Bulge", "Stretch"})
                        m[joaat("MH" + n + kind)] = hand;
                    m[joaat("SKEL" + n)] = hand;
                }
            m[joaat("MH_" + side + "_HandSide")] = hand;
            for (const char* part : {"Canal", "Top", "Inner", "Side", "Lobe"})
                m[joaat("EarRig_" + side + "_" + part)] = joaat("BM_Head");
            m[joaat("EarJaw_" + side)] = joaat("BM_Head");
            m[joaat("BM_" + side + "_Cheek")] = joaat("BM_Head");
        }
        m[joaat("BM_Chin")] = joaat("BM_Head");
        return m;
    }();
    const auto it = all.find(joint);
    return it == all.end() ? joint : it->second;
}

constexpr size_t INFLUENCES = 8;  // so many joints one point of the game's skin follows at most, and one of a garment

struct Body {
    int sex = 1;  // 1 male body (mr1, Jason), 2 female body (fr1, Lucia)
    bool real = false;
    bool as_0420 = false;  // garments are fitted to it the way 0.42.0 did (modmee.ini garment_fit=0)
    // Garments follow every joint the skin under them follows. The game shapes the two leads by the sizes of small muscle joints (Jason
    // about 145 of them, on his arms, shoulders, back and calves), which the body files do not show. Cloth that knows only some of
    // them stays behind, and arms and shoulders come through. false: the 4 strongest and at most 72 joints a garment, as 0.42.1
    // (modmee.ini garment_muscles=0; always so with garment_fit=0).
    bool muscles = false;
    std::string source = "mannequin";
    std::vector<V3> pos, nrm;
    std::vector<std::array<uint32_t, 3>> tris;
    std::vector<uint8_t> region;
    std::vector<std::array<uint32_t, 4>> joint;  // joint hash ids (joaat of the bone name)
    std::vector<std::array<float, 4>> weight;    // sum 1
    std::vector<std::array<uint32_t, INFLUENCES>> every_joint;  // the same with all of them (empty: the 4 above are all)
    std::vector<std::array<float, INFLUENCES>> every_weight;
    Joints joints;                               // measures: where the body narrows and bends, told by its surface
    Joints rest;                                 // where its limbs really turn: the joints of the game's skeleton at rest
    std::vector<std::array<float, 5>> share;     // per point: how much of its weight is trunk, arm L, arm R, leg L, leg R
    std::vector<uint32_t> palette;  // every joint id the body uses, sorted
    std::vector<uint32_t> known;    // every joint id its tables list, sorted (also the ones no point of it uses)
    Box box;
    float floor = 0, top = 0, neck = 0, shoulder_hw = 0, chest_hw = 0, hip_hw = 0;
    int limb(size_t v) const { return limb_of(region[v], pos[v][0]); }
    // may cloth that belongs to this limb only (0: to no arm) follow this point?
    bool of_limb(size_t v, int l) const { return l == 0 ? share[v][1] + share[v][2] < 0.35f : share[v][size_t(l)] > 0.25f; }
};

// ---------------------------------------------------------------- closest point on a triangle (Ericson 5.1.5)
inline V3 closest_on_tri(const V3& p, const V3& a, const V3& b, const V3& c, float bary[3])
{
    const V3 ab = sub(b, a), ac = sub(c, a), ap = sub(p, a);
    const float d1 = dot(ab, ap), d2 = dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) {
        bary[0] = 1, bary[1] = bary[2] = 0;
        return a;
    }
    const V3 bp = sub(p, b);
    const float d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) {
        bary[1] = 1, bary[0] = bary[2] = 0;
        return b;
    }
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) {
        const float v = d1 / (d1 - d3);
        bary[0] = 1 - v, bary[1] = v, bary[2] = 0;
        return add(a, mul(ab, v));
    }
    const V3 cp = sub(p, c);
    const float d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) {
        bary[2] = 1, bary[0] = bary[1] = 0;
        return c;
    }
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) {
        const float w = d2 / (d2 - d6);
        bary[0] = 1 - w, bary[2] = w, bary[1] = 0;
        return add(a, mul(ac, w));
    }
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
        const float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        bary[1] = 1 - w, bary[2] = w, bary[0] = 0;
        return add(b, mul(sub(c, b), w));
    }
    const float den = 1.f / (va + vb + vc);
    const float v = vb * den, w = vc * den;
    bary[0] = 1 - v - w, bary[1] = v, bary[2] = w;
    return add(a, add(mul(ab, v), mul(ac, w)));
}

// ---------------------------------------------------------------- a uniform grid of the body
class Grid {
public:
    struct Hit {
        V3 q{0, 0, 0}, n{0, 0, 1};
        float sd = 1e9f;  // signed distance, + outside
        int tri = -1;
        float bary[3] = {};
    };
    void build(const Body& b, float cell = 0.03f)
    {
        body_ = &b;
        cell_ = cell;
        lo_ = b.box.lo;
        for (int k = 0; k < 3; ++k) {
            lo_[size_t(k)] -= cell;
            dim_[k] = std::max(1, int(std::ceil((b.box.hi[size_t(k)] - b.box.lo[size_t(k)] + 2 * cell) / cell)));
        }
        const size_t cells = size_t(dim_[0]) * dim_[1] * dim_[2];
        if (cells > 8'000'000)
            fail("internal: body grid too large");
        tri_cells_.assign(cells, {});
        vert_cells_.assign(cells, {});
        for (size_t t = 0; t < b.tris.size(); ++t) {
            Box bb;
            for (int k = 0; k < 3; ++k)
                bb.add(b.pos[b.tris[t][size_t(k)]]);
            int a[3], z[3];
            for (int k = 0; k < 3; ++k)
                a[k] = coord(bb.lo[size_t(k)], k), z[k] = coord(bb.hi[size_t(k)], k);
            for (int x = a[0]; x <= z[0]; ++x)
                for (int y = a[1]; y <= z[1]; ++y)
                    for (int w = a[2]; w <= z[2]; ++w)
                        tri_cells_[index(x, y, w)].push_back(uint32_t(t));
        }
        for (size_t v = 0; v < b.pos.size(); ++v)
            vert_cells_[index(coord(b.pos[v][0], 0), coord(b.pos[v][1], 1), coord(b.pos[v][2], 2))].push_back(uint32_t(v));
        sides();
    }
    // the nearest point of the surface within reach (sd = 1e9 when none); `only` one limb's, see Body::of_limb
    Hit closest(const V3& p, float reach = 0.3f, int only = -1) const
    {
        Hit h;
        float best = reach * reach;
        const int c[3] = {coord(p[0], 0), coord(p[1], 1), coord(p[2], 2)};
        const int rings = std::max(1, int(std::ceil(reach / cell_)));
        std::vector<uint32_t> seen;
        for (int r = 0; r <= rings; ++r) {
            if (h.tri >= 0 && float(r - 1) * cell_ > std::sqrt(best))
                break;
            ring(c, r, [&](size_t cell) {
                for (uint32_t t : tri_cells_[cell]) {
                    const auto& T = body_->tris[t];
                    if (only >= 0 && !(body_->of_limb(T[0], only) && body_->of_limb(T[1], only) && body_->of_limb(T[2], only)))
                        continue;
                    float bary[3];
                    const V3 q = closest_on_tri(p, body_->pos[T[0]], body_->pos[T[1]], body_->pos[T[2]], bary);
                    const float d = dist2(p, q);
                    if (d < best) {
                        best = d, h.q = q, h.tri = int(t);
                        h.bary[0] = bary[0], h.bary[1] = bary[1], h.bary[2] = bary[2];
                    }
                }
            });
        }
        if (h.tri < 0)
            return h;
        const auto& T = body_->tris[size_t(h.tri)];
        h.n = unit(add(add(mul(body_->nrm[T[0]], h.bary[0]), mul(body_->nrm[T[1]], h.bary[1])), mul(body_->nrm[T[2]], h.bary[2])));
        const float d = std::sqrt(best);
        h.sd = dot(sub(p, h.q), body_->as_0420 ? h.n : side(size_t(h.tri), h.bary)) >= 0 ? d : -d;
        return h;
    }
    // up to k nearest body vertices within reach: (squared distance, vertex)
    void nearest(const V3& p, size_t k, float reach, std::vector<std::pair<float, uint32_t>>& out, int only = -1) const
    {
        out.clear();
        const int c[3] = {coord(p[0], 0), coord(p[1], 1), coord(p[2], 2)};
        const int rings = std::max(1, int(std::ceil(reach / cell_)));
        for (int r = 0; r <= rings; ++r) {
            if (out.size() >= k && float(r - 1) * cell_ > std::sqrt(out.back().first))
                break;
            ring(c, r, [&](size_t cell) {
                for (uint32_t v : vert_cells_[cell]) {
                    if (only >= 0 && !body_->of_limb(v, only))
                        continue;
                    const float d = dist2(p, body_->pos[v]);
                    if (out.size() < k || d < out.back().first) {
                        out.insert(std::upper_bound(out.begin(), out.end(), std::make_pair(d, v)), {d, v});
                        if (out.size() > k)
                            out.pop_back();
                    }
                }
            });
        }
    }

private:
    // the cells in ring r round cell c, always in the same order. Only the ones of the grid: a garment that is far too big for the
    // body took minutes when the empty ones outside were tried as well.
    template <class F> void ring(const int (&c)[3], int r, F&& each) const
    {
        const int from[3] = {std::max(c[0] - r, 0), std::max(c[1] - r, 0), std::max(c[2] - r, 0)};
        const int to[3] = {std::min(c[0] + r, dim_[0] - 1), std::min(c[1] + r, dim_[1] - 1), std::min(c[2] + r, dim_[2] - 1)};
        for (int x = from[0]; x <= to[0]; ++x)
            for (int y = from[1]; y <= to[1]; ++y) {
                if (std::abs(x - c[0]) == r || std::abs(y - c[1]) == r) {
                    for (int z = from[2]; z <= to[2]; ++z)
                        each(index(x, y, z));
                    continue;
                }
                if (c[2] - r >= 0 && c[2] - r < dim_[2])
                    each(index(x, y, c[2] - r));
                if (c[2] + r >= 0 && c[2] + r < dim_[2])
                    each(index(x, y, c[2] + r));
            }
    }
    const Body* body_ = nullptr;
    float cell_ = 0.03f;
    V3 lo_{0, 0, 0};
    int dim_[3] = {1, 1, 1};
    std::vector<std::vector<uint32_t>> tri_cells_, vert_cells_;
    // Which side of the surface a point is on: next to an edge or a corner the normal of one triangle gives the wrong answer (behind
    // the rim of an ear cloth counted as deep inside the head). With the normals of all triangles that meet there, at a corner by
    // their angles, it is always right: Baerentzen and Aanaes, "Signed distance computation using the angle weighted pseudonormal", 2005.
    std::vector<V3> face_, corner_;
    std::vector<uint32_t> same_;  // one number for the points at one place
    std::unordered_map<uint64_t, V3> edge_;
    static uint64_t pair_of(uint32_t a, uint32_t b) { return uint64_t(std::min(a, b)) << 32 | std::max(a, b); }
    void sides()
    {
        const Body& b = *body_;
        same_.assign(b.pos.size(), 0), corner_.clear(), edge_.clear();
        face_.assign(b.tris.size(), V3{0, 0, 0});
        std::map<std::array<float, 3>, uint32_t> at;
        for (size_t v = 0; v < b.pos.size(); ++v)
            same_[v] = at.try_emplace({b.pos[v][0] + 0.f, b.pos[v][1] + 0.f, b.pos[v][2] + 0.f}, uint32_t(at.size())).first->second;
        corner_.assign(at.size(), V3{0, 0, 0});
        double turn = 0;  // (do the triangles turn the way the normals point?)
        for (size_t t = 0; t < b.tris.size(); ++t) {
            const auto& T = b.tris[t];
            const V3 n = cross(sub(b.pos[T[1]], b.pos[T[0]]), sub(b.pos[T[2]], b.pos[T[0]]));
            if (len(n) > 1e-12f)
                face_[t] = unit(n);
            for (uint32_t v : T)
                turn += double(dot(n, b.nrm[v]));
        }
        for (size_t t = 0; t < b.tris.size(); ++t) {
            const auto& T = b.tris[t];
            if (turn < 0)
                face_[t] = mul(face_[t], -1);
            for (size_t k = 0; k < 3; ++k) {
                const uint32_t v = T[k], x = T[(k + 1) % 3], y = T[(k + 2) % 3];
                const V3 p = sub(b.pos[x], b.pos[v]), q = sub(b.pos[y], b.pos[v]);
                const float l = len(p) * len(q);
                if (l > 1e-12f)
                    corner_[same_[v]] = add(corner_[same_[v]], mul(face_[t], std::acos(std::clamp(dot(p, q) / l, -1.f, 1.f))));
                V3& e = edge_.try_emplace(pair_of(same_[v], same_[x]), V3{0, 0, 0}).first->second;
                e = add(e, face_[t]);
            }
        }
    }
    const V3& side(size_t t, const float (&bary)[3]) const
    {
        const auto& T = body_->tris[t];
        size_t on[3], n = 0;
        for (size_t k = 0; k < 3; ++k)
            if (bary[k] > 1e-4f)
                on[n++] = k;
        if (n == 2)
            return edge_.at(pair_of(same_[T[on[0]]], same_[T[on[1]]]));
        return n == 1 ? corner_[same_[T[on[0]]]] : face_[t];
    }
    int coord(float v, int k) const
    {
        const float c = (v - lo_[size_t(k)]) / cell_;
        return std::isfinite(c) ? int(std::clamp(std::floor(c), 0.f, float(dim_[k] - 1))) : 0;
    }
    size_t index(int x, int y, int z) const { return (size_t(z) * size_t(dim_[1]) + size_t(y)) * size_t(dim_[0]) + size_t(x); }
};

// Where the limbs of the two leads turn in the rest pose, in metres (left side; the right one mirrors x): the joints of the game's
// skeleton. The skin does not tell it, for where a limb bends the skin follows small helper joints and not the two main ones.
inline Joints rest_joints(int sex)
{
    static const struct {
        int joint;
        float fr1[3], mr1[3];
    } list[] = {
        {Hips, {0.f, 0.f, -.032f}, {0.f, .012f, .056f}},
        {Spine, {0.f, .008f, .155f}, {0.f, .046f, .245f}},
        {Neck, {0.f, .028f, .419f}, {0.f, .037f, .526f}},
        {Head, {0.f, -.016f, .555f}, {0.f, -.015f, .649f}},
        {Clavicle, {.027f, -.011f, .382f}, {.024f, .005f, .459f}},
        {Arm, {.157f, .015f, .376f}, {.186f, .038f, .451f}},
        {Forearm, {.361f, -.013f, .198f}, {.410f, .007f, .255f}},
        {Hand, {.516f, -.161f, .046f}, {.563f, -.139f, .106f}},
        {Thigh, {.092f, -.004f, -.093f}, {.093f, -.008f, -.038f}},
        {Calf, {.121f, .009f, -.510f}, {.128f, .006f, -.482f}},
        {Foot, {.149f, .064f, -.920f}, {.159f, .063f, -.902f}},
        {Toe, {.153f, -.053f, -.969f}, {.164f, -.082f, -.963f}},
    };
    Joints j;
    for (const auto& r : list) {
        const float* p = sex == 2 ? r.fr1 : r.mr1;
        if (r.joint == Hips || r.joint == Spine || r.joint == Neck || r.joint == Head)
            j[{r.joint, 0}] = {p[0], p[1], p[2]};
        else
            j[{r.joint, 1}] = {p[0], p[1], p[2]}, j[{r.joint, 2}] = {-p[0], p[1], p[2]};
    }
    return j;
}

// ---------------------------------------------------------------- shared
inline void finish(Body& b)
{
    b.box = box_of(b.pos.begin(), b.pos.end());
    if (b.nrm.size() != b.pos.size()) {
        b.nrm.assign(b.pos.size(), V3{0, 0, 0});
        for (const auto& t : b.tris) {
            const V3 f = cross(sub(b.pos[t[1]], b.pos[t[0]]), sub(b.pos[t[2]], b.pos[t[0]]));
            for (uint32_t v : t)
                b.nrm[v] = add(b.nrm[v], f);
        }
        for (auto& n : b.nrm)
            n = unit(n);
    }
    std::set<uint32_t> ids;
    for (size_t v = 0; v < b.joint.size(); ++v)
        for (int k = 0; k < 4; ++k)
            if (b.weight[v][size_t(k)] > 0)
                ids.insert(b.joint[v][size_t(k)]);
    b.share.assign(b.pos.size(), {});
    {
        std::map<uint32_t, int> of;
        for (uint32_t id : ids)
            of[id] = limb_part(id).limb;
        for (size_t v = 0; v < b.joint.size(); ++v)
            for (int k = 0; k < 4; ++k)
                if (b.weight[v][size_t(k)] > 0)
                    b.share[v][size_t(of[b.joint[v][size_t(k)]])] += b.weight[v][size_t(k)];
    }
    if (b.rest.empty())
        b.rest = b.joints;
    b.palette.assign(ids.begin(), ids.end());
    ids.insert(b.known.begin(), b.known.end());
    ids.erase(0);
    b.known.assign(ids.begin(), ids.end());
    b.floor = b.box.lo[2], b.top = b.box.hi[2];
    auto j = [&](int joint, int side) { auto it = b.joints.find({joint, side}); return it == b.joints.end() ? V3{0, 0, 0} : it->second; };
    b.neck = j(Neck, 0)[2];
    b.shoulder_hw = std::fabs(j(Arm, 1)[0] - j(Arm, 2)[0]) / 2;
    // torso half widths at the chest and the hips, from the torso vertices
    float chest = 0, hip = 0;
    for (size_t v = 0; v < b.pos.size(); ++v) {
        if (b.region[v] != Torso)
            continue;
        const float z = b.pos[v][2], x = std::fabs(b.pos[v][0]);
        if (std::fabs(z - (b.neck * 0.5f)) < 0.04f)
            chest = std::max(chest, x);
        if (std::fabs(z - j(Thigh, 1)[2] - 0.04f) < 0.04f)
            hip = std::max(hip, x);
    }
    b.chest_hw = chest > 0 ? chest : 0.16f;
    b.hip_hw = hip > 0 ? hip : 0.17f;
}

// ---------------------------------------------------------------- the built-in mannequin
struct Proportions {
    float floor, ankle, knee, hip_z, hip_x, neck_z, head_z, head_r[3], shoulder_x, shoulder_z;
    float upper_arm, forearm, hand, arm_down_deg, thigh_r, knee_r, ankle_r, foot_len, arm_r, wrist_r;
    // torso half width / half depth at heights (z)
    std::vector<std::array<float, 3>> torso;
};
inline Proportions proportions(int sex)
{
    // GUESS: anthropometric values for a ~1.84 m man and a ~1.70 m woman, in the clothing mesh space.
    if (sex == 2)
        return Proportions{-1.000f, -0.925f, -0.515f, -0.075f, 0.092f, 0.455f, 0.585f, {0.078f, 0.098f, 0.112f}, 0.170f, 0.390f,
                           0.275f, 0.245f, 0.165f, 42.f, 0.082f, 0.052f, 0.036f, 0.205f, 0.042f, 0.028f,
                           {{-0.12f, 0.175f, 0.115f}, {-0.02f, 0.160f, 0.105f}, {0.05f, 0.130f, 0.092f}, {0.16f, 0.140f, 0.110f},
                            {0.26f, 0.155f, 0.135f}, {0.34f, 0.160f, 0.105f}, {0.40f, 0.175f, 0.090f}, {0.455f, 0.060f, 0.055f}}};
    return Proportions{-1.080f, -0.995f, -0.560f, -0.085f, 0.098f, 0.500f, 0.640f, {0.083f, 0.104f, 0.120f}, 0.195f, 0.425f,
                       0.305f, 0.270f, 0.185f, 40.f, 0.088f, 0.056f, 0.040f, 0.230f, 0.050f, 0.032f,
                       {{-0.12f, 0.170f, 0.112f}, {-0.02f, 0.160f, 0.105f}, {0.06f, 0.150f, 0.105f}, {0.18f, 0.160f, 0.115f},
                        {0.30f, 0.175f, 0.120f}, {0.40f, 0.195f, 0.105f}, {0.46f, 0.150f, 0.080f}, {0.500f, 0.062f, 0.058f}}};
}
// bone names the body palettes hold (tools/characters/tools/wholechar.py NATIVE)
inline uint32_t bone(const char* name) { return joaat(name); }

inline Body mannequin(int sex)
{
    const Proportions P = proportions(sex);
    Body b;
    b.sex = sex;
    b.source = "mannequin";
    const int ring = 24;
    auto tube = [&](const std::vector<V3>& centres, const std::vector<std::array<float, 2>>& radii, const V3& up_hint, uint8_t region,
                    const std::function<void(const V3&, std::array<uint32_t, 4>&, std::array<float, 4>&)>& skin, bool cap_a, bool cap_b) {
        const uint32_t first = uint32_t(b.pos.size());
        for (size_t i = 0; i < centres.size(); ++i) {
            const V3 dir = unit(sub(centres[std::min(i + 1, centres.size() - 1)], centres[i > 0 ? i - 1 : 0]));
            V3 side = cross(dir, up_hint);
            if (len(side) < 1e-4f)
                side = cross(dir, V3{0, 1, 0});
            side = unit(side);
            const V3 other = unit(cross(side, dir));
            for (int k = 0; k < ring; ++k) {
                const float a = float(k) / ring * 6.2831853f;
                const V3 off = add(mul(side, std::cos(a) * radii[i][0]), mul(other, std::sin(a) * radii[i][1]));
                const V3 p = add(centres[i], off);
                b.pos.push_back(p);
                b.nrm.push_back(unit(off));
                b.region.push_back(region);
                std::array<uint32_t, 4> j{};
                std::array<float, 4> w{};
                skin(p, j, w);
                b.joint.push_back(j), b.weight.push_back(w);
            }
        }
        // (the rings turn clockwise seen along the tube: these windings face outwards)
        for (size_t i = 0; i + 1 < centres.size(); ++i)
            for (int k = 0; k < ring; ++k) {
                const uint32_t a = first + uint32_t(i * ring + k), c = first + uint32_t(i * ring + (k + 1) % ring);
                const uint32_t a2 = a + ring, c2 = c + ring;
                b.tris.push_back({a, c2, c});
                b.tris.push_back({a, a2, c2});
            }
        auto cap = [&](size_t i, bool flip) {
            const uint32_t centre = uint32_t(b.pos.size());
            b.pos.push_back(centres[i]);
            b.nrm.push_back(unit(sub(centres[i], centres[flip ? i - 1 : i + 1])));
            b.region.push_back(region);
            std::array<uint32_t, 4> j{};
            std::array<float, 4> w{};
            skin(centres[i], j, w);
            b.joint.push_back(j), b.weight.push_back(w);
            for (int k = 0; k < ring; ++k) {
                const uint32_t a = first + uint32_t(i * ring + k), c = first + uint32_t(i * ring + (k + 1) % ring);
                if (flip)
                    b.tris.push_back({c, a, centre});
                else
                    b.tris.push_back({a, c, centre});
            }
        };
        if (cap_a)
            cap(0, false);
        if (cap_b)
            cap(centres.size() - 1, true);
    };
    auto one = [](uint32_t a) {
        return [a](const V3&, std::array<uint32_t, 4>& j, std::array<float, 4>& w) { j = {a, 0, 0, 0}, w = {1, 0, 0, 0}; };
    };
    auto blend = [](uint32_t a, uint32_t c, float za, float zb, int axis) {
        return [=](const V3& p, std::array<uint32_t, 4>& j, std::array<float, 4>& w) {
            const float t = std::clamp((p[size_t(axis)] - za) / (zb - za), 0.f, 1.f);
            j = {a, c, 0, 0}, w = {1 - t, t, 0, 0};
        };
    };
    const uint32_t pelvis = bone("SKEL_Pelvis"), spine0 = bone("BM_Spine0"), spine5 = bone("BM_Spine5"), neck1 = bone("BM_Neck1"), head = bone("BM_Head");
    // torso: rings from the crotch to the neck, weights pelvis -> spine0 -> spine5 by height
    {
        std::vector<V3> c;
        std::vector<std::array<float, 2>> r;
        for (size_t i = 0; i + 1 < P.torso.size(); ++i)
            for (int s = 0; s < 4; ++s) {
                const float t = s / 4.f;
                const auto& a = P.torso[i];
                const auto& z = P.torso[i + 1];
                c.push_back({0, 0, a[0] + (z[0] - a[0]) * t});
                r.push_back({a[1] + (z[1] - a[1]) * t, a[2] + (z[2] - a[2]) * t});
            }
        c.push_back({0, 0, P.torso.back()[0]});
        r.push_back({P.torso.back()[1], P.torso.back()[2]});
        tube(c, r, V3{0, -1, 0}, Torso, [&](const V3& p, std::array<uint32_t, 4>& j, std::array<float, 4>& w) {
            const float z = p[2];
            if (z < 0.f) {
                const float t = std::clamp((z + 0.08f) / 0.08f, 0.f, 1.f);
                j = {pelvis, spine0, 0, 0}, w = {1 - t, t, 0, 0};
            } else {
                const float t = std::clamp(z / (P.neck_z * 0.7f), 0.f, 1.f);
                j = {spine0, spine5, 0, 0}, w = {1 - t, t, 0, 0};
            }
        }, true, false);
    }
    // neck and head
    tube({{0, 0, P.neck_z - 0.02f}, {0, 0.004f, P.head_z - 0.05f}}, {{0.058f, 0.055f}, {0.055f, 0.052f}}, V3{0, -1, 0}, HeadRegion, blend(spine5, neck1, P.neck_z - 0.02f, P.neck_z + 0.03f, 2), false, false);
    {
        std::vector<V3> c;
        std::vector<std::array<float, 2>> r;
        for (int i = 0; i <= 10; ++i) {
            const float a = -3.14159265f / 2 + 3.14159265f * i / 10;
            c.push_back({0, -0.01f, P.head_z + std::sin(a) * P.head_r[2]});
            const float k = std::max(0.08f, std::cos(a));
            r.push_back({P.head_r[0] * k, P.head_r[1] * k});
        }
        tube(c, r, V3{0, -1, 0}, HeadRegion, blend(neck1, head, P.neck_z + 0.02f, P.head_z - 0.06f, 2), true, true);
    }
    const float down = P.arm_down_deg * 3.14159265f / 180.f;
    for (int side : {1, 2}) {
        const float sx = side == 1 ? 1.f : -1.f;
        const char* L = side == 1 ? "L" : "R";
        const uint32_t upper = bone((std::string("BM_") + L + "_UpperArm").c_str()), fore = bone((std::string("BM_") + L + "_Forearm").c_str()),
                       hand = bone((std::string("SKEL_") + L + "_Hand").c_str()), thigh = bone((std::string("BM_") + L + "_Thigh").c_str()),
                       calf = bone((std::string("BM_") + L + "_Calf").c_str()), foot = bone((std::string("BM_") + L + "_Foot").c_str());
        const V3 sh{sx * P.shoulder_x, 0, P.shoulder_z};
        const V3 dir{sx * std::cos(down), 0, -std::sin(down)};
        const V3 el = add(sh, mul(dir, P.upper_arm)), wr = add(el, mul(dir, P.forearm)), tip = add(wr, mul(dir, P.hand));
        b.joints[{Clavicle, side}] = {sx * 0.03f, -0.02f, P.shoulder_z + 0.01f};
        b.joints[{Arm, side}] = sh, b.joints[{Forearm, side}] = el, b.joints[{Hand, side}] = wr;
        auto armskin = [=](const V3& p, std::array<uint32_t, 4>& j, std::array<float, 4>& w) {
            const float t = dot(sub(p, sh), dir);
            if (t < P.upper_arm - 0.03f) {
                const float s = std::clamp(t / 0.05f, 0.f, 1.f);
                j = {spine5, upper, 0, 0}, w = {1 - s, s, 0, 0};
            } else if (t < P.upper_arm + P.forearm - 0.02f) {
                const float s = std::clamp((t - (P.upper_arm - 0.03f)) / 0.06f, 0.f, 1.f);
                j = {upper, fore, 0, 0}, w = {1 - s, s, 0, 0};
            } else {
                const float s = std::clamp((t - (P.upper_arm + P.forearm - 0.02f)) / 0.04f, 0.f, 1.f);
                j = {fore, hand, 0, 0}, w = {1 - s, s, 0, 0};
            }
        };
        tube({add(sh, mul(dir, -0.02f)), el, wr, tip}, {{P.arm_r, P.arm_r}, {P.arm_r * 0.8f, P.arm_r * 0.75f}, {P.wrist_r, P.wrist_r * 0.75f}, {0.012f, 0.012f}}, V3{0, 1, 0}, Arms, armskin, true, true);
        const V3 hip{sx * P.hip_x, 0, P.hip_z}, knee{sx * (P.hip_x + 0.01f), 0, P.knee}, ankle{sx * (P.hip_x + 0.015f), 0.01f, P.ankle};
        b.joints[{Thigh, side}] = hip, b.joints[{Calf, side}] = knee, b.joints[{Foot, side}] = ankle;
        b.joints[{Toe, side}] = {ankle[0], ankle[1] - P.foot_len * 0.7f, P.floor + 0.02f};
        auto legskin = [=](const V3& p, std::array<uint32_t, 4>& j, std::array<float, 4>& w) {
            const float z = p[2];
            if (z > P.knee + 0.03f) {
                const float s = std::clamp((hip[2] + 0.02f - z) / 0.06f, 0.f, 1.f);
                j = {pelvis, thigh, 0, 0}, w = {1 - s, s, 0, 0};
            } else if (z > P.ankle + 0.02f) {
                const float s = std::clamp((P.knee + 0.03f - z) / 0.06f, 0.f, 1.f);
                j = {thigh, calf, 0, 0}, w = {1 - s, s, 0, 0};
            } else {
                const float s = std::clamp((P.ankle + 0.02f - z) / 0.04f, 0.f, 1.f);
                j = {calf, foot, 0, 0}, w = {1 - s, s, 0, 0};
            }
        };
        tube({{hip[0], 0, hip[2] + 0.06f}, hip, knee, ankle}, {{P.thigh_r * 1.1f, P.thigh_r * 1.05f}, {P.thigh_r, P.thigh_r}, {P.knee_r, P.knee_r}, {P.ankle_r, P.ankle_r}}, V3{0, -1, 0}, Legs, legskin, false, false);
        // the foot: a short tube forward from the ankle to the toes, its sole on the floor
        tube({{ankle[0], ankle[1] + 0.05f, P.floor + 0.035f}, {ankle[0], ankle[1] - 0.02f, P.floor + 0.045f}, {ankle[0], ankle[1] - P.foot_len + 0.05f, P.floor + 0.03f}},
             {{0.035f, 0.035f}, {0.045f, 0.04f}, {0.04f, 0.022f}}, V3{0, 0, 1}, Legs, one(foot), true, true);
    }
    b.joints[{Hips, 0}] = {0, 0, P.hip_z + 0.03f};
    b.joints[{Spine, 0}] = {0, 0, P.neck_z * 0.5f};
    b.joints[{Neck, 0}] = {0, 0, P.neck_z};
    b.joints[{Head, 0}] = {0, 0, P.head_z - 0.06f};
    finish(b);
    return b;
}

// ---------------------------------------------------------------- the game's own body pieces
struct Piece {
    const zdd::Drawable* d = nullptr;
    int kind = 0;  // 0 upper body (hand_*), 1 lower body (feet_*), 2 head
};
inline Body from_pieces(int sex, const std::vector<Piece>& pieces)
{
    Body b;
    b.sex = sex;
    b.real = true;
    b.source = "game reference";
    for (const auto& pc : pieces) {
        const auto G = pc.d->geometry(0);
        const auto pal = pc.d->palettes();
        if (pal.empty())
            fail("a body reference has no joint table");
        const auto table = pc.d->palette_values(pal[0]);
        b.known.insert(b.known.end(), table.begin(), table.end());
        const uint32_t first = uint32_t(b.pos.size());
        const auto* w0 = G.stream(6);
        const auto* w1 = G.stream(7);
        const auto* j0 = G.stream(8);
        const auto* j1 = G.stream(9);
        if (!w0 || !j0)
            fail("a body reference has no skin weights");
        auto jid = [&](const std::vector<uint8_t>* s, int fmt, size_t v, int k) -> uint32_t {
            if (fmt == 0x25)
                return (*s)[v * 4 + size_t(k)];
            if (fmt == 0x8C)
                return Bytes(*s).u32(v * 16 + size_t(k) * 4) & 0x0FFF;
            fail("a body reference stores joints in an unknown way");
        };
        const std::vector<uint8_t>* regions = G.stream(13);
        for (size_t v = 0; v < G.nv; ++v) {
            b.pos.push_back(G.pos[v]);
            b.nrm.push_back(G.normal.size() == G.nv ? G.normal[v] : V3{0, 0, 1});
            uint8_t region = pc.kind == 2 ? HeadRegion : pc.kind == 1 ? Legs : Torso;
            if (pc.kind == 0 && regions && regions->size() >= v * 4 + 2 && (*regions)[v * 4 + 1] == 0x3b)
                region = Arms;
            b.region.push_back(region);
            // up to 8 influences -> the 4 strongest, ids through the table
            std::vector<std::pair<float, uint32_t>> inf;
            for (int set = 0; set < 2; ++set) {
                const auto* ws = set ? w1 : w0;
                const auto* js = set ? j1 : j0;
                if (!ws || !js)
                    continue;
                const int f = G.fmt(set ? 9 : 8);
                for (int k = 0; k < 4; ++k) {
                    const float w = (*ws)[v * 4 + size_t(k)] / 255.f;
                    if (w <= 0)
                        continue;
                    const uint32_t local = jid(js, f, v, k);
                    if (local >= table.size())
                        fail("a body reference has a joint outside its table");
                    inf.push_back({w, table[local]});
                }
            }
            std::sort(inf.begin(), inf.end(), [](auto& a, auto& c) { return a.first > c.first; });
            std::array<uint32_t, 4> j{};
            std::array<float, 4> w{};
            float sum = 0;
            for (size_t k = 0; k < std::min<size_t>(4, inf.size()); ++k)
                j[k] = inf[k].second, w[k] = inf[k].first, sum += inf[k].first;
            for (auto& x : w)
                x = sum > 0 ? x / sum : 0;
            b.joint.push_back(j), b.weight.push_back(w);
            std::array<uint32_t, INFLUENCES> every{};
            std::array<float, INFLUENCES> part{};
            sum = 0;
            for (const auto& x : inf)
                sum += x.first;
            for (size_t k = 0; k < std::min(INFLUENCES, inf.size()); ++k)
                every[k] = inf[k].second, part[k] = inf[k].first / sum;
            b.every_joint.push_back(every), b.every_weight.push_back(part);
        }
        for (const auto& t : G.tris)
            b.tris.push_back({t[0] + first, t[1] + first, t[2] + first});
    }
    if (b.pos.empty() || b.tris.empty())
        fail("the body references are empty");
    // joints: where two bones share their vertices (the blend zone), by the names the body palettes hold;
    // the mannequin's where a pair is not there
    const Body m = mannequin(sex);
    b.joints = m.joints;
    auto zone = [&](const char* a, const char* c, V3& out) {
        const uint32_t ha = joaat(a), hc = joaat(c);
        double sum = 0, acc[3] = {0, 0, 0};
        for (size_t v = 0; v < b.pos.size(); ++v) {
            float wa = 0, wc = 0;
            for (int k = 0; k < 4; ++k) {
                if (b.joint[v][size_t(k)] == ha)
                    wa += b.weight[v][size_t(k)];
                if (b.joint[v][size_t(k)] == hc)
                    wc += b.weight[v][size_t(k)];
            }
            const double w = double(wa) * double(wc);
            if (w <= 0)
                continue;
            sum += w;
            for (int k = 0; k < 3; ++k)
                acc[k] += w * b.pos[v][size_t(k)];
        }
        if (sum < 1e-3)
            return false;
        out = {float(acc[0] / sum), float(acc[1] / sum), float(acc[2] / sum)};
        return true;
    };
    V3 p;
    for (int side : {1, 2}) {
        const std::string L = side == 1 ? "L" : "R";
        if (zone("BM_Spine5", ("BM_" + L + "_UpperArm").c_str(), p))
            b.joints[{Arm, side}] = p;
        if (zone(("BM_" + L + "_UpperArm").c_str(), ("BM_" + L + "_Forearm").c_str(), p))
            b.joints[{Forearm, side}] = p;
        if (zone(("BM_" + L + "_Forearm").c_str(), ("SKEL_" + L + "_Hand").c_str(), p))
            b.joints[{Hand, side}] = p;
        if (zone("SKEL_Pelvis", ("BM_" + L + "_Thigh").c_str(), p))
            b.joints[{Thigh, side}] = p;
        if (zone(("BM_" + L + "_Thigh").c_str(), ("BM_" + L + "_Calf").c_str(), p))
            b.joints[{Calf, side}] = p;
        if (zone(("BM_" + L + "_Calf").c_str(), ("BM_" + L + "_Foot").c_str(), p))
            b.joints[{Foot, side}] = p;
    }
    if (zone("BM_Spine5", "BM_Neck1", p))
        b.joints[{Neck, 0}] = p;
    if (zone("BM_Neck1", "BM_Head", p))
        b.joints[{Head, 0}] = p;
    b.rest = rest_joints(sex);
    finish(b);
    return b;
}

}  // namespace mgs::body
