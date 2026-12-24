#pragma once
#include <algorithm>
#include <cstdint>
#include <string>

namespace modmee {
// The wardrobe and undo snapshots already hold the committed values.
// Remember only which supporting edits were actually made by this pick.
struct WholeDraft {
    bool body=false;
    bool zone[3]{};
    std::string walk;

    template<class Snapshot>
    void stage(const Snapshot& prior,bool cleared,const int* tone,const std::string& selected) {
        body=cleared && prior.preset.body;
        for (int i=0;i<3;++i) zone[i]=!tone[i] && prior.zone[i]!=0;
        if (selected!=prior.walk) walk=selected;
    }
    template<class Snapshot,class Restore>
    void cancel(const Snapshot& prior,bool empty,int* tone,std::string& current,Restore restore) const {
        if (body && empty) restore(prior.preset);
        for (int i=0;i<3;++i) if (zone[i] && !tone[i]) tone[i]=prior.zone[i];
        if (!walk.empty() && current==walk) current=prior.walk;
    }
};

// Extra garments may be contributed by the game after the outfit is
// equipped. An authored non-default variation still has to be present.
template<class Row,class Clothing>
bool variations_present(const Row& want,const Row& seen,Clothing garment,uint32_t base) {
    for (const auto& item:want) {
        if (!garment(item)) continue;
        if (std::none_of(seen.begin(),seen.end(),[&](const auto& got){
                return got.h==item.h && (!item.v || item.v==base || item.v==got.v);
            })) return false;
    }
    return true;
}
}
