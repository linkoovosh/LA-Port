#pragma once
// The catalogue describes choices. The engine can report a choice as a
// single row or as all of its component IDs. Never infer a kit by name or
// infer its parent from the first kit with a shared component.
namespace outfit_parts {
using Row=std::vector<Item>;
inline int kind(uint32_t id) {
    const auto* p=wd_find(id);
    return p ? p->cat : wd_kind_of(id);
}
inline bool salon(int k) { return k>=31 && k<=38; }
inline bool present(Item pick,const Row& row,bool override_dye) {
    const auto direct=std::find_if(row.rbegin(),row.rend(),[&](Item i){return i.h==pick.h;});
    const auto* p=wd_find(pick.h);
    const auto idx=p ? static_cast<size_t>(p-wd::PIECES) : g_wd_kits.size();
    if (direct!=row.rend()) {
        // Unlisted base states may normalize. A selected alternative may not.
        if (direct->v!=pick.v && ((pick.v && pick.v!=0x44e21c90u) ||
            wd_state_change(pick,*direct) || salon(kind(pick.h)))) return false;
        if (idx>=g_wd_kits.size()) return true;
        const auto& parts=g_wd_kits[idx].items;
        if (parts.size()<=1 || std::find(parts.begin(),parts.end(),pick.h)==parts.end()) return true;
    }
    if (!p || idx>=g_wd_kits.size()) return false;
    bool any=false;
    for (const auto h:g_wd_kits[idx].items) {
        if (override_dye && p->cat==31 && kind(h)==32) continue;
        if (!h || !contains(row,h)) return false;
        any=true;
    }
    return any;
}
inline bool complete(const Row& wanted,const Row& built,bool garments) {
    const bool dyed=std::any_of(wanted.begin(),wanted.end(),[](Item i){return kind(i.h)==32;});
    for (auto i:wanted) {
        const auto k=kind(i.h);
        if ((salon(k) || (garments && wd_garment(k))) && !present(i,built,dyed)) return false;
    }
    return true;
}
}
