// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: garment kinds, the wardrobe pieces an import is added as (a NEW piece copied from a donor;
// the donor stays untouched), and the working mesh shared by colours, fitting and weights.
#pragma once
#include "gs_body.hpp"
#include "gs_source.hpp"

namespace mgs {

enum class Kind : int { Top = 0, Full, Bottom, Shoes, Hat, Glasses, Bag, Vest, Count };
inline const char* kind_key(Kind k)
{
    static const char* const keys[] = {"top", "full", "bottom", "shoes", "hat", "glasses", "bag", "vest"};
    return keys[std::clamp(int(k), 0, int(Kind::Count) - 1)];
}
inline const char* kind_label(Kind k)
{
    static const char* const labels[] = {"Top", "Dress or full body", "Bottoms", "Shoes", "Hat", "Glasses", "Bag", "Open vest"};
    return labels[std::clamp(int(k), 0, int(Kind::Count) - 1)];
}
inline bool kind_from_key(const std::string& s, Kind& k)
{
    for (int i = 0; i < int(Kind::Count); ++i)
        if (s == kind_key(Kind(i))) {
            k = Kind(i);
            return true;
        }
    return false;
}
inline bool rigid(Kind k) { return k == Kind::Hat || k == Kind::Glasses; }

// The catalogue records the AutoFit converter already adds imports as (tools/clothing/app/gta6imp/autokit.py DONORS):
// one base state each (the open vest has four). Hash of the donor piece, drawable stem tail per body.
struct Donor {
    const char* host;
    const char* kit[2];     // donor catalogue hash: men, women
    const char* suffix[2];  // drawable stem tail: men, women
    int parts;              // 1: _full; 4: c_full, c_alt_00, o_full, o_alt_00
};
inline const Donor& donor_of(Kind k)
{
    static const Donor specs = {"specssquare", {"4dc56ee4", "0b54bd31"}, {"005_regular_ws00", "001_regular_ws00"}, 1};
    static const Donor hat = {"hatbucket", {"0f101adb", "e0015283"}, {"000_regular_ws00", "000_regular_ws00"}, 1};
    static const Donor shoes = {"shoesflipflops", {"8b7838ce", "158174ae"}, {"006_low_fh", "007_low_fh"}, 1};
    static const Donor shorts = {"shortsjeans", {"76cfa829", "e2955ec1"}, {"000_slim_lw_mid", "018_slim_hw_high"}, 1};
    static const Donor bag = {"backpacktank", {"23a7d962", "a31df94a"}, {"000_regular_ws00", "000_regular_ws00"}, 1};
    static const Donor tank = {"tanktopcasual", {"4336a5cf", "28948af1"}, {"001_regular_un", "023_disheveled_un"}, 1};
    static const Donor vest = {"gilethivis", {"d8e81250", "a788022a"}, {"000_regular", "000_regular"}, 4};
    switch (k) {
    case Kind::Glasses: return specs;
    case Kind::Hat: return hat;
    case Kind::Shoes: return shoes;
    case Kind::Bottom: return shorts;
    case Kind::Bag: return bag;
    case Kind::Vest: return vest;
    default: return tank;
    }
}
inline const char* sex_tag(int sex) { return sex == 2 ? "fr1" : "mr1"; }
inline const char* lead_name(int sex) { return sex == 2 ? "Lucia" : "Jason"; }

// ---------------------------------------------------------------- the working mesh
struct Work {
    std::vector<V3> pos, nrm;
    std::vector<V2> uv;
    std::vector<uint32_t> idx;
    std::vector<uint16_t> part;                     // source part per vertex
    std::vector<std::array<uint8_t, 3>> tint;        // colours painted onto the points (sRGB); empty: none
    std::vector<std::array<uint16_t, 8>> sj;         // source skin per vertex (bones of the source)
    std::vector<std::array<float, 8>> sw;
    std::vector<std::array<uint8_t, 3>> tri_colour;  // per triangle, sRGB
    std::vector<int8_t> limb;                        // per vertex: -1 unknown, 0 trunk, 1/2 arms, 3/4 legs
    std::vector<uint8_t> region;                     // per vertex after painting (0..7)
    std::vector<uint32_t> weld;                      // welded id per vertex
    uint32_t nweld = 0;
    // garment_fit=0: the key of 0.42.0 for equal points. It was the same for some points far apart (the left sleeve's front and the
    // right sleeve's back), which then counted as one.
    bool weld_0420 = false;
    bool any_uv = false, skinned = false;
    size_t triangles() const { return idx.size() / 3; }
};

// welded ids by position (a key of about a tenth of a millimetre)
inline void weld(Work& w)
{
    std::unordered_map<uint64_t, uint32_t> at;
    at.reserve(w.pos.size() * 2);
    w.weld.resize(w.pos.size());
    w.nweld = 0;
    for (size_t v = 0; v < w.pos.size(); ++v) {
        uint64_t key = w.weld_0420 ? 1469598103934665603ull : 0;
        for (int k = 0; k < 3; ++k) {
            const int64_t q = int64_t(std::llround(double(w.pos[v][size_t(k)]) * 10000.0));
            if (w.weld_0420)
                key = (key ^ uint64_t(q)) * 1099511628211ull;
            else  // (21 bits each: 100 m to either side)
                key = key << 21 | uint64_t(std::clamp<int64_t>(q + (1 << 20), 0, (1 << 21) - 1));
        }
        auto it = at.find(key);
        if (it == at.end())
            it = at.emplace(key, w.nweld++).first;
        w.weld[v] = it->second;
    }
}
// unique edges between welded ids
inline std::vector<std::pair<uint32_t, uint32_t>> welded_edges(const Work& w)
{
    std::vector<std::pair<uint32_t, uint32_t>> e;
    e.reserve(w.idx.size());
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3)
        for (int k = 0; k < 3; ++k) {
            uint32_t a = w.weld[w.idx[t + size_t(k)]], b = w.weld[w.idx[t + size_t((k + 1) % 3)]];
            if (a == b)
                continue;
            if (a > b)
                std::swap(a, b);
            e.push_back({a, b});
        }
    std::sort(e.begin(), e.end());
    e.erase(std::unique(e.begin(), e.end()), e.end());
    return e;
}
inline float tri_area(const V3& a, const V3& b, const V3& c) { return 0.5f * len(cross(sub(b, a), sub(c, a))); }
inline void normals(Work& w)
{
    std::vector<V3> acc(w.nweld, V3{0, 0, 0});
    for (size_t t = 0; t + 2 < w.idx.size(); t += 3) {
        const V3 f = cross(sub(w.pos[w.idx[t + 1]], w.pos[w.idx[t]]), sub(w.pos[w.idx[t + 2]], w.pos[w.idx[t]]));
        for (int k = 0; k < 3; ++k)
            acc[w.weld[w.idx[t + size_t(k)]]] = add(acc[w.weld[w.idx[t + size_t(k)]]], f);
    }
    w.nrm.resize(w.pos.size());
    for (size_t v = 0; v < w.pos.size(); ++v)
        w.nrm[v] = unit(acc[w.weld[v]]);
}

}  // namespace mgs
