// Cosmetics travel separately from donor identity and native clothing.
// All inputs are snapshots. Never learn a purchase from a mirror or timer.
#include "core/document.hpp"
namespace story_style {
using Row = std::vector<Item>;
constexpr int cut=31, dye=32, beard=33, beardDye=34, brows=35, makeup=36, nails=37, ink=38;
constexpr int singles[]={cut,dye,beard,beardDye,brows};
constexpr int stacks[]={makeup,nails,ink};
bool cosmetic(int k) { return k>=cut && k<=ink; }
bool known(Item i, int k)
{
    if (!cosmetic(k)) return false;
    const auto* p=wd_piece_of_item(i.h);
    return i.h && p && p->cat==k && wd_kind_of(i.h)==k && wd_usable(*p) &&
           !std::binary_search(std::begin(zt::CHILD_ITEMS),std::end(zt::CHILD_ITEMS),i.h) && !story_body::essential(story_body::place(i.h));
}
// Only a saved selection may request a private NPC item. An unrecognised
// component on a shop mannequin is never evidence of a purchase.
bool allowed(Item i,int k,int body) {
    if (known(i,k)) return !body || wd_fits(*wd_piece_of_item(i.h),body);
    const auto* x=wd_extra(i.h);
    return i.h && x && cosmetic(k) && x->kind==k && wd_kind_of(i.h)==k &&
        wd_fits_sex(x->sex,body) && wd_extra_usable(i.h) &&
        !story_body::essential(story_body::place(i.h)) &&
        !std::binary_search(std::begin(zt::CHILD_ITEMS),std::end(zt::CHILD_ITEMS),i.h);
}
Item single(const Row& row, int k)
{
    Item found{};
    for (auto i:row) {
        if (wd_kind_of(i.h)!=k) continue;
        if (!known(i,k) || (found.h && found!=i)) return {};
        found=i;
    }
    return found;
}
void put(Row& row, Item i, int k)
{
    if (!allowed(i,k,0)) return;
    std::erase_if(row,[&](Item old) {
        if (old.h==i.h) return true;
        // Tattoos can share a projection region. Remove only an exact ID
        // above, or an explicitly removed tattoo in the saved profile.
        if (k==ink || wd_kind_of(old.h)!=k || story_body::essential(story_body::place(old.h))) return false;
        return !wd_stack(k) || wd_share_place(wd_places(i.h),wd_places(old.h));
    });
    row.push_back(i);
}
struct Baseline {
    uintptr_t actor=0;
    uint32_t load=0;
    Row initial;
    uint32_t who=0;
    void observe(uintptr_t p,uint32_t generation,const Row& row,uint32_t owner=0) {
        if (p && (actor!=p || load!=generation || who!=owner)) *this={p,generation,row,owner};
    }
    Row preview(uintptr_t p,uint32_t generation,const Row& incoming,Row selected,const WearSet& saved,uint32_t owner=0) const {
        if (who!=owner || !p || p!=actor || load!=generation || selected.empty()) return selected;
        auto novel=[&](Item i,int k) {
            if (!i.h) return false;
            // A purchased style may already be in the first native outfit
            // after loading. Prefer the pre-edit baseline when available.
            const auto b=saved.base.find(k);
            if (saved.has(k) && b!=saved.base.end() && !b->second.empty())
                return std::find(b->second.begin(),b->second.end(),i)==b->second.end();
            return std::find(initial.begin(),initial.end(),i)==initial.end();
        };
        for (int k:singles) {
            const Item i=single(incoming,k);
            if (novel(i,k)) put(selected,i,k);
        }
        for (auto i:incoming) {
            const int k=wd_kind_of(i.h);
            if (k>=makeup && k<=ink && known(i,k) && novel(i,k) &&
                (k!=ink || !wd_item_in(saved.tattoo_off,i.h))) put(selected,i,k);
        }
        return selected;
    }
};
// Read only the native cosmetics rows. No alternate-body, face, previous
// wardrobe, clothing, or in-progress editor state is shared with a companion.
struct Profile {
    WearSet picks;
    int body=0;
    // Keep streaming references alive even after the game takes ownership
    // of clothing. Never issue a model request inside a dress callback.
    bool resident() const {
        if (!wd_hold_set(picks)) return false;
        for (const auto& [k,items]:picks.kinds) for (auto i:items) {
            const auto* x=wd_extra(i.h);
            if (!x && !g_wd_extra_done && !wd_find(i.h)) return false;
            if (!x || x->kind!=k || !x->model || !wd_fits_sex(x->sex,body)) continue;
            const auto it=g_wd_owner.find(x->model);
            if (it==g_wd_owner.end() || !it->second.in || !wd_extra_usable(i.h)) return false;
        }
        return true;
    }
    bool clear(int k) const {
        return picks.has(k) && picks.kinds.at(k).empty() && !picks.partial(k) && wd_can_none(k);
    }
    bool removals_hold(const Row& shown) const {

        return std::none_of(shown.begin(),shown.end(),[&](Item i) {
            const int k=wd_kind_of(i.h);
            return wd_item_in(picks.tattoo_off,i.h) || (cosmetic(k) && clear(k) && allowed(i,k,body));
        });
    }
    void read(FILE* file) {
        modmee::Document document;
        document.read_stream(file,WD_N);
        read(document);
    }
    void read(const modmee::Document& document) {
        WearSet decoded;
        for (const auto& row:document.lines) wd_read_line(row.c_str(),decoded);
        picks={};
        for (auto& [k,v]:decoded.kinds) if (cosmetic(k)) {
            picks.kinds.emplace(k,std::move(v));
            if (decoded.base.count(k)) picks.base.emplace(k,std::move(decoded.base.at(k)));
        }
        picks.tattoo_off=std::move(decoded.tattoo_off);
    }
    Row companion(Row selected,const Row& native,bool gameOwned=true) const {
        for (int k:singles) {
            if (clear(k)) {
                std::erase_if(selected,[&](Item i){ return allowed(i,k,body); });
            } else if (picks.has(k)) {
                const auto& v=picks.kinds.at(k);
                if (v.size()==1 && allowed(v.front(),k,body)) put(selected,v.front(),k);
            } else {
                const auto i=single(native,k);
                if (i.h && allowed(i,k,body)) put(selected,i,k);
            }
        }
        for (int k:stacks) {
            if (clear(k)) {
                std::erase_if(selected,[&](Item i){return allowed(i,k,body);});
                continue;
            }
            if (k==ink) std::erase_if(selected,[&](Item i){return wd_item_in(picks.tattoo_off,i.h);});
            for (auto i:native)
                if (known(i,k) && allowed(i,k,body) && (k!=ink || !wd_item_in(picks.tattoo_off,i.h)))
                    put(selected,i,k);
            if (picks.has(k)) for (auto i:picks.kinds.at(k))
                if (allowed(i,k,body)) put(selected,i,k);
        }
        // Only a known game replacement outside the recorded baseline
        // can take precedence over an explicit selection after a switch.
        if (!gameOwned) return selected;
        for (const auto& [k,prior]:picks.base) {
            if (prior.empty() || k==ink || clear(k)) continue;
            auto changed=[&](Item item) {
                if (allowed(item,k,body) && known(item,k) &&
                    std::find(prior.begin(),prior.end(),item)==prior.end() &&
                    !wd_item_in(picks.kinds.at(k),item.h)) put(selected,item,k);
            };
            if (wd_stack(k)) {
                for (auto item:native) changed(item);
            } else if (auto item=single(native,k);item.h) changed(item);
        }
        return selected;
    }
};
// The played body can lose private pieces when their owners stream out.
// Derive a repair from explicit edits only. A new salon choice, another
// variant, or an occupied unrelated slot always wins over an old pick.
struct Recovery {
    Profile saved;
    uintptr_t actor=0;
    uint32_t who=0,load=0,edit=0;
    double next=0;
    bool ready=false;
    void refresh(uintptr_t p,uint32_t w,uint32_t gen,uint32_t revision,int body,const WearSet& set) {
        if (actor==p && who==w && load==gen && edit==revision && saved.body==body) return;
        *this={};
        actor=p; who=w; load=gen; edit=revision; saved.body=body;
        for (const auto& [k,row]:set.kinds) {
            if (!cosmetic(k) || row.empty()) continue;
            for (auto i:row) {
                if (wd_find(i.h)) continue; // public catalogue picks use the normal wardrobe
                saved.picks.kinds[k].push_back(i);
            }
        }
    }
    bool active() const { return !saved.picks.kinds.empty(); }
    bool poll(double now) {
        if (!active() || (now<next && now>=next-2)) return false;
        next=now+2;
        const bool previous=ready;
        ready=saved.resident();
        return previous!=ready;
    }
    bool restore(Row& row,const WearSet& set,const Row& native) const {
        if (!ready || row.empty()) return false;
        bool changed=false;
        for (const auto& [k,picks]:saved.picks.kinds) for (auto i:picks) {
            if (!allowed(i,k,saved.body) || contains(row,i.h) || wd_item_in(set.tattoo_off,i.h)) continue;
            const auto baseline=[&](Item item) {
                for (const auto* map:{&set.base,&set.was}) {
                    auto it=map->find(k);
                    if (it!=map->end() && std::find(it->second.begin(),it->second.end(),item)!=it->second.end())
                        return true;
                }
                return false;
            };
            if (wd_stack(k) && set.was.count(k) && wd_item_in(set.was.at(k),i.h)) continue;
            auto conflicts=[&](Item other) {
                const int kind=wd_kind_of(other.h);
                if (k==cut && (kind==17 || kind==18 || kind==19)) return true;
                if (kind!=k) return false;
                if (other.h==i.h) return other.v!=i.v;
                if (k==ink) return false;
                if (wd_stack(k) && !wd_share_place(wd_places(i.h),wd_places(other.h))) return false;
                return !baseline(other);
            };
            if (std::any_of(row.begin(),row.end(),conflicts) ||
                std::any_of(native.begin(),native.end(),conflicts)) continue;
            put(row,i,k);
            changed=true;
        }
        return changed;
    }
};
} // namespace story_style
