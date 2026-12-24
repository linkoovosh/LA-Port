#pragma once
#include <cstdint>
#include <utility>

namespace modmee {
using RequestId=std::pair<uint64_t,uint64_t>;
inline bool identified(RequestId id) {return id.first || id.second;}

// A handle can be reused across loads and the outfit under it can be edited
// by the game while a request is streaming. Keep both sides of the edit.
template<class Row>
struct OutfitChange {
    uint64_t lo=0,hi=0;
    uint32_t load=0;
    double start=0;
    Row before, wanted;

    template<class Handle>
    void begin(Handle h,uint32_t gen,double now,Row from,Row to) {
        lo=h.lo;hi=h.hi;load=gen;start=now;
        before=std::move(from);
        wanted=std::move(to);
    }
    template<class Handle>
    bool current(Handle h,uint32_t gen,double now) const {
        return (lo || hi) && h.lo==lo && h.hi==hi && gen==load &&
               now>=start && now-start<=15 && !wanted.empty();
    }
    template<class Handle,class Check>
    bool ready(Handle h,uint32_t gen,double now,const Row& live,const Row& built,bool complete,Check check) const {
        return current(h,gen,now) && complete && !built.empty() &&
               !before.empty() && before==live && check(wanted,built);
    }
};
}
