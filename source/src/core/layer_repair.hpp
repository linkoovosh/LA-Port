#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>
// Repair only the exact omission left by a confirmed full outfit request.
// No swapping back and forth when the game evicts one piece for another.
namespace modmee::wardrobe {
struct LayerRepair {
    double until = 0;
    std::vector<uint32_t> requested, sent;
    template<class Rows, class Pair, class Equip>
    bool pending(const Rows& wanted, const Rows& actual, double now, Pair pair, Equip equip) {
        if (actual.empty() || actual.size()>=wanted.size() || wanted.size()>254 ||
            wanted.size()-actual.size()>32 || (until && now>=until)) return false;
        Rows missing=wanted;
        for (auto item:actual) {
            auto i=std::find(missing.begin(),missing.end(),item);
            if (i==missing.end()) return false; // outfit, variant or actor changed
            missing.erase(i);
        }
        for (auto item:missing) {
            if (!item.h || std::count_if(wanted.begin(),wanted.end(),[&](auto x){return x.h==item.h;})!=1 ||
                !std::any_of(actual.begin(),actual.end(),[&](auto x){return pair(item,x);})) return false;
        }
        if (!until) until=now+1.25;
        // A successful call can take a frame to become visible. If an
        // earlier addition displaced something else, stop and reject.
        if (requested.empty()) {
            for(auto item:missing) requested.push_back(item.h);
        }
        for (auto item:missing)
            if (std::find(requested.begin(),requested.end(),item.h)==requested.end()) return false;
        const auto item=missing.front();
        if(std::find(sent.begin(),sent.end(),item.h)!=sent.end())return true;
        const int rc= equip(item, loading!=item.h);
        if(rc<0)return false;
        loading=item.h;
        if(rc>0)sent.push_back(item.h);
        return true;
    }
    uint32_t loading=0;
};
}
