// ------------------------------------------------------------------------------------------------
// The wardrobe of the editor (owner 12-08/09: "full hair, beard, tattoo, makeup, clothes, and jewellery selection";
// "Everything must persist, and if the user goes to a shop and changes it after that must persist too"; "a legit
// character creator with full story use ... no matter what form we take").
//
// Every piece the editor offers is one of the game's own wardrobe pieces (wardrobe.inc: 6311 named pieces in 43 kinds,
// from VISE / Kerosene, MIT). A catalog piece normally uses its "base" variant
// (read on Jason 12-09: his hair, beard, shirt, trousers and shoes are catalog pieces by their own names), and each
// of the game's pieces takes one place on a body (its slot, read from the game's own list of loaded pieces).
// What was picked is kept per kind (a WearSet): a piece picked replaces what is worn in its place - a person's own
// hair as well as a catalog one - and "None" takes everything in that kind's places off. The set is laid over
// whatever else the body wears (their own look or someone's look): wd_merge. For Lucia and Jason, what they wore in a
// kind before it was first picked is kept too ("<who>'s own" puts it back). Kept in the character's file (Lucia,
// Jason) or the person's file (people of the world):
//   wear <kind> <piece> <piece> ...     the pieces of that kind
//   wear <kind>                         that kind taken off
//   wearoff 38 <piece:variant>          one tattoo explicitly removed, after the wear 38 row
//   wearwas <kind> <piece:variant> ...  what was worn in that kind before (Lucia and Jason)
// Adults only as everywhere: a person gets a set only through the editor, which only lets adults in.
// ------------------------------------------------------------------------------------------------
#include "face_copy.inc"  // Copy face (12-13): another adult's face, laid over whatever the body wears (WearSet::face)
#include "wardrobe.inc"
constexpr int WD_N = static_cast<int>(std::size(wd::CATS));
// kinds that hold several pieces at once (each in its own place): makeup, nails, tattoos, necklaces, watches,
// bracelets, rings, piercings & earrings - a click puts a piece on or takes it off again
#include "core/wardrobe.hpp"
bool g_solo_preview = false;
bool g_stack_clothes = false;
bool wd_additive(int k) { return g_stack_clothes && modmee::wardrobe::clothing(k); }
bool wd_layers(int a,int b) {
    return modmee::wardrobe::layers(a,b) || (a!=b && wd_additive(a) && wd_additive(b));
}
inline bool wd_stack(int k) { return modmee::wardrobe::stack(k); }
// kinds that can be taken off altogether (not hair, its colour, the beard's colour or the eyebrows: a body keeps those)
inline bool wd_can_none(int k) { return k != 31 && k != 32 && k != 34 && k != 35; }
inline bool wd_full_body(int k) { return (modmee::wardrobe::bit(k)&modmee::wardrobe::suits)!=0; }
inline bool wd_top_bottom(int k) { return (modmee::wardrobe::bit(k)&(modmee::wardrobe::tops|modmee::wardrobe::bottoms))!=0; }
// Clothing categories can compete even with distinct physical slots. Resolve
// these alternatives before the game sees the list, independent of item order.
constexpr uint64_t wd_bit(int k) { return modmee::wardrobe::bit(k); }
inline uint64_t wd_alternatives(int k)
{
    return wd_additive(k) ? 0 : modmee::wardrobe::blocked(k);
}
// clothing (jewellery, hair, makeup and tattoos stay on)
inline bool wd_cloth(int k) { return k >= 0 && k < WD_N && wd::CATS[k].group == 0 && !(k >= 22 && k <= 25); }
const wd::Piece* wd_find(uint32_t h)
{
    static const auto idx = [] {
        std::vector<std::pair<uint32_t, uint16_t>> idx;
        idx.reserve(std::size(wd::PIECES));
        for (size_t i = 0; i < std::size(wd::PIECES); ++i)
            idx.emplace_back(wd::PIECES[i].h, static_cast<uint16_t>(i));
        std::sort(idx.begin(), idx.end());
        return idx;
    }();
    const auto it = std::lower_bound(idx.begin(), idx.end(), std::make_pair(h, uint16_t(0)));
    return it != idx.end() && it->first == h ? &wd::PIECES[it->second] : nullptr;
}
// the name of each catalog piece, made once (a piece without a name: its kind and its number in that kind)
const std::string& wd_label(const wd::Piece& p)
{
    // Building one alternate style must not construct every shop label.
    static std::vector<std::string> names(std::size(wd::PIECES));
    static const auto ordinal = [] {
        std::vector<int> out;
        out.reserve(std::size(wd::PIECES));
        int nr[WD_N]{};
        for (const auto& q : wd::PIECES)
            out.push_back(++nr[q.cat < WD_N ? q.cat : 0]);
        return out;
    }();
    const size_t i = static_cast<size_t>(&p - wd::PIECES);
    static const std::string none;
    if (i >= names.size()) return none;
    auto& label = names[i];
    if (label.empty()) {
        const int k = p.cat < WD_N ? p.cat : 0;
        const char* n = p.name < std::size(wd::STR) ? wd::STR[p.name] : "";
        const char* v = p.var && p.var < std::size(wd::STR) ? wd::STR[p.var] : "";
        label = n && *n ? n : std::string(wd::CATS[k].name) + " " + std::to_string(ordinal[i]);
        if (v && *v) label += std::string(" - ") + v;
    }
    return label;
}
// ---- What a catalog piece is in an outfit. A wardrobe piece is a kit: put into an outfit it becomes one or more of the
// game's own pieces (a hair mesh with its colour, a shirt with its parts), and what a body is read to wear are those.
// Each catalog piece is put once into an empty outfit that nobody wears and read back (a few hundred a tick).
constexpr uint32_t WD_BASE = 0x44E21C90u;
#include "stock_states.inc"
// A successful insert with a generic state can still hide exposed skin.
// Resolve at selection, load and merge time, including before slot streaming.
// Preserve explicit shop and outfit variants exactly as selected.
inline Item wd_catalog_item(uint32_t h,uint32_t state=WD_BASE)
{
    if (!state || state == WD_BASE) {
        if (const auto* p = wd_find(h); p && p->style) state = p->style;
    }
    return Item{h,state};
}
inline bool wd_needs_state(Item i) { return wd_catalog_item(i.h,i.v).v != i.v; }
bool wd_repair_present(std::vector<Item>& outfit,Item selected)
{
    auto it=std::find_if(outfit.begin(),outfit.end(),[&](Item i){return i.h==selected.h;});
    if(it==outfit.end() || !wd_needs_state(*it) ||
       std::count_if(outfit.begin(),outfit.end(),[&](Item i){return i.h==selected.h;})!=1)return false;
    it->v=wd_catalog_item(it->h,selected.v).v;
    return true;
}
struct WdKit {
    std::vector<uint32_t> items;  // the game's pieces it becomes (empty: the game does not know it)
};
std::vector<WdKit> g_wd_kits;                             // per catalog piece
std::unordered_map<uint32_t, uint16_t> g_wd_item_piece;  // a game piece -> the first catalog piece it is part of
size_t g_wd_read = 0;                                     // catalog pieces read so far
size_t g_wd_kit_refused = 0, g_wd_kit_empty = 0, g_wd_kit_incomplete = 0;
// Allow a delayed provider one fresh scratch collection on the next tick
// per phase. A persistent fault must not add a frame for every catalog ID.
bool g_wd_kit_retried = false, g_wd_unavailable = false;
bool wd_kits_ready() { return g_wd_read >= std::size(wd::PIECES); }
// No game handle survives a yield. The clock is injectable for offline replays.
struct WdSlice {
    double (*now)() = nullptr;
    double deadline = 0;
    bool expired() const { return now && now() >= deadline; }
};
double wd_ms()
{
    static const double factor = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return 1000.0 / static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) * factor;
}
void wd_kits_tick(int budget, WdSlice slice = {wd_ms, wd_ms() + 2.0})
{
    if (g_wd_unavailable || wd_kits_ready())
        return;
    if (g_wd_kits.empty()) {
        g_wd_kits.resize(std::size(wd::PIECES));
        g_wd_item_piece.reserve(std::size(wd::PIECES) * 2);
    }
    while (budget-- > 0 && g_wd_read < std::size(wd::PIECES) && !slice.expired()) {
        const uint32_t c = coll_new();
        if (!coll_valid(c))
            return;  // no free outfit just now: next tick
        const size_t i = g_wd_read;
        WdKit& k = g_wd_kits[i];
        const auto choice=wd_catalog_item(wd::PIECES[i].h);
        if (coll_insert(c, choice.h, choice.v) || coll_insert(c, choice.h, 0)) {
            bool complete = false;
            const auto items = coll_items(c, &complete);
            if (!complete && !g_wd_kit_retried) {
                g_wd_kit_retried = true;
                coll_release(c);
                return;
            }
            if (!complete) ++g_wd_kit_incomplete;
            else if (items.empty()) ++g_wd_kit_empty;
            else for (const auto& it : items)
                if (it.h && std::find(k.items.begin(), k.items.end(), it.h) == k.items.end())
                    k.items.push_back(it.h);
        } else ++g_wd_kit_refused;
        coll_release(c);
        ++g_wd_read;
        for (uint32_t h : k.items)
            g_wd_item_piece.emplace(h, static_cast<uint16_t>(i));
    }
    // Avoid a second full catalogue traversal for diagnostics on the final tick.
    if (wd_kits_ready())
        logf("wardrobe: %zu catalog pieces read, %zu unique game pieces", g_wd_read, g_wd_item_piece.size());
}
// ---- The place each of the game's pieces takes on a body (its slot, as the game's own list of loaded pieces keeps it):
// a piece picked replaces what is worn in the same place, and nothing else. Read once, a part each tick, from the
// game's list for the human body (COutfitManager item catalog 0; read only - VISE notes, MIT).
std::unordered_map<uint32_t, uint32_t> g_wd_slot;  // game piece -> its place
uint32_t g_wd_slot_at = 0;
bool g_wd_refresh_failed = false;
bool g_wd_slots_done = false;
size_t g_wd_group_fail = 0, g_wd_slot_fail = 0, g_wd_initial_slots = 0;
// A whole look can stream its private head, hat and glasses after the
// initial scan. Fill the gaps in batches. Keep known slots usable throughout.
bool g_wd_refresh = false;
void wd_refresh_equipped(const std::vector<Item>& worn)
{
    if (!g_wd_slots_done || g_wd_refresh || g_wd_unavailable) return;
    static std::unordered_set<uint32_t> checked;
    for (const auto& i : worn)
        if (i.h && !g_wd_slot.count(i.h) && checked.insert(i.h).second)
            g_wd_refresh = true;
    if (g_wd_refresh) g_wd_slot_at = 0;
}
void wd_slots_tick(uint32_t budget, WdSlice slice = {})
{
    if (g_wd_unavailable || (g_wd_slots_done && !g_wd_refresh))
        return;
    // Never mix two backing tables across a yield. Keep refresh deltas
    // private until every group has been read. Enrichment can add other
    // entries to g_wd_slot during the scan, so never replace that map on refresh.
    struct Source {
        uintptr_t cats, dense, groups;
        uint32_t count, groupCount;
        bool operator==(const Source&) const = default;
    };
    static Source source{};
    static decltype(g_wd_slot) pending;
    static size_t badGroups = 0, badSlots = 0;
    static bool retried = false;
    uintptr_t cats = 0, dense = 0, groups = 0;
    uint32_t cnt = 0, ngroups = 0;
    uint8_t ready = 0;
    if (!rd(g_base + 0x0AB566C0, cats) || !cats || !rd(cats + 0x0C, cnt) || !rd(cats + 0x10, dense) || !rd(cats + 0x18, ngroups) || !rd(cats + 0x20, groups) ||
        !rd(cats + 0x28, ready) || ready != 1 || !dense || !groups || !ngroups || ngroups > 200000 || !cnt || cnt > 1000000) {
        g_wd_slot_at = 0;
        if (g_wd_refresh) {
            g_wd_refresh = false;
            g_wd_refresh_failed = true;
            logf("wardrobe: refresh unavailable, kept known slots");
        }
        return;  // wait for the initial provider
    }
    const Source current{cats, dense, groups, cnt, ngroups};
    if (!g_wd_slot_at || source != current) {
        source = current;
        g_wd_slot_at = 0;
        badGroups = badSlots = 0;
        pending.clear();
        if (!g_wd_refresh) pending.reserve(cnt);
    }
    uint8_t g[0xD0];
    for (; budget > 0 && g_wd_slot_at < ngroups && !slice.expired(); --budget, ++g_wd_slot_at) {
        if (!safe_read(groups + size_t(g_wd_slot_at) * 0xD0, g, sizeof g)) {
            ++badGroups;
            continue;
        }
        for (int k = 0; k < 16; ++k) {
            if (g[k] >= 0x80)
                continue;
            uint32_t h = 0, idx = 0, slot = 0;
            memcpy(&h, g + 0x10 + k * 12, 4);
            memcpy(&idx, g + 0x10 + k * 12 + 4, 4);
            if (!h) continue;
            if (idx >= cnt || !rd(dense + size_t(idx) * 0x58 + 0x18, slot) || !slot) {
                ++badSlots;
                continue;
            }
            const auto old = g_wd_slot.find(h);
            if (!g_wd_refresh || old == g_wd_slot.end() || old->second != slot)
                pending[h] = slot;
        }
    }
    if (g_wd_slot_at >= ngroups) {
        if (g_wd_refresh) {
            g_wd_refresh_failed = badGroups || badSlots;
            if (g_wd_refresh_failed) {
                logf("wardrobe: refresh incomplete (%zu groups, %zu slots), kept known slots", badGroups, badSlots);
                g_wd_refresh = false;
                return;
            }
            for (const auto& [h, slot] : pending) g_wd_slot[h] = slot;
        } else {
            if ((badGroups || badSlots || pending.empty()) && !retried) {
                retried = true;
                g_wd_slot_at = 0;
                return;
            }
            g_wd_group_fail = badGroups;
            g_wd_slot_fail = badSlots;
            if (pending.empty()) {
                g_wd_unavailable = true;
                logf("wardrobe: no readable slots, indexing stopped");
                return;
            }
            g_wd_slot.swap(pending);
            g_wd_initial_slots = g_wd_slot.size();
        }
        g_wd_slots_done = true;
        g_wd_refresh = false;
        logf("wardrobe: the places of %zu game pieces read (%u groups)", g_wd_slot.size(), ngroups);
    }
}
uint32_t wd_slot(uint32_t h)
{
    const auto it = g_wd_slot.find(h);
    return it == g_wd_slot.end() ? 0 : it->second;
}
// the catalog piece a worn game piece belongs to (nullptr: none, or not read yet)
const wd::Piece* wd_piece_of_item(uint32_t h)
{
    if (const wd::Piece* p = wd_find(h))
        return p;
    const auto it = g_wd_item_piece.find(h);
    return it == g_wd_item_piece.end() ? nullptr : &wd::PIECES[it->second];
}

// ---- Kinds and places. Each of the game's pieces takes one place (slot) on a body; a catalog piece that is a kit (a
// beard: its beard and stubble parts) takes the places of its parts. Each place belongs to the first catalog kind seen
// in it (T-shirts and shirts can share one: one of them at a time).
std::unordered_map<uint32_t, int> g_wd_slot_kind;  // place -> kind
std::vector<std::vector<uint32_t>> g_wd_kind_slots;  // kind -> its places
// the places a piece takes (none known: empty)
std::vector<uint32_t> wd_places(uint32_t h)
{
    std::vector<uint32_t> v;
    if (const uint32_t sl = wd_slot(h))
        v.push_back(sl);
    if (const wd::Piece* p = wd_find(h)) {
        const size_t i = static_cast<size_t>(p - wd::PIECES);
        if (i < g_wd_kits.size())
            for (uint32_t x : g_wd_kits[i].items)
                if (const uint32_t sl = x != h ? wd_slot(x) : 0; sl && std::find(v.begin(), v.end(), sl) == v.end())
                    v.push_back(sl);
    }
    return v;
}
bool wd_share_place(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b)
{
    for (uint32_t x : a)
        if (std::find(b.begin(), b.end(), x) != b.end())
            return true;
    return false;
}
// Slots with no loaded shop piece to teach the editor their category. Only fill gaps.
void wd_more_places()
{
    auto add = [](uint32_t slot, int kind) {
        if (g_wd_slot_kind.emplace(slot, kind).second)
            g_wd_kind_slots[kind].push_back(slot);
    };
    add(0x485EE834u, 5);   // vests
    add(0xEABE0032u, 26);  // gloves
    add(0xA0D27180u, 27);  // backpacks
    add(0x9EE0C21Au, 27);  // duffels
    add(0xF8BB65BEu, 28);  // body armour
    add(0xCB9390D3u, 30);  // beltattachments, kept separate from bags
    // Additional named tattoo slots, verified by hashing their native names.
    for (uint32_t slot : {
             0xABB2213Bu, 0xFD51EE81u, 0x69057228u, 0x9AB1C4DEu, 0xF3A56B84u,  // arms
             0x8EC4F0AAu, 0x78925E45u, 0xDB2820CBu, 0xE85F0996u, 0x766EF65Au,  // back, upper body
             0x9F28E232u, 0x5969339Cu, 0x0FE62D1Bu, 0xA34E73FAu, 0xF969C61Bu,  // hip, collar, face
             0xEB4099EEu, 0x66DFDB06u, 0xED13B364u, 0xF1BA7686u,              // head, legs, neck
             0x1F1E163Bu, 0xFDE1C3B3u, 0xE9E4A2EBu, 0xC7950F0Fu})             // stomach, torso
        add(slot, 38);
}
void wd_places_build(WdSlice slice = {})
{
    if (!g_wd_kind_slots.empty() || !g_wd_slots_done || !wd_kits_ready())
        return;
    // Other systems use a non-empty kind table as a readiness signal. Build
    // privately in the original order, own slots first and then kit parts.
    static decltype(g_wd_slot_kind) kinds;
    static decltype(g_wd_kind_slots) slots(WD_N);
    static int pass = 0;
    static size_t next = 0;
    for (; pass < 2; ++pass, next = 0) {
        while (next < std::size(wd::PIECES)) {
            if (slice.expired()) return;
            const auto& p = wd::PIECES[next++];
            if (p.cat >= WD_N) continue;
            const uint32_t own = wd_slot(p.h);
            for (uint32_t sl : wd_places(p.h)) {
                if ((pass == 0) != (sl == own)) continue;
                kinds.emplace(sl, p.cat);
                auto& v = slots[p.cat];
                if (std::find(v.begin(), v.end(), sl) == v.end()) v.push_back(sl);
            }
        }
    }
    g_wd_slot_kind.swap(kinds);
    g_wd_kind_slots.swap(slots);
    wd_more_places();
    logf("wardrobe: %zu places classified", g_wd_slot_kind.size());
}
// the kind the Z-ROX appearance pages give a game piece (-1: none of the wardrobe's, or not on those pages)
int wd_kind_by_page(uint32_t h)
{
    switch (appear_sub(h)) {
    case 0: return 31;                                            // hair styles
    case 1: return 32;                                            // hair colour
    case 3: case 5: return 33;                                    // beards, moustaches
    case 4: case 6: case 8: return 34;                            // their colours, the eyebrows' colour
    case 7: return 35;                                            // eyebrows
    case 11: case 12: case 13: case 14: case 15: case 16: case 17: return 36;  // makeup
    case 18: case 19: return 37;                                  // nails
    case 20: case 21: case 22: case 23: return 38;                // tattoos
    case 26: return 41;                                           // chest hair
    case 45: return 40;                                           // grills
    default: return -1;
    }
}
// the kind of a worn piece: a catalog piece by its own kind; another (a person's own hair, a look's beard) by its
// place, else by its appearance page; -1: none of the wardrobe's kinds.
// ui1 (12-11, owner: "makeup menu is attached to tattoo"): makeup, nails and tattoos are skin layers, and a place of
// theirs can be shared - a person's tattoo whose place a makeup piece took first was filed as makeup (and offered on
// the Makeup page, and taken off with "None" there). Between those three kinds the appearance page, where it knows the
// piece, wins over the place.
std::unordered_set<uint32_t> g_wd_mask_ids;  // unlisted wraps can share a slot with named hats
int wd_kind_of(uint32_t h)
{
    if (const wd::Piece* p = wd_find(h))
        return p->cat;
    if (g_wd_mask_ids.count(h))
        return 19;
    if (const uint32_t sl = wd_slot(h)) {
        const auto it = g_wd_slot_kind.find(sl);
        if (it != g_wd_slot_kind.end()) {
            const int k = it->second;
            if (k >= 36 && k <= 38)
                if (const int pk = wd_kind_by_page(h); pk >= 36 && pk <= 38 && pk != k)
                    return pk;
            return k;
        }
    }
    return wd_kind_by_page(h);
}
// A hair style the game's barbers and salons sell: a catalog Hairstyle, or the hair piece one becomes on a body (not
// its colour part). In the game's own outfit of a played character it is a choice made in the game (look_sub,
// plugin.cpp; the look's own pieces and Lucia's stock hair are told apart there). Lucia's own hair is not in the
// catalog. Known at once for a catalog piece; for the piece one becomes on a body once the kits and places are read.
bool wd_shop_hair(uint32_t h)
{
    const wd::Piece* p = wd_piece_of_item(h);
    return p && p->cat == 31 && wd_kind_of(h) == 31;
}
// ---- People's own pieces (12-10: "we need all items in the game, protag and NPC"; "doesn't let me use lucia hair at
// all"). The catalog holds the 6311 pieces the game's shops know by name. What the people of the game wear besides -
// their hair, beards, clothes, jewellery - is in people_pieces.inc (read in the game from every adult of the people
// list, one outfit each; heads, bodies and skin left out) and is offered in the same lists, named after the person
// ("Vicky's hair"), with Lucia's own hair, the one piece of hers the catalog lacks. The game knows such a piece only
// while that person's model with their outfit is in memory: asked for while a set holds one (wd_hold_set, wear_ui.inc).
// Adults only as everywhere: the list is made from people on ADULT_MODELS, and checked again when it is built.
#include "people_pieces.inc"
struct WdExtra {
    uint32_t h = 0, v = 0;
    int kind = -1;
    uint8_t sex = 0;     // the catalog's way: 1 men, 2 women, 0 anyone
    uint64_t model = 0;  // whose it is
    std::string label, low;
    uint8_t featured = 0;  // zero for ordinary items
    const WdState* stock = nullptr;
    std::string title;  // for alternate rows, separate from their state caption
    bool cut = false;   // LinkoArts (fork): whose body it is cut for is known (its mesh is a named piece's: core/make.hpp)
    int like = -1;      // ... and that piece of the catalogue
    int nth = 0;        // ... and which of its unnamed colours this is (1, 2 ...)
    bool back = false;  // a favorite put back from an earlier session, not asked for yet (wardrobe_kept.inc)
};
modmee::make::Index g_wd_make;
// The first state of every piece the game has in memory now. False: more next tick.
bool wd_make_tick(WdSlice slice)
{
    static uint32_t at = 0, count = 0;
    static uintptr_t table = 0;
    static bool done = false;
    if (done) return true;
    uintptr_t cats = 0, dense = 0;
    uint32_t cnt = 0;
    if (!rd(g_base + 0x0AB566C0, cats) || !cats || !rd(cats + 0x0C, cnt) || !rd(cats + 0x10, dense) || !dense || !cnt || cnt > 1000000) return done = true;
    if (dense != table || cnt < count) at = 0, g_wd_make.clear();
    table = dense, count = cnt;
    for (; at < cnt; ++at) {
        if (slice.expired()) return false;
        uint8_t rec[0x20], state[0x18];
        if (!safe_read(dense + size_t(at) * 0x58, rec, sizeof rec)) continue;
        uint32_t h = 0, states = 0;
        uint64_t first = 0;
        modmee::make::Entry e;
        memcpy(&h, rec, 4), memcpy(&states, rec + 8, 4), memcpy(&first, rec + 0x10, 8), memcpy(&e.place, rec + 0x18, 4);
        if (!h || !states || states > 64 || first < 0x10000 || !safe_read(static_cast<uintptr_t>(first), state, sizeof state)) continue;
        memcpy(&e.mesh, state + 8, 8), memcpy(&e.picture, state + 0x10, 8);
        g_wd_make.of[h] = e;
    }
    logf("wardrobe: what %zu of %u game pieces are made of", g_wd_make.of.size(), cnt);
    return done = true;
}
std::vector<WdExtra> g_wd_extra;                       // made once the places are known (wd_extra_build, wear_ui.inc)
std::unordered_map<uint32_t, uint32_t> g_wd_extra_of;  // piece -> its entry
std::vector<std::vector<uint32_t>> g_wd_extra_kind;    // kind -> its entries, by name
bool g_wd_extra_done = false;
constexpr uint32_t WD_LUCIA_HAIR = 0x02B84EE7u;  // Lucia's stock hair style
const WdExtra* wd_extra(uint32_t h)
{
    const auto it = g_wd_extra_of.find(h);
    return it == g_wd_extra_of.end() ? nullptr : &g_wd_extra[it->second];
}
// The item definition may not be resident yet. Only named catalogue
// garments and entries admitted by the wardrobe are evidence of clothing.
bool wd_recorded_clothing(uint32_t h)
{
    if (const auto* p = wd_find(h))
        return p->cat <= 29;
    const auto* x = wd_extra(h);
    return x && x->kind >= 0 && x->kind <= 29;
}
// The game takes a put-on whole or not at all, and a person's own piece only while its owner is in memory (some not
// even then: a piece of another outfit of theirs). One such piece must not keep the rest of a set off the body: a
// piece the game refuses is left out of every set for a while (wd_merge), then tried again.
// (All of this under the dress gate's lock, as every put-on of the mod's: the tick holds it, the gate takes it.)
//
// Only a refusal that says something about the piece counts (second review, 12-10):
//  - of a put-on that must go on whole with a wardrobe set in it (WdPut::ask, the gate's outfits, a person's set, the
//    whole look) - not of any put-on of the mod's (a person's own pieces given back while their model leaves memory
//    are refused as a matter of course);
//  - while a set holds the piece's owner (wd_hold_set asked for it in the last 30 s);
//  - not while it is left out already (the time is not pushed on by other refusals).
// An owner that comes into memory ends the wait of its pieces refused while it was out (a set just picked: the keeper
// waits up to 9 s for the owner, the gate and the whole look cannot - they go on without the piece until then).
// A piece refused again right after its wait is left out twice as long each time (1, 2, 4, 8, 16 min): one refused
// put-on at those times, no more.
struct WdOwner {
    double since = 0;    // waited for since then (anew after the hold was let go)
    double last = -100;  // a set last asked for it then
    bool in = false;     // in memory then
};
// LinkoArts (fork): the owner of a worn piece that no list names (a glove of somebody's second outfit): found once by
// asking people into memory one after another until the game takes the piece (wd_whose_tick, wear_ui.inc).
constexpr uint32_t WD_PLAIN = 0xFFFFFFFF;  // the model asked for as a script asks: without an outfit
struct WdWhose {
    uint64_t model = 0;
    uint32_t kit = 0;
};
std::map<uint32_t, WdWhose> g_wd_whose;
uint32_t g_wd_whose_gen = 0;    // one more each time a lost piece can go on again
std::set<uint32_t> g_wd_lost;  // refused, and nobody is known to have them: to be looked for
bool wd_in_set(uint32_t h);    // wear_ui.inc: is it picked in the set worn now
std::map<uint64_t, WdOwner> g_wd_owner;  // the owners of people's own pieces in the sets, as wd_hold_set saw them (tick only)
struct WdOff {
    double until = 0;       // left out until then
    bool said = false;      // told in the log for this time
    bool owner_in = false;  // refused with its owner in memory: the owner's coming in does not end the wait
    int n = 0;              // times in a row
};
std::map<uint32_t, WdOff> g_wd_extra_off;  // people's own pieces the game refused (at most one entry a piece)
void wd_extra_refused(uint32_t h)
{
    const WdExtra* x = wd_extra(h);
    // LinkoArts (fork): a piece of the set that is in no list is left out alone as well, never the whole set with it
    if (!x && (!g_wd_extra_done || !wd_in_set(h)))
        return;
    const auto whose = g_wd_whose.find(h);
    const uint64_t owner = x && x->model ? x->model : whose != g_wd_whose.end() ? whose->second.model : 0;
    bool in = x != nullptr;
    if (owner) {
        const auto ow = g_wd_owner.find(owner);
        if (ow == g_wd_owner.end() || g_now - ow->second.last > 30.0)
            return;  // in no set now
        in = ow->second.in;
        if (in && !(x && x->model))
            g_wd_whose.erase(whose), g_wd_lost.insert(h);  // not theirs after all
    } else if (wd_in_set(h))
        in = false, g_wd_lost.insert(h);
    WdOff& o = g_wd_extra_off[h];
    if (g_now < o.until)
        return;
    if (g_now > o.until + 120.0)
        o.n = 0;  // it went on in between
    o.until = g_now + 60.0 * (1 << std::min(o.n, 4));
    ++o.n;
    o.owner_in = in, o.said = false;
}
void wd_owner_in(uint64_t model)  // an owner came into memory: its pieces refused while it was out are tried again now
{
    for (auto& [h, o] : g_wd_extra_off) {
        const WdExtra* x = wd_extra(h);
        const auto whose = g_wd_whose.find(h);
        const uint64_t owner = x && x->model ? x->model : whose != g_wd_whose.end() ? whose->second.model : 0;
        if (!o.owner_in && owner == model && g_now < o.until)
            o.until = g_now;
    }
}
bool wd_extra_usable(uint32_t h)
{
    if (g_wd_extra_off.empty())
        return true;
    const auto it = g_wd_extra_off.find(h);
    return it == g_wd_extra_off.end() || g_now >= it->second.until;
}
// A row of a wardrobe list names its piece by one number: a catalog piece by its index, a person's own piece by
// WD_XARG + its entry.
constexpr int WD_XARG = 1 << 20;
inline bool wd_arg_extra(int a) { return a >= WD_XARG && a - WD_XARG < static_cast<int>(g_wd_extra.size()); }
inline bool wd_arg_ok(int a) { return (a >= 0 && a < static_cast<int>(std::size(wd::PIECES))) || wd_arg_extra(a); }
inline int wd_arg_kind(int a) { return wd_arg_extra(a) ? g_wd_extra[static_cast<size_t>(a - WD_XARG)].kind : wd::PIECES[a].cat; }
inline Item wd_arg_item(int a)
{
    if (wd_arg_extra(a))
        return Item{g_wd_extra[static_cast<size_t>(a - WD_XARG)].h, g_wd_extra[static_cast<size_t>(a - WD_XARG)].v};
    return wd_catalog_item(wd::PIECES[a].h);
}
inline const std::string& wd_arg_label(int a) { return wd_arg_extra(a) ? g_wd_extra[static_cast<size_t>(a - WD_XARG)].label : wd_label(wd::PIECES[a]); }
// fits the body: sex 1 a woman's body, 2 a man's, 0 not known; the piece's 1 men, 2 women, 0 anyone
inline bool wd_fits_sex(uint8_t piece_sex, int sex) { return piece_sex == 0 || sex == 0 || (sex == 2 && piece_sex == 1) || (sex == 1 && piece_sex == 2); }
// is a worn piece in kind k (its own kind, or in one of k's places)
bool wd_in_kind(int k, uint32_t h)
{
    const int kind = wd_kind_of(h);
    if (kind == k)
        return true;
    // None applies to the category, not every category sharing one of
    // its slots (pants/leggings, shorts/swimwear, shirts/sweatshirts).
    // Real replacements still resolve their occupied slots in wd_merge.
    if (wd_layers(kind,k) || (wd_top_bottom(kind) && wd_top_bottom(k) && wd_find(h)))
        return false;
    // Caps and wraps share a slot. Clear and history belong to their
    // own category. Putting on a replacement still uses physical places.
    if ((kind == 19 && k == 17) || (kind == 17 && k == 19))
        return false;
    if (k < 0 || k >= static_cast<int>(g_wd_kind_slots.size()))
        return false;
    return wd_share_place(wd_places(h), g_wd_kind_slots[k]);
}
// a catalog piece the game takes (read once; before that, every piece)
bool wd_usable(const wd::Piece& p)
{
    const size_t i = static_cast<size_t>(&p - wd::PIECES);
    if (g_wd_unavailable) return false;
    return !wd_kits_ready() || (i < g_wd_kits.size() && !g_wd_kits[i].items.empty());
}
// fits the body: sex 1 a woman's body, 2 a man's (cc_sex), 0 not known; the catalog's 1 men, 2 women, 0 anyone
#include "hairfit.inc"
bool wd_fits(const wd::Piece& p, int sex) { return hairfit::fits(p,sex); }

struct WearSet {
    std::map<int, std::vector<Item>> kinds;  // kind -> its pieces (empty: that kind taken off)
    std::map<int, std::vector<Item>> was;        // Lucia, Jason: what they wore in a kind before it was first picked
    std::map<int, std::vector<Item>> base;       // Lucia, Jason: what the game showed in a kind (and the kinds sharing its places)
                                                 // when it was last picked - a piece of the game's beyond those is its own new
                                                 // choice (a shop's, the wardrobe's, a cutscene's) and wins there (dressgate.inc)
    // Absence alone is ambiguous: a saved stack can coexist with native additions.
    std::vector<Item> tattoo_off;
    bool partial(int k) const { return k == 38 && !tattoo_off.empty(); }
    void forget(int k)
    {
        if (k == 38) tattoo_off.clear();
        kinds.erase(k);
    }
    facecopy::Face face;                         // Lucia, Jason: a face copied from another adult (Copy face); never a
                                                 // person of the world's (their sets are read and written without it)
    bool empty() const { return kinds.empty() && was.empty() && !face.on(); }
    bool has(int k) const { return kinds.count(k) != 0; }
    bool any_on(bool (*f)(int)) const
    {
        for (const auto& [k, v] : kinds)
            if (f(k) && !v.empty())
                return true;
        return false;
    }
};
std::vector<Item> g_game_open_tattoo_off;  // alongside g_game_open_set for edits to native tattoos
int wd_hold_set(const WearSet& w);  // wear_ui.inc: the owners of people's own pieces in a set stay in memory
std::vector<Item> wd_face_on(const std::vector<Item>& cur, const facecopy::Face& f);  // wear_ui.inc: the copied face
std::vector<Item> wd_head_guard(const std::vector<Item>& cur);  // wear_ui.inc: never a story body without a head
                                  // laid over what the body wears, once it may go on (checked, its owner in memory)
bool wd_look_piece(uint32_t h);  // wear_ui.inc: a piece of the look that is on Lucia or Jason now
bool wd_item_in(const std::vector<Item>& v, uint32_t h) { return std::any_of(v.begin(), v.end(), [&](const Item& x) { return x.h == h; }); }

// What a body wears with the set applied
// A compound cut can put its primary into the colour restore row.
// Release only known haircuts, leaving dyes, accessories and unknowns intact.
bool wd_restore_cut(Item i)
{
    const auto* p = wd_find(i.h);
    if (i.v != WD_BASE) return false;
    if (p) return p->cat == 31;
    // The observed character bob is outside the shop catalogue. Only its
    // confirmed primary state in colour restore history follows this action.
    return i.h == 0x10f8fbb0u && wd_slot(i.h) == 0x864b03aeu && wd_kind_of(i.h) == 31;
}
bool wd_cut_pending(const WearSet& w)
{
    const auto it = w.was.find(32);
    return w.has(31) || w.was.count(31) ||
           (it != w.was.end() && std::any_of(it->second.begin(), it->second.end(), wd_restore_cut));
}
void wd_release_colour_cut(WearSet& w)
{
    auto it = w.was.find(32);
    if (it != w.was.end() && std::erase_if(it->second, wd_restore_cut) && it->second.empty())
        w.was.erase(it);
}

// A colour slot can be part of a haircut kit. Ignore only confirmed
// catalogue colours at the barber. When checking restore history, an
// identified colour slot also suffices. Unknown members still block it.
Item wd_salon_cut(const std::vector<Item>& items, bool allow_slot_colour = false)
{
    Item cut{};
    for (const auto& i : items) {
        if (!wd_in_kind(31, i.h)) continue;
        const auto* p = wd_find(i.h);
        if ((p && p->cat == 32) || (allow_slot_colour && wd_kind_of(i.h) == 32)) continue;
        if (!p || p->cat != 31 || !wd_usable(*p) || (cut.h && !(cut == i))) return {};
        cut = i;
    }
    return cut;
}

// Giving back another kind (e.g. hair colour) can also restore its old
// cut. Suppress only one confirmed catalogue base cut from history.
// Check before the merge deduplicates history by ID.
uint32_t wd_history_cut(const std::vector<Item>& cur, const std::vector<Item>& out, const WearSet& w)
{
    const auto pick = w.kinds.find(31);
    if (pick == w.kinds.end() || pick->second.size() != 1) return 0;
    const Item cut = pick->second.front();
    const auto* p = wd_find(cut.h);
    if (!p || p->cat != 31 || !wd_usable(*p) || std::find(out.begin(), out.end(), cut) == out.end()) return 0;
    for (const auto& i : out)
        if (const auto* q = wd_find(i.h); q && q->cat == 31 && !(i == cut)) return 0;

    uint32_t old = 0;
    for (const auto& [k, items] : w.was) {
        if (w.has(k)) continue;
        for (const auto& i : items) {
            const auto* q = wd_find(i.h);
            if (!q || q->cat != 31 || i.h == cut.h) continue;
            if (i.v != WD_BASE || (old && old != i.h)) return 0;
            if (contains(cur, i.h)) {
                // Colour Own can remember the exact cut being replaced.
                // Only skip its re-add when both histories agree and no
                // other primary, variant or duplicate is present.
                const auto base = w.base.find(31), was = w.was.find(31);
                if (k != 32 || cut.v != WD_BASE || base == w.base.end() || was == w.was.end() ||
                    wd_salon_cut(base->second, true) != i || wd_salon_cut(was->second, true) != i ||
                    wd_salon_cut(items, true) != i || wd_salon_cut(cur, true) != i) return 0;
                const auto opening = w.was.find(31);
                if (k != 32 || opening == w.was.end() ||
                    std::count(opening->second.begin(), opening->second.end(), i) != 1 ||
                    std::count(items.begin(), items.end(), i) != 1 ||
                    std::count(cur.begin(), cur.end(), i) != 1 ||
                    std::count_if(cur.begin(), cur.end(), [](Item x) { return wd_kind_of(x.h) == 31; }) != 1)
                    return 0;
            }
            old = i.h;
        }
    }
    return old;
}

// What a body wears with the set laid over what it wears now.
//  - a piece of the set stays; a worn piece in the place of a piece of the set comes off
//  - a kind taken off ("None"): everything in its places comes off
//  - a kind of one piece (hair, a shirt): the other pieces of that kind come off
//  - a one-piece and a top or bottom, a hat and a helmet: one or the other
//  - a kind given back ("<who>'s own"): what they wore in it before goes on again, the catalog's pieces come off
bool wd_separate_layers(int k,Item a,int other,Item b)
{
    if (!modmee::wardrobe::separateLayers(k,other) || !wd_slot(a.h) || !wd_slot(b.h)) return false;
    const auto* p=wd_find(a.h);
    const auto* q=wd_find(b.h);
    return p && q && p->cat==k && q->cat==other && !wd_share_place(wd_places(a.h),wd_places(b.h));
}
// Existing profiles have no click order. Prefer outer garments to competing
// underlayers. A new pick clears its competitors in wd_replace_conflicts,
// so either direction works. Never rewrite a profile merely by reading it.
uint64_t wd_blocked_layers(const WearSet& w)
{
    uint64_t blocked = 0;
    for (int k : {0,1,2,3,4,5,10,11,12,14,7,8,9,29,6,13}) {
        const auto it = w.kinds.find(k);
        if (it == w.kinds.end() || it->second.empty() || (blocked & wd_bit(k))) continue;
        auto mask=wd_alternatives(k);
        if (mask && it->second.size()==1)
            for (const auto& [j,row]:w.kinds)
                if ((mask & wd_bit(j)) && row.size()==1 && wd_separate_layers(k,it->second.front(),j,row.front()))
                    mask &= ~wd_bit(j);
        blocked |= mask;
    }
    return blocked;
}
// The native list and the visual layers form one outfit. Keep every pick
// in the profile. Omit only pieces with a verified, selected native anchor.
struct WdPair {
    Item base{},extra{};
    int inner=-1,outer=-1,depth=1;
    uintptr_t shown=0;
    bool matches(const WearSet& w) const {
        const auto one=[&](int k,Item x) {
            return w.has(k) && w.kinds.at(k).size()==1 && w.kinds.at(k).front()==x;
        };
        return extra.h && one(inner,base) && one(outer,extra);
    }
};
struct WdOuter {
    static constexpr int limit=4;
    WdPair rows[limit]{};
    int count=0;
    uint32_t who=0,load=0;
    double until=0;
    bool failed=false;
    bool selected(const WearSet& w) const {
        if(!count)return false;
        for(int i=0;i<count;i++)if(!rows[i].matches(w))return false;
        return true;
    }
    bool includes(uint32_t h)const{
        for(int i=0;i<count;i++)if(rows[i].extra.h==h)return true;
        return false;
    }
    bool confirmed(uintptr_t actor,uint32_t h) const {
        if(!actor||failed)return false;
        for(int i=0;i<count;i++)if(rows[i].extra.h==h)return rows[i].shown==actor;
        return false;
    }
    void native(std::vector<Item>& out,const WearSet& selectedSet) const {
        for(int i=0;i<count;i++){
            const auto& p=rows[i];
            // During cancel or removal a sibling may be out of date for
            // one frame. A still-selected pair remains a visual layer.
            if(p.matches(selectedSet) && contains(out,p.base.h))
                std::erase_if(out,[&](auto x){return x.h==p.extra.h;});
        }
    }
} g_wd_outer;
modmee::wardrobe::WardrobeYield g_wd_yield;
std::vector<Item> wd_merge(const std::vector<Item>& cur, const WearSet& w0, bool player_hair = false, bool stock = true)
{
    if (w0.empty())
        return cur;
    // people's own pieces the game refuses just now are left out - of the picked kinds and of what a kind given back
    // puts on again; a kind left with nothing is as if not picked
    WearSet w1;
    const WearSet* wp = &w0;
    if (!g_wd_extra_off.empty()) {
        bool off = false;
        for (const auto& [k, v] : w0.kinds)
            for (const auto& x : v)
                off = off || !wd_extra_usable(x.h);
        for (const auto& [k, v] : w0.was)
            if (!w0.has(k))
                for (const auto& x : v)
                    off = off || !wd_extra_usable(x.h);
        if (off) {
            auto out = [](const Item& x) {
                if (wd_extra_usable(x.h))
                    return false;
                WdOff& o = g_wd_extra_off[x.h];
                if (!o.said) {
                    o.said = true;
                    const WdExtra* e = wd_extra(x.h);
                    logf("wardrobe: the game does not take %s (%08x) now%s - left out of the set for %.0f min, the rest goes on", e ? e->label.c_str() : "a piece", x.h,
                         o.owner_in ? "" : " (its owner is not in memory)", std::ceil((o.until - g_now) / 60.0));
                }
                return true;
            };
            w1 = w0;
            uint64_t lost = 0;  // the kinds left with nothing
            for (auto it = w1.kinds.begin(); it != w1.kinds.end();) {
                auto& v = it->second;
                const size_t n0 = v.size();
                v.erase(std::remove_if(v.begin(), v.end(), out), v.end());
                if (n0 && v.empty())
                    lost |= wd_bit(it->first), w1.was.erase(it->first), it = w1.kinds.erase(it);
                else
                    ++it;
            }
            // 0.42.2: the empty rows beside such a piece (the shorts it displaced, the kinds a saved outfit does not
            // hold) count on it. With nothing else of the set on that half of the body, what is worn there stays on.
            for (const bool legs : {false, true}) {
                const uint64_t half = legs ? modmee::wardrobe::bottoms | (modmee::wardrobe::suits & ~wd_bit(7)) : modmee::wardrobe::tops | modmee::wardrobe::suits;
                const bool dressed = std::any_of(w1.kinds.begin(), w1.kinds.end(), [&](const auto& row) { return !row.second.empty() && (half & wd_bit(row.first)); });
                if (!(lost & half) || dressed)
                    continue;
                for (auto it = w1.kinds.begin(); it != w1.kinds.end();)
                    if (it->second.empty() && (half & wd_bit(it->first)))
                        w1.was.erase(it->first), it = w1.kinds.erase(it);
                    else
                        ++it;
            }
            for (auto it = w1.was.begin(); it != w1.was.end();) {
                auto& v = it->second;
                const size_t n0 = v.size();
                if (!w1.has(it->first))
                    v.erase(std::remove_if(v.begin(), v.end(), out), v.end());
                if (n0 && v.empty())
                    it = w1.was.erase(it);
                else
                    ++it;
            }
            wp = &w1;
        }
    }
    // Turning off a visual layer must never submit it as a second native
    // kit. Keep the underlying dress, even if Classic would rank a tee
    // first. Only project a matched pair, never edit the saved selections.
    if(stock && !g_stack_clothes){
        for(int i=0;i<g_wd_outer.count;i++){
            const auto& row=g_wd_outer.rows[i];
            if(!row.matches(*wp))continue;
            if(wp==&w0){w1=w0;wp=&w1;}
            w1.kinds.erase(row.outer);
            w1.was.erase(row.outer);
        }
    }
    const WearSet& w = *wp;
    const uint64_t blocked = stock ? wd_blocked_layers(w) : 0;
    // A one-piece the game put on (not a pick) under a separate layer picked
    // over it: wd_split_one_piece leaves it whole, so it stays as a picked
    // one would. Only when nothing else in the set rules it out and it rules
    // out none of the picks that are worn.
    const auto under_layer = [&](Item i, int k) {
        if (!(blocked & wd_bit(k)) || !wd_full_body(k) || w.has(k)) return false;
        WearSet with;
        with.kinds = w.kinds;
        with.kinds[k] = {i};
        const uint64_t b = wd_blocked_layers(with);
        if (b & wd_bit(k)) return false;
        for (const auto& [j, row] : w.kinds)
            if (!row.empty() && !(blocked & wd_bit(j)) && (b & wd_bit(j))) return false;
        return true;
    };
    std::vector<Item> picked;
    std::vector<uint32_t> filled;  // the places the set's pieces take
    for (const auto& [k, v] : w.kinds) {
        if (blocked & wd_bit(k))
            continue;
        for (const auto& x : v) {
            picked.push_back(wd_catalog_item(x.h,x.v));
            for (uint32_t sl : wd_places(x.h))
                filled.push_back(sl);
        }
    }
    const bool full_on = w.any_on(wd_full_body), tb_on = w.any_on(wd_top_bottom);
    const bool hat_on = w.has(17) && !w.kinds.at(17).empty(), helmet_on = w.has(18) && !w.kinds.at(18).empty();
    std::vector<Item> out;
    Item live_tint{};
    out.reserve(cur.size() + picked.size() + 4);
    for (const auto& i : cur) {
        auto pick=std::find_if(picked.begin(),picked.end(),[&](const Item& p){return p.h==i.h;});
        if (pick!=picked.end()) {
            // Replace only a known single occurrence. Unrecognised live
            // states (and ambiguous duplicate layers) still belong to the game.
            const bool change = stock && wd_state_change(i, *pick) &&
                std::count_if(cur.begin(), cur.end(), [&](Item x) { return x.h == i.h; }) == 1;
            out.push_back(wd_needs_state(i) || change ? *pick : i);
            continue;
        }
        const int k = wd_kind_of(i.h);
        if (k == 38 && w.has(38) && wd_item_in(w.tattoo_off, i.h))
            continue;
        const auto live_places = wd_places(i.h);
        bool off = wd_share_place(live_places, filled);
        // A projection region is not a tattoo identity. Nor is a shared
        // secondary kit slot enough to undress a different upper layer.
        if (off && (k == 38 || wd_additive(k) || (k >= 0 && k <= 5))) {
            off = std::any_of(picked.begin(), picked.end(), [&](Item x) {
                const int other = wd_kind_of(x.h);
                if ((k == 38 && other == 38) || wd_layers(k, other)) return false;
                return wd_share_place(live_places, wd_places(x.h));
            });
        }
        // A haircut kit can include its own default colour. If only that
        // cut would displace a single live dye, put the dye on after it.
        if (off && player_hair && k == 32 && !w.has(32) && !w.was.count(32) &&
            w.has(31) && w.kinds.at(31).size() == 1) {
            const auto cut = w.kinds.at(31).front();
            const auto* p = wd_find(cut.h);
            if (p && p->cat == 31 && wd_usable(*p) &&
                std::count_if(cur.begin(), cur.end(), [](Item x) { return wd_kind_of(x.h) == 32; }) == 1 &&
                std::none_of(picked.begin(), picked.end(), [&](Item x) {
                    return x.h != cut.h && wd_share_place(wd_places(i.h), wd_places(x.h));
                }))
                live_tint = i;
        }
        // With no cut to apply or restore, a separate tint must not evict
        // a single game haircut kit just because it includes a colour.
        if (off && player_hair && k == 31 && !w.has(31) && !w.was.count(31) &&
            w.has(32) && w.kinds.at(32).size() == 1 && wd_salon_cut(cur) == i) {
            const auto tint = w.kinds.at(32).front();
            const auto* p = wd_find(tint.h);
            if (p && p->cat == 32)
                off = std::any_of(picked.begin(), picked.end(), [&](Item x) {
                    return x.h != tint.h && wd_share_place(wd_places(i.h), wd_places(x.h));
                });
        }
        for (auto it = w.kinds.begin(); !off && it != w.kinds.end(); ++it)
            if (it->second.empty() && !w.partial(it->first) && wd_in_kind(it->first, i.h))
                off = true;  // that kind taken off
        if (!off && k >= 0 && !wd_stack(k) && w.has(k) && !w.kinds.at(k).empty())
            off = true;  // one piece of that kind: the set's
        if (!off && k >= 0 && (((blocked & wd_bit(k)) && !under_layer(i, k)) || (!stock && !wd_additive(k) && ((full_on && wd_top_bottom(k)) || (tb_on && wd_full_body(k)))) ||
                               (hat_on && k == 18) || (helmet_on && k == 17)))
            off = true;
        // given back: of the catalog's pieces and people's own, only what was worn before. Never a piece of the look
        // that is on (people's own pieces are also what a look is made of; `was` can be from an earlier look).
        if (!off && k >= 0 && (wd_find(i.h) || (wd_extra(i.h) && !wd_look_piece(i.h))) && !w.has(k) && w.was.count(k)) {
            const auto& was = w.was.at(k);
            off = std::none_of(was.begin(), was.end(), [&](const Item& x) { return x.h == i.h; });
            // An implicit opening piece has no explicit pick to return to on Undo.
            if (!off && stock && was.size() == 1 && wd_state_change(i, was.front()) &&
                std::count_if(cur.begin(), cur.end(), [&](Item x) { return x.h == i.h; }) == 1) {
                out.push_back(was.front());
                continue;
            }
        }
        if (!off)
            out.push_back(i);
    }
    if (live_tint.h) picked.push_back(live_tint);
    // after everything else: where two pieces want the same place, the game keeps the later one. Never a child's piece
    // (fail-closed like the adult check everywhere: the catalog has none, this only makes sure).
    auto child = [](uint32_t h) { return std::binary_search(std::begin(zt::CHILD_ITEMS), std::end(zt::CHILD_ITEMS), h); };
    for (const auto& x : picked)
        if (!contains(out, x.h) && !child(x.h))
            out.push_back(x);
    const uint32_t stale = player_hair && !w.was.empty() ? wd_history_cut(cur, out, w) : 0;
    // A return to Own must not put the displaced hat back over a helmet
    // (or vice versa). Keep the history for Undo.
    for (const auto& [k, v] : w.was)
        if (!w.has(k) && !(helmet_on && k == 17) && !(hat_on && k == 18) &&
            !(blocked & wd_bit(k)) && (stock || wd_additive(k) || (!(full_on && (wd_top_bottom(k) || wd_full_body(k))) && !(tb_on && wd_full_body(k)))))
            for (const auto& x : v)
                if ((!stale || x.h != stale) && !contains(out, x.h) && !child(x.h))
                    out.push_back(x);
    // Copy face: last, over whatever the body wears (its own head, a whole look's, a shop's). Only once the face is
    // checked and its owner is in memory - until then the body keeps the head it has (never a body without one).
    if (w.face.on())
        out = wd_face_on(out, w.face);
    // NPCs share skin and teeth with the leads. Only a story wardrobe
    // can request the native-head fallback after clearing a copied face.
    else if (stock)
        out = wd_head_guard(out);
    if(stock && g_stack_clothes && g_wd_outer.count)g_wd_outer.native(out,w0);
    return out;
}
// Ignore normal state changes made by the game, but distinguish a missing
// state from a supported one. Otherwise the keeper skips a same-shirt repair.
bool wd_same(const std::vector<Item>& a, const std::vector<Item>& b)
{
    if (a.size() != b.size())
        return false;
    for (const auto& i : a)
        if (std::none_of(b.begin(),b.end(),[&](const Item& j){
                return i.h==j.h && wd_needs_state(i)==wd_needs_state(j) && !wd_state_change(i,j);
            }))
            return false;
    return true;
}
// the body wears what the set asks for
bool wd_satisfied(const std::vector<Item>& cur, const WearSet& w, bool player_hair = false, bool stock = true)
{
    if (w.empty())  // (12-15: an empty set still wants a head on a story body - wd_head_guard)
        return !stock || wd_same(wd_head_guard(cur), cur);
    return wd_same(wd_merge(cur, w, player_hair, stock), cur);
}
// what a body wears in kind k now
std::vector<Item> wd_worn_in(const std::vector<Item>& cur, int k)
{
    std::vector<Item> v;
    for (const auto& i : cur)
        if (wd_in_kind(k, i.h))
            v.push_back(i);
    return v;
}
// Cards and toggles see the same tattoos, including native ones in free slots.
std::vector<Item> wd_tattoos(const std::vector<Item>& seen, const WearSet& w)
{
    auto items = wd_merge(seen, w);
    std::erase_if(items, [](Item i) { return wd_kind_of(i.h) != 38; });
    return items;
}
bool wd_garment(int k) { return (k >= 0 && k <= 16) || (k >= 26 && k <= 29); }
// modmee.ini wear_any (default 1): a piece made
// for the other body goes on as it is when this body has no cut of its own; the game's content tag for it is switched on
// when it is put in an outfit (plugin.cpp ct_allow). 0: refused as before ("No matching fit").
bool g_wd_wear_any = true;
// The same garment can have separate catalogue entries for the two rigs.
// Only an unambiguous name, colour and category match is interchangeable.
int wd_garment_arg(int arg, int body)
{
    if (!wd_arg_ok(arg)) return -1;
    if (!wd_garment(wd_arg_kind(arg))) return arg;
    if (wd_arg_extra(arg)) {
        const auto& x = g_wd_extra[arg - WD_XARG];
        return (g_wd_wear_any || wd_fits_sex(x.sex, body)) && wd_extra_usable(x.h) ? arg : -1;
    }
    const auto& p = wd::PIECES[arg];
    if (wd_fits(p, body)) return wd_usable(p) ? arg : -1;
    const int as_is = g_wd_wear_any && wd_usable(p) ? arg : -1;  // wear_any: no cut for this body - the piece itself
    if (!p.name) return as_is;
    static const auto matches = [] {
        std::map<uint64_t, int> index;
        for (const auto& q : wd::PIECES) {
            if (!wd_garment(q.cat) || !q.name) continue;
            for (int sex : {1, 2}) if (wd_fits(q, sex)) {
                const auto key = (uint64_t(sex) << 48) | (uint64_t(q.cat) << 32) | (uint64_t(q.name) << 16) | q.var;
                if (!index.emplace(key, int(&q - wd::PIECES)).second) index[key] = -1;
            }
        }
        return index;
    }();
    const auto key = (uint64_t(body) << 48) | (uint64_t(p.cat) << 32) | (uint64_t(p.name) << 16) | p.var;
    const auto it = matches.find(key);
    return it != matches.end() && it->second >= 0 && wd_usable(wd::PIECES[it->second]) ? it->second : as_is;
}
// Only fill unoccupied, compatible clothing slots. Never replace a new
// choice, restore a deliberate None or infer fit for unknown body parts.
bool wd_fill_garments(std::vector<Item>& out, const std::vector<Item>& source, const WearSet& edits, int body)
{
    if (!body) return false;
    const auto n = out.size();
    const auto blocked = wd_blocked_layers(edits);
    for (const auto& x : source) {
        const int k = wd_kind_of(x.h);
        if (!wd_garment(k) || edits.has(k) || (blocked & wd_bit(k)) || contains(out, x.h)) continue;
        if (const auto* p = wd_find(x.h)) {
            if (!wd_fits(*p, body) || !wd_usable(*p)) continue;
        } else {
            const auto* e = wd_extra(x.h);
            if (!e || !wd_fits_sex(e->sex, body) || !wd_extra_usable(x.h)) continue;
        }
        const auto places = wd_places(x.h);
        if (places.empty() || std::any_of(out.begin(), out.end(), [&](Item i) {
            const int other = wd_kind_of(i.h);
            return k == other || (wd_alternatives(k) & wd_bit(other)) ||
                   (!wd_layers(k,other) && wd_share_place(places, wd_places(i.h)));
        })) continue;
        out.push_back(x);
    }
    return out.size() != n;
}
void wd_write(FILE* f, const WearSet& w, const char* pre = "")
{
    for (const auto& [k, v] : w.kinds) {
        fprintf(f, "%swear %d", pre, k);
        for (const auto& x : v)
            fprintf(f, " %08x:%08x", x.h, x.v);
        fprintf(f, "\n");
    }
    if (w.has(38))
        for (const auto& x : w.tattoo_off)
            fprintf(f, "%swearoff 38 %08x:%08x\n", pre, x.h, x.v);
    for (const auto& [k, v] : w.was) {
        fprintf(f, "%swearwas %d", pre, k);
        for (const auto& x : v)
            fprintf(f, " %08x:%08x", x.h, x.v);
        fprintf(f, "\n");
    }
    for (const auto& [k, v] : w.base) {
        fprintf(f, "%swearbase %d", pre, k);
        for (const auto& x : v)
            fprintf(f, " %08x:%08x", x.h, x.v);
        fprintf(f, "\n");
    }
}
#include "core/profile.hpp"
// one line of a file: true if it was a wardrobe line. Picks are the catalog's pieces of that kind, or what the one
// wore in it (a stacking kind keeps what was on); "was" lists any pieces. "piece" alone means the base variant.
bool wd_read_line(const char* line, WearSet& w)
{
    if (!strncmp(line, "wearoff ", 8)) {
        // Require one complete ID and variant. Never turn a malformed row into None.
        if (!w.has(38) || strncmp(line + 8, "38 ", 3)) return true;
        const char* id = line + 11;
        const char* hex = "0123456789abcdefABCDEF";
        if (strspn(id, hex) != 8 || id[8] != ':' || strspn(id + 9, hex) != 8 ||
            id[17 + strspn(id + 17, "\r\n")]) return true;
        const auto h = static_cast<uint32_t>(strtoul(id, nullptr, 16));
        const auto* p = wd_find(h);
        if (h && (!p || p->cat == 38) && !wd_item_in(w.kinds.at(38), h) && !wd_item_in(w.tattoo_off, h))
            w.tattoo_off.push_back({h, static_cast<uint32_t>(strtoul(id + 9, nullptr, 16))});
        return true;
    }
    const bool was = !strncmp(line, "wearwas ", 8), base = !strncmp(line, "wearbase ", 9);
    if (!was && !base && strncmp(line, "wear ", 5))
        return false;
    const char* p = line + (was ? 8 : base ? 9 : 5);
    int k=0;
    std::vector<Item> v;
    if (!modmee::ProfileRow(p).decode(WD_N,base ? 128u : 64u,WD_BASE,k,v)) return true;
    // Original profiles wrote the two unnamed tattoos after the ordinary
    // tattoo stack, as category 42. Preserve the stack and its removals.
    if (k==42 && !v.empty() && std::all_of(v.begin(),v.end(),[](Item x) {
            return x.h==0xa5cb7a04u || x.h==0xeae86823u;
        })) {
        auto& rows=was ? w.was : base ? w.base : w.kinds;
        // Those editors read 64 pieces of a row (128 of wearbase): a full stack keeps its own, or every save of the
        // profile fails its read-back.
        for (auto x:v) {
            if (!was && !base && wd_item_in(w.tattoo_off,x.h)) continue;
            if (!wd_item_in(rows[38],x.h) && rows[38].size()<(base ? 128u : 64u)) rows[38].push_back(x);
        }
        return true;
    }
    if (was)
        w.was[static_cast<int>(k)] = std::move(v);
    else if (base)
        w.base[static_cast<int>(k)] = std::move(v);
    else {
        if (k == 38) w.tattoo_off.clear();
        // RC6 could save multiple cards for one category. Only collapse
        // independent catalogue choices, never the components of a kit.
        if (modmee::wardrobe::clothing(k) && v.size()>1 &&
            std::all_of(v.begin(),v.end(),[&](Item x){auto p=wd_find(x.h);return p && p->cat==k;}))
            v = {v.back()};
        w.kinds[static_cast<int>(k)] = std::move(v);
    }
    return true;
}
WearSet g_wear;  // the edited main character's (g_cc_who): kept in their character file with the sliders
// A look of the other sex (Jason as a woman, Lucia as a man) has a wardrobe of its own: a man's shirt or beard never
// goes onto a woman's body, and a pick made for the one body is not lost to the other. g_wear is always the set for the
// body the character shows now (wd_sex_sync, wear_ui.inc); the other one waits here. In the character file the lines of
// the other sex's set start with "x" (xwear, xwearoff, xwearwas, xwearbase).
WearSet g_wear_alt;
bool g_wear_cross = false;  // g_wear is the set for the other sex's body now
void wd_write_both(FILE* f, const WearSet& selected)
{
    const auto& own = g_wear_cross ? g_wear_alt : selected;
    const auto& other = g_wear_cross ? selected : g_wear_alt;
    wd_write(f, own);
    wd_write(f, other, "x");
    facecopy::write(f, own.face, "");
    facecopy::write(f, other.face, "x");
}

// ---- The editor's wardrobe pages
struct WdPage {
    const char* tab;   // its name among the pages
    const char* what;  // "hair, beard ..." for the help line
    std::vector<int> kinds;
};
const WdPage WD_PAGES[] = {
    {"Hair and beard", "hair, beard, eyebrows and chest hair", {31, 32, 33, 34, 35, 41}},
    {"Makeup and nails", "makeup and nails", {36, 37}},
    {"Tattoos", "tattoos", {38}},
    {"Clothes", "clothes", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 29, 10, 11, 12, 13, 14, 15, 16, 26, 27, 28, 30}},
    {"Jewellery and accessories", "jewellery, hats, glasses and accessories", {17, 18, 19, 20, 21, 22, 23, 24, 25, 39, 40, 42}},
};
constexpr int WD_NPAGES = static_cast<int>(std::size(WD_PAGES));
const char* const WD_SHORT[] = {"Tops", "Shirts", "Sweatshirts", "Hoodies", "Jackets", "Vests", "Bras", "Bodysuits", "Dresses", "Coveralls",
                                "Pants", "Shorts", "Skirts", "Bikini", "Leggings", "Shoes", "Socks", "Hats", "Helmets", "Masks",
                                "Glasses", "Headphones", "Necklaces", "Watches", "Bracelets", "Rings", "Gloves", "Bags", "Armor", "Outfits",
                                "Other", "Hairstyle", "Hair colour", "Beard", "Beard colour", "Eyebrows", "Makeup", "Nails", "Tattoos", "Piercings",
                                "Grills", "Chest hair", "Other"};
static_assert(std::size(WD_SHORT) == std::size(wd::CATS), "a short name for every kind");
