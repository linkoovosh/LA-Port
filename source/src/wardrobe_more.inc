// Collect unlisted pieces without trying anything on a character. The running
// table is authoritative. Additional measured IDs still need a successful
// round trip in an empty outfit. Request the base state and check the item
// identity on readback, as the game can normalize the state.
struct WdLibraryEntry {
    uint32_t h, slot;
    const char* name = nullptr;
    uint8_t featured = 0;
    int kind = -1;
};
#include "wardrobe_index.inc"
constexpr uint32_t WD_MASK = 0x7505EF42u, WD_WRAP = 0xBF718B3Au, WD_BAND = 0xB8F8D0AEu, WD_PIGMENT = 0x83BC550Au;
int wd_library_group(uint32_t sl)
{
    return sl == WD_MASK ? 0 : sl == WD_WRAP ? 1 : sl == WD_BAND ? 2 : sl == WD_PIGMENT ? 3 : -1;
}
struct WdLibrary {
    bool started = false, retried = false;
    size_t next = 0, owner = 0, candidate = 0, liveSize = 0;
    uint32_t resume = 0;
    bool scanning = false, prepared = false;
    std::unordered_set<uint32_t> skip, protectedSlots;
    std::vector<WdLibraryEntry> pending, accepted;
    size_t refused = 0, empty = 0, incomplete = 0, identity = 0, unmapped = 0;
    size_t counts[4] = {};  // original mask and pigment groups only
};
WdLibrary g_wd_library;
bool wd_library_tick(int budget, WdSlice slice = {})
{
    auto& r = g_wd_library;
    if (!r.prepared) {
        auto& skip = r.skip;
        auto& protected_slots = r.protectedSlots;
        if (!r.started) {
            r.started = true;
            const size_t n = g_wd_slot.size() + std::size(WD_LIBRARY);
            skip.reserve(n + std::size(pp::PIECES));
            r.pending.reserve(n);
            skip.insert(WD_LUCIA_HAIR);
            skip.insert(0x764295ABu);  // empty parent for the mascot family
        }
        while (r.owner < std::size(pp::PIECES)) {
            if (slice.expired()) return false;
            skip.insert(pp::PIECES[r.owner++].h);
        }
        if (!r.scanning) {
            auto protect = [&](const auto& ids) {
                for (const auto h : ids)
                    if (const auto sl = wd_slot(h)) protected_slots.insert(sl);
            };
            protect(zt::HEADS);
            protect(zt::BODY_UPPER);
            protect(zt::BODY_LOWER);
            protect(zt::BARE_LAYERS);
            protect(zt::PUBIC);
            r.scanning = true;
        }
        auto consider = [&](WdLibraryEntry e) {
            if (!e.h || !e.slot || protected_slots.count(e.slot) || skip.count(e.h) || wd_find(e.h) ||
                g_wd_item_piece.count(e.h) || in(zt::CHILD_ITEMS, e.h) || in(zt::HEADS, e.h) ||
                is_body_mesh(e.h) || in(zt::BARE_LAYERS, e.h) || in(zt::PUBIC, e.h))
                return;
            skip.insert(e.h);
            const auto live = g_wd_slot.find(e.h);
            if (live != g_wd_slot.end() && live->second != e.slot)
                return;
            const int group = wd_library_group(e.slot);
            if (group >= 0)
                e.kind = group == 3 ? 32 : 19;
            else {
                // Use only slots classified by the wardrobe. Respect the existing
                // appearance-page tie breaker for makeup, nails and tattoos.
                const auto mapped = g_wd_slot_kind.find(e.slot);
                if (mapped == g_wd_slot_kind.end()) {
                    ++r.unmapped;
                    return;
                }
                e.kind = live == g_wd_slot.end() ? mapped->second : wd_kind_of(e.h);
                if (e.kind < 0 || e.kind >= WD_N || (e.kind == 30 && e.slot != 0xCB9390D3u) || e.kind == 42)
                    return;
            }
            r.pending.push_back(e);
        };
        while (r.candidate < std::size(WD_LIBRARY)) {
            if (slice.expired()) return false;
            consider(WD_LIBRARY[r.candidate++]);
        }
        // Retain a key, never an iterator across ticks. A slot refresh can
        // rehash the table. Revisit on growth and deduplicate with skip.
        auto it = r.resume && r.liveSize == g_wd_slot.size() ? g_wd_slot.find(r.resume) : g_wd_slot.begin();
        r.liveSize = g_wd_slot.size();
        for (; it != g_wd_slot.end(); ++it) {
            const auto [h, sl] = *it;
            if (slice.expired()) {
                r.resume = h;
                return false;
            }
            // Only use these labels when the current game supplies the matching item and slot.
            const char* name = nullptr;
            if (h == 0x7FE398DAu && sl == 0xCB9390D3u) name = "Chase Fox tail";
            if (h == 0x23A0040Fu && sl == 0xEABE0032u) name = "Apex Lioness paws";
            if (h == 0x8C896B7Au && sl == 0xD7C6BADDu) name = "Apex Lioness feet";
            consider({h, sl, name});
        }
        r.prepared = true;
        r.accepted.reserve(r.pending.size());
    }
    // Retire the large temporary set in slices too.
    while (!r.skip.empty()) {
        if (slice.expired()) return false;
        r.skip.erase(r.skip.begin());
    }
    while (budget-- > 0 && r.next < r.pending.size() && !slice.expired()) {
        const auto& e = r.pending[r.next];
        const uint32_t c = coll_new();
        if (!coll_valid(c))
            return false;
        bool accepted = false;
        if (coll_insert(c, e.h, WD_BASE)) {
            bool complete = false;
            const auto a = coll_items(c, &complete);
            if (!complete && !r.retried) {
                r.retried = true;
                coll_release(c);
                return false;
            }
            if (!complete) ++r.incomplete;
            else if (a.empty()) ++r.empty;
            else if (a.size() != 1 || a.front().h != e.h) ++r.identity;
            else accepted = true;
        } else ++r.refused;
        coll_release(c);
        if (accepted) {
            r.accepted.push_back(e);
            if (const int group = wd_library_group(e.slot); group >= 0)
                ++r.counts[group];
        }
        if (e.featured)
            logf("mask library: %s %08x, live slot %08x, scratch %s", e.name, e.h, wd_slot(e.h), accepted ? "accepted" : "refused");
        ++r.next;
    }
    return r.next == r.pending.size();
}
std::string wd_library_label(const WdLibraryEntry& e)
{
    const char* base = e.name ? e.name : e.slot == WD_MASK ? "Full mask" : e.slot == WD_WRAP ? "Face cover" :
                       e.slot == WD_BAND ? "Head wrap" : e.slot == WD_PIGMENT ? "Hair tint" :
                       e.slot == 0x9EE0C21Au ? "Duffel bag" : e.slot == 0xA0D27180u ? "Backpack" :
                       e.slot == 0xCB9390D3u ? "Belt attachment" :
                       WD_SHORT[e.kind];
    char label[80];
    snprintf(label, sizeof label, "%s %08X", base, e.h);
    return label;
}
