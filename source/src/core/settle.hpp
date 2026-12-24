#pragma once
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace modmee {
// Each actor owns this value. Take two samples after a dress, restore only
// explicitly edited controls that stopped moving, then verify once. No
// steady-state polling or feedback loop against animation.
struct SettledControls {
    using Values=std::unordered_map<uint32_t,float>;
    uint64_t event=0,revision=0;
    unsigned phase=0;
    double due=0;
    Values sample;
    bool inspect(uint64_t dress,uint64_t saved,double now) {
        if (!phase || dress!=event || saved!=revision) {
            event=dress; revision=saved; sample.clear();
            phase=1; due=now+.55;
        }
        return phase<=3 && now>=due;
    }
    template<class Read,class Write>
    unsigned update(const Values& wanted,const Read& current,double now,Write write) {
        if (phase==0 || phase>3 || now<due) return 0;
        unsigned count=0;
        for (const auto& [id,live]:current) {
            auto it=wanted.find(id);
            if (it==wanted.end() || !std::isfinite(live) || !std::isfinite(it->second)) continue;
            if (std::fabs(live-it->second)<=.002f) continue;
            if (phase==1) sample[id]=live;
            else if (auto prev=sample.find(id);prev!=sample.end()) {
                if (phase==2 && std::fabs(prev->second-live)<=.0001f) {
                    write(id,it->second,live); ++count;
                } else if (phase==3) ++count;
                else sample.erase(prev);
            }
        }
        due=now+.25;
        if ((phase==1 && sample.empty()) || (phase==2 && !count)) phase=4;
        else ++phase;
        return count;
    }
};
}
