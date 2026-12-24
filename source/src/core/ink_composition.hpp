#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

// Each design may already include several presets. Never split such a
// design, or hide one from the saved profile if the host cannot combine it.
namespace modmee::ink {
struct Design {
    uint32_t id=0, place=0;
    std::vector<uint32_t> presets;
};
struct Group {
    uint32_t place=0;
    std::vector<uint32_t> ids,presets;
    bool operator==(const Group&) const = default;
    uint32_t key() const {
        uint32_t h=0x4d4d4931;
        auto append=[&](uint32_t v) { for(int i=0;i<4;++i) { h^=v&255u; h*=16777619u; v>>=8; } };
        append(place); append(uint32_t(ids.size()));
        for(auto v:ids)append(v);
        append(uint32_t(presets.size()));
        for(auto v:presets)append(v);
        return h;
    }
};
inline std::vector<Group> compose(std::vector<Design> selected) {
    std::sort(selected.begin(),selected.end(),[](const Design& a,const Design& b){return a.id<b.id;});
    uint32_t last=0;
    std::vector<Group> plan;
    for(const auto& d:selected) {
        if(!d.id || d.id==last || !d.place || d.presets.empty())return {};
        last=d.id;
        auto it=std::find_if(plan.begin(),plan.end(),[&](const Group& g){return g.place==d.place;});
        if(it==plan.end()) { plan.emplace_back(); it=plan.end()-1; it->place=d.place; }
        it->ids.push_back(d.id);
        for(auto h:d.presets) {
            if(!h)return {};
            if(std::find(it->presets.begin(),it->presets.end(),h)==it->presets.end())it->presets.push_back(h);
        }
    }
    return plan;
}
// Encode only complete groups, when an independent catalogue entry has
// been verified. Incoming and saved lists always use the original ids.
template<class Rows>
bool encode(Rows& items,const Group& g,uint32_t state) {
    const auto key=g.key();
    if(!key || g.ids.size()<2 || g.presets.empty())return false;
    size_t count=0;
    for(auto x:items){
        if(x.h==key)return false;
        if(std::find(g.ids.begin(),g.ids.end(),x.h)!=g.ids.end()){
            if(x.v!=state)return false;
            ++count;
        }
    }
    if(count!=g.ids.size())return false;
    for(auto id:g.ids)if(std::count_if(items.begin(),items.end(),[&](auto x){return x.h==id;})!=1)return false;
    bool first=true;
    Rows result;
    result.reserve(items.size());
    for(auto x:items){
        if(std::find(g.ids.begin(),g.ids.end(),x.h)==g.ids.end())result.push_back(x);
        else if(first){result.push_back({key,state});first=false;}
    }
    items.swap(result);
    return true;
}
template<class Rows>
bool decode(Rows& items,const Group& g,uint32_t state) {
    if(g.ids.size()<2 || items.size()+g.ids.size()-1>254)return false;
    const auto key=g.key();
    auto it=std::find_if(items.begin(),items.end(),[&](auto x){return x.h==key;});
    if(it==items.end() || it->v!=state || std::count_if(items.begin(),items.end(),[&](auto x){return x.h==key;})!=1)return false;
    for(auto x:items)if(std::find(g.ids.begin(),g.ids.end(),x.h)!=g.ids.end())return false;
    Rows result;
    result.reserve(items.size()+g.ids.size()-1);
    for(auto x:items){
        if(x.h!=key)result.push_back(x);
        else for(auto id:g.ids)result.push_back({id,state});
    }
    items.swap(result);
    return true;
}
}
