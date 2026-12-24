// The game can send an entire stale appearance for one change on the Items
// wheel. Never learn that list as an original or copy anatomy from it.
namespace wheel {
using Row = std::vector<Item>;
// Headwear, gloves, bags (including parachutes) and body armour. Keep the
// jewellery, clothes and uniform checks independent of these wheel slots.
constexpr int kinds[] = {17,18,19,20,21,26,27,28};
bool gear(int k, uint32_t h)
{
    // Only the belt attachment slot is gear in the mixed "Other" category.
    const bool known = k == 30 ? wd_slot(h) == 0xCB9390D3u :
        std::find(std::begin(kinds),std::end(kinds),k) != std::end(kinds);
    return known && !story_body::essential(story_body::place(h)) &&
           !story_body::identity_piece(story_body::jason,h) &&
           !story_body::identity_piece(story_body::lucia,h);
}
bool accessory(const Item& i) { return gear(wd_kind_of(i.h),i.h); }
Row select(const Row& row, bool accessories)
{
    Row result;
    for (const auto& i : row) {
        const int k = wd_kind_of(i.h);
        if (k >= 0 && k <= 30 && gear(k,i.h) == accessories) result.push_back(i);
    }
    std::sort(result.begin(),result.end(),[](Item a,Item b){return a.h==b.h ? a.v<b.v : a.h<b.h;});
    return result;
}
Row compose(const Row& worn, const Row& incoming, bool mixed=false)
{
    const auto clothes = select(worn,false);
    auto requested = select(incoming,false);
    if (clothes.empty()) return {};
    if (clothes != requested) {
        // After a switch the wheel can include the native shoes that the
        // selected body never wore. Never take them or replace worn shoes.
        auto shoes=[](Item i){return wd_kind_of(i.h)==15;};
        if (!mixed || std::any_of(clothes.begin(),clothes.end(),shoes) ||
            std::none_of(clothes.begin(),clothes.end(),[](Item i){return wd_kind_of(i.h)<15;})) return {};
        requested.erase(std::remove_if(requested.begin(),requested.end(),shoes),requested.end());
        if (clothes!=requested) return {};
    }
    Row result;
    for (const auto& i : worn) if (!accessory(i)) result.push_back(i);
    for (const auto& i : incoming) {
        if (!i.h || in(zt::CHILD_ITEMS,i.h)) return {};
        if (!accessory(i)) continue;
        if (contains(result,i.h)) return {};
        result.push_back(i);
    }
    return result;
}
struct Snapshot {
    uint32_t who=0, load=0, set=0, epoch=0;
    uintptr_t actor=0;
    Row worn;
    bool matches(uint32_t w, uintptr_t p, uint32_t l, uint32_t s, uint32_t e) const {
        return p && actor==p && who==w && load==l && set==s && epoch==e && !worn.empty();
    }
};
} // namespace wheel
