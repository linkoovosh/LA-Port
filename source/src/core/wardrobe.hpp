#pragma once
#include <cstdint>
namespace modmee::wardrobe {
// Another dresser owns this actor until an explicit outfit choice. Focus,
// catalog refresh and an identical base coming back do not clear this.
struct WardrobeYield {
    std::uintptr_t actor=0;
    std::uint32_t who=0,load=0;
    bool holds(std::uintptr_t p,std::uint32_t lead,std::uint32_t generation) const {
        return actor && actor==p && who==lead && load==generation;
    }
};
using Mask=unsigned long long;
constexpr Mask bit(int k) { return k>=0 && k<64 ? Mask{1}<<k : 0; }
constexpr Mask suits=bit(7)|bit(8)|bit(9)|bit(29);
constexpr Mask shirts=bit(0)|bit(1), sweaters=bit(2)|bit(3);
constexpr Mask tops=shirts|sweaters|bit(4)|bit(5)|bit(6);
constexpr Mask bottoms=bit(10)|bit(11)|bit(12)|bit(13)|bit(14);
constexpr Mask stacks=bit(22)|bit(23)|bit(24)|bit(25)|bit(36)|bit(37)|bit(38)|bit(39);
// Each row defines a symmetric conflict between two groups. A separate
// physical-slot check handles collisions specific to an individual kit.
struct Conflict { Mask first,second; };
constexpr Conflict conflicts[]={
    {suits,suits|tops|bottoms}, {bottoms,bottoms},
    // Shirts (1) can go over bras (6). Still check the actual kit slots.
    {bit(6),bit(0)|sweaters}
};
constexpr Mask blocked(int kind) {
    const Mask selected=bit(kind);
    Mask result=0;
    for (auto rule:conflicts) {
        if (selected&rule.first) result|=rule.second;
        if (selected&rule.second) result|=rule.first;
    }
    return result&~selected;
}
// A kit may claim an extra slot under a different layer. Keep separate
// upper-body layers in the request, including tops under shirts.
constexpr bool clothing(int k) { return (k>=0 && k<=16) || (k>=26 && k<=30); }
constexpr bool layers(int a,int b) {
    return a>=0 && a<=5 && b>=0 && b<=5 && a!=b && !(blocked(a)&bit(b));
}
constexpr bool stack(int k) { return (bit(k)&stacks)!=0; }
// LinkoArts (fork): the game dresses its character again after every load, close and death, in the outfit it had before.
// That is no choice of the player's; an outfit with other clothes (a shop, its wardrobe) is one. Hair, make-up, tattoos (31 and
// up) have their own ways. `kind` gives a piece's kind, -1 for none; an outfit not seen before is none either.
template <class Items, class Kind>
bool other_clothes(const Items& before, const Items& now, const Kind& kind) {
    if (before.empty() || now.empty()) return false;
    const auto missing=[&](const Items& a, const Items& b) {
        for (const auto& x : a) {
            const int k=kind(x.h);
            if (k<0 || k>30) continue;
            bool found=false;
            for (const auto& y : b) found=found || (y.h==x.h && y.v==x.v);
            if (!found) return true;
        }
        return false;
    };
    return missing(before,now) || missing(now,before);
}
// LinkoArts (fork): in the editor what is picked has to be seen. How far out a kind is worn; a piece further out than the one
// picked comes off, an open jacket or vest (4, 5) stays. The other way round (a shirt over a top) both stay if the game lets them.
constexpr int depth(int k) {
    switch (k) {
    case 6: case 13: return 0;               // bras, swimwear
    case 7: case 14: return 1;               // bodysuits, leggings
    case 0: return 2;                        // tops
    case 1: case 10: case 11: case 12: return 3;  // shirts; trousers, shorts, skirts
    case 2: return 4;                        // sweatshirts
    case 3: return 5;                        // hoodies
    default: return -1;
    }
}
constexpr bool covers(int worn,int picked) {
    const int a=depth(worn), b=depth(picked);
    if (a<0 || b<0 || a<=b) return false;
    const bool legs=(bit(worn)&bottoms)!=0;
    return legs==((bit(picked)&bottoms)!=0);
}
// A shop category is not a body slot. Community looks (GTAFits) wear
// these category pairs together: a top over a bra, a jacket or vest over
// a one-piece, a bodysuit or coverall with a bottom, a dress or romper with
// bikini bottoms or leggings, bikini bottoms or leggings under a bottom,
// shorts over pants. Only allow a pair when both actual garments are known
// and their kits occupy separate places.
constexpr bool separateLayers(int a,int b) {
    const int x=a<b?a:b, y=a<b?b:a;
    return (x>=0 && x<=3 && y==6) ||
           ((x==4 || x==5 || x==6) && y>=7 && y<=9) ||
           ((x==7 || x==9) && y>=10 && y<=14) ||
           (x==8 && (y==13 || y==14)) ||
           (x>=10 && x<=12 && (y==13 || y==14)) ||
           (x==10 && y==11);
}
}
