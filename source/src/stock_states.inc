// Keep the original index for streaming, refusals and outfits. Only the
// picker has several rows per ID. Populate once, under the wardrobe lock.
struct WdState {
    uint32_t item, original, state, slot;
    uint64_t owner;
    int kind, sex;
    bool shop;
    std::string caption;
    int family;
};
// Populated before the first tick. Never resize once cards have pointers.
std::vector<WdState> WD_STATES;
std::unordered_map<uint32_t, std::vector<uint32_t>> g_wd_states;
bool wd_state_change(Item from, Item to)
{
    if (from.h != to.h || from.v == to.v) return false;
    const auto it = g_wd_states.find(from.h);
    if (it == g_wd_states.end()) return false;
    const auto& states = it->second;
    auto known = [&](uint32_t v) { return std::find(states.begin(), states.end(), v) != states.end(); };
    return known(from.v) && known(to.v);
}
bool wd_marked(const std::vector<Item>& items, Item pick)
{
    return std::any_of(items.begin(), items.end(), [&](Item i) {
        return i.h == pick.h && (!g_wd_states.count(i.h) || i.v == pick.v);
    });
}
