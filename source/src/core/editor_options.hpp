// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

namespace modmee::editor {
enum Part { All, Face, Body, Hair, Clothes, Accessories, Cosmetics, Count };
constexpr const char* labels[]={"All","Face","Body","Hair","Clothes","Accessories","Cosmetics"};
constexpr Part kindPart(int k) {
    if (k<0 || k>42) return All;
    if ((k>=31 && k<=35) || k==41) return Hair;
    if (k>=36 && k<=38) return Cosmetics;
    if ((k>=17 && k<=25) || k==39 || k==40 || k==42) return Accessories;
    return Clothes;
}
// Only explicit scalar fields can enter a partial load. Wardrobe rows are
// grouped after decoding so legacy tattoo rows can migrate from kind 42.
constexpr Part scalar(std::string_view line) {
    const auto key=line.substr(0,line.find(' '));
    if (key=="face" || key=="copyface") return Face;
    if (key=="finish1" || key=="bodypreset" || key=="size" || key=="c" || key=="skin" || key=="skinzone" ||
        key=="warmth" || key=="wet" || key=="marks" || key=="jiggle" || key=="gen") return Body;
    if (key=="haircol" || line.starts_with("copyfrom hair ")) return Hair;
    if (key=="fit" || key=="cloth" || line.starts_with("copyfrom clothes ")) return Clothes;
    if (line.starts_with("copyfrom makeup ")) return Cosmetics;
    return All;
}
struct Options {
    int part=All;
    // Face, body and the five wardrobe pages. Locks are per protagonist.
    unsigned locks=0;
    bool locked(int i) const { return i>=0 && i<7 && (locks & (1u<<i)); }
    void toggle(int i) {
        if (i>=0 && i<7) locks^=1u<<i;
    }
    bool keepLook() const { return locks!=0; }
    bool allLocked() const { return locks==127; }
};
struct Recent {
    std::vector<uint64_t> items;
    void add(uint64_t k) {
        if (!k) return;
        std::erase(items,k);
        items.insert(items.begin(),k);
        if (items.size()>64) items.pop_back();
    }
    bool has(uint64_t k) const { return std::find(items.begin(),items.end(),k)!=items.end(); }
};
}
