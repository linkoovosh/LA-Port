// ------------------------------------------------------------------------------------------------
// The wardrobe in the editor and in the world (wear.inc: the catalog, the sets, how a set is laid over a body).
//   pages:   hair and beard, makeup and nails, tattoos, clothes, jewellery and accessories (wd_build, wd_press)
//   copy:    what is picked goes onto the editor's copy at once, inside the copy's own script (wd_copy_tick)
//   keeper:  the played Lucia or Jason wears their set in every look, through the story; what the game itself puts
//            on in a shop or a barber's chair is taken into the set (wd_keep_tick)
//   people:  a person's set goes onto every person of that model in the world (npc_world_tick)
// ------------------------------------------------------------------------------------------------
// dressgate.inc: the set as it goes on now (kinds giving way to the game's own choices left out), a pick's baseline,
// whether the gate sees the game's own outfits for a character
const WearSet& gt_main_set(uint32_t who);
std::string gt_diff(const std::vector<Item>& from, const std::vector<Item>& to);  // dressgate.inc
void gt_note_pick(WearSet& w, int k, uint32_t who);
extern bool g_gt_on;
bool gt_active(uint32_t who);
bool gt_only_ours(uint32_t who, const std::vector<Item>& own, double at);
bool shower_active(uint32_t who);
void su_prev_back(const char* why);  // creator.inc (shop-ui try-on)
int g_wd_sel[WD_NPAGES] = {31, 36, 38, 0, 17};  // the kind shown on each page
uint32_t g_wd_gen = 1;                           // one more with every change: the copy and the played one follow
std::vector<Item> g_wd_seen;                     // what the one in the editor wears now (the "on now" marks)
WearSet& wd_cur() { return g_pe.on ? g_pe.wear : g_wear; }
std::string wd_who() { return g_pe.on ? g_pe.label : !cc_other() ? "Lucia" : g_cc_who == PERSCHAR_JASON ? "Jason" : "This character"; }
std::string wd_lower(std::string s)
{
    for (auto& ch : s)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}
// the body in the editor: 1 a woman's, 2 a man's, 0 not known (everything is offered)
int wd_body_sex()
{
    if (g_pe.on)
        return g_pe.sex;  // a look on them is of the same sex (the look list keeps to it)
    const int look = cc_look_now();
    if (look >= 0)
        return cc_sex(g_people[look].first, cc_tag(g_people[look].first));
    return g_cc_who == PERSCHAR_JASON ? 2 : !cc_other() ? 1 : 0;
}
// The independent Body choice can differ from the current Look.
int wd_clothing_body()
{
    int sex = 0;
    uint64_t model = 0;
    if (!g_pe.on && body_preset::body_of(g_cc_who, sex, model))
        return sex;
    return wd_body_sex();
}
// Hair, makeup and other non-clothing tabs keep their own browse setting.
bool g_wd_all = true;
bool g_wd_keep_search = false;  // shop-ui: the next change of kind keeps what was typed (a search's jump to another kind)
int wd_ui_sex()
{
    if (cc_is_wd(g_cc.page) && cc_wd_index(g_cc.page) == 3)
        return g_wd_wear_any ? 0 : wd_clothing_body();
    return g_wd_all ? 0 : wd_body_sex();
}
int wd_main_sex(uint32_t who);
#include "hairwear.inc"
bool wd_hair_fitted() { return hairwear::active(g_cc_who, g_wear); }
bool su_hair_fit_available();
void wd_hair_fit_press(int chip);
// a kind's pieces, by name (made once)
const std::vector<uint16_t>& wd_kind_list(int k)
{
    static std::vector<std::vector<uint16_t>> by;
    if (by.empty()) {
        by.resize(WD_N);
        for (size_t i = 0; i < std::size(wd::PIECES); ++i)
            if (wd::PIECES[i].cat < WD_N)
                by[wd::PIECES[i].cat].push_back(static_cast<uint16_t>(i));
        for (auto& v : by)
            std::stable_sort(v.begin(), v.end(), [](uint16_t a, uint16_t b) { return wd_label(wd::PIECES[a]) < wd_label(wd::PIECES[b]); });
    }
    static const std::vector<uint16_t> none;
    return k >= 0 && k < WD_N ? by[k] : none;
}
const std::string& wd_label_lower(size_t i)
{
    static std::vector<std::string> low;
    if (low.empty()) {
        low.resize(std::size(wd::PIECES));
        for (size_t j = 0; j < low.size(); ++j)
            low[j] = wd_lower(wd_label(wd::PIECES[j]));
    }
    return low[i];
}
// Match the item itself, not a kit component or a variant. Only a full
// eight-digit ID changes the search mode. Short names stay text searches.
struct WdSearch {
    std::string text;
    uint32_t id = 0;
    bool exact = false;
    explicit WdSearch(const std::string& query) : text(wd_lower(query))
    {
        const size_t start = text.starts_with("0x") ? 2 : 0;
        if (text.size() != start + 8) return;
        for (size_t i = start; i < text.size(); ++i) {
            const char c = text[i];
            if (c >= '0' && c <= '9') id = (id << 4) | (c - '0');
            else if (c >= 'a' && c <= 'f') id = (id << 4) | (c - 'a' + 10);
            else return;
        }
        exact = true;
    }
    bool empty() const { return text.empty(); }
    bool matches(uint32_t h, const std::string& label) const {
        if (exact) return h == id;
        // Names and colours often appear in a different order on the card.
        for (size_t pos=0;pos<text.size();) {
            const size_t end=text.find(' ',pos);
            const auto part=std::string_view(text).substr(pos,end-pos);
            if (!part.empty() && label.find(part)==std::string::npos) return false;
            if (end==std::string::npos) break;
            pos=end+1;
        }
        return true;
    }
    bool shop(size_t i) const {
        return empty() || matches(wd::PIECES[i].h,wd_label_lower(i));
    }
};
// ---- People's own pieces (wear.inc): the list, made once the places of the game's pieces are known.
// one of a kind, for "<Person>'s hair"
const char* const WD_ONE[] = {"top", "shirt", "sweatshirt", "hoodie", "jacket", "vest", "bra", "bodysuit", "dress", "coverall",
                              "pants", "shorts", "skirt", "bikini bottom", "leggings", "shoes", "socks", "hat", "helmet", "mask",
                              "glasses", "headphones", "necklace", "watch", "bracelet", "ring", "gloves", "bag", "armor", "outfit",
                              "piece", "hair", "hair colour", "beard", "beard colour", "eyebrows", "makeup", "nails", "tattoo", "piercing",
                              "grills", "chest hair", "piece"};
static_assert(std::size(WD_ONE) == std::size(wd::CATS), "a name for one of every kind");
#include "wardrobe_more.inc"
#include "stock_rows.inc"
// The wardrobe is read by the editor and story logic between ticks. Keep
// new rows and every index into those rows private until all of them agree.
struct WdExtraBuild {
    decltype(g_wd_extra) rows;
    decltype(g_wd_extra_of) byId;
    decltype(g_wd_extra_kind) byKind;
    decltype(g_wd_mask_ids) masks;
    decltype(g_wd_states) states;
    WdStockBuild stock;
    size_t accepted = 0, indexed = 0, kind = 0;
    size_t width = 1, start = 0, left = 0, right = 0;
    std::vector<uint32_t> merged;
    std::unordered_map<int, int> nth;  // a piece of the catalogue -> its unnamed colours so far

    void reserve() {
        const size_t n = g_wd_library.accepted.size() + std::size(pp::PIECES) + 1;
        byId.reserve(n);
        rows.reserve(n + WD_STATES.size() + 1024);
        byKind.resize(WD_N);
    }
    void add(uint32_t h, uint32_t v, uint64_t model, int kind, uint8_t sex, std::string label) {
        WdExtra x;
        x.h = h, x.v = v, x.kind = kind, x.sex = sex, x.model = model;
        x.low = wd_lower(label);
        x.label = std::move(label);
        byId.emplace(h, static_cast<uint32_t>(rows.size()));
        rows.push_back(std::move(x));
    }
    bool before(uint32_t a, uint32_t b) const {
        const auto& x = rows[a];
        const auto& y = rows[b];
        if (x.featured != y.featured)
            return x.featured && (!y.featured || x.featured < y.featured);
        if (bool(x.model) != bool(y.model)) return x.model != 0;
        return x.label < y.label;
    }
    // Bottom-up stable merge. A large category can yield inside a merge.
    bool sort(WdSlice slice) {
        for (; kind < byKind.size(); ++kind) {
            auto& v = byKind[kind];
            while (width < v.size()) {
                if (merged.empty()) merged.reserve(v.size());
                while (start < v.size()) {
                    const size_t mid = std::min(start + width, v.size());
                    const size_t end = std::min(start + 2 * width, v.size());
                    if (merged.size() == start) {
                        left = start;
                        right = mid;
                    }
                    while (merged.size() < end) {
                        if (slice.expired()) return false;
                        if (right < end && (left == mid || before(v[right], v[left])))
                            merged.push_back(v[right++]);
                        else
                            merged.push_back(v[left++]);
                    }
                    start = end;
                }
                v.swap(merged);
                merged.clear();
                start = 0;
                width *= 2;
            }
            width = 1;
        }
        return true;
    }
    // LinkoArts (fork): the pieces somebody is known to wear tell the cut of the ones without a name.
    void tell_cuts() {
        for (size_t i = 0; i < std::size(wd::PIECES) && i < g_wd_kits.size(); ++i)
            if (g_wd_kits[i].items.size() == 1) g_wd_make.known(g_wd_kits[i].items.front(), wd::PIECES[i].sex, static_cast<int>(i));
        for (const auto& x : rows)
            if (x.model && x.sex) g_wd_make.known(x.h, x.sex, -1);
    }
    bool finish(WdSlice slice) {
        const auto& entries = g_wd_library.accepted;
        if (!accepted) tell_cuts();
        while (accepted < entries.size()) {
            if (slice.expired()) return false;
            const auto& e = entries[accepted++];
            if (byId.count(e.h)) continue;
            const auto it = g_wd_slot.try_emplace(e.h, e.slot).first;
            if (it->second != e.slot) continue; // live slot changed since discovery
            if (e.kind == 19) masks.insert(e.h);
            add(e.h, WD_BASE, 0, e.kind, 0, wd_library_label(e));
            auto& x = rows.back();
            const auto kin = g_wd_make.kin(e.h);
            x.sex = modmee::make::sex_of(kin), x.cut = kin.sexes != 0;
            if (kin.named >= 0 && wd::PIECES[kin.named].cat == e.kind) x.like = kin.named, x.nth = ++nth[kin.named];
            x.featured = e.featured;
            if (e.featured) x.low += " furry animal novelty costume fox cat";
        }
        if (!wd_stock_step(stock, slice, rows, byId, states)) return false;
        while (indexed < rows.size()) {
            if (slice.expired()) return false;
            byKind[rows[indexed].kind].push_back(static_cast<uint32_t>(indexed));
            ++indexed;
        }
        return sort(slice);
    }
    void publish() {
        rows.swap(g_wd_extra);
        byId.swap(g_wd_extra_of);
        byKind.swap(g_wd_extra_kind);
        masks.swap(g_wd_mask_ids);
        states.swap(g_wd_states);
        g_wd_extra_done = true;
    }
};
#ifdef LINKOARTS_PROBE
// Every piece the game has in memory now and what became of it, for a count over several runs (tests only).
void wd_dump_all()
{
    FILE* f = _wfopen((g_dir / L"linkoarts_clothes.tsv").c_str(), L"wb");
    if (!f) return;
    fputs("piece\tplace\tmesh\tpicture\tkind\tsource\tsex\tcut\tlike\tmodel\n", f);
    std::unordered_map<uint32_t, int> shop;
    for (size_t i = 0; i < g_wd_kits.size() && i < std::size(wd::PIECES); ++i)
        for (const uint32_t h : g_wd_kits[i].items) shop.emplace(h, static_cast<int>(i));
    std::set<uint32_t> all;
    for (const auto& [h, e] : g_wd_make.of) all.insert(h);
    for (const auto& [h, sl] : g_wd_slot) all.insert(h);
    for (const auto& [h, i] : shop) all.insert(h);
    for (const auto& x : g_wd_extra) all.insert(x.h);
    for (const uint32_t h : all) {
        const auto* e = g_wd_make.find(h);
        const auto s = shop.find(h);
        const auto* x = wd_extra(h);
        const char* source = s != shop.end() ? "shop" : x && x->model ? "person" : x ? "library" :
            in(zt::CHILD_ITEMS, h) ? "child" : in(zt::HEADS, h) || is_body_mesh(h) || in(zt::BARE_LAYERS, h) || in(zt::PUBIC, h) ? "body" : "left";
        fprintf(f, "%08x\t%08x\t%016llx\t%016llx\t%d\t%s\t%d\t%d\t%d\t%016llx\n", h, wd_slot(h), e ? static_cast<unsigned long long>(e->mesh) : 0ull,
                e ? static_cast<unsigned long long>(e->picture) : 0ull, wd_kind_of(h), source,
                s != shop.end() ? wd::PIECES[s->second].sex : x ? x->sex : 0, s != shop.end() || (x && (x->cut || x->model)), x ? x->like : -1,
                x ? static_cast<unsigned long long>(x->model) : 0ull);
    }
    fclose(f);
    logf("wardrobe: %zu pieces written to linkoarts_clothes.tsv", all.size());
}
#endif
// Publication and read health are separate. Keep good rows on a partial
// scan. A missing item or a rejected probe alone need not be a read error.
bool wd_index_partial()
{
    return g_wd_group_fail || g_wd_slot_fail || g_wd_kit_incomplete || g_wd_library.incomplete ||
           g_wd_item_piece.empty() || (!g_wd_library.pending.empty() && g_wd_library.accepted.empty());
}
#include "wardrobe_kept.inc"
void wd_extra_build(WdSlice slice = {})
{
    if (g_wd_unavailable || g_wd_extra_done || g_wd_kind_slots.empty() || g_people.empty() ||
        !wd_library_tick(100, slice) || slice.expired() || !wd_make_tick(slice)) return;
    if (g_wd_item_piece.empty() && g_wd_library.accepted.empty()) {
        g_wd_unavailable = true;
        g_wd_refresh = false;
        logf("wardrobe: no verified kits or library items, indexing stopped");
        return;
    }
    static WdExtraBuild build;
    static size_t hair = 0, baked = 0, owner = 0, piece = 0, kept = 0, back = 0;
    static bool initialized = false;
    static std::unordered_map<uint64_t, size_t> person;
    static std::unordered_set<uint32_t> body_places;
    static const bool useBaked = dv2_on();
    // An NPC's item may only be resident when their model is loaded. These 70 adult
    // people_pieces entries were measured in the hair-colour slot in the full index.
    // Fill missing locations only. Live records and all owner/body checks win.
    constexpr uint32_t hair_colours[] = {
        0x027FD085u, 0x0A3F3267u, 0x0E9AABBEu, 0x0F5A6F23u, 0x1589D1B8u, 0x1849AC10u, 0x1A3985C4u,
        0x1DA64227u, 0x213712D7u, 0x223E94E7u, 0x2A47DE63u, 0x2AD6CF0Du, 0x2DF8576Du, 0x308D35FEu,
        0x31726CD6u, 0x33B76C1Au, 0x37DEF9B8u, 0x38667AA0u, 0x38E0F1CDu, 0x391FC25Fu, 0x45225F28u,
        0x4A6641BFu, 0x4AD582BCu, 0x4B81ED1Du, 0x4E3472A2u, 0x51D3C597u, 0x52E0FAA5u, 0x55404439u,
        0x5D43DCD8u, 0x5D788B10u, 0x5F9C6128u, 0x5FA32A4Du, 0x60093346u, 0x62CF44C4u, 0x6450EF5Du,
        0x663D49E2u, 0x6701F054u, 0x673D53A3u, 0x6FB62F8Bu, 0x74AA0218u, 0x7D421A7Bu, 0x7F1708D2u,
        0x87642D5Eu, 0x88D51887u, 0x8975FFFCu, 0x8D081316u, 0x94F06DB8u, 0x981ACECBu, 0x9A4EBB7Au,
        0x9C2908BDu, 0x9D70208Cu, 0xA0230ADCu, 0xA8F64E35u, 0xAB69479Fu, 0xB0BB1A7Cu, 0xB5256ED9u,
        0xB607CBC5u, 0xB894D7ADu, 0xBF66E44Au, 0xC439A869u, 0xC45D0502u, 0xC658913Fu, 0xDC928F64u,
        0xDCA48B1Au, 0xE6FD66BDu, 0xE763A3A8u, 0xE9CB5824u, 0xEB762D2Bu, 0xF125372Fu, 0xF747AEADu,
    };
    while (hair < std::size(hair_colours)) {
        if (slice.expired()) return;
        g_wd_slot.try_emplace(hair_colours[hair++], 0x83BC550Au);
    }
    while (useBaked && baked < std::size(ps::PIECES)) {
        if (slice.expired()) return;
        const auto& b = ps::PIECES[baked++];
        g_wd_slot.try_emplace(b.h, b.slot);
    }
    while (owner < g_people.size()) {
        if (slice.expired()) return;
        const size_t i = owner++;
        if (const uint64_t m = vise::game::model_hash64(g_people[i].first.c_str()))
            person.emplace(m, i);
    }
    if (!initialized) {
        if (slice.expired()) return;
        build.reserve();
        auto note = [&](const auto& ids) {
            for (auto id : ids)
                if (const auto sl = wd_slot(id)) body_places.insert(sl);
        };
        note(zt::HEADS);
        note(zt::BODY_UPPER);
        note(zt::BODY_LOWER);
        note(zt::PUBIC);
        note(zt::BARE_LAYERS);
        // The live model owns the hair, not the name hash.
        build.add(WD_LUCIA_HAIR, WD_BASE, 0x6B13B6B43F959856ull, 31, 2, "Lucia's own hair");
        initialized = true;
    }
    while (piece < std::size(pp::PIECES)) {
        if (slice.expired()) return;
        const auto& p = pp::PIECES[piece++];
        const uint64_t m = p.owner < std::size(pp::MODELS) ? pp::MODELS[p.owner] : 0;
        const auto it = person.find(m);
        // LinkoArts (fork): its owner is not in memory now, so the game says no place of it: the table's. Without a place
        // the piece was in no list, its owner was never called in and a set with it was refused whole.
        if (!wd_slot(p.h))
            if (const uint32_t place = appearance_slots::baked_slot(p.h)) g_wd_slot.emplace(p.h, place);
        if (it == person.end() || it->second >= g_people.size() || !model_adult(m) || model_child(m)) continue;
        if (wd_find(p.h) || g_wd_item_piece.count(p.h) || build.byId.count(p.h))
            continue;  // the catalog's own, or a part of one of its pieces
        const bool known = is_wearable(p.h) || appear_sub(p.h) >= 0;
        if (in(zt::CHILD_ITEMS, p.h) || in(zt::HEADS, p.h) || is_body_mesh(p.h) || in(zt::BARE_LAYERS, p.h) || in(zt::PUBIC, p.h) ||
            (!known && body_places.count(wd_slot(p.h)))) {
            continue;
        }
        const int k = dv2_on() ? dv2_kind(p.h) : wd_kind_of(p.h);  // dress2: else the kind the dump gave its place
        if (k < 0 || k >= WD_N) continue;
        const auto& who = g_people[it->second];
        if (vise::game::model_hash64(who.first.c_str()) != m) continue;
        const int sx = cc_sex(who.first, cc_tag(who.first));
        build.add(p.h, p.v, m, k, sx == 1 ? 2 : sx == 2 ? 1 : 0, who.second + "'s " + WD_ONE[k]);
    }
    // Starred rows of an earlier session that this one does not have.
    if (wd_load_kept())
        while (kept < g_wd_kept.rows.size()) {
            if (slice.expired()) return;
            back += wd_put_back(build, g_wd_kept.rows[kept++]);
        }
    if (!build.finish(slice) || slice.expired()) return;
    build.publish();
#ifdef LINKOARTS_PROBE
    wd_dump_all();
#endif
    if (back) logf("wardrobe: %zu favorites of an earlier session put back", back);
    wd_kept_settle();
    logf("wardrobe: %zu extra rows %s, library accepted %zu/%zu", g_wd_extra.size(),
         wd_index_partial() ? "partial" : "ready",
         g_wd_library.accepted.size(), g_wd_library.pending.size());
}
// ---- lookfilter: which of a person's pieces go on with their whole look (12-11, owner: "Surprise me" put a woman's look
// on Lucia and she came with a goatee line and a chin tuft). A look carried EVERY piece of its person that is not
// clothing, also pieces that are in none of the tables - an unnamed person of the street is made anew each time, with
// pieces nobody read before. Now a piece of theirs goes on only when it is known:
//  - a head, body or skin piece of the tables, or an appearance piece (hair, brows, makeup ...);
//  - a piece of the catalog (or a part of one), or one of the people's own (people_pieces.inc);
//  - a piece whose kind its place tells (hair, hair colour, makeup, tattoos, piercings ...);
//  - a piece in a place of the body's own: where the tables' heads, bodies and skin layers sit, and the places nearly
//    every one of the 377 people read has a piece in (LOOK_BODY_PLACES; no table lists those pieces).
// Facial and chest hair never go onto a woman's body with a look. The rest stays off and is written down (piece@place).
// modmee.ini: look_unknown=1 - every piece goes on, as before; look_keep= / look_drop= - pieces or places (hex), one by one.
constexpr uint32_t LOOK_BODY_PLACES[] = {
    0xEA24B45Eu,               // one of their own each (376 of the 377 people read)
    0xF87BA513u,               // everybody (2 pieces among all of them)
    0x2B7F9BC8u,               // 318 of 377
    0x96EDAE5Cu,               // teeth
    0x7C50AD43u, 0xBC5D1108u,  // eyebrows, their colour
    0x83A664E7u, 0xBB5A1E47u,  // eyelashes, their colour
    0x864B03AEu, 0x83BC550Au,  // hair, its colour
};
// ---- #6 freckles and moles (issue #6, the Body page's "Freckles and moles" rows): skin layers of a look's person, by the
// game's own place names (joaat checked; HANDOVER-issues-b.md "#6"): each is a piece with NO mesh, material or texture
// of its own, one overlay preset - leaving one off leaves no hole. 154 of the 377 people read wear at least one; Lucia's
// own three marks sit in other places (what they draw is not known) and are not touched.
// Three zones (the Body page's three rows): 1 face, 2 upper body, 4 legs. By place where the game has the piece in
// memory (wd_slot), else by the pieces read from the people (modmee_places.txt; five of them worn by nobody read).
struct MarkPlace {
    uint32_t place;
    int zone;
};
constexpr MarkPlace MARK_PLACES[] = {
    {0x9DCAFACAu, 1}, {0x977963DFu, 1},                                      // pigment_moles_head, pigment_freckles_head
    {0x42C0027Au, 2}, {0xE52CCFE4u, 2}, {0x6B8CCA4Bu, 2}, {0x9A87FA45u, 2},  // combo_body, pigment_moles/_freckles/_liverspots_body
    {0xD9FD195Au, 4}, {0x5C4266FAu, 4},                                      // pigment_moles_legs, pigment_freckles_legs
};
struct MarkPiece {
    uint32_t h;
    int zone;
};
constexpr MarkPiece MARK_PIECES[] = {  // sorted by h
    {0x09027764U, 1}, {0x0AEBFB2BU, 1}, {0x0F88046FU, 1}, {0x1E4A1393U, 1}, {0x20807E05U, 2}, {0x263CB2F9U, 2},
    {0x2D21998AU, 2}, {0x2DF84143U, 1}, {0x300DB716U, 1}, {0x301965E1U, 4}, {0x3036B76CU, 1}, {0x335C8927U, 2},
    {0x361A228FU, 2}, {0x3ABDDADAU, 1}, {0x468DCA1FU, 2}, {0x4A4579E9U, 1}, {0x4F020483U, 2}, {0x62EC9FBDU, 4},
    {0x66CEA497U, 1}, {0x70A73B32U, 4}, {0x7418E26EU, 2}, {0x757427EBU, 2}, {0x7969C9CDU, 1}, {0x81F1144CU, 1},
    {0x85DE0416U, 2}, {0x8989F992U, 2}, {0x8DCE80F3U, 2}, {0x937A0C4DU, 1}, {0x979AB39EU, 2}, {0xA0C8A80FU, 2},
    {0xA4FCAF4FU, 2}, {0xAA5B83D0U, 4}, {0xAAE1D9D4U, 2}, {0xAD93E849U, 1}, {0xB54E447FU, 4}, {0xBB2A5BAAU, 2},
    {0xBBF9A5A9U, 2}, {0xBCA47D59U, 2}, {0xBD186AF0U, 1}, {0xBD9561A8U, 2}, {0xC06F6634U, 2}, {0xC4F5EF39U, 2},
    {0xC8446963U, 4}, {0xC8BE9E9EU, 1}, {0xCB00A322U, 1}, {0xCDF35307U, 1}, {0xD0AC86ADU, 1}, {0xD455A43AU, 2},
    {0xD73893D1U, 1}, {0xD871D95BU, 2}, {0xDF6717A8U, 4}, {0xE04DC647U, 4}, {0xE2BC027DU, 2}, {0xEC7FBE5FU, 1},
    {0xF4E5A6D0U, 2}, {0xFC0A4F10U, 1},
};
int skin_mark(uint32_t h)  // 0: not a skin mark; else its zone bit (1 face, 2 upper body, 4 legs)
{
    const auto e = std::end(MARK_PIECES);
    const auto it = std::lower_bound(std::begin(MARK_PIECES), e, h, [](const MarkPiece& p, uint32_t x) { return p.h < x; });
    if (it != e && it->h == h)
        return it->zone;
    const uint32_t sl = wd_slot(h);
    if (sl)
        for (const auto& p : MARK_PLACES)
            if (p.place == sl)
                return p.zone;
    return 0;
}
bool look_places_known() { return g_wd_slots_done; }
bool look_pp_has(uint32_t h)
{
    const auto e = std::end(pp::PIECES);
    const auto it = std::lower_bound(std::begin(pp::PIECES), e, h, [](const pp::Piece& p, uint32_t x) { return p.h < x; });
    return it != e && it->h == h;
}
bool look_body_place(uint32_t sl)
{
    static std::unordered_set<uint32_t> places;
    if (places.empty()) {
        auto note = [&](const uint32_t* b, const uint32_t* e) {
            for (; b != e; ++b)
                if (const uint32_t p = wd_slot(*b))
                    places.insert(p);
        };
        note(std::begin(zt::HEADS), std::end(zt::HEADS));
        note(std::begin(zt::BODY_UPPER), std::end(zt::BODY_UPPER));
        note(std::begin(zt::BODY_LOWER), std::end(zt::BODY_LOWER));
        note(std::begin(zt::PUBIC), std::end(zt::PUBIC));
        note(std::begin(zt::BARE_LAYERS), std::end(zt::BARE_LAYERS));
        for (uint32_t p : LOOK_BODY_PLACES)
            places.insert(p);
    }
    return sl && places.count(sl);
}
// 0: the piece goes on with the look. 1: no table knows it and it sits in no place of the body's own. 2: facial or chest
// hair, and the look ends on a woman's body. 3: modmee.ini look_drop.
int look_off(uint32_t h, bool woman)
{
    const uint32_t sl = wd_slot(h);
    if (g_cfg.look_keep.count(h) || (sl && g_cfg.look_keep.count(sl)))
        return 0;
    if (g_cfg.look_drop.count(h) || (sl && g_cfg.look_drop.count(sl)))
        return 3;
    if (g_cfg.look_unknown)
        return 0;
    const int sub = appear_sub(h), k = wd_kind_of(h);
    if (woman && (k == 33 || k == 41 || (sub >= 3 && sub <= 6) || sub == 26 || sub == 27))
        return 2;
    if (is_known_identity(h) || k >= 0 || wd_piece_of_item(h) || look_pp_has(h))
        return 0;
    if (!g_wd_slots_done)
        return 0;  // the places are not read yet (the first seconds after a start): judged again once they are
    // 12-11 (owner 15:01, "are eyes bugged": a Surprise man came with EMPTY eye sockets): an unnamed person of the street
    // had 6 pieces whose place could not be read (place 0: none of the read places knows them) - his eyes among them -
    // and all 6 were left off. A piece whose place is not known is never left off (facial and chest hair on a woman's
    // body still are, above): only a piece in a known place that is none of the body's own is.
    if (!sl)
        return 0;
    return look_body_place(sl) ? 0 : 1;
}
// ---- LinkoArts (fork): whose a piece is that no list names. A set kept from another day can hold one: the game had it in
// memory then because somebody near wore it. People are asked into memory one after another, each with one outfit, till
// the game takes the piece; who that was is kept (modmee_piece_owners.txt) and held while the piece is worn.
bool wd_in_set(uint32_t h)
{
    for (const auto* row : {&g_wear.kinds, &g_wear.was})
        for (const auto& [k, v] : *row)
            if (wd_item_in(v, h)) return true;
    return false;
}
void wd_whose_load()
{
    static bool done = false;
    if (done) return;
    done = true;
    if (FILE* f = _wfopen((g_dir / L"modmee_piece_owners.txt").c_str(), L"rb")) {
        char line[96];
        unsigned h = 0, kit = 0;
        unsigned long long m = 0;
        while (fgets(line, sizeof line, f))
            if (sscanf(line, "%x %llx %x", &h, &m, &kit) == 3 && h && model_adult(m) && !model_child(m)) g_wd_whose[h] = {m, kit};
        fclose(f);
    }
}
void wd_whose_save()
{
    if (FILE* f = _wfopen((g_dir / L"modmee_piece_owners.txt").c_str(), L"wb")) {
        for (const auto& [h, w] : g_wd_whose) fprintf(f, "%08x %016llx %08x\n", h, static_cast<unsigned long long>(w.model), w.kit);
        fclose(f);
    }
}
bool wd_taken(uint32_t h)  // does the game take it now: asked of an outfit of our own
{
    const uint32_t c = coll_new();
    if (!coll_valid(c)) return false;
    const bool ok = coll_insert(c, h, WD_BASE);
    coll_release(c);
    return ok;
}
int wd_call_in(uint64_t m, uint32_t kit)  // as hold_outfit answers
{
    if (kit != WD_PLAIN) return hold_outfit(m, kit);
    request_model(m);
    return model_loaded(m) ? 2 : 0;
}
void wd_whose_tick()
{
    static std::vector<std::pair<uint64_t, uint32_t>> list;  // whom to ask, in which outfit
    static size_t at = 0;
    static double since = 0, next = 0;
    static bool ours = false;  // asked for by the search alone
    static std::set<uint32_t> nobodys;
    std::erase_if(g_wd_lost, [](uint32_t h) { return nobodys.count(h) || !wd_in_set(h); });
    auto leave = [&] {
        if (since > 0 && ours && at < list.size()) hold_drop(list[at].first, list[at].second);
        since = 0;
    };
    if (g_wd_lost.empty()) return leave(), void(at = 0);
    if (g_now < next || g_load_now) return;
    next = g_now + 0.1;
    if (list.empty()) {
        std::set<std::pair<uint64_t, uint32_t>> seen;
        auto put = [&](uint64_t m, uint32_t kit) {
            if (m && model_adult(m) && !model_child(m) && seen.insert({m, kit}).second) list.push_back({m, kit});
        };
        auto all = [&](uint64_t m) { for (const auto& [kit, pick] : model_outfits(m)) put(m, kit); };
        for (const uint64_t m : {g_cfg.src_model, g_full_model}) put(m, WD_PLAIN), all(m);  // whom looks are made from first
        for (const uint64_t m : pp::MODELS) put(m, 0);
        for (const uint64_t m : pp::MODELS) all(m);
    }
    auto found = [&](uint32_t h, const WdWhose* w) {
        if (w) g_wd_whose[h] = *w;
        if (const auto o = g_wd_extra_off.find(h); o != g_wd_extra_off.end()) o->second.until = g_now;
        ++g_wd_whose_gen;  // the keeper puts the set on again, with it
        if (!g_wd_refresh && !g_wd_unavailable && !wd_slot(h)) g_wd_refresh = true, g_wd_slot_at = 0;
    };
    const std::set<uint32_t> lost = g_wd_lost;
    if (since <= 0) {
        for (const uint32_t h : lost)
            if (wd_taken(h)) found(h, nullptr), g_wd_lost.erase(h);  // somebody near brought it
        if (g_wd_lost.empty()) return;
        if (at >= list.size()) {
            for (const uint32_t h : g_wd_lost) nobodys.insert(h), logf("wardrobe: nobody of %zu outfits has %08x", list.size(), h);
            g_wd_lost.clear(), at = 0;
            return;
        }
        if (at == 0) logf("wardrobe: whose %08x is, is looked for (%zu outfits)", *g_wd_lost.begin(), list.size());
        since = g_now, ours = !hold_known(list[at].first, list[at].second);
    }
    const WdWhose who{list[at].first, list[at].second};
    const int in = wd_call_in(who.model, who.kit);
    if (in == 0 && g_now - since < 4.0) return;
    if (who.kit == WD_PLAIN && g_now - since < 2.0) return;  // the model can be in for another outfit already, its pieces not yet
    bool theirs = false;
    if (in == 2)
        for (const uint32_t h : lost)
            if (wd_taken(h)) {
                theirs = true, found(h, &who), g_wd_lost.erase(h);
                logf("wardrobe: %08x is of model %016llx in outfit %08x - held while it is worn", h, static_cast<unsigned long long>(who.model), who.kit);
            }
    if (theirs) wd_whose_save(), ours = false;
    leave(), ++at;
}
// The owners of people's own pieces in a set: their models with their outfits stay in memory while the set is worn (the
// game takes a person's piece only then; let go 30 s after the last call). 0: one is still coming in - wait; else 2.
// Also the owners of what a kind given back puts on again (`was`: a piece of an earlier look can be a person's own).
int wd_hold_set(const WearSet& w)
{
    // One wait of 9 s at most for an owner (hold_outfit says "wait" for 8 s after every new request, and asks anew
    // every 15 s for one that does not come in: a set would be held back for half of all time). After that the set
    // goes on; a piece the game then refuses is left out for a while (wd_extra_refused). The wait starts anew once the
    // owner was not asked for in 30 s (its hold is let go by then: it has to come in again).
    wd_whose_load();
    int r = 2;
    auto piece = [&r](const Item& i, bool picked) {
        const WdExtra* x = wd_extra(i.h);
        const auto whose = g_wd_whose.find(i.h);
        const bool told = !(x && x->model) && whose != g_wd_whose.end();
        if (!x && !told) {
            // not built yet (the list of people's pieces comes some seconds after a start): a piece that is not
            // the catalog's is one of them - waited for, in the first minute only
            if (picked && !g_wd_extra_done && g_now < 60.0 && !wd_find(i.h))
                r = 0;
            return;
        }
        const uint64_t model = told ? whose->second.model : x->model;
        if (!model)
            return;
        WdOwner& ow = g_wd_owner[model];
        if (g_now - ow.last > 30.0)
            ow.since = g_now, ow.in = false;
        ow.last = g_now;
        const int h = wd_call_in(model, told ? whose->second.kit : 0);
        if (h == 2) {
            if (!ow.in)
                ow.in = true, wd_owner_in(model);
            return;
        }
        ow.in = false;
        if (h == 0 && g_now - ow.since < 9.0)
            r = 0;
    };
    for (const auto& [k, v] : w.kinds)
        for (const auto& i : v)
            piece(i, true);
    for (const auto& [k, v] : w.was)
        if (!w.has(k))
            for (const auto& i : v)
                piece(i, false);
    if (w.face.on()) {  // Copy face: the donor's model stays in memory while their face is worn (the same wait of 9 s)
        WdOwner& ow = g_wd_owner[w.face.model];
        if (g_now - ow.last > 30.0)
            ow.since = g_now, ow.in = false;
        ow.last = g_now;
        const int h = hold_outfit(w.face.model);
        if (h == 2) {
            if (!ow.in)
                ow.in = true, wd_owner_in(w.face.model);
        } else {
            ow.in = false;
            if (h == 0 && g_now - ow.since < 9.0)
                r = 0;
        }
    }
    return r;
}
// Copy face: a copied face is checked before it is ever worn - from a file too (a saved or imported character, an edited
// one): only an adult's, read through the adults-only check of their record (modmee_people), the head among that
// record's pieces, no story character's face and no child's piece. Then it waits for its owner in memory (wd_hold_set):
// until then the body keeps the head it has.
struct FcVerdict {
    uint64_t model = 0;
    uint32_t head = 0;
    bool ok = false;
};
std::vector<FcVerdict> g_fc_verdicts;  // (a handful at most: one per face copied or read this session)
bool fc_checked(const facecopy::Face& f, std::string* why = nullptr)
{
    if (!f.on())
        return false;
    // Recheck the destination before consulting the cached donor verdict.
    const int body = wd_body_sex();
    if (!body || wd_sex_of_model(f.model) != body) {
        if (why) *why = "the head and body rigs do not match";
        return false;
    }
    const uint32_t head = f.pieces.front().h;
    for (const auto& v : g_fc_verdicts)
        if (v.model == f.model && v.head == head) {
            if (!v.ok && why)
                *why = "this face could not be checked";
            return v.ok;
        }
    std::string reason;
    bool ok = !model_child(f.model);
    if (!ok)
        reason = "only adults can be copied";
    for (const Item& i : f.pieces)
        if (ok && (std::binary_search(std::begin(zt::CHILD_ITEMS), std::end(zt::CHILD_ITEMS), i.h) ||
                   facecopy::story_part(story_body::lucia, i.h) || facecopy::story_part(story_body::jason, i.h)))
            ok = false, reason = "it holds a piece no copied face may have";
    if (ok) {
        PersonRead r;
        std::string w;
        if (!person_load(f.model, r, &w))
            ok = false, reason = w.empty() ? "no checked record of this person on this PC yet (Read everyone once on Saved characters)" : w;
        else if (!std::any_of(r.items.begin(), r.items.end(), [&](const Item& x) { return x.h == head; }))
            ok = false, reason = "the head is not this person's";
    }
    if (g_fc_verdicts.size() > 64)
        g_fc_verdicts.erase(g_fc_verdicts.begin());
    g_fc_verdicts.push_back({f.model, head, ok});
    logf("copy face: %s's face (model %016llx, head %08x) %s%s", f.name.c_str(), static_cast<unsigned long long>(f.model), head,
         ok ? "checked: adult, their own head" : "not worn - ", ok ? "" : reason.c_str());
    if (why)
        *why = reason;
    return ok;
}
void fc_checked_forget(uint64_t model)  // a record read anew (Read everyone, a new copy): checked again on next use
{
    std::erase_if(g_fc_verdicts, [&](const FcVerdict& v) { return v.model == model; });
}
bool wd_face_drop_part()
{
#ifndef LOOK_ONLY
    return g_cfg.fc_drop_part;  // GUESS (T-FC4): the body's own face part comes off under a head that brings none
#else
    return false;
#endif
}
// A copied face goes on Lucia's and Jason's own bodies. While a whole look of another person is on, it rests (kept in the
// set, not worn): her look machine and his take the look's head for the look itself - a head of someone else in its
// place is "the look gone", and they put the whole look on again, at once and for as long as it takes (plugin.cpp: "a
// head that did not go on is tried again"; wear_ui.inc: "her own look is back on her"). GUESS (T-FC11): with the
// private switch fc_on_looks the face goes over a whole look too, its places left to the set (wd_face_place).
bool fc_on_looks()
{
#ifndef LOOK_ONLY
    return g_cfg.fc_on_looks;
#else
    return false;
#endif
}
bool fc_resting() { return g_wear.face.on() && cc_look_now() != -1 && !fc_on_looks(); }
bool wd_face_ready(const facecopy::Face& f)
{
    if (cc_look_now() != -1 && !fc_on_looks())
        return false;
    if (!fc_checked(f))
        return false;
    const auto it = g_wd_owner.find(f.model);
    return it != g_wd_owner.end() && it->second.in && g_now - it->second.last <= 30.0;
}
std::vector<Item> wd_face_on(const std::vector<Item>& cur, const facecopy::Face& f)  // (wd_merge: last, over everything)
{
    return f.on() && wd_face_ready(f) ? facecopy::overlay(cur, f, &story_body::place, wd_face_drop_part()) : cur;
}
// 12-15 (live test23): "Lucia's own head" after a Copy -> Head left the F5 copy, then the played one, with no
// head and no face part for ~5 s (the copied face's pieces went, nothing put the story head back; the body repair did).
// A list of Lucia's or Jason's (one of their identity pieces in it) with no head gets their story head, and their face part
// when it has none.
template<size_t N> void wd_add_story_head(std::vector<Item>& out, const story_body::Part (&parts)[N], bool face_too)
{
    for (const auto& p : parts)
        if (p.place == story_body::head || (face_too && p.place == story_body::face))
            out.push_back(Item{p.h, p.variant});
}
std::vector<Item> wd_head_guard(const std::vector<Item>& cur)
{
    const auto s = story_body::inspect(cur);
    if (s.has_lucia == s.has_jason)
        return cur;
    const bool lucia = s.has_lucia;
    // GUESS (0.42.3, #137): the teeth and the like in a look can stand in the other lead's own list too: Valentina's are
    // Lucia's. On Jason that made his list "one of Lucia's", the look's head "left over", and Lucia's head and eyes went in
    // for it: a body the checks refuse, so the look never came on or came off again. A list that shows only the other lead's
    // pieces is a look on this one: its head is the look's. (The set is the edited character's, as in wd_on_main.)
    if (g_cfg.look_head && lucia != ((g_cc_who ? g_cc_who : PERSCHAR_LUCIA) == PERSCHAR_LUCIA))
        return cur;
    const uint32_t own_head = lucia ? 0x144e6ee3u : 0x1ffa54dcu, own_face = lucia ? 0x9b098d4eu : 0x90355d25u;
    // test25 live: the F5 copy kept Ali's head after "Lucia's own head" (the set compares kinds only, so it looked
    // satisfied). A head that is not the story head, with no face copied now (wd_merge calls this only then), no whole look
    // and no "head from" person, is what a copied face left: it gives way to the story head (and its face part).
    const bool look_head = cc_look_now() != -1 || cc_head_now() >= 0 ||
                           (lucia ? g_cfg.enabled && contains(g_src_items, s.h.h) : g_ol.st != OlState::Off && contains(g_ol.items, s.h.h));
    const bool leftover = s.h.h && s.h.h != own_head && !look_head;
    if (s.h.h && !leftover)
        return cur;
    std::vector<Item> out;
    for (const auto& i : cur) {
        const uint32_t pl = story_body::place(i.h);
        if (leftover && (pl == story_body::head || (pl == story_body::face && i.h != own_face)))
            continue;
        out.push_back(i);
    }
    const bool face_missing = !story_body::inspect(out).f.h;
    if (lucia)
        wd_add_story_head(out, story_body::lucia, face_missing);
    else
        wd_add_story_head(out, story_body::jason, face_missing);
    static double said = -100;
    if (g_now - said > 10) {
        said = g_now;
        logf("wardrobe: a list of %s's had %s - %s story head put in (%zu -> %zu pieces)", lucia ? "Lucia" : "Jason",
             leftover ? "a copied face's head left over" : "no head", lucia ? "her" : "his", cur.size(), out.size());
    }
    return out;
}
// a piece in the places of the face worn now (head, face part): the set's business, as a kind it picks (the look machines
// leave it to the keeper: never "the look's head is gone, the look goes on again")
bool wd_face_place(uint32_t h)
{
    const facecopy::Face& f = g_wear.face;
    if (!f.on() || !wd_face_ready(f))
        return false;
    if (wd_item_in(f.pieces, h))
        return true;
    const uint32_t pl = story_body::place(h);
    return pl && (std::find(f.places.begin(), f.places.end(), pl) != f.places.end() || (pl == facecopy::P_FACE && wd_face_drop_part()));
}
// a piece of a look that is on now: Jason's whole look, the look on Lucia (people keep no "worn before": no rule asks for theirs)
bool wd_look_piece(uint32_t h)
{
    if (g_ol.st != OlState::Off && contains(g_ol.items, h))
        return true;
    return g_cfg.enabled && contains(g_src_items, h);
}
// the kinds of a page that have pieces for this body
bool wd_extra_visible(const WdExtra& x, int sex)
{
    if (wd_garment(x.kind) && !wd_extra_usable(x.h))
        return false;
    if (x.stock) {
        const int body = sex ? sex : wd_clothing_body();
        return !g_pe.on && body && (g_wd_wear_any || wd_fits_sex(x.sex, body));
    }
    return x.kind == 19 || (x.kind == 32 && !g_pe.on) || wd_fits_sex(x.sex, sex);
}
std::vector<int> wd_page_kinds(int page, int sex)
{
    std::vector<int> out;
    if (page < 0 || page >= WD_NPAGES)
        return out;
    for (int k : WD_PAGES[page].kinds) {
        const auto& shop = wd_kind_list(k);
        bool visible = std::any_of(shop.begin(), shop.end(), [&](uint16_t i) {
            const auto& p = wd::PIECES[i];
            return (k == 19 || wd_fits(p, sex)) && wd_usable(p);
        });
        if (!visible && static_cast<size_t>(k) < g_wd_extra_kind.size()) {
            const auto& extras = g_wd_extra_kind[k];
            visible = std::any_of(extras.begin(), extras.end(), [&](uint32_t i) {
                return wd_extra_visible(g_wd_extra[i], sex);
            });
        }
        if (visible)
            out.push_back(k);
    }
    return out;
}
// A main character's look machine (Jason's whole look, Lucia's look): its list with the wardrobe set laid over it, so
// it never takes the set off again. The set is the one in the editor's file (g_cc_who): the played one's, except
// while the editor works on the other one.
std::vector<Item> wd_on_main(std::vector<Item> w, uint32_t who)
{
    const uint32_t mine = g_cc_who ? g_cc_who : PERSCHAR_LUCIA;
    if (!who || who != mine || full_pending(who))
        return w;
    body_preset::compose(who,w);
    const auto& effective = gt_main_set(who);
    if (effective.empty()) return w;
    auto out = wd_merge(w, effective, hairwear::played(who));
    hairwear::trim(who, out, effective);
    return out;
}

// A worn piece in one of the kinds the wardrobe set of a main character picks or takes off: the wardrobe keeper's
// business as well. What the game shows for a picked piece is not always that piece - a hair colour shows as the tinted
// hair pieces - and her look machine dressed her again and again to take those off (12-10, log: "stays on" five pieces
// after "Blonde Balayage" was picked; the keeper already knows such a piece as one the body "does not show").
bool wd_main_set_kind(uint32_t h, uint32_t who)
{
    const uint32_t mine = g_cc_who ? g_cc_who : PERSCHAR_LUCIA;
    if (!who || who != mine || g_wear.empty())
        return false;
    if (wd_face_place(h))
        return true;  // Copy face: the head's places are the set's while a face is worn
    for (const auto& [k, v] : g_wear.kinds)
        if (wd_in_kind(k, h))
            return true;
    return false;
}
// a piece of the wardrobe set laid over a main character's look (wd_on_main): his look machine leaves those to the
// keeper (some never read back off a body, as tattoos: his look was put on again for them)
bool wd_main_set_piece(uint32_t h, uint32_t who)
{
    const uint32_t mine = g_cc_who ? g_cc_who : PERSCHAR_LUCIA;
    if (!who || who != mine || g_wear.empty())
        return false;
    if (h == hairwear::choppy && hairwear::active(who, g_wear))
        return true;
    if (wd_face_place(h))
        return true;
    for (const auto& [k, v] : g_wear.kinds)
        if (wd_item_in(v, h))
            return true;
    for (const auto& [k, v] : g_wear.was)
        if (wd_item_in(v, h))
            return true;
    return false;
}

// Any colour (haircol.inc): on the hair colour kind for the hair, on the beard colour and the eyebrow kind for beard,
// eyebrows and chest hair. Lucia and Jason only (a person of the world keeps the game's colours).
std::string su_hc_recent_text(int t);  // ui1.inc
int hc_kind_target(int k) { return k == 32 ? 0 : k == 34 || k == 35 ? 1 : -1; }
bool hc_kind_on(int k) { return !g_pe.on && hc_kind_target(k) >= 0 && g_cc_hair.t[hc_kind_target(k)].on; }
bool g_hc_game_list = false;
bool hc_from_preview(HcMapColours& out);
int su_hc_preset_now(const HcCol& c);
// The colour pages have their own rows and never run the thumbnail rack.
extern int g_hc_state;  // haircol_game.inc (below in the build)
bool hc_wheel_only(int k) { return !g_pe.on && (k == 32 || k == 34); }
bool hc_begin(HcCol& c)
{
    if (c.on) return true;
    HcCol fresh;
    if (!hc_from_preview(fresh.colours)) return false;
    fresh.on=fresh.mapped=true;
    auto sample=[](uint32_t p,int& h,int& s,int& v){hc_hsv(p&255,(p>>8)&255,(p>>16)&255,h,s,v);};
    sample(fresh.colours.px[0][0],fresh.h,fresh.s,fresh.v);
    sample(fresh.colours.px[0][15],fresh.th,fresh.ts,fresh.tv);
    c=fresh;
    return true;
}
void hc_rows(CcView& v, int k)
{
    const int t = hc_kind_target(k);
    if (t < 0 || g_pe.on)
        return;
    // ui3 (12-19, Main's brief: "presets row first, a recent-colours row, the wheel as one focus stop"): the quick picks
    // as rows of swatches - the presets, then the colours used last (newest first) - ahead of the modes and the wheel; the
    // wheel stays one row (its own recent swatches move to that row)
    const bool quick3 = cc_ui3_on();
    auto quick = [&](CcView& to, const HcCol& cc) {
        cc_row(to, 5, su_hc_preset_text(), A_HC_PRESET, t, cc_flags(SU_HC_NPRESET, cc.on ? su_hc_preset_now(cc) : -1));
        to.rows.back().pic = 20;
        const std::string rec = su_hc_recent_text(t);
        std::string names, flags;
        for (size_t at = 0; at < rec.size();) {
            const size_t e = std::min(rec.find(';', at), rec.size());
            int h = 0, s = 0, vv = 0;
            if (sscanf(rec.substr(at, e - at).c_str(), "%d,%d,%d", &h, &s, &vv) == 3) {
                names += (names.empty() ? "" : "|") + hc_words(h, s, vv);
                flags += cc.on && cc.h == h && cc.s == s && cc.v == vv ? '1' : '0';
            }
            at = e + 1;
        }
        if (!names.empty()) {
            cc_row(to, 5, names, A_HC_RECENT, t, flags);
            to.rows.back().pic = 23;
            to.rows.back().var = rec;
        }
    };
    size_t quickAt = 0;  // hair: where the quick rows go (made where the colour of the mode is known)
    if (!t) {
        cc_row(v, 5, "Custom|Game presets", A_HC_VIEW, 0, cc_flags(2, g_hc_game_list ? 1 : 0));
        if (g_hc_game_list)
            return;
    }
    HcCol c = g_cc_hair.t[t];
    if (const char* note = hc_note(t)) {  // not on this game, or resting: said here
        cc_row(v, 4, note);
        if (g_hc_state < 0)
            return;  // (no wheel that does nothing)
    }
    if (!t) {
        // Panel thread sees only the completed swatches. Never retain the preview's address.
        if (!c.on && !hc_begin(c)) c=HcCol{};
        HcMapColours m;
        if (c.on) hc_palette(c,m);
        quickAt = v.rows.size();
        cc_row(v,5,"Base|Tips|Advanced",A_HC_MODE,0,cc_flags(3,int(g_hc_mode)));
        if (c.on) {
            v.rows.back().pic=22;
            v.rows.back().var.assign(reinterpret_cast<const char*>(m.px),sizeof m.px);
        }
        if (g_hc_mode==HcMode::Advanced) {
            cc_row(v,5,"All hair|Group 1|Group 2|Group 3|Group 4",A_HC_GROUP,0,cc_flags(5,g_hc_pick.group));
            if (c.on) {
                v.rows.back().pic=21;
                v.rows.back().var.assign(reinterpret_cast<const char*>(m.px),sizeof m.px);
            }
            cc_row(v,5,"Full length|Roots|Upper|Lower|Tips",A_HC_PART,0,cc_flags(5,g_hc_pick.part));
            HcCol raw=c;
            raw.streak=0;
            if (raw.tip) raw.last={-1,-1};
            hc_selected(raw,g_hc_pick,c.h,c.s,c.v);
        } else {
            cc_row(v,5,"Linked tips|Separate tips",A_HC_TIP,0,cc_flags(2,c.tip?1:0));
            if (g_hc_mode==HcMode::Tips && c.tip) {
                c.h=c.th; c.s=c.ts; c.v=c.tv;
            } else if (c.on && c.mapped) {
                const auto p=c.colours.px[0][g_hc_mode==HcMode::Tips ? 15 : 0];
                hc_hsv(p&255,(p>>8)&255,(p>>16)&255,c.h,c.s,c.v);
            }
        }
        cc_row_slider(v,"Streaks",std::to_string(c.streak)+"%",float(c.streak),0.f,100.f,0.f,c.streak!=0,A_HC,6);
        if (quick3) {  // first on the page (the colour of the mode chosen now lights its preset)
            CcView q;
            quick(q, c);
            v.rows.insert(v.rows.begin() + static_cast<std::ptrdiff_t>(quickAt), q.rows.begin(), q.rows.end());
        } else {
        cc_row(v, 5, su_hc_preset_text(), A_HC_PRESET, 0, cc_flags(SU_HC_NPRESET, c.on ? su_hc_preset_now(c) : -1));
        v.rows.back().pic = 20;
        }
        if (!c.on && g_hc_mode!=HcMode::Base)
            cc_row(v,4,"Choose a base colour or wait for the hair to load.");
    }
    else if (quick3)
        quick(v, c);  // the beard and eyebrows: their presets and last colours too, right above their wheel
    const char* title=t ? "Beard and eyebrow colour" : g_hc_mode==HcMode::Tips ? "Tip colour" :
        g_hc_mode==HcMode::Base ? "Base colour" : "Strand colour";
    cc_row(v,4,std::string(title)+" - drag on the ring and the square",A_NONE,t,quick3 ? std::string() : su_hc_recent_text(t));
    CcRow& r = v.rows.back();
    r.pic = 30;
    char b[48];
    snprintf(b, sizeof b, "%d,%d,%d,%d", c.h, c.s, c.v, c.on ? 1 : 0);
    r.var = b;  // the colour now and whether it is on (the wheel draws from it; the sliders are not on the page)
    if (g_cc.sel == static_cast<int>(v.rows.size()) - 1)  // while the wheel is chosen (12-11 15:05: a row like any other)
        v.keys = std::string("Left/Right: colour   Shift+Up/Down: brightness   Shift+Left/Right: strength   Home: the game's own colour   Up/Down or Tab: next row") +
                 (hc_wheel_only(k) ? "" : "   Enter: on to the shapes") + "   PgUp/PgDn page   Esc or F5 close";
    else if (hc_wheel_only(k))
        v.keys = k == 32 ? "Left/Right: choose group, length or swatch   Up/Down: next row   Home on wheel: restore preset" :
                           "Up/Down or Tab: choose   Left/Right: kinds   Enter: pick   PgUp/PgDn page   Esc or F5 close";
}
// Home on the wheel returns to the chosen preset. Category defaults reset both.
void cr_default(int k);
void hc_wheel_default(int t, int k)
{
    if (t < 0 || t >= HC_N || g_pe.on)
        return;
    HcCol& x = g_cc_hair.t[t];
    const bool was = x.on;
    if (was) {
        cc_mark(A_HC_ON * 4096 + t + 1);
        x.on = false;
        cc_touch();
    }
    if (k == 32 && wd_cur().has(k))
        g_cc_note = "Hair: back to the selected game preset.";
    else if (hc_wheel_only(k) && wd_cur().has(k))
        cr_default(k);
    else
        g_cc_note = std::string(t == 2 ? "Lower hair" : t ? "Beard and eyebrows" : "The hair") + (was ? ": the game's own colour again (Undo goes back)." : ": the game's own colour already.");
    logf("ui2: colour wheel - %s: the game's own colour (any colour was %s)", t ? hc_target_name(t) : "hair", was ? "on" : "off");
}

bool cr_default_on(const WearSet& w, int k);  // cat_reset.inc (ui2: a category's Default card)
std::string cr_default_word();
void cr_default(int k);
modmee::ink::Browser g_ink_groups;
struct InkLocation { modmee::ink::Area group; std::string terms; };
const InkLocation& su_ink_location(uint32_t h,int index);
int g_su_col0 = 0;  // ui2: the grid column su_wd_cards starts at (after the None / Default cards)
void su_kind_counts(CcView& v, const std::vector<int>& kinds, int sex);  // ui1.inc
void su_wd_cards(CcView& v, int k, const std::vector<uint16_t>& rows, const std::vector<uint32_t>& xrows, size_t xn, const std::vector<Item>* picked);  // ui1.inc
std::vector<int> g_wd_strip_kinds;  // shop-ui: the wardrobe kinds of the strip, in its order (cc_publish fixes their marks during a try-on)
void cc_defaults_row(CcView& v);  // creator.inc: "Return to Defaults", the first row of every category page
#include "clothcolour.inc"
#include "stock_view.inc"
uint32_t su_fit_worn(int k);
// The edit set wins over the last frame's wardrobe, including explicit None.
uint32_t wd_worn_choice(const WearSet& w,int k)
{
    if(w.has(k)){
        const auto& v=w.kinds.at(k);
        return v.empty() ? 0 : v.front().h;
    }
    for(const auto& i:g_wd_seen) if(wd_in_kind(k,i.h))return i.h;
    return 0;
}
// Offer an explicit try-on. A different rig must never silently change a saved haircut.
int wd_hair_alternative(uint32_t current,int body,bool hat)
{
    const auto src=hairfit::style(current);
    if(!body || !src.body || src.body==body)return -1;
    const auto* cut=wd_find(current);
    if(!cut)return -1;
    int best=-1, score=-1;
    for(uint16_t i:wd_kind_list(31)){
        const auto& candidate=wd::PIECES[i];
        const auto info=hairfit::style(candidate.h);
        if(info.body!=body || info.family!=src.family || !wd_usable(candidate))continue;
        // Keep the same named cut when it exists. Prefer an available hat
        // version and then a plain cut before another pattern.
        int rank=1000 + 4000*int(candidate.name==cut->name) + 2000*int(hat && info.hat)
            - int(std::strlen(wd::STR[candidate.name]));
        if(rank>score){score=rank; best=int(i);}
    }
    return best;
}
void wd_clothes_filter_row(CcView& v)
{
    cc_row(v, 7, "Clothing filter\x1f" "Fits body|All clothes", A_WD_CLOTHES_FILTER, 0, g_wd_wear_any ? "01" : "10");
}
void wd_clothes_filter_press(int chip)
{
    if (chip < -1 || chip > 1 || g_cc.cmp) return;
    const bool any = chip < 0 ? !g_wd_wear_any : chip == 1;
    if (any == g_wd_wear_any) return;
    lk_write("wear_any", any);
    load_cfg(true);
    if (g_wd_wear_any != any) {
        g_cc_note = "Could not save the clothing filter.";
        return;
    }
    // A colourway list can still point at a hidden cut. Keep the search
    // even if the chosen category no longer contains any matching pieces.
    g_clothcolour = {};
    g_wd_keep_search = cc_is_wd(g_cc.page) && cc_wd_index(g_cc.page) == 3;
    ++g_cc.top;
    g_cc_note = any ? "All clothes. Other cuts may clip." : "Showing clothes for this body.";
}
bool wd_hidden_fit(uint32_t key);
#ifdef MODMEE_LOCAL_GARMENTS
constexpr int A_AI_MINE=930;
void ai_rows(CcView&,int,const std::vector<int>&);
void iu_rows(CcView&,int);
void iu_select(CcView&);
bool iu_press(const CcRow&,int);
// garment_studio.inc (Custom clothing): its rows (true: it fills the page), presses and sliders
namespace gf {
constexpr int Open=18320,Filter=18321,Page=18322,Select=18323,Paste=18324,Refresh=18325,Back=18326,Toggle=18327,Try=18328,Close=18329,Star=18330,Save=18331;
bool rows(CcView&);
bool press(const CcRow&,int);
bool star(const CcRow&);
void close();
}
bool gs_rows(CcView&,int);
bool gs_models_open();
void gs_models_page(CcView&);
bool gs_models_back();
bool gs_model_search(int action);
bool gs_press(const CcRow&,int);
bool gs_slide(const CcRow&,bool,float,int,bool);
#endif
void wd_build(CcView& v, int page)
{
#ifdef MODMEE_LOCAL_GARMENTS
    if(page==3 && !g_pe.on && !g_cc.cmp && !g_wear_cross && gs_models_open() && gs_rows(v,page)){
        g_wd_strip_kinds.clear();return;
    }
    if(page==3 && !g_pe.on && !g_cc.cmp && !g_wear_cross && gf::rows(v)){
        g_wd_strip_kinds.clear();return;
    }
#endif
    const WdPage& P = WD_PAGES[page];
    const int sex = wd_ui_sex();
    const auto kinds = wd_page_kinds(page, sex);
    const WearSet& w = wd_cur();
    const std::string who = wd_who();
    int& sel = g_wd_sel[page];
    if (!kinds.empty() && std::find(kinds.begin(), kinds.end(), sel) == kinds.end())
        sel = kinds.front();
    {  // another page or kind: what was typed for the last one goes (not when the search itself led there)
        static int last = -1;
        const int key = page * 100 + sel;
        if (last >= 0 && key != last && !g_wd_keep_search)
            g_cc.search.clear();
        g_wd_keep_search = false;
        last = key;
    }
    v.keys = "Type to search   Up/Down choose   Enter: put it on (again: take it off, for tattoos, makeup and jewellery)   Del: none   Home: default   PgUp/PgDn page   Esc or F5 close";
    cc_row(v, 2, cc_upper(P.tab) + " - " + cc_upper(who));
    if (g_wd_extra_done && wd_index_partial())
        cc_row(v, 4, "Some clothing could not be indexed. See Saved characters for diagnostics.");
    if (!g_pe.on && sel == 31 && !kinds.empty()) {
        const bool free = !wd_cut_pending(w);
        cc_row(v, 6, "Follow game hairstyle", A_WD_OWN, 31, free ? "on now" : "Clear hair pick", free);
    }
    cc_defaults_row(v);  // the kind in view goes back to their defaults (was "Give everything on this page back", at the bottom)
    if (page == 3)
        wd_clothes_filter_row(v);
    const bool wheel = !kinds.empty() && hc_wheel_only(sel);  // colour pages build their own controls
    if (!wheel) {
        v.card_style=g_grid_style;
        cc_row(v,7,"Cards\x1f" "Compact|Large|Styles",A_GRID_STYLE,0,
               g_grid_style==0 ? "100" : g_grid_style==1 ? "010" : "001");
        if(page==3)
            cc_row(v,7,"Clothing fit\x1f" "Layered|Classic|Solo",A_PREVIEW_LAYERS,0,
                   g_stack_clothes ? "100" : g_solo_preview ? "001" : "010");
        if(!g_pe.on && page==3 && g_stack_clothes)
            cc_row(v,4,"Auto-fit layers up to 4 extra pieces. More layers can lower FPS.");
        if(!g_pe.on && page==3)
            cc_row(v,7,"Failed fits\x1f" "Hide|Show",A_GRID_RETRY,0,g_grid_retry ? "01" : "10");
        // shop-ui: says how this kind works now - a try-on rack (rest on a piece, Enter keeps it) or a stack (Enter adds, again takes off)
        const bool stack = !kinds.empty() && wd_stack(sel);
        const std::string pick = std::string(kinds.size() > 1 ? "Pick a kind above (Left/Right). " : "") +
                                  (modmee::wardrobe::clothing(sel) ? "Click to try on. Click again to keep. One item per category." :
                                  sel == 23 ? "Rest on a watch to preview. Enter keeps it or removes a worn watch." :
                                  stack ? "Enter adds a piece, again takes it off." : "Rest on a piece to try it on, Enter keeps it.");
        if (g_pe.on)  // a person of the world: nothing stays until Save
            cc_row(v, 4, pick + " Apply to all updates every " + g_pe.label + " in the world.");
        else if (sel == 38)
            cc_row(v,4,"Select to add a design. Select again to remove it. Close F5 to apply.");
        else if(modmee::wardrobe::clothing(sel))
            cc_row(v,4,"Click to try on. Click again or press Enter to keep. Close F5 to apply.");
        else if (sel == 31)
            cc_row(v, 4, "Enter keeps a cut. Follow game hairstyle clears just the cut. Default can select the original cut. A swapped look may supply its own hair.");
        else
            cc_row(v, 4, pick + " It stays in every look and through the story; what you choose in a shop or at a barber's is kept too.");
    }
    if (sel == 19)
        cc_row(v, 4, "All mask fits are shown. Search Mascot for animal heads. Fit varies by body.");
    else if (page != 3 && !wheel)
        cc_row(v, 7, "Show pieces\x1f" "For this body|Both sexes", A_WD_ALL, 0, g_wd_all ? "01" : "10");
    if (page == 3)
        cc_row(v, 4, g_wd_wear_any ? "Matching cuts are preferred. Other cuts may clip."
                                   : "Only matching cuts are shown. Changing the filter keeps your current outfit.");
    else if (g_wd_all && !wheel && sel != 19)
        cc_row(v, 4, "Pieces made for the other sex's body go on too. Some sit loosely or cut into the body, and a few do not show at all.");
    if (!wheel && (sel==31 || sel==17)) {
        const auto style=hairfit::style(su_fit_worn(31));
        const bool hat=su_fit_worn(17)!=0;
        const int body=wd_body_sex();
        if (body == 1 && style.item == hairwear::undercut && su_hair_fit_available()) {
            cc_row(v,4,"Platinum Undercut Mullet can float on this head. Fit uses Choppy Mullet for this session and keeps your saved cut.");
            cc_row(v,7,"Mullet fit\x1f" "Fit to head|Original cut",A_WD_HAIR_FIT,0,hairwear::enabled(g_cc_who) ? "10" : "01");
        } else if(style.body && body && style.body!=body){
            cc_row(v,4,"This haircut was made for a different head and may float.");
            if(sel==31 && g_cc.search.empty()){
                const int alt=wd_hair_alternative(style.item,body,hat);
                if(alt>=0)cc_row(v,0,"Try "+wd_arg_label(alt),A_WD_PIECE,alt,"For this body");
            }
        }else if(style.body && !style.hat && hat)
            cc_row(v,4,"This style has no hat version. Surprise Me on the hair page picks a cut with a hat version.");
    }
    if (kinds.empty()) {
        cc_row(v, 4, "The game has nothing of this for " + who + "'s body.");
        v.rows.back().pic = 40;
        return;
    }
    if (page == 1 && wd_body_sex() == 2)  // shop-ui (12-10): said, not hidden - the owner may still want to try one
        cc_row(v, 4, "Makeup and nails are made for women: on a man's body they may not show.");
    if (!(page == 1 && wd_body_sex() == 2) && !wheel) {  // shop-ui (12-10): every page gets its "Surprise me" (makeup and nails show on no man's body)
        static const char* const what[] = {"random hair", "random makeup and nails", "random tattoos", "a random outfit", "random accessories"};
        cc_row(v, 0, "Surprise me", A_SURPRISE_WD, page, page >= 0 && page < 5 ? what[page] : "");
    }
#ifdef MODMEE_LOCAL_GARMENTS
    if(!g_pe.on && !wheel && !g_cc.cmp && !g_wear_cross){
        if(gs_rows(v,page)){  // Custom clothing is open: its pages take the wardrobe's place
            g_wd_strip_kinds.clear();
            return;
        }
        if(page==3) cc_row(v,0,"GTAFits",gf::Open,0,"Browse outfits");
        if(page==3 && furrvi::files(g_dir).there) cc_row(v,0,furrvi::files(g_dir).studio?"FurrVI Studio":"VicePeds characters",gf::Open,1,furrvi::files(g_dir).studio?"Saved looks and projects":"Import them");
        iu_rows(v,page);
        ai_rows(v,page,kinds);
    }
#endif
    g_wd_strip_kinds.clear();
    if (kinds.size() > 1)  // shop-ui: the kinds are a strip under the tabs (Left/Right or a click); a picked kind has a mark
        for (size_t c = 0; c < kinds.size(); ++c) {
            g_wd_strip_kinds.push_back(kinds[c]);
            v.kinds.push_back(WD_SHORT[kinds[c]]);
            v.kind_changed.push_back(w.has(kinds[c]) || hc_kind_on(kinds[c]) ? 1 : 0);
            if (kinds[c] == sel)
                v.kind = static_cast<int>(c);
        }
    if (kinds.size() > 1)
        su_kind_counts(v, g_wd_strip_kinds, sex);  // ui1: the pieces of each kind, on its chip
    const int k = sel;
    const std::string kn = wd_lower(WD_SHORT[k]);
    hc_rows(v, k);  // any colour (hair colour, beard colour, eyebrows)
    if (wheel && (k != 32 || !g_hc_game_list))
        return;
    if (!wheel) {
        wd_load_favorites();
        cc_row(v,7,"Show\x1f" "All|Favorites|Recent",A_WD_FAVORITES,0,g_wd_recent_only ? "001" : g_wd_favorites_only ? "010" : "100");
        const auto settings=su_settings();
        for (size_t i=0;i<settings.size();++i) {
            const auto& s=settings[i];
            if (s.rows.empty() || s.rows.front()!=3) continue;
            cc_row(v,7,"Local item pictures\x1f" "Off|On",A_SETTING,int(i),cc_flags(2,su_setting_now(s)));
            break;
        }
    }
    cc_row(v, 3, g_cc.search, A_SEARCH, 0, k==38 ? "Search by design, body area or item ID" :
           "Search " + kn + " by name, colour or item ID");
    if (wd_stock_view(v, k, w))
        return;
    if (clothcolour_rows(v, k, sex, w))
        return;
    const bool decided = w.has(k), none = decided && w.kinds.at(k).empty() && !w.partial(k);
    if (!g_pe.on && !wheel && k != 31) {  // (a person: their own is the Default card)
        const int look = k >= 31 ? cc_look_now() : -1;  // the kinds of a look: hair, beard, brows, make-up ...
        cc_row(v, 6, look >= 0 ? "The look's " + kn + " (" + g_people[static_cast<size_t>(look)].second + "'s)" : who + "'s own " + kn, A_WD_OWN, k,
               decided ? "" : "on now", !decided);
    }
    const WdSearch q(g_cc.search);
    const bool recent = !wheel && g_wd_recent_only;
    const bool favorites = !wheel && (g_wd_favorites_only || recent);
    const bool hiding=page==3 && !g_stack_clothes && !g_pe.on && !g_grid_retry && !g_wear_cross;
    const int fit_body = (favorites || hiding) && !g_pe.on ? wd_clothing_body() : 0;
    auto listed = [&](int arg) {
        if (!g_pe.on && (favorites || hiding) && wd_garment(wd_arg_kind(arg))) {
            arg=wd_garment_arg(arg,fit_body);
            if(arg<0 || (hiding && wd_hidden_fit(wd_arg_item(arg).h))) return false;
        }
        if (!favorites) return true;
        return recent ? g_wd_recent.has(wd_favorite_key(arg)) : g_wd_favorites.has(wd_favorite_key(arg));
    };
    // people's own pieces of this kind (wear.inc), after the catalog's - Lucia's own hair first of all
    std::vector<uint32_t> xrows;
    size_t xn = 0;
    const WdExtra* lucia_hair = k == 31 ? wd_extra(WD_LUCIA_HAIR) : nullptr;
    if (lucia_hair && (!wd_extra_visible(*lucia_hair, sex) || !q.matches(lucia_hair->h, lucia_hair->low) ||
                       !listed(WD_XARG+int(lucia_hair-g_wd_extra.data()))))
        lucia_hair = nullptr;
    std::vector<uint16_t> rows;
    size_t n = 0;
    for (uint16_t i : wd_kind_list(k)) {
        const wd::Piece& p = wd::PIECES[i];
        if ((k != 19 && !wd_fits(p, sex)) || !wd_usable(p) || !listed(i) ||
            (!q.shop(i) && (k!=38 || !q.matches(p.h,wd_label_lower(i)+" "+su_ink_location(p.h,i).terms))))
            continue;
        ++n;
        rows.push_back(i);
    }
    if (static_cast<size_t>(k) < g_wd_extra_kind.size())
        for (uint32_t xi : g_wd_extra_kind[static_cast<size_t>(k)]) {
            const WdExtra& x = g_wd_extra[xi];
            // Hair pigments have no body mesh. Do not filter them by the donor's body.
            if (&x == lucia_hair || !wd_extra_visible(x, sex) || !listed(WD_XARG+int(xi)) ||
                (!q.matches(x.h,x.low) && (k!=38 || !q.matches(x.h,x.low+" "+su_ink_location(x.h,-1).terms))))
                continue;
            ++n, ++xn;
            xrows.push_back(xi);
        }
    n += lucia_hair ? 1 : 0;
    char b[128];
    snprintf(b, sizeof b, "%zu %s", n, n == 1 ? "piece" : "pieces");
    if (wheel) {
        v.keys = "Type to search   Enter: apply preset   Home: default   PgUp/PgDn page   Esc or F5 close";
        cc_row(v, 2, std::to_string(n) + " GAME PRESETS");
        cc_row(v, 0, "Default", A_WD_DEFAULT, k, cr_default_word());
        auto preset = [&](int arg) {
            const uint32_t h = wd_arg_item(arg).h;
            const bool worn = decided ? wd_item_in(w.kinds.at(k), h) : contains(g_wd_seen, h);
            cc_row(v, 0, wd_arg_label(arg), A_WD_PIECE, arg, worn ? (hc_kind_on(k) ? "base" : "on now") : "", worn);
        };
        for (uint16_t i : rows)
            preset(i);
        bool characters = false, tints = false;
        for (uint32_t xi : xrows) {
            if (g_wd_extra[xi].model && !characters)
                cc_row(v, 2, "CHARACTER PRESETS"), characters = true;
            if (!g_wd_extra[xi].model && !tints)
                cc_row(v, 2, "MORE GAME TINTS"), tints = true;
            preset(WD_XARG + static_cast<int>(xi));
        }
    } else {
        cc_row(v, 2, std::string(b) + (recent ? "   /   RECENT" : favorites ? "   /   FAVORITES" : "   /   STAR OR INSERT TO FAVORITE"));
        const auto grid_start=v.rows.size();
        // ui2 (12-11): None and Default, the first two cards of the category's grid (Del / Home on the keyboard; Undo / Redo)
        int col = 0;
        if (wd_can_none(k)) {
            cc_row(v, 6, "None", A_WD_NONE, k, none ? "on now" : "", none);
            CcRow& r = v.rows.back();
            r.pic = 50, r.gx = col++, r.tag = 1, r.wk = k, r.var = "All " + kn + " off";
        }
        {
            const bool d_on = cr_default_on(w, k);
            cc_row(v, 6, "Default", A_WD_DEFAULT, k, d_on ? "on now" : "", d_on);
            CcRow& r = v.rows.back();
            r.pic = col == 0 ? 50 : 52, r.gx = col++, r.tag = 2, r.wk = k, r.var = cr_default_word();
        }
        if (lucia_hair) {
            const bool on = decided ? wd_item_in(w.kinds.at(k), lucia_hair->h) : contains(g_wd_seen, lucia_hair->h);
            cc_row(v, 6, lucia_hair->label, A_WD_PIECE, WD_XARG + static_cast<int>(lucia_hair - g_wd_extra.data()), on ? "on now" : "", on);
            v.rows.back().pic = col == 0 ? 50 : 52, v.rows.back().gx = col, v.rows.back().key = lucia_hair->h, v.rows.back().wk = k;  // ui1 snap 2: a card
            col = (col + 1) % SU_GRID_COLS;
        }
        g_su_col0 = col;  // (the catalog's cards go on in the same line)
        const auto first = v.rows.size();
        su_wd_cards(v, k, rows, xrows, xn, decided ? &w.kinds.at(k) : nullptr);  // ui1 snap 2: picture cards (ui1.inc)
        if (!g_pe.on && wd_garment(k)) {
            const int body = wd_clothing_body();
            for (size_t i = first; i < v.rows.size(); ++i) {
                auto& row = v.rows[i];
                if (row.act != A_WD_PIECE) continue;
                const int fit = wd_garment_arg(row.arg, body);
                if (fit < 0) {
                    row.act = A_NONE; // never enter try-on and uncover layers for a refused fit
                    row.sub = "No matching fit";
                } else if (fit != row.arg) {
                    row.arg = fit;
                    row.key = wd_arg_item(fit).h;
                    row.on = decided ? wd_item_in(w.kinds.at(k), row.key) : contains(g_wd_seen, row.key);
                    row.sub = "Matching fit";
                }
                row.garment_pick = fit >= 0 && row.key != 0;
            }
        }
        arrange_cards(v.rows,grid_start,v.card_style);
        g_su_col0 = 0;
    }
    // An empty preset list can still have matches in another category on this page.
    if (n == 0 && (favorites || !q.empty())) {
        int shown = 0;
        for (size_t c = 0; c < kinds.size(); ++c) {
            if (kinds[c] == k || (hc_wheel_only(kinds[c]) && kinds[c] != 32))
                continue;
            size_t m = 0;
            for (uint16_t i : wd_kind_list(kinds[c])) {
                const wd::Piece& p = wd::PIECES[i];
                if ((kinds[c] == 19 || wd_fits(p, sex)) && wd_usable(p) && q.shop(i) && listed(i))
                    ++m;
            }
            if (static_cast<size_t>(kinds[c]) < g_wd_extra_kind.size())
                for (uint32_t xi : g_wd_extra_kind[kinds[c]]) {
                    const WdExtra& x = g_wd_extra[xi];
                    if (wd_extra_visible(x, sex) && q.matches(x.h, x.low) && listed(WD_XARG+int(xi)))
                        ++m;
                }
            if (!m)
                continue;
            if (!shown++)
                cc_row(v, 4, recent ? "Recent in other categories" : favorites ? "Favorites in other categories" : "Matches in other categories");
            cc_row(v, 6, std::string(WD_SHORT[kinds[c]]) + (q.empty() ? "" : " with '" + g_cc.search + "'"), A_WD_JUMP, page * 100 + static_cast<int>(c),
                   std::to_string(m) + (m == 1 ? " piece" : " pieces"));
        }
        if (!shown) {
            cc_row(v, 4, recent ? "No recent picks here. Choose All to browse." : favorites ? "No matching favorites. Choose All and click a star or press Insert." :
                                    "Nothing on this page fits the search. Clear the search box to see them all.");
            v.rows.back().pic = 40;  // ui1 snap 2: drawn as an empty list
        }
    } else if (n == 0 && wheel) {
        cc_row(v, 4, "No matching presets. Clear the search to see all colours.");
    } else if (n == 0) {
        cc_row(v, 4, "Nothing fits the search. Clear the search box to see them all.");
        v.rows.back().pic = 40;  // ui1 snap 2: drawn as an empty list
    }
}
// a change: the copy follows at once, the played one when the editor closes; saved with the character or the person
void wd_changed(const std::string& note)
{
    // An outfit or style chosen again earlier in this visit (Try on, a saved outfit or character) stays chosen again:
    // a later pick or a hover's try-on must not keep the close from putting it on.
    const bool outfit = pick_stays(g_outfit_pick), style = pick_stays(g_style_pick);
    ++g_wd_gen;
    if (outfit) g_outfit_pick.revision = g_wd_gen;
    if (style) g_style_pick.revision = g_wd_gen;
    if (g_pe.on)
        g_pe.changed();
    else {
        cc_touch();
        g_wd_changed_in_subj = true;  // creator.inc: when the editor closes, the set goes on the played one at once
    }
    g_cc_note = note;
}
const std::vector<Item>* wd_wrist_stack(const WearSet& w);
// Lucia and Jason: what they wore in a kind before it was first picked ("<who>'s own" puts it back)
void wd_note_was(WearSet& w, int k)
{
    if (g_pe.on || w.was.count(k) || g_wd_seen.empty())
        return;
    // An applied try-on may still be on the rack after cancellation.
    const auto* wrist = k == 23 && !w.has(k) ? wd_wrist_stack(w) : nullptr;
    w.was[k] = wrist ? *wrist : wd_worn_in(g_wd_seen, k);
}
// Recheck a published row before a hover can remove a covering layer.
// An outfit, owner refusal or active body may have changed since search.
bool wd_stock_ready(const WdExtra& x)
{
    if (!x.stock) return true;
    const auto& s = *x.stock;
    const int body = wd_clothing_body();
    return !g_pe.on && body && (g_wd_wear_any || wd_fits_sex(x.sex, body)) && x.h == s.item && x.v == s.state &&
           x.model == s.owner && x.kind == s.kind && x.sex == s.sex && wd_slot(x.h) == s.slot &&
           wd_extra_usable(x.h);
}
void wd_note_wrist_removal(uint32_t h);
bool su_tryon_on();  // creator.inc: a piece is only tried on now
bool wd_editing_wrist();
bool wd_omit_wrist(const Item& i);
void wd_follow_wrist_removal();
void wd_follow_kept_shirt(int kind, bool reset);
void wd_kind_changed(int kind, const std::string& note, bool reset = false)
{
    wd_changed(note);
    wd_follow_kept_shirt(kind, reset);
    if (kind != 23 || !reset)
        wd_follow_wrist_removal();
}
bool wd_retry_accessory(int k, uint32_t h, bool yielded);
bool wd_saved_only(int k, Item p);
void wd_refit_saved(int k, Item p);
void wd_release_cut(WearSet& w);
bool cr_default_list(int k, std::vector<Item>& out);
// A dress or suit occupies two halves of the outfit. Splitting it is a
// single edit, so Undo, cancel and failed fitting restore both halves.
bool wd_split_one_piece(WearSet& w, int k, Item pick)
{
    if (!wd_top_bottom(k)) return false;
    // A one-piece of the set that this pick is worn with covers the other half already (a swimsuit with shorts, a
    // jacket over a dress). A default top there would hide a picked swimsuit, and a default bottom would go over it.
    if (std::any_of(w.kinds.begin(),w.kinds.end(),[&](const auto& entry) {
        const auto& [kind,row]=entry;
        return wd_full_body(kind) && row.size()==1 && wd_separate_layers(k,pick,kind,row.front());
    })) return false;
    const bool split = std::any_of(w.kinds.begin(),w.kinds.end(),[&](const auto& entry) {
        const auto& [kind,row]=entry;
        return wd_full_body(kind) && !row.empty() && !(row.size()==1 && wd_separate_layers(k,pick,kind,row.front()));
    }) || std::any_of(g_wd_seen.begin(),g_wd_seen.end(),[&](Item i) {
        const int kind = wd_kind_of(i.h);
        return wd_full_body(kind) && !w.has(kind) && !wd_separate_layers(k,pick,kind,i);
    });
    if (!split) return false;
    const bool wantBottom = k < 7;
    const auto opposite = [&](int kind) { return wd_top_bottom(kind) && (kind >= 10) == wantBottom; };
    for (const auto& [kind,row] : w.kinds)
        if (opposite(kind) && !row.empty()) return false;
    for (auto i : g_wd_seen)
        if (opposite(wd_kind_of(i.h)) && !w.has(wd_kind_of(i.h))) return false;

    const int body = wd_main_sex(g_cc_who);
    if (body != 1 && body != 2) return false;
    const auto places = wd_places(pick.h);
    for (bool original : {false,true}) {
        for (int kind : {10,11,12,14,13,0,1,2,3,4,5,6}) {
            if (!opposite(kind)) continue;
            std::vector<Item> row;
            if (original) cr_default_list(kind,row);
            else if (w.was.count(kind)) row = w.was.at(kind);
            if (row.size() != 1) continue;
            const auto item = row.front();
            const auto* p = wd_find(item.h);
            if (!p || p->cat != kind || !wd_fits(*p,body) || !wd_usable(*p) ||
                wd_share_place(places,wd_places(item.h))) continue;
            wd_note_was(w,kind);
            gt_note_pick(w,kind,g_cc_who);
            w.kinds[kind] = {wd_catalog_item(item.h,item.v)};
            return true;
        }
    }
    return false;
}
// That half from the default outfit stands in for one the person or look put on does not have. When theirs (`picks`, by kind)
// does bring a piece for it, or a one-piece, and that stayed on, the stand-in is not part of what was put on, also where the
// two could be worn as separate layers: its kind and notes go back to what they were before.
template <class Picks>
void wd_drop_stand_in(WearSet& w, const WearSet& before, const Picks& picks)
{
    for (int k : {0, 1, 2, 3, 4, 5, 6, 10, 11, 12, 13, 14}) {
        const bool theirs = std::any_of(picks.begin(), picks.end(), [&](const auto& p) {
            return !p.second.empty() && w.has(p.first) && !w.kinds.at(p.first).empty() &&
                   (wd_full_body(p.first) || (wd_top_bottom(p.first) && (p.first >= 10) == (k >= 10)));
        });
        if (!theirs || picks.count(k) || !w.has(k) || w.kinds.at(k).empty() || (before.has(k) && !before.kinds.at(k).empty())) continue;
        const auto back = [&](auto& to, const auto& from) {
            if (const auto it = from.find(k); it != from.end()) to[k] = it->second;
            else to.erase(k);
        };
        back(w.kinds, before.kinds);
        back(w.was, before.was);
        back(w.base, before.base);
    }
}
// Resolve explicit choices while the most recent pick is known.
// Keep empty rows so the look cannot add displaced pieces back.
bool wd_replace_conflicts(WearSet& w, int k, Item pick)
{
    if (g_pe.on || wd_additive(k) || !wd_garment(k)) return false;
    const auto places = wd_places(pick.h);
    bool changed = wd_split_one_piece(w,k,pick);
    if (g_ed_on) {  // LinkoArts (fork): the same for what the character has on of their own, never picked here (a uniform's shirt
                    // stayed on over every dress, seen 23.12)
        std::map<int, std::vector<Item>> own;
        for (const Item& x : g_wd_seen)
            if (const int o = wd_kind_of(x.h); o != k && wd_garment(o) && !w.has(o)) own[o].push_back(x);
        for (auto& [o, row] : own) {
            const bool apart = row.size() == 1 && wd_separate_layers(k,pick,o,row.front());
            if (!modmee::wardrobe::covers(o,k) && (apart || !(wd_alternatives(k) & wd_bit(o)))) continue;
            logf("editor entry: the character's own %s (%zu) comes off for a piece of %s", WD_SHORT[o], row.size(), WD_SHORT[k]);
            w.was.try_emplace(o, row);
            gt_note_pick(w, o, g_cc_who);
            w.kinds[o].clear();
            changed = true;
        }
    }
    for (auto& [other, row] : w.kinds) {
        if (other == k || row.empty() || !wd_garment(other)) continue;
        if (g_ed_on && modmee::wardrobe::covers(other,k)) {
            w.was.try_emplace(other, row);
            gt_note_pick(w, other, g_cc_who);
            row.clear();
            changed = true;
            continue;
        }
        if (row.size()==1 && wd_separate_layers(k,pick,other,row.front())) continue;
        // In Classic a newly chosen shirt owns the actual native slot.
        // A shared secondary kit slot still need not replace a top.
        if (wd_layers(k,other) && (g_stack_clothes || !wd_slot(pick.h) ||
            std::none_of(row.begin(),row.end(),[&](Item x){return wd_slot(x.h)==wd_slot(pick.h);}))) continue;
        const bool incompatible = (wd_alternatives(k) & wd_bit(other)) != 0;
        if (!incompatible && !std::any_of(row.begin(), row.end(), [&](const Item& x) {
                return wd_share_place(places, wd_places(x.h));
            })) continue;
        w.was.try_emplace(other, row);
        gt_note_pick(w, other, g_cc_who);
        row.clear();
        changed = true;
    }
    return changed;
}
void wd_press(int act, int arg, int chip)
{
    WearSet& w = wd_cur();
    const std::string who = wd_who();
    switch (act) {
    case A_WD_JUMP:  // a search's "Pants with 'cargo'": that kind, the search kept
        [[fallthrough]];
    case A_WD_KIND: {
        const int page = arg / 100, c = arg % 100 + std::max(chip, 0);
        const auto kinds = wd_page_kinds(page, wd_ui_sex());
        if (page >= 0 && page < WD_NPAGES && c >= 0 && c < static_cast<int>(kinds.size())) {
            g_wd_keep_search = act == A_WD_JUMP;
            if (g_wd_keep_search && !g_pe.on && kinds[c] == 32)
                g_hc_game_list = true;  // a matching preset is hidden behind the custom wheel
            g_wd_sel[page] = kinds[c], ++g_cc.top;
        }
        return;
    }
    case A_WD_ALL:
        g_wd_all = chip >= 0 && chip < 2 ? chip == 1 : !g_wd_all;
        g_cc.search.clear();
        ++g_cc.top;
        g_cc_note = g_wd_all ? "The wardrobe lists the pieces of both sexes now." : "The wardrobe lists the pieces made for this body.";
        return;
    case A_WD_HAIR_FIT:
        wd_hair_fit_press(chip);
        return;
    case A_WD_PIECE: {
        if (!wd_arg_ok(arg))
            return;
        if (wd_arg_extra(arg) && !wd_stock_ready(g_wd_extra[arg - WD_XARG]))
            return;
        if (wd_arg_extra(arg) && !wd_kept_wake(static_cast<size_t>(arg - WD_XARG))) {
            const auto worn = w.kinds.find(wd_arg_kind(arg));
            if (worn == w.kinds.end() || !wd_marked(worn->second, wd_arg_item(arg))) {
                g_cc_note = "The game has not loaded this piece right now. Nothing changed. Try it again later.";
                return;
            }
        }
        if ((!g_pe.on || !g_wd_wear_any) && wd_garment(wd_arg_kind(arg))) {
            arg = wd_garment_arg(arg, wd_clothing_body());
            if (arg < 0) {
                g_cc_note = "No matching fit for this body. Outfit unchanged.";
                return;
            }
        }
        const Item p = wd_arg_item(arg);  // a catalog piece in its base variant, or a person's own piece (wear.inc) in theirs
        const int k = wd_arg_kind(arg);
        const std::string& plabel = wd_arg_label(arg);
        const bool replaced = wd_replace_conflicts(w, k, p);
        if (k == 19 && wd_arg_extra(arg))
            logf("mask pick: %s on %s, slot %08x, state %08x", plabel.c_str(), who.c_str(), wd_slot(p.h), p.v);
        if (!w.has(k)) {
            wd_note_was(w, k);
            auto worn = wd_stack(k) ? wd_worn_in(g_wd_seen, k) : std::vector<Item>{};
            if (wd_additive(k)) {
                for (auto x : g_wd_seen)
                    if (wd_kind_of(x.h)==k && wd_find(x.h) && !wd_item_in(worn,x.h) && worn.size()<64) worn.push_back(x);
            }
            // The rack can still contain the last removal until readback.
            if (k == 23 && wd_editing_wrist())
                std::erase_if(worn, wd_omit_wrist);
            w.kinds[k] = std::move(worn);
        }
        auto& v = w.kinds[k];
        // Clicking the saved row can take priority back from the game
        // without changing the saved item. Check before updating its baseline.
        const bool yielded = !g_pe.on && (k == 21 || k == 35 || k == 40) &&
                             v.size() == 1 && v.front() == p && !gt_main_set(g_cc_who).has(k);
        if (!g_pe.on)
            gt_note_pick(w, k, g_cc_who);  // what the game shows there now: the pick wins over it
        if (k == 38 && !wd_item_in(v, p.h)) {
            for (const auto& live : wd_tattoos(g_wd_seen, w))
                if (live.h == p.h) {
                    w.tattoo_off.push_back(live);
                    wd_kind_changed(k, plabel + ": off");
                    return;
                }
            if (v.size() >= 64) {
                g_cc_note = "64 tattoo layers selected. Remove a design before adding another.";
                return;
            }
            std::erase_if(w.tattoo_off, [&](Item x) { return x.h == p.h; });
        }
        const auto it = std::find_if(v.begin(), v.end(), [&](const Item& x) { return x.h == p.h; });
        if (wd_additive(k)) {
            const bool same = it != v.end() && !wd_state_change(*it,p);
            const bool reapply = same && wd_saved_only(k,p);
            const bool remove = same && !reapply;
            if (remove) v.clear();
            else v.assign(1,p);
            wd_kind_changed(k, plabel + (remove ? ": removed" : ": wearing"));
            if (reapply) wd_refit_saved(k,p);
            return;
        }
        if (wd_stack(k)) {
            if (it != v.end()) {
                if (k == 38) w.tattoo_off.push_back(*it);
                v.erase(it);
                // shop-ui: back to just what was worn before the first pick (a tattoo put on and taken off again): the kind
                // is their own again, not "None" (12-10: the list said None was on though nobody chose it)
                if (const auto wa = w.was.find(k); wa != w.was.end() && wa->second.size() == v.size() &&
                    // Only a lone temporary tattoo can return to Own here. A partial
                    // stack may still have live tattoos outside the saved picks.
                    (k != 38 || (v.empty() && w.tattoo_off.size() == 1 &&
                        std::none_of(g_wd_seen.begin(), g_wd_seen.end(), [&](Item x) { return x.h != p.h && wd_kind_of(x.h) == 38; }))) &&
                    std::all_of(v.begin(), v.end(), [&](const Item& x) { return wd_item_in(wa->second, x.h); })) {
                    w.forget(k);
                    wd_kind_changed(k, plabel + ": off - " + who + "'s own again");
                    // Returning to the opening stack gives clothing back to
                    // the game. Its merge no longer removes the copy's watch.
                    if (k == 23 && !g_pe.on && g_subj.on)
                        wd_note_wrist_removal(p.h);
                    return;
                }
                wd_kind_changed(k, plabel + ": off");
                if (k == 23 && !g_pe.on && g_subj.on)
                    wd_note_wrist_removal(p.h);
                return;
            }
            const auto pl = wd_places(p.h);
            if (k != 38 && !pl.empty())
                v.erase(std::remove_if(v.begin(), v.end(), [&](const Item& x) { return wd_share_place(wd_places(x.h), pl); }), v.end());
            // LinkoArts (fork): a place of the body holds one tattoo. The one there already went out only after the game had
            // dropped the new one and the editor had put the old one back (seen 23.12: five seconds and nothing changed).
            if (const uint32_t place = wd_slot(p.h); g_ed_on && k == 38 && place)
                std::erase_if(v, [&](const Item& x) {
                    if (wd_slot(x.h) != place) return false;
                    logf("editor entry: tattoo %08x leaves its place %08x to %08x", x.h, place, p.h);
                    return true;
                });
            v.push_back(p);
        } else {
            if (v.size() == 1 && v[0].h == p.h && !wd_state_change(v[0], p)) {
                if (replaced)
                    wd_kind_changed(k, plabel + ": on " + who);
                else if (v[0] == p && wd_retry_accessory(k, p.h, yielded))
                    wd_kind_changed(k, plabel + ": trying again");
                return;
            }
            v.assign(1, p);
        }
        wd_kind_changed(k, plabel + ": on " + who);
        return;
    }
    case A_WD_NONE:
        if (arg < 0 || arg >= WD_N)
            return;
        wd_note_was(w, arg);
        if (!g_pe.on)
            gt_note_pick(w, arg, g_cc_who);
        if (arg == 38) w.tattoo_off.clear();
        w.kinds[arg].clear();
        wd_kind_changed(arg, std::string(WD_SHORT[arg]) + ": none", true);
        return;
    case A_WD_DEFAULT:  // ui2: the category's Default card (cat_reset.inc)
        cr_default(arg);
        return;
    case A_WD_OWN:
        if (arg == 31) {
            wd_release_cut(w);
            return;
        }
        if (arg < 0 || arg >= WD_N || !w.has(arg))
            return;
        w.forget(arg);
        wd_kind_changed(arg, std::string(WD_SHORT[arg]) + ": " + who + "'s own again", true);
        return;
    case A_WD_RESET:
        if (arg < 0 || arg >= WD_NPAGES)
            return;
        for (int k : WD_PAGES[arg].kinds)
            w.forget(k);
        if (arg == 0 && !g_pe.on)  // the page's "any colour" goes off too (its sliders stay where they are)
            g_cc_hair.t[0].on = g_cc_hair.t[1].on = false;
        wd_changed(std::string(WD_PAGES[arg].tab) + ": " + who + "'s own again");
        return;
    default:
        return;
    }
}

// ---- What a body wears without the question of the wardrobe. Reading a body that wears someone's look leaves some of
// that person's pieces out (12-08: the head among them): for Lucia and Jason with a look on, it is what their look
// keeps them in (their look machine's own list), else what they are read to wear.
void wd_cross_was_fix(uint32_t who);
std::vector<Item> wd_active_layers(uint32_t who, std::vector<Item> base, const std::vector<Item>& cur)
{
    // Only a confirmed, already worn look can contribute live layers.
    // Apply the same choices to both lists before checking for omissions.
    const bool jason = who == PERSCHAR_JASON;
    if (!full_pick(who, jason ? g_ol.model : g_cfg.src_model) || full_pending(who) ||
        shower_active(who) ||
        (jason ? !ol_on() || g_ol.who != who : !g_cfg.enabled || g_stage != Stage::Ready))
        return base;
    const auto& source = jason ? g_ol.items : g_src_items;
    if (source.empty() || !story_body::selected(story_body::inspect(cur), cur, source, g_cfg.body_meshes, who))
        return base;
    const auto& edits = gt_main_set(who);
    auto live = edits.empty() ? cur : wd_merge(cur, edits);
    wd_fill_garments(base, live, g_wear, wd_main_sex(who));
    // A strict omission is not a choice. Even an unlisted fit can stay
    // exactly as already worn on this actor when nothing was selected.
    // Never transfer such a fit to another body or a changed outfit.
    if (base.size() < live.size()) {
        auto extra = live;
        for (auto item : base) {
            const auto it = std::find(extra.begin(), extra.end(), item);
            if (it == extra.end()) return base;
            extra.erase(it);
        }
        for (auto item : extra) {
            const int k = wd_kind_of(item.h);
            if (edits.empty() && g_wear.empty() && wd_garment(k) && wd_find(item.h)) continue;
            if (g_wear.has(k) || (k != 38 && (k < 17 || k > 25))) return base;
        }
        return live;
    }
    return base;
}
std::vector<Item> wd_look_base(uint32_t who, const std::vector<Item>& cur);
std::vector<Item> wd_main_base(uint32_t who, const std::vector<Item>& cur)
{
    return wd_active_layers(who, wd_look_base(who, cur), cur);
}
std::vector<Item> wd_look_base(uint32_t who, const std::vector<Item>& cur)
{
    if (who == PERSCHAR_JASON && ol_on() && g_ol.who == who && !g_ol.items.empty()) {
        wd_cross_was_fix(who);  // (a look of the other sex: nothing of another body's clothes is "given back" onto this one)
        return ol_want(cur);
    }
    if ((who == PERSCHAR_LUCIA || !who) && g_cfg.enabled && g_stage == Stage::Ready && !g_src_items.empty() && (contains(cur, g_src_head) || wd_face_place(g_src_head)))
        return want_from(cur);  // the look is on her (the person's head is): what her look machine keeps her in
    auto result = cur;
    body_preset::compose(who,result);
    return result;
}
// A woman's look is on Jason, with a record of her clothes: what he wears is her pieces and clothes with the wardrobe
// set laid over them (ol_want), on whatever body he shows.
bool wd_cross_look(uint32_t who)
{
    return who == PERSCHAR_JASON && ol_on() && g_ol.who == who && !g_ol.items.empty() && ol_cross() && !person_cloth(g_ol.model).empty();
}
// The set for a look of the other sex also keeps what was worn in a kind before it was first picked ("Jason's own" puts
// that back) - read off the body at that pick. For clothes this holds only while they are the clothes of the person
// whose look is on: with a look from before 12-10 they were his own (a man's, worn under her head), and after another
// woman's look they are the last one's. Given back, such a piece went onto this body and stayed - his look machine
// takes a piece of the set's for the wardrobe's business. An entry with a piece of clothing that is not among the
// clothes of the look's person is dropped: that kind is the look's own again (ol_want brings her clothes).
void wd_cross_was_fix(uint32_t who)
{
    if (!g_wear_cross || g_cc_who != who || g_wear.was.empty() || !wd_cross_look(who))
        return;
    const auto& theirs = person_cloth(g_ol.model);
    bool done = false;
    for (auto it = g_wear.was.begin(); it != g_wear.was.end();) {
        uint32_t bad = 0;
        for (const auto& x : it->second)
            if (!bad && ol_clothing(x.h) && !contains(theirs, x.h))
                bad = x.h;
        if (!bad) {
            ++it;
            continue;
        }
        logf("wardrobe: what was worn in %s before it was picked (%08x) is not among the clothes of %s, whose look is on - not kept for giving back",
             it->first >= 0 && it->first < WD_N ? WD_SHORT[it->first] : "a kind", bad, g_ol.label.c_str());
        it = g_wear.was.erase(it), done = true;
    }
    if (done) {
        ++g_wd_gen;
        cc_touch();
    }
}
// With a look of the other sex the list a body wears is its person's pieces and clothes with the wardrobe set laid
// over them - nothing of what the body wore before is carried along. A piece of clothing on the body that this
// list does not have is what a kind just given back, or a try-on that ended, left on it: it comes off with the put-on
// that follows the change. (12-10: only his look machine took it off, by putting the whole look on again - "1 pieces
// of his own clothes are on him", three times between loads at most, with its own line of news in the editor.)
// Never a piece in a kind the set picks or takes off, nor one of the set's own (what the game shows for a picked piece
// is not always that piece; `w` is the whole set, also the kinds that give way to a choice of the game's just now), and
// none of `kept`: those stayed on through a put-on - the game's own, not asked again.
// cross: the list is such a one (the caller's word: wd_cross_look, or Lucia's stand-in on the body of her look's own
// person, whose list is that person's record).
std::vector<uint32_t> wd_cross_left(bool cross, const std::vector<Item>& cur, const std::vector<Item>& want, const WearSet& w, const std::vector<uint32_t>& kept)
{
    std::vector<uint32_t> out;
    if (!cross)
        return out;
    for (const auto& i : cur) {
        if (!ol_clothing(i.h) || contains(want, i.h) || std::find(kept.begin(), kept.end(), i.h) != kept.end() ||
            std::find(out.begin(), out.end(), i.h) != out.end())
            continue;
        bool set = false;
        for (const auto& [k, v] : w.kinds)
            set = set || wd_in_kind(k, i.h) || wd_item_in(v, i.h);
        for (const auto& [k, v] : w.was)
            set = set || wd_item_in(v, i.h);
        if (!set)
            out.push_back(i.h);
    }
    return out;
}
// the sex of the people list's person of model m: 1 a woman, 2 a man, 0 not known
int wd_sex_of_model(uint64_t m)
{
    if (!m)
        return 0;
    const auto& hs = cc_people_hashes();
    const auto end = hs.begin() + std::min(hs.size(), g_people.size());
    const auto it = std::find(hs.begin(), end, m);
    if (it == end) return 0;
    const auto& name = g_people[static_cast<size_t>(it - hs.begin())].first;
    return cc_sex(name, cc_tag(name));
}
// The body main character `who` shows now: 1 a woman's, 2 a man's - their own, or that of the person whose look is on
// them (Jason: from the moment the look is put together).
int wd_main_sex(uint32_t who)
{
    if (who == PERSCHAR_JASON) {
        if (g_ol.who == who && g_ol.model && (g_ol.st == OlState::Hold || g_ol.st == OlState::Apply || g_ol.st == OlState::On))
            if (const int s = wd_sex_of_model(g_ol.model))
                return s;
        return 2;
    }
    if (who == PERSCHAR_LUCIA || !who) {
        if (g_cfg.enabled)
            if (const int s = wd_sex_of_model(g_cfg.src_model ? g_cfg.src_model : DEFAULT_SOURCE_MODEL))
                return s;
        return 1;
    }
    return 0;
}
// g_wear is the set for the body the edited character shows now: with a look of the other sex on, that body's own set
// (wear.inc: g_wear_alt, g_wear_cross). Looked at every tick, and whenever a look machine puts its list together.
void wd_sex_sync()
{
    if (!g_cc.loaded)
        return;
    const uint32_t who = g_cc_who ? g_cc_who : PERSCHAR_LUCIA;
    if (who != PERSCHAR_JASON && who != PERSCHAR_LUCIA)
        return;
    // Jason while a look is fetched: he still shows what he showed - decided when the look is put together
    if (who == PERSCHAR_JASON && g_ol.who == who && ol_busy() && g_ol.st != OlState::Hold && g_ol.st != OlState::Apply && g_ol.st != OlState::Back)
        return;
    const int sex = wd_main_sex(who);
    const bool cross = who == PERSCHAR_JASON ? sex == 1 : sex == 2;
    if (cross == g_wear_cross)
        return;
    if (!g_pe.on)  // (a person's try-on is on their own set, not on this one)
        su_prev_back("the body changed");  // shop-ui: given back to the set it was made on, before the other set comes in
    std::swap(g_wear, g_wear_alt);
    g_wear_cross = cross;
    ++g_wd_gen;
    logf("wardrobe: %s shows a %s body now - the wardrobe set for that body is in place (%zu kinds picked; the set for %s body waits, %zu kinds)",
         who == PERSCHAR_JASON ? "Jason" : "Lucia", sex == 1 ? "woman's" : "man's", g_wear.kinds.size(), cross ? "their own" : "the other", g_wear_alt.kinds.size());
}
// Jason with someone's look on: that person's model with their outfit stays in memory while his set is laid over the
// look - the game refuses their pieces without it (12-09: 5 of Abe Gonzales' pieces refused once his hidden copy was
// gone). 0: wait for it.
int wd_hold_look(uint32_t who)
{
    if (who != PERSCHAR_JASON || !ol_on() || g_ol.who != who || !g_ol.model)
        return 2;
    return hold_outfit(g_ol.model, g_ol.kit);  // (the outfit their pieces were read in)
}
bool tw_wait(vise::NativeHandle h);  // twin.inc (SMOOTH-c): the editor's twin copy is still being dressed like the copy
bool wd_close_jacket(uint32_t who, std::vector<Item>& items, std::vector<Item>& before);
bool wd_prepare_close(uint32_t who, std::vector<Item>& items, std::vector<Item>& before)
{
    const auto& visit = g_cc_opening_outfit;
    if (who != PERSCHAR_LUCIA || !g_subj.on || g_subj.cross || g_pe.on || g_cc.open ||
        g_cc_who != who || g_subj.real_who != who || g_who_played != who) return true;
    // Hair, head, marks and fit have their own apply paths. Neither those
    // edits nor Undo bookkeeping authorize replaying a shortened rack.
    if (!visit.tracked && g_wear_cross && g_game_open_who == who &&
        g_game_open_set == g_wear.kinds && !full_look_edited()) return false;
    if (body_preset::active.id.body || !g_wear.tattoo_off.empty()) return true;
    if (visit.tracked && !g_wear_cross && visit.look == (g_cfg.enabled ? g_cfg.src_model : 0) &&
        visit.kit == g_cfg.source_kit && visit.clothes == g_cfg.source_clothes &&
        visit.full == g_full_model && (!visit.full || visit.edit == g_full_edit) && visit.picks == g_wear.kinds &&
        !(g_outfit_pick.current(who) && visit.same_appearance()))
        return false;
    // The look machine owns an unresolved switch. An old or half-built
    // rack must not become its first confirmed outfit.
    if (g_bc_want.load() != -1 || full_pending(who)) return false;
    const bool full = full_look_edited() && g_full_model;
    if (full || (visit.tracked && g_cfg.enabled && visit.look != g_cfg.src_model)) {
        if (!g_cfg.enabled || g_stage != Stage::Ready || g_src_items.empty() ||
            (full && !full_pick(who, g_cfg.src_model)) ||
            !story_body::selected(story_body::inspect(items), items, g_src_items, g_cfg.body_meshes, who))
            return false;
    }
    const auto count = items.size();
    const bool same_body = visit.tracked && !g_wear_cross && !full_look_edited() && !g_cfg.source_clothes &&
                           !shower_active(who) && visit.actor &&
                           visit.actor == real_player_ptr() && visit.load == g_load_over_gen;
    if (full && !shower_active(who)) {
        // Only the confirmed incoming donor may supply a missing layer.
        const auto donor = wd_main_base(who, items);
        wd_fill_garments(items, donor, g_wear, wd_main_sex(who));
    } else if (same_body && visit.picks != g_wear.kinds && !visit.picks.count(4) && !visit.same_appearance() &&
               visit.look == (g_cfg.enabled ? g_cfg.src_model : 0) && visit.kit == g_cfg.source_kit && !visit.clothes) {
        if (!wd_close_jacket(who, items, before)) return false;
    } else if (same_body && visit.picks == g_wear.kinds) {
        // A face or hair change on this body is not a clothing removal.
        // Bind a repair to the live read, as for a partial wardrobe edit.
        const auto me = real_player_ped();
        if (me.valid() && exists(me)) {
            const auto live = capture(me);
            if (live.size() >= 8 && live.size() < 255 && story_ok(who, live) &&
                wd_fill_garments(items, live, g_wear, wd_main_sex(who)))
                before = live;
        }
    }
    return items.size() < 255 && (count == items.size() || (story_ok(who, items)));
}
// A wardrobe request for an editor copy or a player must keep all
// requested body slots and garments after the game builds its collection.
#include "outfit_parts.hpp"
bool wd_preview_complete(const std::vector<Item>& wanted, const std::vector<Item>& built)
{
    // A catalogue kit can resolve to multiple inventory entries even on
    // an NPC. The editor owner must not switch off validation of its parts.
    if (!outfit_parts::complete(wanted,built,true)) return false;
    return !story_body::LookProof::from(wanted).mismatch(built);
}
#include "wardrobe_backend_1021.inc"

// A piece of the set that is not on the body right after the game put the set on does not show on that body (or is
// not read back from it). It no longer counts as missing: every new try re-dressed the whole body (12-09: "twitching
// of body and clothes on and off"; the editor's copy was dressed three times on every change, and the played one again
// and again every minute). The set itself stays as picked and is put on whole: a piece that shows but is not read back
// stays on.
struct WdSkip {
    std::vector<uint32_t> skip;
    void clear() { skip.clear(); }
    bool has(uint32_t h) const { return std::find(skip.begin(), skip.end(), h) != skip.end(); }
    // after a put-on that went through: the set's pieces of `asked` not on `cur` (the newly left out)
    std::vector<uint32_t> note(const std::vector<Item>& asked, const std::vector<Item>& cur, const WearSet& w)
    {
        std::vector<uint32_t> out;
        for (const auto& x : asked) {
            if (contains(cur, x.h) || has(x.h) || std::find(out.begin(), out.end(), x.h) != out.end())
                continue;
            bool mine = false;  // a piece of the set (never the look's or the body's own: those are always wanted)
            for (const auto& [k, v] : w.kinds)
                mine = mine || wd_item_in(v, x.h);
            for (const auto& [k, v] : w.was)
                mine = mine || wd_item_in(v, x.h);
            if (mine)
                skip.push_back(x.h), out.push_back(x.h);
        }
        return out;
    }
};
// the set without the pieces left out: a kind whose only pieces they were is as if not picked
WearSet wd_without(const WearSet& w, const WdSkip& s)
{
    if (s.skip.empty())
        return w;
    WearSet o = w;
    auto drop = [&](std::vector<Item>& v) {
        const bool had = !v.empty();
        v.erase(std::remove_if(v.begin(), v.end(), [&](const Item& x) { return s.has(x.h); }), v.end());
        return had && v.empty();
    };
    for (auto it = o.kinds.begin(); it != o.kinds.end();)
        if (drop(it->second))
            o.was.erase(it->first), it = o.kinds.erase(it);
        else
            ++it;
    for (auto it = o.was.begin(); it != o.was.end();)
        if (drop(it->second))
            it = o.was.erase(it);
        else
            ++it;
    return o;
}
// 12-10 (owner: "when i click none for beard it keeps switching between two outfits" - "it switches between removing my
// outer layer and putting it back on"): two picked pieces the game cannot show together (his T-shirt and a long-sleeve top
// filed under bras) - after each put-on one of them was left out, but every change of the set (a beard, Surprise me) cleared
// that and asked for both again, and the game showed the other one each time. A left-out piece stays left out through a
// change that does not touch its own area: clothing pieces while the clothing picks are the same, a hair or body piece
// while its own kind is the same.
void wd_skip_keep(WdSkip& s, const WearSet& was_set, const WearSet& now_set)
{
    if (s.skip.empty())
        return;
    const auto same_kind = [&](int k) {
        const auto a = was_set.kinds.find(k), b = now_set.kinds.find(k);
        const bool ka = a != was_set.kinds.end(), kb = b != now_set.kinds.end();
        if (ka != kb || (ka && !(a->second == b->second)))
            return false;
        const auto c = was_set.was.find(k), d = now_set.was.find(k);
        const bool wa = c != was_set.was.end(), wb = d != now_set.was.end();
        return wa == wb && (!wa || c->second == d->second);
    };
    bool cloth_same = true;
    for (int k = 0; k < static_cast<int>(std::size(wd::CATS)) && cloth_same; ++k)
        if (wd::CATS[k].group == 0)
            cloth_same = same_kind(k);
    s.skip.erase(std::remove_if(s.skip.begin(), s.skip.end(),
                                [&](uint32_t h) {
                                    const wd::Piece* p = wd_find(h);
                                    if (!p || p->cat >= std::size(wd::CATS))
                                        return true;
                                    return wd::CATS[p->cat].group == 0 ? !cloth_same : !same_kind(p->cat);
                                }),
                 s.skip.end());
}
// The body area a clothing kind covers (bits: 1 upper body, 2 legs, 4 feet, 8 head); 0 for the rest.
int wd_area(int k)
{
    if ((k >= 0 && k <= 7) || k == 28)
        return 1;
    if (k == 8 || k == 9)
        return 1 | 2;
    if (k >= 10 && k <= 14)
        return 2;
    if (k == 15 || k == 16)
        return 4;
    if (k >= 17 && k <= 19)
        return 8;
    return 0;
}
// Pieces the game swaps with each other: left out pieces of the set not on the body now while another left-out piece of
// the same area is on it (each has been the one left out in turn, with the same clothing picks). Asked for together, the
// game shows one or the other at every put-on; the one on now stays and the other is no longer asked for (a piece that
// shows but is never read back never has such a partner, so it is still asked for).
WdSkip wd_swapped(const WdSkip& s, const std::vector<Item>& cur)
{
    WdSkip out;
    for (uint32_t x : s.skip) {
        const wd::Piece* px = wd_find(x);
        if (!px || contains(cur, x) || wd_area(px->cat) == 0)
            continue;
        for (uint32_t y : s.skip) {
            const wd::Piece* py = wd_find(y);
            if (y != x && py && contains(cur, y) && (wd_area(py->cat) & wd_area(px->cat))) {
                out.skip.push_back(x);
                break;
            }
        }
    }
    return out;
}
// the set with the swapped pieces taken out of their kinds; the kind stays picked (empty: taken off), so the look's own
// piece of that kind does not come back in their place and swap with the one on
WearSet wd_without_swapped(const WearSet& w, const WdSkip& s)
{
    if (s.skip.empty())
        return w;
    WearSet o = w;
    for (auto& [k, v] : o.kinds)
        v.erase(std::remove_if(v.begin(), v.end(), [&](const Item& x) { return s.has(x.h); }), v.end());
    return o;
}
bool wd_satisfied_but(const std::vector<Item>& cur, const WearSet& w, const WdSkip& s, bool player_hair)
{
    return wd_satisfied(cur, wd_without(w, s), player_hair);
}
std::string wd_names(const std::vector<uint32_t>& hs)
{
    std::string out;
    for (uint32_t h : hs) {
        if (!out.empty())
            out += ", ";
        if (const wd::Piece* p = wd_find(h))
            out += wd_label(*p);
        else if (const WdExtra* x = wd_extra(h))
            out += x->label;
        else {
            char b[16];
            snprintf(b, sizeof b, "%08x", h);
            out += b;
        }
    }
    return out;
}

// ---- The editor's copy: what is picked goes on at once (in the copy's own script)
#include "wardrobe_delivery.hpp"
namespace layer1021 { int equip(vise::NativeHandle,uintptr_t,Item,bool); }
bool wd_repair_layers(modmee::wardrobe::LayerRepair& job, vise::NativeHandle h, uintptr_t actor,
                      const std::vector<Item>& expected, const std::vector<Item>& live)
{
    // Collections expand on real bodies. Compare against the full
    // requested set, allowing extra engine components only for an ink
    // repair. No substitution, changed variant or extra tattoo is OK.
    auto wanted=expected;
    if(!live.empty() && live.size()<=254 && !expected.empty()){
        bool ink=false,complete=true;
        for(auto x:expected){
            if(std::find(live.begin(),live.end(),x)!=live.end())continue;
            if(wd_kind_of(x.h)!=38 || contains(live,x.h)){complete=false;break;}
            ink=true;
        }
        if(ink && complete){
            for(auto x:live)if(!contains(expected,x.h)){
                if(wd_kind_of(x.h)==38 || contains(wanted,x.h))return false;
                wanted.push_back(x);
            }
            if(!job.until)logf("layers: ink repair requested=%zu live=%zu expanded=%zu",expected.size(),live.size(),wanted.size());
        }
    }
    return job.pending(wanted,live,g_now,[](Item a,Item b) {
        auto* x=wd_find(a.h);
        auto* y=wd_find(b.h);
        if(!x || !y)return false;
        if(x->cat==38 && y->cat==38)return true;
        return x->cat!=y->cat && modmee::wardrobe::clothing(x->cat) && modmee::wardrobe::clothing(y->cat) &&
               wd_share_place(wd_places(a.h),wd_places(b.h));
    },[&](Item i,bool start){return layer1021::equip(h,actor,i,start);});
}
WdPut g_wd_copy;
wardrobe::Delivery g_wd_delivery;
wardrobe::Ticket g_wd_ticket;
wardrobe::Target wd_target(const CcDoll& d)
{
    return {d.ptr, d.who, g_pe.on ? g_pe.who : g_cc_who, g_load_over_gen, g_pe.on, !g_pe.on && g_wear_cross};
}
bool wd_awaiting_read() { return g_wd_delivery.awaiting(); }
void wd_drop_copy_request()
{
    g_wd_copy.drop();
    g_wd_delivery.reset();
    g_wd_ticket = {};
}
bool (*g_dv2_copy_base)(const CcDoll& d, std::vector<Item>& base) = nullptr;  // dress2 (dress_v2_game.inc, dress_v2=1): the played one's list
// A watch and a left bracelet can occupy different places in one category.
// The normal merge preserves independent pieces, including a removed watch
// or a cancelled try-on still on the copy. Track only those exact IDs.
struct WdWristRemoval {
    uintptr_t actor = 0;
    uint32_t who = 0, gen = 0;
    std::unordered_set<uint32_t> items;
    std::map<uint32_t, uint32_t> undone;  // exact variants from history or an applied try-on
    std::vector<Item> restore;
} g_wd_wrist;
bool wd_editing_wrist()
{
    const auto& r = g_wd_wrist;
    return r.actor && g_subj.on && r.actor == g_subj.ptr && !g_pe.on && r.who == g_cc_who && r.gen == g_wd_gen;
}
// A completed return to the native wrist is still needed by Undo. Keep
// it on this copy only, outside the set that gets merged and saved.
struct WdReturnedWrist {
    uintptr_t actor = 0;
    uint32_t who = 0, load = 0;
    std::vector<Item> items;
    bool current() const {
        return actor && actor == g_subj.ptr && g_subj.on && !g_subj.cross && !g_wear_cross &&
               !g_pe.on && who == g_cc_who && who == g_subj.real_who && load == g_load_over_gen &&
               who == g_game_open_who && !full_look_edited();
    }
} g_wd_returned_wrist;
// While a preview or history step is in flight, the original stack
// remains relevant even after it has stopped being a restore request.
const std::vector<Item>* wd_wrist_stack(const WearSet& w)
{
    if (w.has(23)) return &w.kinds.at(23);
    const auto it = w.was.find(23);
    if (it != w.was.end()) return &it->second;
    return g_wd_returned_wrist.current() ? &g_wd_returned_wrist.items : nullptr;
}
void wd_follow_uncovered();
// A pick on the other wrist can supersede a pending request. Keep the
// removed IDs until readback, a category reset or a change of owner.
void wd_follow_wrist_removal()
{
    if (su_tryon_on())
        wd_follow_uncovered();
    auto& r = g_wd_wrist;
    if (r.actor && r.gen + 1 == g_wd_gen && r.who == g_cc_who && !g_pe.on &&
        g_subj.on && r.actor == g_subj.ptr && wd_wrist_stack(g_wear))
        r.gen = g_wd_gen;
}
// Undo and Redo restore a snapshot without going through wd_press. An
// older watch on the copy would otherwise survive the next stack merge.
void wd_undo_wrist(const std::map<int, std::vector<Item>>& before)
{
    if (g_pe.on || !g_subj.on || !g_subj.ptr || g_subj.cross || g_cc.cmp || g_subj.real_who != g_cc_who)
        return;
    wd_follow_wrist_removal();
    if (!before.count(23) && g_wear.has(23) && !g_wear.was.count(23) && g_wd_returned_wrist.current())
        g_wear.was[23] = g_wd_returned_wrist.items;
    // Redo can start on the native stack. Then the original variant is
    // recorded in was, even though there is no explicit wrist selection.
    const auto& prior = before.count(23) ? before : g_wear.was;
    const auto previous = prior.find(23);
    const auto* restored = wd_wrist_stack(g_wear);
    if (previous == prior.end() || !restored || previous->second == *restored)
        return;
    // Undo or Redo can beat the first wrist request back to the copy.
    if (before.count(1) && g_wear.has(1) && before.at(1) == g_wear.kinds.at(1))
        wd_follow_kept_shirt(23, false);
    if (!wd_editing_wrist())
        g_wd_wrist = {g_subj.ptr, g_cc_who, g_wd_gen, {}, {}, {}};
    for (const auto& item : previous->second)
        if (!wd_item_in(*restored, item.h))
            g_wd_wrist.undone[item.h] = item.v;
    // Keep the missing part of the snapshot until readback. Returning to
    // the game's outfit can leave no active pick to restore a displaced item.
    g_wd_wrist.restore.clear();
    for (const auto& item : *restored) {
        // Both snapshots can list the same bracelet while a try-on has
        // displaced it on the copy. Only an applied piece in its slot counts.
        const bool displaced = std::any_of(g_wd_wrist.items.begin(), g_wd_wrist.items.end(), [&](uint32_t id) {
            return item.h != id && wd_share_place(wd_places(item.h), wd_places(id));
        });
        if (!wd_item_in(previous->second, item.h) || displaced)
            g_wd_wrist.restore.push_back(item);
    }
}
bool wd_wrist_pending(const CcDoll& d)
{
    const auto& r = g_wd_wrist;
    return r.actor && r.actor == d.ptr && r.who == d.who && r.who == g_cc_who &&
           r.gen == g_wd_gen && !g_pe.on;
}
bool wd_omit_wrist(const Item& i)
{
    // The active preview or a kept choice of the same watch always wins.
    const auto exact = g_wd_wrist.undone.find(i.h);
    if (exact != g_wd_wrist.undone.end() ? exact->second != i.v : !g_wd_wrist.items.count(i.h))
        return false;
    const auto* stack = wd_wrist_stack(g_wear);
    return stack && !wd_item_in(*stack, i.h);
}
bool wd_need_restored_wrist(const std::vector<Item>& items, const Item& pick)
{
    const auto* stack = wd_wrist_stack(g_wear);
    if (!stack || contains(items, pick.h) || std::find(stack->begin(), stack->end(), pick) == stack->end())
        return false;
    const auto* p = wd_find(pick.h);
    if (!p || p->cat != 23 || !wd_fits(*p, wd_main_sex(g_cc_who)) || !wd_usable(*p))
        return false;
    const auto places = wd_places(pick.h);
    return !places.empty() && std::none_of(items.begin(), items.end(), [&](const Item& other) {
        return wd_share_place(places, wd_places(other.h));
    });
}
void wd_apply_wrist(std::vector<Item>& items)
{
    if (items.empty()) return;
    std::erase_if(items, wd_omit_wrist);
    for (const auto& item : g_wd_wrist.restore)
        if (wd_need_restored_wrist(items, item))
            items.push_back(item);
}
uintptr_t g_wd_request_actor = 0;
bool g_wd_request_first_look = false;
uint32_t g_wd_copy_gen = 0;
double g_wd_copy_next = 0;
std::vector<Item> g_wd_copy_last;  // a person's copy: what was last put on it
int g_wd_copy_tries = 0;           // the same pieces put on again because the copy does not show them all
WdSkip g_wd_copy_skip;             // pieces of the set the copy does not show: no longer missing, until the next change
uint32_t g_wd_copy_skip_gen = 0, g_wd_copy_skip_who = 0;  // the set and the character the left-out pieces were noted for
WearSet g_wd_copy_skip_set;  // the set at that time (wd_skip_keep: a change elsewhere keeps them left out)
bool g_wd_copy_left_due = false;       // the set changed: clothing it left on the copy comes off with the next put-on (wd_cross_left)
std::vector<uint32_t> g_wd_copy_kept;  // such pieces that stayed on through a put-on: the game's own on this copy
const WearSet* su_before_preview();
// rv7e (12-11): the card pictures' bake (thumbs.inc, build B) puts pieces on the copy through the set itself; while it has
// changed the set this points at the set from before the bake (else null). Such a piece is only put on for its picture -
// never a list the copy settled in, never what goes on the played one at the close.
const WearSet* g_wd_bake_saved = nullptr;
// note 7i (12-11): the list the copy last settled in - read when its last put-on had gone through and been looked at again,
// with no try-on on - and the set it was read under (wd_close_list)
struct WdSettled {
    uint32_t who = 0;
    std::vector<Item> items;
    WearSet set;
    double at = 0;
} g_wd_copy_settled;
// The last shirt Undo can return clothing to the game. The normal merge
// then ignores the shirt restore row, but the copy still wears our pick.
struct WdShirtUndo {
    uintptr_t actor = 0;
    uint32_t who = 0, load = 0, gen = 0;
    Item pick;
    std::vector<Item> before, after, covered;
    enum Step { Idle, Undo, Redo } step = Idle;

    bool selected(const std::map<int, std::vector<Item>>& kinds) const {
        const auto it = kinds.find(1);
        return it != kinds.end() && it->second.size() == 1 && it->second.front() == pick;
    }

    // Rapid Redo can arrive before Undo gets a single frame. The same
    // shirt is still on, possibly with the preview's jacket still off.
    void follow(const std::map<int, std::vector<Item>>& previous) {
        if (!actor || gen + 1 != g_wd_gen || actor != g_subj.ptr || who != g_cc_who ||
            load != g_load_over_gen || g_pe.on || g_subj.cross || g_cc.cmp || g_wear_cross)
            return;
        // Two Undos can arrive before the first one puts its shirt on.
        // Follow the selection while checking the copy against the last
        // successful request. Only a shirt may change between these steps.
        if (previous.size() == 1 && selected(previous) && g_wear.kinds.size() == 1 &&
            g_wear.has(1) && g_wear.kinds.at(1).size() == 1) {
            const Item next = g_wear.kinds.at(1).front();
            const auto* p = wd_find(next.h);
            if (!p || p->cat != 1 || !wd_fits(*p, wd_main_sex(who)) || !wd_usable(*p))
                return;
            // Keep may still be waiting for the native jacket to return.
            if (!covered.empty()) {
                WearSet shirt;
                shirt.kinds[1] = {next};
                covered = wd_merge(covered, shirt);
                step = Redo;
            }
            pick = next;
            gen = g_wd_gen;
            return;
        }
        const bool redo = step == Undo;
        const auto& on = redo ? g_wear.kinds : previous;
        const auto& off = redo ? previous : g_wear.kinds;
        if (off.count(1) || !selected(on) || on.size() != off.size() + 1 ||
            !std::all_of(off.begin(), off.end(),
                [&](const auto& p) { return on.count(p.first) && on.at(p.first) == p.second; }))
            return;
        gen = g_wd_gen;
        step = !redo ? Undo : covered.empty() ? Idle : Redo;
    }
    const std::vector<Item>& target() const { return step == Undo ? before : covered; }
} g_wd_shirt;
// The last request for the story copy's own outfit (no try-on, card picture or NPC) and its set.
// Once the game applies it, or a hover replaces it before it applies, a preview before the next
// read starts from that outfit.
struct WdReal {
    bool asked = false, on = false;
    uint32_t who = 0;
    WearSet set;
    // If a fit was declined, keep the actual outfit from before this run
    // of previews. Only switching back to its cut can make it settled.
    uint32_t preview_gen = 0;
    WdSettled other_fit;
    // Only a third accepted removal that changes nothing else is eligible
    // for one more request, and only after an explicit Default press.
    std::vector<Item> wrist_before;
    bool retry_wrist = false;
    std::vector<Item> undo_before;
    Item displaced_hat;
    std::vector<Item> wrist_covers;  // native layers hidden by this try-on during a wrist removal
    std::vector<Item> cover_before;  // copy at the start of a request to put hidden layers back
    uint32_t uncover_gen = 0;  // preview that hid clothing on the settled copy
    bool uncover_applied = false;
    std::vector<Item> prior_preview;  // still worn while the next shirt loads
    WdShirtUndo shirt;
} g_wd_copy_real;
// A cap and a helmet displace each other even when their slots differ.
int wd_hat_pick(const WearSet& w)
{
    for (int k : {17, 18})
        if (w.has(k) && w.kinds.at(k).size() == 1) return k;
    return 0;
}
// Enter can keep a second piece while the copy still wears the first try-on.
// Remember only that exact readback while its replacement is pending.
struct WdPendingPreview {
    uintptr_t actor = 0;
    uint32_t who = 0, gen = 0;
    WearSet set;
    std::vector<Item> before;
    bool native_change = false;
    int retry_kind = 0;  // single accessory rebuilt over a jacket colour change
    uint32_t load = g_load_over_gen;
    double read_until = 0;
} g_wd_pending_preview;
bool wd_set_same(const WearSet& a, const WearSet& b);
// Moving between shirts can advance the selection twice before the
// copy ticks. Only follow the same continuous try-on on this copy.
void wd_follow_uncovered()
{
    auto& r = g_wd_copy_real;
    if (!r.uncover_gen || r.uncover_gen + 1 != g_wd_gen || g_wd_request_actor != g_subj.ptr ||
        r.who != g_cc_who || g_wd_bake_saved)
        return;
    const auto* saved = su_before_preview();
    if (saved && wd_set_same(*saved, g_wd_copy_settled.set))
        r.uncover_gen = g_wd_gen;
}
// A successful apply can precede readback. Never treat a queued or
// refused outfit as worn, or carry a previous preview past a new sample.
bool wd_showing_uncovered(const std::vector<Item>& cur)
{
    const auto& r = g_wd_copy_real;
    return !cur.empty() && ((r.uncover_applied && wd_exact_same(cur, g_wd_copy_last)) ||
                            wd_exact_same(cur, r.prior_preview));
}
bool wd_retry_wrist_default(int kind)
{
    auto& r = g_wd_copy_real;
    if (kind != 23 || !g_cc.open || g_cc.cmp || r.wrist_before.empty() || !r.on || g_wd_copy.st || g_wd_copy_gen != g_wd_gen ||
        !wd_editing_wrist() || g_wd_request_actor != g_subj.ptr || su_tryon_on() || g_wd_bake_saved)
        return false;
    r.retry_wrist = true;
    g_cc_note = "Checking the wrist preview again.";
    return true;
}

bool wd_wrist_retry_matches(const CcDoll& d, const std::vector<Item>& cur)
{
    const auto& r = g_wd_copy_real;
    return g_cc.open && !g_cc.cmp && wd_wrist_pending(d) && wd_editing_wrist() &&
           g_wd_request_actor == d.ptr && r.who == d.who && !su_tryon_on() && !g_wd_bake_saved &&
           wd_set_same(r.set, g_wear) && wd_exact_same(cur, r.wrist_before);
}
bool wd_played_copy(const CcDoll& d);
bool wd_previous_preview(const CcDoll& d, const std::vector<Item>& cur)
{
    auto& p = g_wd_pending_preview;
    const bool same = p.actor && p.actor == d.ptr && p.who == d.who && d.who == g_cc_who && !g_pe.on &&
                      p.gen == g_wd_gen && wd_set_same(p.set, g_wear) && wd_exact_same(p.before, cur);
    if (!p.read_until) return same;
    // A rebuilt request can be accepted before the accessory appears.
    // Stop waiting at the first scheduled check or any observed change.
    if (same && g_now < p.read_until && wd_awaiting_read() && p.load == g_load_over_gen &&
        wd_played_copy(d) && !g_wear_cross && !su_tryon_on() &&
        !full_pending(d.who) && !full_look_edited() && gt_active(d.who) && gt_main_set(d.who).has(p.retry_kind))
        return true;
    p = {};
    return false;
}
uint32_t g_wd_cancel_gen = 0;
// Returning the final hat pick to the game clears the native merge's
// "was" entry. Correct only that exact hat on this copy. The same request
// may have put on a wrist try-on for which no wrist pick ever existed.
struct WdCapUndo {
    uintptr_t actor = 0;
    uint32_t who = 0, gen = 0;
    int kind = 0;
    Item picked, trial, displaced;
    std::vector<Item> wrist;
    uint32_t load = g_load_over_gen;
    uint64_t model = g_full_model;
    uint32_t edit = g_full_edit;
    bool same_body() const {
        return load == g_load_over_gen && model == g_full_model && (!model || edit == g_full_edit) &&
               !g_wear_cross && !full_pending(who);
    }
} g_wd_cap_undo;
bool wd_played_copy(const CcDoll& d)
{
    return g_subj.on && d.ptr && d.ptr == g_subj.ptr && d.who == g_cc_who && d.who == g_subj.real_who &&
           !g_subj.cross && !g_pe.on && !g_cc.cmp && !g_wd_bake_saved;
}
// A shop entry can fit the scratch collection and still be discarded when
// the game fits it to an actual body. Only the latter read confirms a pick.
// Session only. Never learn from missing reads, a missing previously worn
// layer, a pending request, a copied body or a different preview.
struct WdFailedFits {
    uintptr_t actor=0;
    uint32_t who=0,load=0;
    std::vector<uint32_t> keys;
    void observe(uint32_t id,bool rejected) {
        if(actor!=g_subj.ptr || who!=g_cc_who || load!=g_load_over_gen)
            *this={g_subj.ptr,g_cc_who,g_load_over_gen,{}};
        std::erase(keys,id);
        if(rejected)keys.push_back(id);
    }
} g_failed_fits;
bool wd_hidden_fit(uint32_t key) {
    const auto& s=g_failed_fits;
    return s.actor && s.actor==g_subj.ptr && s.who==g_cc_who && s.load==g_load_over_gen &&
           std::find(s.keys.begin(),s.keys.end(),key)!=s.keys.end();
}
struct WdFitting {
    uintptr_t actor = 0;
    uint32_t who = 0, load = 0, gen = 0;
    WdSettled before;
    WearSet selected;
    bool delayed = false;
    std::vector<uint32_t> keep;
    modmee::wardrobe::LayerRepair repair;

    bool owner() const {
        // A selection only belongs to this preview and load.
        return actor && g_cc.open && !g_pe.on && g_subj.on && !g_subj.cross && !g_wear_cross &&
               g_subj.ptr == actor && who == g_cc_who && who == g_subj.real_who && load == g_load_over_gen;
    }
    bool current() const {
        return owner() && gen == g_wd_gen && !su_tryon_on() && !g_wd_bake_saved && wd_set_same(selected,g_wear);
    }
    uint32_t missing(const std::vector<Item>& live) const {
        for (auto h : keep)
            if (!contains(live,h) && !g_wd_outer.confirmed(actor,h)) return h;
        for (const auto& [kind, picks] : selected.kinds) {
            if ((!wd_garment(kind) && kind!=38 && !wd_additive(kind)) || (before.set.has(kind) && before.set.kinds.at(kind) == picks)) continue;
            for (const auto& x : picks) {
                if(g_wd_outer.confirmed(actor,x.h))continue;
                // A profile from an earlier build may already contain a
                // hidden design. It must not prevent removing another one.
                if (kind==38 && before.set.has(38) && wd_item_in(before.set.kinds.at(38),x.h) &&
                    !contains(before.items,x.h)) continue;
                const auto it = std::find_if(live.begin(),live.end(),[&](Item i){return i.h == x.h;});
                if (it != live.end() && !wd_state_change(*it,x)) continue;
                // A catalogue kit may expand to its component IDs.
                if (const auto* p = wd_find(x.h)) {
                    const auto n = size_t(p - wd::PIECES);
                    if (n < g_wd_kits.size()) {
                        const auto& parts = g_wd_kits[n].items;
                        if (!parts.empty() && std::all_of(parts.begin(),parts.end(),[&](uint32_t h){
                            return h != x.h && contains(live,h);
                        })) continue;
                    }
                }
                return x.h;
            }
        }
        return 0;
    }
    WdOuter previousOuter{};
    uint32_t ink_edit=0;
} g_wd_fitting;

void wd_track_pick(int kind, const WearSet& before)
{
    if (!g_cc.open || g_pe.on || !g_subj.on || !g_subj.ptr || g_subj.cross || g_wear_cross ||
        g_cc_who != g_subj.real_who || su_tryon_on() || g_wd_bake_saved || !exists(g_subj.h) ||
        (kind >= 0 && (!g_wear.has(kind) || g_wear.kinds.at(kind).empty())) || wd_set_same(before,g_wear)) return;
    auto& fit = g_wd_fitting;
    auto live = capture(g_subj.h);
    WdSettled prior;
    if (fit.owner() && wd_set_same(fit.selected,before) && fit.missing(live))
        prior = std::move(fit.before); // another click overtook the first request
    else if (g_wd_copy_settled.who == g_cc_who && wd_set_same(g_wd_copy_settled.set,before) &&
             !g_wd_copy_settled.items.empty())
        prior = g_wd_copy_settled;
    else
        prior = {g_cc_who, std::move(live), before, g_now};
    const auto previous=g_wd_outer.selected(prior.set)?g_wd_outer:fit.previousOuter;
    fit = {g_subj.ptr,g_cc_who,g_load_over_gen,g_wd_gen,std::move(prior),g_wear};
    if(previous.selected(fit.before.set))fit.previousOuter=previous;
    if(kind==38)for(auto x:g_wear.kinds.at(38)){
        if(before.has(38) && wd_item_in(before.kinds.at(38),x.h))continue;
        if(fit.ink_edit){fit.ink_edit=0;break;}
        fit.ink_edit=x.h;
    }
    // A late preview may return only the last design for a projection
    // region. Keep the last confirmed stack until the whole edit fits.
    // (LinkoArts: in our editor a top goes on whatever the game drops under it: keeping the old one took the new one back
    // off, so sweatshirts, hoodies and vests did nothing over a shirt, seen 23.12)
    if (kind==38 || wd_additive(kind) || (kind>=0 && kind<=5 && !g_ed_on)) {
        for (auto x : fit.before.items) {
            const int other=wd_kind_of(x.h);
            if (!((kind==38 && other==38) || wd_layers(kind,other))) continue;
            if (kind>=0 && kind<=6 && other>=10 && other<=14) continue; // checked below
            if (g_wear.has(other) && !wd_item_in(g_wear.kinds.at(other),x.h)) continue;
            if (other==38 && wd_item_in(g_wear.tattoo_off,x.h)) continue;
            fit.keep.push_back(x.h);
        }
    }
    // A visual piece is absent from the native capture by design. An
    // unrelated click must still wait for it on this exact preview.
    for(int i=0;i<fit.previousOuter.count;i++){
        const auto& p=fit.previousOuter.rows[i];
        if(g_wear.has(p.outer) && wd_item_in(g_wear.kinds.at(p.outer),p.extra.h))
            fit.keep.push_back(p.extra.h);
    }
    // A plain top must not succeed at the cost of an unrelated bottom.
    // Check actual equipped pieces, including game-owned, unsaved pants.
    if (kind >= 0 && kind <= 6) {
        for (auto x : fit.before.items) {
            const int other = wd_kind_of(x.h);
            if (other >= 10 && other <= 14 &&
                (!g_wear.has(other) || wd_item_in(g_wear.kinds.at(other),x.h)))
                fit.keep.push_back(x.h);
        }
    }
}
const WearSet* wd_confirmed_for_save(const WearSet* preview)
{
    const auto& f = g_wd_fitting;
    if (preview ? (f.owner() && wd_set_same(f.selected,*preview)) : f.current())
        return &f.before.set;
    return preview;
}
// Share the existing cancel/restore path with try-ons. Never send a second
// wardrobe request directly from an input handler or a save callback.
bool wd_check_fitting(const std::vector<Item>& live, bool final)
{
    auto& f = g_wd_fitting;
    if (!f.current()) return false;
    const auto absent = f.missing(live);
    if (!final && absent && g_wd_outer.includes(absent) && g_wd_outer.selected(f.selected) &&
        !g_wd_outer.failed && g_now<g_wd_outer.until) {
        g_wd_copy_next=g_now+0.08;
        return true;
    }
    if (absent && !final && !f.delayed) {
        f.delayed = true;
        g_wd_copy_next = g_now + 0.18;
        return true;
    }
    if (absent && !final && f.delayed && g_wd_request_actor==f.actor && g_wd_copy_gen==f.gen &&
        contains(g_wd_copy_last,absent) && wd_repair_layers(f.repair,g_subj.h,f.actor,g_wd_copy_last,live)) {
        g_wd_copy_next = g_now + 0.08;
        return true;
    }
    if (!f.repair.sent.empty())
        logf("layers: preview confirmed=%d individual=%zu missing=%08x",!absent,f.repair.sent.size(),absent);
    if(!live.empty() && (!absent || f.delayed)) {
        for(const auto& [kind,picks]:f.selected.kinds) {
            if(g_stack_clothes || !wd_garment(kind) || picks.size()!=1 || (f.before.set.has(kind) && f.before.set.kinds.at(kind)==picks))continue;
            const auto id=picks.front().h;
            if(!absent || (absent==id && !contains(live,id)))g_failed_fits.observe(id,absent!=0);
        }
    }
    if (absent) {
        g_wd_copy_settled = std::move(f.before);
        g_wear = g_wd_copy_settled.set;
        if(f.previousOuter.selected(g_wear)){
            g_wd_outer=f.previousOuter;
            for(auto& row:g_wd_outer.rows)row.shown=0;
            g_wd_outer.until=g_now+5.;
        }
        g_wd_cancel_gen = ++g_wd_gen;
        g_wd_delivery.reset();
        g_wd_copy_next = 0;
        g_cc_note = wd_kind_of(absent)==38 ?
            "The game dropped a tattoo. Previous selection restored. Try another placement." :
            "The game left a layer off. Previous outfit restored.";
        logf("wardrobe: missing layer %08x on %08x, returning to the previous outfit (planned=%d expected=%zu live=%zu)",
             absent,f.who,contains(g_wd_copy_last,absent),g_wd_copy_last.size(),live.size());
    }
    f = {};
    cc_touch();
    return absent != 0;
}
void wd_finish_fitting()
{
    if (g_wd_fitting.current())
        wd_check_fitting(exists(g_subj.h) ? capture(g_subj.h) : std::vector<Item>{},true);
    g_wd_fitting = {};
}
// A close gesture while a confirmed card is streaming must not silently
// cancel that card. Only defer the user's close, never a forced shutdown.
struct WdCloseWhenFitted {
    uintptr_t actor=0;
    uint32_t who=0,gen=0,load=0;
    double until=0;
    bool take(bool close) {
        const auto& f=g_wd_fitting;
        // (0.42.3, f5_close_sure) The game left the layer off and the outfit before it is back (wd_check_fitting): nothing is
        // waited for any more. The close was forgotten with that, and F5 stayed open until it was asked for again.
        if(actor && g_cfg.f5_close_sure && g_cc.open && g_subj.on && g_subj.ptr==actor && g_cc_who==who &&
           g_load_over_gen==load && g_wd_gen==gen+1 && g_wd_cancel_gen==g_wd_gen && !g_pe.on && !g_cc.cmp && !su_tryon_on()) {
            *this={};
            logf("creator: the close that waited for a layer goes on - the game left it off, the outfit before it is back");
            g_cc_later_note=g_cc_note;
            return true;
        }
        if(actor && (!g_cc.open || !g_subj.on || g_subj.ptr!=actor || g_cc_who!=who ||
                     g_load_over_gen!=load || g_wd_gen!=gen || g_pe.on || g_cc.cmp || su_tryon_on()))
            *this={};
        if(actor) {
            if(!close && f.current() && g_now<until) return false;
            *this={};
            return true;
        }
        if(!close || !f.current() || g_cc.cmp) return close;
        for(const auto& [kind,row]:f.selected.kinds) {
            if(row.empty() || (kind!=38 && !wd_additive(kind)) ||
               (f.before.set.has(kind) && f.before.set.kinds.at(kind)==row))continue;
            if(!exists(g_subj.h) || !f.missing(capture(g_subj.h)))break;
            *this={f.actor,f.who,f.gen,f.load,std::max(g_now+3.0,g_wd_outer.until)};
            logf("creator: close asked - waits at most %.1f s for the clothes just picked (close again to skip the wait)",until-g_now);
            g_cc_note="Checking layers before applying. Close again to skip the wait.";
            return false;
        }
        return true;
    }
} g_wd_close_fit;
// Retry a hidden pick or a saved pick that just regained priority.
// Both leave the settled close list stale under an identical set.
bool wd_retry_accessory(int k, uint32_t h, bool yielded)
{
    if ((!wd_garment(k) && k != 21 && k != 35 && k != 40) || !g_cc.open || g_cc.cmp || g_pe.on || !g_subj.on ||
        g_subj.cross || g_wear_cross || g_subj.real_who != g_cc_who || !g_subj.ptr || g_subj.ptr != g_wd_request_actor ||
        su_tryon_on() || g_wd_bake_saved || full_pending(g_cc_who) || full_look_edited() ||
        g_wd_copy.st || g_wd_copy_gen != g_wd_gen || g_wd_copy_skip_who != g_cc_who ||
        contains(g_wd_seen, h))
        return false;
    if (!g_wd_copy_skip.has(h) && !(yielded && gt_main_set(g_cc_who).has(k)))
        return false;
    std::erase(g_wd_copy_skip.skip, h);
    g_wd_copy_settled = {};  // the old close list has the same picks but lacks this piece
    return true;
}
bool wd_shirt_pending(const CcDoll& d)
{
    const auto& u = g_wd_shirt;
    return u.step != WdShirtUndo::Idle && u.gen == g_wd_gen && u.actor == d.ptr && u.who == d.who &&
           u.load == g_load_over_gen && u.who == g_game_open_who && u.who == g_who_played &&
           wd_played_copy(d) && !g_wear_cross && !su_tryon_on() &&
           !full_pending(d.who) && !full_look_edited() &&
           (u.step == WdShirtUndo::Redo || game_layers(d.who));
}
const std::vector<Item>* wd_shirt_target(const CcDoll& d, const std::vector<Item>& cur)
{
    return wd_shirt_pending(d) && wd_exact_same(cur, g_wd_shirt.after) ? &g_wd_shirt.target() : nullptr;
}
bool wd_cap_pending(const CcDoll& d)
{
    const auto& u = g_wd_cap_undo;
    return u.gen && u.gen == g_wd_gen && u.actor == d.ptr && u.who == d.who && wd_played_copy(d) &&
           u.same_body() && !su_tryon_on();
}
// Record only successful requests. A refused pick cannot undo the game's
// later choice of that same piece. A wrist hover can put on both at once.
void wd_note_applied_cap(const CcDoll& d)
{
    const int kind = wd_hat_pick(g_wear);
    if (!kind || !wd_played_copy(d) || !g_wd_copy_real.undo_before.empty())
        return;
    const auto& hat = g_wear.kinds.at(kind).front();
    if (std::find(g_wd_copy_last.begin(), g_wd_copy_last.end(), hat) == g_wd_copy_last.end())
        return;
    auto& u = g_wd_cap_undo;
    u = {d.ptr, d.who, 0, kind, hat};
    u.displaced = g_wd_copy_real.displaced_hat;
    const auto* saved = su_before_preview();
    if (!saved || wd_wrist_stack(*saved) || !g_wear.has(23) || !g_wear.was.count(23))
        return;
    const auto& original = g_wear.was.at(23);
    for (const auto& x : g_wear.kinds.at(23)) {
        if (wd_item_in(original, x.h) || !contains(g_wd_copy_last, x.h)) continue;
        u.trial = x;
        for (const auto& item : original)
            if (wd_share_place(wd_places(item.h), wd_places(x.h)))
                u.wrist.push_back(item);
        break;
    }
}
// Undo can still be loading after the kept preview has finished and its
// cover tracking has retired. Bind the history request to the same copy.
struct WdAccessoryHistory {
    uintptr_t actor = 0;
    uint32_t who = 0, load = 0, gen = 0;
    int kind = 0;
    Item undone;
    bool unread = false;
    Item incoming;
    enum { Ordinary, Rebuilding, Returned } retry = Ordinary;
    bool waited_for_slot = false;

    void follow(const std::map<int, std::vector<Item>>& before) {
        if (!g_subj.on || g_pe.on || g_subj.cross || g_wear_cross || g_cc.cmp ||
            g_wd_bake_saved || g_subj.real_who != g_cc_who) return;
        // Replacing a saved pick leaves the number of categories unchanged.
        // Follow exactly one addition, removal or swap, never a whole outfit.
        const auto& after = g_wear.kinds;
        for (int k : {21, 35, 40}) {
            const auto old = before.find(k), next = after.find(k);
            if ((old != before.end() && old->second.size() != 1) ||
                (next != after.end() && next->second.size() != 1)) continue;
            const Item from = old == before.end() ? Item{} : old->second.front();
            const Item to = next == after.end() ? Item{} : next->second.front();
            if (from.h == to.h) continue;
            if (before.size() - before.count(k) != after.size() - after.count(k) ||
                !std::all_of(before.begin(), before.end(), [&](const auto& p) {
                    return p.first == k || (after.count(p.first) && after.at(p.first) == p.second);
                })) return;
            // A reversal that never reached the copy usually has no preview to protect.
            const bool reversed = to.h && undone == to && kind == k && actor == g_subj.ptr &&
                                  who == g_cc_who && load == g_load_over_gen && gen + 1 == g_wd_gen;
            const bool skipped = reversed && gen != g_wd_copy_gen;
            // A second Undo can skip Redo while the first Undo is still
            // unread. The copy already wore that pick before the first Undo.
            const auto& prior = g_wd_copy_real.undo_before;
            const bool was_worn = skipped && unread && std::find(prior.begin(), prior.end(), from) != prior.end();
            // Redo can already look satisfied while the successful Undo
            // is still on its way. A queued request alone cannot arrive late.
            const bool pending = reversed && !skipped && from.h && wd_awaiting_read() && g_wd_request_actor == actor &&
                                 std::find(g_wd_copy_last.begin(), g_wd_copy_last.end(), from) != g_wd_copy_last.end();
            // A second Undo can be cancelled and its rebuild refused while
            // the first Undo is still arriving. Only carry that applied pick
            // through consecutive reversals on this copy.
            const Item late = pending ? from : reversed ? incoming : Item{};
            *this = {g_subj.ptr, g_cc_who, g_load_over_gen, g_wd_gen, k, skipped && !was_worn ? Item{} : from,
                     from.h && late == from, late};
            return;
        }
    }
    bool current(const CcDoll& d) const {
        return actor && actor == d.ptr && who == d.who && gen == g_wd_gen && load == g_load_over_gen &&
               wd_played_copy(d) && !g_wear_cross && !su_tryon_on() &&
               !full_pending(who) && !full_look_edited();
    }
    // A cancelled request used one of the three tries without applying.
    // Keep Undo across the rebuild until the copy shows it took effect.
    void readback(const std::vector<Item>& cur) {
        if (retry != Rebuilding || contains(cur, undone.h)) return;
        // A partial outfit can be missing both pieces.
        const auto pick = g_wear.kinds.find(kind);
        const bool restored = pick != g_wear.kinds.end() && !pick->second.empty()
            ? std::find(cur.begin(), cur.end(), pick->second.front()) != cur.end()
            : wd_exact_same(cur, g_wd_copy_last);
        if (restored) {
            retry = Returned;
            incoming = {};
        }
    }
    bool needs_retry(const std::vector<Item>& cur) const {
        return undone.h && (g_wd_copy_tries == 1 || (retry == Rebuilding && g_wd_copy_tries == 2)) &&
               !contains(g_wd_copy_last, undone.h) &&
               std::find(cur.begin(), cur.end(), undone) != cur.end();
    }
    // Redo can see an empty slot before the earlier Undo arrives. Only
    // bridge that gap for an applied pick, never for a queued request.
    bool partial_return(const std::vector<Item>& cur) const {
        return unread && incoming.h && incoming == undone &&
               std::none_of(cur.begin(), cur.end(), [&](Item x) { return wd_in_kind(kind, x.h); });
    }
    bool missing_only_pick(const std::vector<Item>& cur, const WearSet& set) const {
        const auto pick = set.kinds.find(kind);
        if (pick == set.kinds.end() || pick->second.size() != 1 || !partial_return(cur)) return false;
        auto requested = g_wd_copy_last;
        return std::erase(requested, pick->second.front()) == 1 && wd_exact_same(requested, cur);
    }
    bool still_worn(const std::vector<Item>& cur) const {
        return partial_return(cur) || (wd_awaiting_read() && needs_retry(cur)) ||
               ((unread || retry == Rebuilding) && std::find(cur.begin(), cur.end(), undone) != cur.end());
    }
    // A newer variant or a fresh choice of the same piece after the
    // return belongs to the game. Leave the saved history intact.
    void preserve(const std::vector<Item>& cur, WearSet& set) const {
        if (undone.h && std::any_of(cur.begin(), cur.end(),
            [&](Item x) { return x.h == undone.h && (x.v != undone.v || retry == Returned); })) {
            set.forget(kind);
            set.was.erase(kind);
        }
    }
} g_wd_accessory_history;
bool wd_follow_cancelled_accessory();
// Single-piece previews that can interrupt a kept shirt. Undo and Redo
// must follow the same kinds as a click or hover. Watches have their own stack.
constexpr int WD_SINGLE_PREVIEWS[] = {17, 18, 19, 20, 21, 31, 35, 40};
void wd_undo_picks(const std::map<int, std::vector<Item>>& before)
{
    // Undo and Redo of a clothing edit can arrive before Back is visible.
    if (before.count(1) && g_wear.has(1) && before.at(1) == g_wear.kinds.at(1) &&
        before.count(23) == g_wear.kinds.count(23) && (!before.count(23) || before.at(23) == g_wear.kinds.at(23))) {
        g_wd_accessory_history.follow(before);
        // The next pick can be undone before it or the jacket is visible.
        if (!wd_follow_cancelled_accessory()) {
            for (int k : WD_SINGLE_PREVIEWS)
                if (before.count(k) != g_wear.kinds.count(k) || (before.count(k) && before.at(k) != g_wear.kinds.at(k))) {
                    wd_follow_kept_shirt(k, false);
                    break;
                }
        }
    }
    g_wd_shirt.follow(before);
    wd_undo_wrist(before);
    auto& u = g_wd_cap_undo;
    if (!u.actor || u.actor != g_subj.ptr || u.who != g_cc_who || !g_subj.on || g_subj.cross ||
        g_cc.cmp || g_pe.on || g_subj.real_who != g_cc_who || g_wd_bake_saved)
        return;
    // Rapid Redo keeps the cap, but never the cancelled try-on.
    if (u.gen && u.gen + 1 == g_wd_gen && !g_wear.has(23))
        u.gen = g_wd_gen;
    if (before.count(u.kind) && !g_wear.has(u.kind) && g_wear.was.count(u.kind)) {
        u.gen = g_wd_gen;
        if (g_wd_cancel_gen + 1 != g_wd_gen || g_wd_copy_gen + 2 != g_wd_gen)
            u.trial = {};
    }
}
bool wd_apply_cap_undo(std::vector<Item>& items, const std::vector<Item>& cur)
{
    const auto& u = g_wd_cap_undo;
    bool edited = false;
    // The merge can already have removed the hat. While the exact applied
    // variant is still visible, guard that request against body changes too.
    if (u.picked.h && !g_wear.has(u.kind) && g_wear.was.count(u.kind) &&
        (std::erase(items, u.picked) || std::find(cur.begin(), cur.end(), u.picked) != cur.end())) {
        edited = true;
        if (wd_worn_in(items, 17).empty() && wd_worn_in(items, 18).empty()) {
            WearSet original;
            original.was[u.kind] = g_wear.was.at(u.kind);
            const int other = u.kind == 17 ? 18 : 17;
            if (u.displaced.h && original.was.at(u.kind).empty() && !g_wear.has(other)) {
                const auto* p = wd_find(u.displaced.h);
                if (p && p->cat == other && wd_fits(*p, wd_main_sex(u.who)) && wd_usable(*p))
                    original.was[other] = {u.displaced};
            }
            items = wd_merge(items, original);
        }
    }
    if (u.trial.h && !g_wear.has(23) && std::erase(items, u.trial)) {
        edited = true;
        for (const auto& item : u.wrist) {
            const auto* p = wd_find(item.h);
            const auto slots = wd_places(item.h);
            if (p && p->cat == 23 && wd_fits(*p, wd_main_sex(u.who)) && wd_usable(*p) &&
                std::none_of(items.begin(), items.end(), [&](const Item& x) { return wd_share_place(slots, wd_places(x.h)); }))
                items.push_back(item);
        }
    }
    return edited;
}
void wd_hair_fit_press(int chip)
{
    if (!hairwear::available(g_cc_who, g_wear)) return;
    bool& on = hairwear::enabled(g_cc_who);
    const bool next = chip == 0 || (chip < 0 && !on);
    if (chip > 1 || next == on) return;
    // A fit click can cancel a try-on in this same frame. The copy still wears
    // the preview, so switch only the hair in the outfit waiting to go back on.
    auto& settled = g_wd_copy_settled;
    const bool cancelled = g_wd_cancel_gen && g_wd_cancel_gen == g_wd_gen;
    bool restoring = cancelled && settled.who == g_cc_who && wd_set_same(settled.set, g_wear) &&
                     hairwear::switch_fit(settled.items, next);
    const auto& other = g_wd_copy_real.other_fit;
    if (cancelled && !restoring && g_wd_copy_real.preview_gen + 1 == g_wd_gen &&
        other.who == g_cc_who && wd_set_same(other.set, g_wear)) {
        settled = other;
        restoring = true;
    }
    on = next;
    ++g_wd_gen;
    g_wd_changed_in_subj = true;
    if (restoring)
        g_wd_cancel_gen = g_wd_gen;
    else
        settled = {};
    g_wd_copy_real = {};
    std::erase_if(g_wd_copy_skip.skip, [](uint32_t h) { return h == hairwear::undercut || h == hairwear::choppy; });
    g_cc_note = on ? "Choppy Mullet fitted for this session." : "Showing your original Platinum Undercut Mullet.";
}
void wd_cancel_preview()
{
    g_wd_cancel_gen = g_wd_gen;
    wd_follow_wrist_removal();
}
// A released cut is not a request to restore the pre-editor hair. In
// particular, an outstanding "was" row can displace the next salon cut.
void wd_release_cut(WearSet& w)
{
    if (g_pe.on || g_cc.cmp || (g_cc_who != PERSCHAR_LUCIA && g_cc_who != PERSCHAR_JASON))
        return;
    if (!wd_cut_pending(w)) {
        g_cc_note = "No hairstyle pick to clear.";
        return;
    }
    // Clicking this row directly from a try-on cancels that preview first.
    // Keep the normal restoration of the same copy's settled outfit alive.
    auto& s = g_wd_copy_settled;
    const bool cancelling = g_wd_cancel_gen && g_wd_cancel_gen == g_wd_gen && g_subj.on &&
        g_subj.real_who == g_cc_who && !g_subj.cross && s.who == g_cc_who &&
        !s.items.empty() && wd_set_same(s.set, w);
    w.kinds.erase(31);
    w.was.erase(31);
    w.base.erase(31);
    wd_release_colour_cut(w);
    wd_kind_changed(31, "Hairstyle pick cleared. The next cut comes from the game or your look. Colour unchanged.", true);
    if (cancelling) {
        s.set = w;
        g_wd_cancel_gen = g_wd_gen;
    }
}
void wd_note_wrist_removal(uint32_t h)
{
    if (!wd_editing_wrist())
        g_wd_wrist = {g_subj.ptr, g_cc_who, g_wd_gen, {}, {}, {}};
    g_wd_wrist.items.insert(h);
    g_wd_wrist.undone.erase(h);  // a direct toggle removes the item as worn

    // Pressing a worn watch can first cancel a shirt try-on. The removal
    // advances the set again before the copy gets a tick to put its jacket back.
    const auto& r = g_wd_copy_real;
    auto& s = g_wd_copy_settled;
    if (!r.uncover_gen || r.uncover_gen + 1 != g_wd_cancel_gen || g_wd_cancel_gen + 1 != g_wd_gen ||
        su_tryon_on() || g_wd_bake_saved || !wd_editing_wrist() || !g_cc.open || g_cc.cmp ||
        g_subj.cross || g_wear_cross || g_subj.ptr != g_wd_request_actor || g_subj.real_who != r.who ||
        g_cc_who != r.who || s.who != r.who || full_pending(r.who) ||
        !contains(s.items, h) || !exists(g_subj.h) || !wd_showing_uncovered(capture(g_subj.h)))
        return;
    auto items = s.items;
    wd_apply_wrist(items);
    if (!contains(items, h) && wd_satisfied(items, g_wear, hairwear::played(r.who))) {
        s = {r.who, std::move(items), g_wear, g_now};
        g_wd_cancel_gen = g_wd_gen;
    }
}
// Only an applied preview can leave a new watch behind. Compare with
// what the copy wore at request time. The rack can show an older outfit.
void wd_note_wrist_preview(const CcDoll& d)
{
    if (!su_tryon_on() || g_wd_bake_saved || g_pe.on || !g_subj.on ||
        d.ptr != g_subj.ptr || d.who != g_cc_who || !g_wear.has(23))
        return;
    const WearSet* saved = su_before_preview();
    const auto* before = saved ? wd_wrist_stack(*saved) : nullptr;
    if (!before)
        return;
    for (const auto& x : g_wear.kinds.at(23)) {
        if (wd_item_in(*before, x.h) || contains(g_wd_seen, x.h) || !contains(g_wd_copy_last, x.h))
            continue;
        wd_note_wrist_removal(x.h);
        g_wd_wrist.undone[x.h] = x.v;  // a later colour of this same piece belongs to the game
    }
}
bool wd_copy_asking() { return g_wd_copy.st == 1; }
// A try-on temporarily sets covering kinds to None. Enter restores the
// picks, but a game-owned cover has no pick to put it back on the copy.
struct WdCovers {
    uintptr_t actor = 0;
    uint32_t who = 0, load = 0, gen = 0;
    bool cross = false;
    std::vector<Item> layers;
    std::vector<Item> preview;  // applied shirt before the layers return
    uint32_t next = 0;  // selection that interrupted the return
    uint32_t trial_gen = 0;  // accessory preview that took over this return
    int trial_kind = 0;
    struct Trial {
        int kind;
        Item piece;
        bool operator==(const Trial&) const = default;
    };
    std::vector<Trial> tried;  // pieces from successful requests only
    bool same_copy() const {
        return actor == g_subj.ptr && g_subj.on && who == g_cc_who && cross == g_wear_cross &&
               load == g_load_over_gen && !g_pe.on && !g_wd_bake_saved;
    }
    bool own_shirt() const {
        return actor && !cross && !g_subj.cross && who == g_subj.real_who && !g_cc.cmp &&
               !full_pending(who) && !full_look_edited();
    }
    bool matches(const CcDoll& d) const {
        return actor == d.ptr && who == d.who && same_copy() && own_shirt();
    }
    // A second kind can start while the first is still coming off.
    // Keep reversing only the earlier kind until the copy catches up.
    bool returning_trial() const {
        return std::any_of(tried.begin(), tried.end(), [&](Trial t) { return !trial_gen || t.kind != trial_kind; });
    }
    bool separate_parts(int kind) const {
        return (kind == 21 || kind == 35 || kind == 40) &&
               std::count_if(preview.begin(), preview.end(), [&](Item x) { return wd_kind_of(x.h) == kind; }) > 1;
    }
    bool current(const CcDoll& d) const {
        return (!layers.empty() || returning_trial()) && actor == d.ptr && who == d.who &&
               g_wd_cancel_gen != g_wd_gen &&
               (!su_tryon_on() || trial_gen == g_wd_gen) &&
               (next ? next == g_wd_gen && own_shirt() : gen + 1 == g_wd_gen) && same_copy();
    }
    void applied(const CcDoll& d) {
        // Only retire layers once the whole request is visible. A delayed
        // read can still show the previous piece on the next hover.
        const bool trying = trial_gen && trial_gen == g_wd_gen && su_tryon_on();
        if (!trying && g_wd_copy_real.cover_before.empty()) return;
        if (wd_exact_same(capture(d.h), g_wd_copy_last)) {
            if (!trial_gen) {
                *this = {};
                return;
            }
            layers.clear();
            std::erase_if(tried, [](Trial t) {
                return std::find(g_wd_copy_last.begin(), g_wd_copy_last.end(), t.piece) == g_wd_copy_last.end();
            });
        }
        if (!trying || !matches(d) || !g_wear.has(trial_kind)) return;
        // The fitted cut on the copy can differ from the saved choice.
        WearSet fit;
        const auto& shown = trial_kind == 31 ? hairwear::visible(d.who, g_wear, fit) : g_wear;
        for (auto x : shown.kinds.at(trial_kind)) {
            const auto it = std::find_if(g_wd_copy_last.begin(), g_wd_copy_last.end(), [&](Item i) { return i.h == x.h; });
            if (it == g_wd_copy_last.end()) continue;
            // Trying one original part on its own still displaces its siblings.
            if (contains(preview, x.h)) {
                if (!separate_parts(trial_kind)) continue;
                if (*it != x && std::find(preview.begin(), preview.end(), *it) == preview.end()) continue;
                x = *it;
            }
            const Trial trial{trial_kind, x};
            if (std::find(tried.begin(), tried.end(), trial) == tried.end())
                tried.push_back(trial);
        }
    }
    bool backing_out(uint32_t selection = g_wd_gen) const {
        return trial_gen && trial_gen + 1 == selection && g_wd_cancel_gen == selection;
    }
    // Caps and helmets displace each other even across slots.
    // A wrap is displaced only when the slots actually overlap.
    static bool headwear(int kind) { return kind == 17 || kind == 18; }
    static bool single_choice(int kind) {
        return std::find(std::begin(WD_SINGLE_PREVIEWS), std::end(WD_SINGLE_PREVIEWS), kind) != std::end(WD_SINGLE_PREVIEWS);
    }
    // The first preview may have returned every layer. A second request
    // still belongs to this copy, even if Keep comes before its readback.
    bool following_pick(const CcDoll& d) const {
        return next && next == g_wd_gen && !headwear(trial_kind) && single_choice(trial_kind) && matches(d);
    }
    // A single choice replaces its own kind even across slots. A stock
    // haircut can be known before the slot map finishes loading.
    static bool replaces(Item item, int choice) {
        const int kind = wd_kind_of(item.h);
        if (headwear(choice)) return headwear(kind);
        if (choice == 31 && hairwear::primary(item.h)) return true;
        return single_choice(choice) && kind == choice;
    }
    // Only restore a different kind (such as a cap under a wrap) on overlap.
    void restore_displaced(std::vector<Item>& out, Item trial, int choice) const {
        const auto places = wd_places(trial.h);
        for (const auto& item : preview) {
            if (contains(out, item.h)) continue;
            const bool replaced = replaces(item, choice);
            const auto slots = wd_places(item.h);
            if (!replaced) {
                if (!wd_share_place(slots, places)) continue;
                const int kind = wd_kind_of(item.h);
                if (choice == 23) {
                    if (!wd_in_kind(23, item.h)) continue;
                } else if (headwear(choice)) {
                    if (kind != 19) continue;
                } else if (!headwear(kind) && kind != 19 && kind != 20) continue;
            }
            const bool cut = replaced && choice == 31;
            const bool occupied = std::any_of(out.begin(), out.end(), [&](const Item& x) {
                if (cut && wd_kind_of(x.h) == 32) return false;
                // A single pick can displace several original parts. A part
                // already restored in another slot isn't a new choice.
                if (replaced && replaces(x, choice)) {
                    if (!separate_parts(choice)) return true;
                    if (std::find(preview.begin(), preview.end(), x) == preview.end()) return true;
                }
                return wd_share_place(slots, wd_places(x.h));
            });
            if (occupied) continue;
            // Apply a compound cut before the live dye, so its built-in
            // colour cannot overwrite a tint chosen during the preview.
            auto pos = out.end();
            if (cut)
                pos = std::find_if(out.begin(), out.end(), [](Item x) { return wd_kind_of(x.h) == 32; });
            out.insert(pos, item);
        }
    }
    // Undo only the applied variant. Replaying an outfit would also
    // undo unrelated changes that appeared while the preview loaded.
    bool undo_trial(std::vector<Item>& out, int keep_kind = 0) const {
        bool removed = false;
        for (const auto& [kind, trial] : tried) {
            if (kind == keep_kind || !std::erase(out, trial)) continue;
            removed = true;
            restore_displaced(out, trial, kind);
        }
        return removed;
    }
    std::vector<Item> back(const CcDoll& d, std::vector<Item> out) const {
        if (!matches(d)) return out;
        wd_fill_garments(out, layers, g_wear, wd_main_sex(who));
        undo_trial(out);
        return out;
    }
    bool restore(const CcDoll& d, std::vector<Item>& out) const {
        if (!current(d)) return false;
        const bool filled = wd_fill_garments(out, layers, g_wear, wd_main_sex(who));
        return undo_trial(out, trial_gen ? trial_kind : 0) || filled;
    }
} g_wd_covers;
// Keeping a long try-on must save the new set even if the old one was
// autosaved during the preview. Return true only if the set also changed.
bool wd_keep_wrist(int arg)
{
    const int kind = wd_arg_kind(arg);
    // Keep ends this try-on even if the next one starts before a tick.
    if (g_wd_covers.trial_gen && g_wd_covers.trial_gen == g_wd_gen && g_wd_covers.trial_kind == kind) {
        std::erase_if(g_wd_covers.tried, [kind](auto t) { return t.kind == kind; });
        g_wd_covers.trial_gen = 0;
        g_wd_copy_settled = {};
    }
    if (kind != 23) {
        // Restoring the covers advances the selection once even though
        // the applied shirt is still the one being kept.
        if (kind == 1 && !g_wd_shirt.covered.empty() && g_wd_shirt.gen + 1 == g_wd_gen &&
            g_wd_shirt.step == WdShirtUndo::Idle && g_wd_shirt.pick == wd_arg_item(arg)) {
            g_wd_shirt.gen = g_wd_gen;
            if (g_wd_covers.gen + 1 == g_wd_gen)
                g_wd_covers.preview = g_wd_shirt.after;
        }
        // Save the kept outfit for the next hover. Let WdCovers fill
        // empty slots on Keep without replaying the whole snapshot.
        const auto& r = g_wd_copy_real;
        if (!r.wrist_covers.empty() && r.set.has(kind) && wd_item_in(r.set.kinds.at(kind), wd_arg_item(arg).h) &&
            wd_editing_wrist() && !g_subj.cross && !g_wear_cross && !full_pending(r.who) &&
            !g_cc.cmp && !g_wd_bake_saved && g_subj.ptr == g_wd_request_actor &&
            g_cc_who == r.who && g_subj.real_who == r.who && g_wd_copy_gen + 1 == g_wd_gen &&
            exists(g_subj.h) && wd_exact_same(capture(g_subj.h), g_wd_copy_last)) {
            auto kept = g_wd_copy_last;
            kept.insert(kept.end(), r.wrist_covers.begin(), r.wrist_covers.end());
            if (wd_satisfied(kept, g_wear, hairwear::played(r.who)))
                g_wd_copy_settled = {r.who, std::move(kept), g_wear, g_now};
        }
        return false;
    }
    cc_touch();
    // The game can accept a pair but equip only the new piece. A repair
    // after close would put the old one back and displace the new choice.
    const auto& seen = g_wd_copy_real;
    const Item pick = wd_arg_item(arg);
    // wd_note_wrist_preview records the new ID after a successful apply.
    // A second request can already be loading when the user presses Keep.
    if (!wd_editing_wrist() || !g_wd_wrist.items.count(pick.h) || g_subj.cross ||
        g_cc.cmp || g_wd_bake_saved || !g_subj.ptr || g_subj.ptr != g_wd_request_actor ||
        g_cc_who != seen.who || g_subj.real_who != seen.who || g_wd_copy_gen != g_wd_gen ||
        !wd_set_same(g_wear, seen.set) || !g_wear.has(23) || !exists(g_subj.h))
        return false;
    auto& pair = g_wear.kinds.at(23);
    if (pair.size() != 2 || !(pair.back() == pick) || pair.front().h == pick.h)
        return false;
    auto expected = g_wd_copy_last;
    if (std::erase(expected, pair.front()) != 1 || std::find(expected.begin(), expected.end(), pick) == expected.end() ||
        !wd_exact_same(capture(g_subj.h), expected))
        return false;
    logf("wardrobe: kept %08x alone after the game left %08x off the wrist", pick.h, pair.front().h);
    pair.erase(pair.begin());
    return true;
}
// A garment click can supersede Back before the cancelled accessory
// comes off. Carry only its reversal into the new clothing merge.
bool wd_follow_cancelled_accessory()
{
    auto& c = g_wd_covers;
    if (!(c.backing_out(g_wd_gen - 1) || (c.returning_trial() && c.next + 1 == g_wd_gen)) ||
        su_tryon_on() || !g_cc.open || !c.same_copy() || !c.own_shirt())
        return false;
    c.trial_gen = 0;
    c.next = g_wd_gen;
    // A new pick can arrive before the rack is sampled again.
    if (g_wear.has(c.trial_kind))
        std::erase_if(c.tried, [&](auto t) { return wd_item_in(g_wear.kinds.at(c.trial_kind), t.piece.h); });
    c.undo_trial(g_wd_seen);
    return true;
}
// A new pick can interrupt Keep before the jacket goes back on. Only
// follow the exact shirt preview the copy accepted, never a queued one.
void wd_follow_kept_shirt(int kind, bool reset)
{
    auto& c = g_wd_covers;
    const bool accessory = !reset && (WdCovers::single_choice(kind) || kind == 23);
    const bool switching = !reset && WdCovers::single_choice(kind) && WdCovers::single_choice(c.trial_kind) &&
                           kind != c.trial_kind && c.backing_out(g_wd_gen - 1);
    if ((wd_garment(kind) || switching || (accessory && c.returning_trial())) && wd_follow_cancelled_accessory())
        return;
    const auto* saved = su_tryon_on() ? su_before_preview() : nullptr;
    const bool trying = accessory && saved;
    if (trying && switching && g_cc.open && c.same_copy() && c.own_shirt() && exists(g_subj.h)) {
        // A refused second request still leaves the first preview visible.
        // Use the corrected readback as the new baseline for Back.
        auto base = capture(g_subj.h);
        if (base.empty()) return;
        c.undo_trial(base);
        c.undo_trial(g_wd_seen);
        c.preview = std::move(base);
        c.trial_kind = kind;
        c.trial_gen = c.next = g_wd_gen;
        return;
    }
    if (trying && c.trial_kind == kind && c.trial_gen && c.trial_gen + 1 == g_wd_gen &&
        g_cc.open && c.same_copy() && c.own_shirt()) {
        c.trial_gen = c.next = g_wd_gen;
        return;
    }
    // Clicking a different shirt can cancel the hover and choose the new
    // row in the same frame. Carry only the confirmed copy's exact preview
    // into the normal layer check below. Explicit removals still win.
    if (kind == 1 && !reset && !su_tryon_on() && g_cc.open && c.preview.empty() &&
        c.gen + 1 == g_wd_cancel_gen && g_wd_cancel_gen + 1 == g_wd_gen &&
        c.same_copy() && c.own_shirt() && g_wd_copy_gen == c.gen && g_wd_request_actor == c.actor &&
        exists(g_subj.h) && wd_exact_same(capture(g_subj.h), g_wd_copy_last) &&
        wd_worn_in(g_wd_copy_last, 1).size() == 1)
        c.preview = g_wd_copy_last;
    if (c.layers.empty() || c.preview.empty() || (c.next ? c.next + 1 : c.gen + 2) != g_wd_gen ||
        !g_cc.open || !c.same_copy() || !c.own_shirt() || !exists(g_subj.h))
        return;
    const bool pick = (!reset && kind == 1) || accessory;
    if (!pick && (!g_wear.has(kind) || wd_worn_in(c.layers, kind).empty()))
        return;

    auto cur = capture(g_subj.h);
    if (!su_tryon_on() || trying) {
        // A new jacket ends its own gap without losing the hoodie.
        auto base = cur;
        std::erase_if(base, [&](Item x) {
            const int k = wd_kind_of(x.h);
            return std::any_of(c.layers.begin(), c.layers.end(), [k](Item y) { return wd_kind_of(y.h) == k; });
        });
        if (!wd_exact_same(base, c.preview)) return;
        std::erase_if(c.layers, [&](Item x) {
            const int k = wd_kind_of(x.h);
            return g_wear.has(k) || !wd_worn_in(cur, k).empty();
        });
        // A rapid Undo follows the selection even while the copy still
        // shows the first shirt. Leave its actual readback unchanged.
        auto& u = g_wd_shirt;
        if (kind == 1 && u.gen + 1 == g_wd_gen && !u.covered.empty() && wd_exact_same(cur, u.after) &&
            g_wear.kinds.size() == 1 && g_wear.has(1) && g_wear.kinds.at(1).size() == 1) {
            u.pick = g_wear.kinds.at(1).front();
            u.gen = g_wd_gen;
        }
        if (trying) {
            c.trial_kind = kind;
            c.trial_gen = g_wd_gen;
        }
        c.next = g_wd_gen;
        return;
    }
    // A second shirt hover needs the kept outfit for both Keep and Back.
    if (kind == 1 && saved && !c.next && wd_exact_same(cur, c.preview) &&
        wd_fill_garments(cur, c.layers, *saved, wd_main_sex(c.who))) {
        g_wd_copy_settled = {c.who, std::move(cur), *saved, g_now};
        wd_fill_garments(g_wd_seen, c.layers, *saved, wd_main_sex(c.who));
    }
}
// Only accept an observed shirt change. Apart from the temporarily
// uncovered layers and a pending wrist edit, nothing else may differ.
WdShirtUndo wd_shirt_change(const CcDoll& d, const std::vector<Item>& cur, const std::vector<Item>& want)
{
    if (!g_wear.has(1) || g_wear.kinds.at(1).size() != 1 || !g_wear.was.count(1) ||
        !wd_played_copy(d) || g_wear_cross || full_look_edited() ||
        d.who != g_game_open_who || g_game_open_set.count(1))
        return {};
    const Item pick = g_wear.kinds.at(1).front();
    const auto& old = g_wear.was.at(1);
    if (!wd_find(pick.h) || old.size() > 1 ||
        (!old.empty() && (!wd_find(old.front().h) || wd_kind_of(old.front().h) != 1 || old.front() == pick)))
        return {};
    const auto& u = g_wd_shirt;
    // Carry the opening outfit through consecutive shirt picks on the
    // same copy. Uncovering a try-on advances the selection a second time.
    const bool uncovered = su_tryon_on() && g_wd_covers.gen == g_wd_gen && !g_wd_covers.layers.empty();
    const auto* saved = uncovered ? su_before_preview() : nullptr;
    const bool replacing = u.step == WdShirtUndo::Idle && u.pick != pick &&
                           (u.gen + 1 == g_wd_gen || (u.gen + 2 == g_wd_gen && saved && u.selected(saved->kinds)));
    const bool same = u.gen == g_wd_gen && u.step != WdShirtUndo::Undo && u.pick == pick;
    const bool continuing = (same || replacing) && u.actor == d.ptr && u.who == d.who &&
                            u.load == g_load_over_gen && wd_exact_same(cur, u.after);
    auto before = continuing ? u.before : cur;
    if (wd_wrist_pending(d)) wd_apply_wrist(before);
    if (!wd_exact_same(wd_worn_in(before, 1), old)) return {};
    std::vector<Item> covered;
    if (uncovered) {
        covered = want;
        if (!saved || !wd_fill_garments(covered, g_wd_covers.layers, *saved, wd_main_sex(d.who)))
            return {};
    }
    auto back = covered.empty() ? want : covered;
    if (std::erase(back, pick) != 1) return {};
    back.insert(back.end(), old.begin(), old.end());
    if (!wd_exact_same(back, before)) return {};
    return {d.ptr, d.who, g_load_over_gen, g_wd_gen, pick, std::move(before), want, std::move(covered)};
}
void su_end_stale_preview(const WearSet& requested);
void wd_copy_reset()
{
    g_wd_fitting = {};
    g_wd_shirt = {};
    g_wd_covers = {};
    g_wd_accessory_history = {};
    g_wd_wrist = {};
    g_wd_returned_wrist = {};
    g_wd_cap_undo = {};
    g_wd_cancel_gen = 0;
    wd_drop_copy_request();
    g_wd_copy_gen = 0, g_wd_copy_next = 0, g_wd_copy_tries = 0;
    g_wd_copy_last.clear();
    g_wd_copy_settled = WdSettled{};
    g_wd_copy_real = WdReal{};
    g_wd_pending_preview = {};
    g_wd_seen.clear();
}
void wd_copy_tick(CcDoll& d)
{
    if (d.st != CcDoll::On || !d.ptr || d.mir != 0 || !exists(d.h))
        return;
    // A reload can reuse a pointer and a revision. Never poll a collection
    // for the previous owner or let its readback settle on the new body.
    const auto target = wd_target(d);
    // Replacing only the editor copy retains its hidden-item history.
    // An in-flight write is still bound to the exact actor (current below).
    if ((wd_copy_asking() || wd_awaiting_read()) && !g_wd_ticket.target.same_session(target)) {
        if (g_wd_ticket.revision == g_wd_gen && su_tryon_on())
            su_end_stale_preview(g_wd_copy_real.set);
        if (g_wd_request_first_look && g_wd_request_actor == d.ptr) d.look_put = false;
        wd_copy_reset();
        return;
    }
    if (g_wd_pending_preview.read_until)
        wd_previous_preview(d, capture(d.h));
    // Lucia's stand-in on the body of her look's own person (creator.inc, g_subj.cross: a man's look is on her). Her look
    // works through her own model and rests on such a copy (plugin.cpp); the wardrobe dresses it as the body swap dresses
    // that body in the world - his record as read when the copy was asked for, with her set for that body laid over it.
    const bool rec = !g_pe.on && d.look && d.who == PERSCHAR_LUCIA && g_subj.on && g_subj.cross && !d.look_items.empty();
    if (g_wd_cap_undo.actor && (!wd_played_copy(d) || g_wd_cap_undo.actor != d.ptr ||
        g_wd_cap_undo.who != d.who || !g_wd_cap_undo.same_body()))
        g_wd_cap_undo = {};
    // A previous selection can finish loading after the cursor moves or a
    // try-on is cancelled. Drop it before polling, even on its ready tick.
    if (!rec && full_pending(d.who)) {
        g_wd_cap_undo = {};
        if (g_wd_copy.st == 1) wd_copy_reset();
        return;  // the incoming donor supplies the preview, including the outfit
    }
    const bool history = g_wd_accessory_history.current(d);
    auto drop_undo = [&] {
        // Closing can read the copy before the next tick rebuilds a dropped
        // request. Keep correcting only the exact accessory still worn.
        if (history && g_wd_copy_gen == g_wd_gen && g_wd_request_actor == d.ptr) {
            auto& h = g_wd_accessory_history;
            h.unread = true;
            if (g_cc.open && h.retry == WdAccessoryHistory::Ordinary && h.needs_retry(g_wd_copy_real.undo_before))
                h.retry = WdAccessoryHistory::Rebuilding;
        }
        wd_drop_copy_request();
    };
    // The copy still ticks while closing. Only the close list needs the
    // correction then. Do not send or finish a request on the outgoing copy.
    if (!g_cc.open && (wd_cap_pending(d) || wd_shirt_pending(d) || history)) {
        if (g_wd_copy.st == 1) drop_undo();
        return;
    }
    // A game change during streaming must win over the old Undo request.
    if (g_wd_copy.st == 1 && !g_wd_copy_real.undo_before.empty() &&
        ((!wd_cap_pending(d) && !wd_shirt_pending(d) && !history) || !wd_exact_same(g_wd_copy_real.undo_before, capture(d.h)))) {
        if (g_wd_shirt.step != WdShirtUndo::Idle) g_wd_shirt = {};
        drop_undo();
        g_wd_copy_real = {};
        g_wd_copy_next = 0;
        return;
    }
    // Keep fills empty slots, but a request writes the entire outfit.
    // If the game redressed the copy while loading, use its new pieces.
    if (g_wd_copy.st == 1 && !g_wd_copy_real.cover_before.empty() && g_wd_copy_gen == g_wd_gen &&
        ((!g_wd_covers.current(d) && !g_wd_covers.following_pick(d) &&
          !(g_wd_covers.backing_out() && g_wd_covers.matches(d))) ||
         !wd_exact_same(g_wd_copy_real.cover_before, capture(d.h)))) {
        wd_drop_copy_request();
        g_wd_copy_real = {};
        g_wd_copy_next = 0;
        return;
    }
    // A manual retry belongs to this exact copy. Drop it before the usual
    // actor-change path can start a fresh round of automatic requests.
    if (g_wd_copy.st == 1 && g_wd_copy_real.retry_wrist &&
        (g_wd_copy_gen != g_wd_gen || g_wd_request_actor != d.ptr || rec || !wd_wrist_retry_matches(d, capture(d.h)))) {
        wd_drop_copy_request();
        g_wd_copy_real = {};
        return;
    }
    if (wd_copy_asking() && !g_wd_delivery.current(g_wd_ticket, target, g_wd_gen)) {
        logf("wardrobe: discarded superseded preview after %.0f ms", (g_now-g_wd_copy.at)*1000);
        if (g_wd_request_actor == d.ptr && g_wd_request_first_look)
            d.look_put = false;
        g_wd_copy_real.on = g_wd_copy_real.asked && g_wd_request_actor == d.ptr;  // still what its set puts on this copy
        wd_drop_copy_request();
        g_wd_copy_next = 0;
        g_wd_copy_gen = 0;
    }
    // A queued request writes the whole outfit. Check for a newer game
    // choice before polling, even on the tick the request becomes ready.
    if (g_wd_copy.st == 1 && g_wd_copy_real.asked && wd_played_copy(d) && !g_wear_cross &&
        !full_look_edited() && gt_active(d.who)) {
        bool wait_for_jacket = false;
        for (int k : {21, 35, 40}) {
            const auto pick = g_wear.kinds.find(k);
            if (pick == g_wear.kinds.end() || pick->second.size() != 1) continue;
            const auto h = pick->second.front().h;
            if (gt_main_set(d.who).has(k)) {
                // A missing accessory may return in a compatible colour.
                // A jacket the set leaves alone can also change colour
                // while the same accessory request is loading.
                if (contains(g_wd_seen, h) || !contains(g_wd_copy_last, h)) continue;
                auto live = capture(d.h);
                const auto jacket = wd_worn_in(live, 4);
                const auto queued = wd_worn_in(g_wd_copy_last, 4);
                const bool changed_jacket = !g_wear.has(4) && queued.size() == 1 && jacket != queued &&
                                            queued == wd_worn_in(g_wd_seen, 4);
                // Even a ready request would overwrite a jacket missing
                // or doubled in this read. Only a full match below can
                // replace it. Still check for a later accessory choice.
                if (changed_jacket) wait_for_jacket = true;
                const auto now = wd_worn_in(live, k);
                if (now.size() != 1) continue;
                const bool returned = now.front().h == h;
                if (returned ? !wd_same(now, pick->second) : now != wd_worn_in(g_wd_seen, k)) continue;

                auto expected = g_wd_copy_last;
                if (changed_jacket && jacket.size() == 1 && jacket.front().h == queued.front().h) {
                    *std::find(expected.begin(), expected.end(), queued.front()) = jacket.front();
                } else if (!returned || now == pick->second) continue;
                // Require every other piece and state, including duplicates.
                const auto wanted = std::find(expected.begin(), expected.end(), pick->second.front());
                if (wanted == expected.end()) continue;
                *wanted = now.front();
                if (!wd_exact_same(live, expected)) continue;
                wd_drop_copy_request();
                g_wd_copy_real = {};
                g_wd_copy_next = 0;
                // Rebuild only if the click still needs to go on. Closing
                // in the meantime merges it over this exact readback.
                g_wd_pending_preview = {};
                if (!returned)
                    g_wd_pending_preview = {d.ptr, d.who, g_wd_gen, g_wear, std::move(live), true, k};
                return;
            }
            auto cur = capture(d.h);
            if (contains(cur, h)) continue;
            const auto now = wd_worn_in(cur, k);
            if (now.empty()) continue;
            // The queued outfit can already contain a game choice. A
            // second choice or colour supersedes that single piece too.
            if (!contains(g_wd_copy_last, h)) {
                const auto queued = wd_worn_in(g_wd_copy_last, k);
                if (queued.size() != 1 || now.size() != 1 || queued == now) continue;
            }
            wd_drop_copy_request();
            g_wd_copy_real = {};
            g_wd_copy_next = 0;
            g_wd_pending_preview = {d.ptr, d.who, g_wd_gen, g_wear, std::move(cur), true};
            return;
        }
        if (wait_for_jacket) {
            // Keep the original deadline. A lasting removal or ambiguous
            // read must not start another attempt from a partial outfit.
            if (g_wd_copy.expired()) {
                wd_drop_copy_request();
                g_wd_copy_real = {};
                g_wd_copy_tries = 3;
            }
            return;
        }
    }
    if (g_wd_copy.st == 1) {
        const int r = g_wd_copy.poll(d.h, &g_wd_delivery.expected());
        if (r != 0) {
            g_wd_copy_next = g_now + (r > 0 ? 0.6 : 2.0);
            g_wd_delivery.complete(g_wd_ticket, r > 0);
            if (r > 0) {
                auto& p = g_wd_pending_preview;
                if (p.retry_kind && g_wd_copy_real.asked) {
                    p.read_until = g_wd_copy_next;
                    wd_previous_preview(d, capture(d.h));
                } else p = {};
                g_wd_copy_real.uncover_applied = g_wd_copy_real.uncover_gen != 0;
                // A fast readback retires the correction before the next
                // normal sample. The game may choose this shirt again.
                if (wd_shirt_pending(d) && wd_exact_same(capture(d.h), g_wd_shirt.target()))
                    g_wd_shirt = {};
                if (history && g_wd_accessory_history.retry == WdAccessoryHistory::Rebuilding)
                    g_wd_accessory_history.readback(capture(d.h));
                if (g_wd_copy_real.shirt.actor)
                    g_wd_shirt = std::move(g_wd_copy_real.shirt);
                g_wd_covers.applied(d);
                wd_note_applied_cap(d);
                wd_note_wrist_preview(d);
            }
            g_wd_copy_real.on = r > 0 && g_wd_copy_real.asked;
            if (g_wd_copy_real.retry_wrist) {
                g_wd_copy_real.wrist_before.clear();
                g_wd_copy_real.retry_wrist = false;
            }
            if (r > 0 && rec && !d.dressed_at)
                d.dressed_at = g_now;  // (creator.inc: the copy is shown from now)
            if (r < 0) {
                logf("wardrobe: the copy's pieces did not go on");
                if (rec)
                    d.look_put = false;  // his record is not on it yet: asked again (three tries, as for any set)
            }
        }
        return;
    }
    if (g_pe.on && g_pe.look_apply != 0)
        return;  // the person's look is still going on
    if (!g_pe.on && ol_busy())
        return;  // his look machine is at work on the copy
    if (g_now < g_wd_copy_next && g_wd_copy_gen == g_wd_gen)
        return;
    static double look_wait = 0;  // (below) looked at again a moment later, not on every tick
    if (g_now < look_wait)
        return;
    g_wd_copy_next = g_now + 1.0;
    bool completeRead=false;
    const auto cur = capture(d.h,&completeRead);
    g_layer_trace.record("preview",d.who,d.h,g_load_over_gen,g_wd_gen,g_story_dresses.load(),
        wd_cur(),cur,completeRead,wd_awaiting_read() && g_wd_delivery.belongs_to(target) &&
        g_wd_ticket.revision==g_wd_gen ? g_wd_delivery.expected() : std::vector<Item>{});
    // While closing, merge the pending edit in the close list only.
    if (!g_cc.open && g_wd_pending_preview.native_change && wd_previous_preview(d, cur)) return;
    if (cur.empty()) {
        if (rec && !d.look_put)
            g_wd_copy_next = g_now + 0.1;  // a fresh copy whose pieces are still coming in: his record is waiting to go on
        return;
    }
    // Lucia's fresh copy wears her own look for a moment: her look machine dresses it, with the set laid over the look.
    // Asked for before that, the copy was dressed twice within a second - first in her own look with the set, then in the
    // person's (12-10). Waited for at most 4 s from the copy coming in.
    if (!g_pe.on && !rec && d.who == PERSCHAR_LUCIA && g_cfg.enabled && g_stage == Stage::Ready && !g_src_items.empty() && !contains(cur, g_src_head) && !wd_face_place(g_src_head) &&
        g_now - d.at < 4.0) {
        look_wait = g_now + 0.15;
        return;
    }
    const WearSet& w = wd_cur();
    if (!g_pe.on && !w.empty() && wd_hold_look(d.who) == 0)
        return;  // the look's person is still coming into memory
    if (!w.empty() && wd_hold_set(w) == 0)
        return;  // the owner of one of people's own pieces in the set is still coming into memory
    // A person of the world: their own pieces are the game's only while their model with that outfit is asked for. The
    // making of the fresh copy asks for it and lets it go: a moment later the game refused the very pieces the copy wore,
    // and with them the whole put-on (12-10: Alicia from the list - 15 of 45 refused, a try-on showed nothing). Asked for
    // from the first pick on and kept while the person is in the editor (their look's person: pe_look_step holds that one).
    if (g_pe.on && !g_pe.look && (!w.empty() || !g_wd_copy_last.empty()) && hold_outfit(g_pe.model, npc_own_kit()) == 0)
        return;  // their outfit is still coming into memory
    const bool changed = g_wd_copy_gen != g_wd_gen;
    // A delayed read can confirm the return after the successful poll.
    // A later choice of the same accessory then belongs to the game.
    if (!changed && g_wd_covers.returning_trial() && g_wd_covers.current(d) &&
        g_wd_copy_real.on && g_wd_request_actor == d.ptr && wd_exact_same(cur, g_wd_copy_last))
        g_wd_covers = {};
    const bool just_put = !changed && wd_awaiting_read();  // the last put-on went through, and this is the first look at the copy since
    if (wd_played_copy(d) && g_wd_fitting.current()) {
        if ((just_put || !g_wd_fitting.missing(cur) ||
             (g_wd_outer.selected(g_wear) && (g_wd_outer.failed || g_now>=g_wd_outer.until))) &&
             wd_check_fitting(cur,false)) return;
    }
    // After the next ordinary sample the game can choose that exact piece again.
    if (history && !changed) {
        auto& h = g_wd_accessory_history;
        h.readback(cur);
        // A successful Redo may still be waiting for the earlier Undo.
        // Give an otherwise complete outfit one more scheduled read.
        const bool first = just_put && g_wd_copy_tries == 1 && g_wd_request_actor == d.ptr;
        if (first && !h.waited_for_slot && h.missing_only_pick(cur, w)) {
            h.waited_for_slot = true;
            return;
        }
        // All other pieces already showed. Only a still-empty slot is
        // evidence of a hidden pick. The exact Undo gets the usual retry.
        const bool second = first && h.waited_for_slot;
        if (second && !h.partial_return(cur)) g_wd_delivery.observe(g_wd_delivery.belongs_to(target) && wd_exact_same(cur, g_wd_delivery.expected()));
        if ((second && !h.needs_retry(cur)) || (!just_put && !(g_wd_copy_tries == 0 && h.partial_return(cur)))) {
            h.unread = false;
            // The sample that rebuilds a cancelled request is not a readback.
            if (h.retry != WdAccessoryHistory::Rebuilding || g_wd_copy_tries != 1)
                h.incoming = {};
        }
    }
    g_wd_copy_gen = g_wd_gen;
    if ((changed || just_put) && w.has(19))
        for (const auto& x : w.kinds.at(19))
            if (g_wd_mask_ids.count(x.h))
                logf("mask preview: %08x on %s, %s, present in captured outfit=%d", x.h, wd_who().c_str(),
                     just_put ? "after apply" : "selection changed", contains(cur, x.h) ? 1 : 0);
    // A refused request leaves the try-on on the copy. Even a successful
    // request can precede its readback. Keep the settled outfit for retries
    // and for closing the editor until it is back or the selection changes.
    const auto& settled = g_wd_copy_settled;
    const bool cancelled = g_wd_cancel_gen && g_wd_cancel_gen == g_wd_gen && !su_tryon_on() && !g_pe.on && !g_wd_bake_saved;
    const WearSet* saved = !g_pe.on && !rec && d.who == g_cc_who ? su_before_preview() : nullptr;
    auto& real = g_wd_copy_real;
    if (!real.prior_preview.empty() && !wd_exact_same(cur, real.prior_preview))
        real.prior_preview.clear();
    // The next hover shares the first hover's saved set. A thumbnail can
    // also end a tick before the fit click. Neither makes the cap our base.
    const WearSet* preview_set = cancelled && !rec ? &w : saved;
    const bool same_preview = preview_set && settled.items.empty() && !real.other_fit.items.empty() &&
                              g_wd_request_actor == d.ptr && real.other_fit.who == d.who &&
                              (real.preview_gen + 1 == g_wd_gen || (saved && real.preview_gen == g_wd_gen)) &&
                              hairwear::available(d.who, *preview_set) && wd_set_same(real.other_fit.set, *preview_set);
    std::vector<Item> want;
    if (cancelled && g_wd_covers.backing_out())
        want = g_wd_covers.back(d, cur);
    else if (cancelled && same_preview) {
        want = real.other_fit.items;
        if (!hairwear::switch_fit(want, hairwear::enabled(d.who)))
            want.clear();
    } else if (cancelled && settled.who == d.who && wd_set_same(settled.set, w))
        want = settled.items;
    const auto* undoing_shirt = wd_shirt_target(d, cur);
    if (undoing_shirt)
        want = *undoing_shirt;
    else if (g_wd_shirt.step != WdShirtUndo::Idle)
        g_wd_shirt = {};
    const bool pending = wd_wrist_pending(d);
    const bool removing = pending && std::any_of(cur.begin(), cur.end(), wd_omit_wrist);
    const bool returning = pending && std::any_of(g_wd_wrist.restore.begin(), g_wd_wrist.restore.end(),
        [&](const Item& item) { return wd_need_restored_wrist(cur, item); });
    // Consume the click at the next normal read. A late success, new variant
    // or different selection invalidates the retry without restarting the timer.
    bool retry_wrist = false;
    if (!real.wrist_before.empty()) {
        const bool unchanged = !changed && removing && !rec && wd_wrist_retry_matches(d, cur);
        retry_wrist = unchanged && real.retry_wrist;
        if (!unchanged || real.retry_wrist)
            real.wrist_before.clear();
        real.retry_wrist = false;
    }
    if (pending) {
        // A cancelled try-on may restore a snapshot taken before removal.
        wd_apply_wrist(want);
        if (!su_tryon_on() && !g_wd_bake_saved && !removing && !returning) {
            // The next try-on can start before the settled list is sampled
            // again. Retire these IDs from its matching snapshot too.
            const bool same = settled.who == d.who && wd_set_same(settled.set, w);
            if (same)
                wd_apply_wrist(g_wd_copy_settled.items);
            // Another edit (e.g. jacket None) keeps the normal merge active.
            // Once the opening wrist is back, an outstanding restore row
            // would strip the game's next watch on every merge, even on reload.
            // Require the whole accepted outfit. A partial sample can
            // also show an empty wrist while the old watch is still on.
            const auto original = w.was.find(23);
            if (just_put && real.on && real.who == d.who && g_wd_request_actor == d.ptr &&
                original != w.was.end() && !w.has(23) && g_cc.open && wd_played_copy(d) &&
                d.who == g_game_open_who && !g_game_open_set.count(23) && !g_wear_cross &&
                !full_look_edited() && wd_exact_same(cur, g_wd_copy_last) &&
                wd_exact_same(wd_worn_in(cur, 23), original->second)) {
                g_wd_returned_wrist = {d.ptr, d.who, g_load_over_gen, original->second};
                g_wear.was.erase(23);
                if (same) g_wd_copy_settled.set.was.erase(23);
                cc_touch();
            }
            g_wd_wrist = {};  // a later choice of this same ID belongs to the game
        }
    }
    if (!want.empty() && wd_played_copy(d))
        hairwear::trim(d.who, want, gt_main_set(d.who));
    const bool restoring = !want.empty() && !wd_same(cur, want);
    if (!restoring)
        g_wd_cancel_gen = 0;
    if (!changed && !just_put && !restoring && !g_pe.on && !su_tryon_on() && !g_wd_bake_saved && !wd_previous_preview(d, cur)) {
        g_wd_copy_settled.who = d.who, g_wd_copy_settled.items = cur, g_wd_copy_settled.set = wd_cur(), g_wd_copy_settled.at = g_now;
        // Undoing a subsequent change must return the latest native watch.
        if (g_wd_returned_wrist.current() && wd_played_copy(d) && !w.has(23) && !w.was.count(23))
            g_wd_returned_wrist.items = wd_worn_in(cur, 23);
    }
    if (changed) {
        g_wd_pending_preview = {};
        g_wd_copy_tries = 0, g_wd_delivery.reset();
        g_wd_copy_left_due = true, g_wd_copy_kept.clear();
        // A new copy of the same character with the same set: the pieces the last copy did not show are not missed on
        // this one either (12-10: every opening of the editor dressed the copy once more for "Blonde Balayage").
        const uint32_t skip_who = g_pe.on ? g_pe.who ^ 0x80000000u : d.who;
        if (g_wd_copy_skip_who != skip_who)
            g_wd_copy_skip.clear();
        else if (g_wd_copy_skip_gen != g_wd_gen) {
            const size_t before = g_wd_copy_skip.skip.size();
            wd_skip_keep(g_wd_copy_skip, g_wd_copy_skip_set, wd_cur());
            static size_t said = 0;
            if (g_wd_copy_skip.skip.size() != said && !g_wd_copy_skip.skip.empty())
                logf("wardrobe: the set changed elsewhere - %zu of %zu pieces the copy of %s does not show stay left out", g_wd_copy_skip.skip.size(), before,
                     wd_who().c_str());
            said = g_wd_copy_skip.skip.size();
        }
        g_wd_copy_skip_gen = g_wd_gen, g_wd_copy_skip_who = skip_who;
        g_wd_copy_skip_set = wd_cur();
    }
    else if (wd_awaiting_read() && !restoring) {  // just put on: a piece of the set not on the copy now does not show on it
        g_wd_delivery.observe(g_wd_delivery.belongs_to(target) && wd_exact_same(cur, g_wd_delivery.expected()));
        // A mask can temporarily displace a cap and glasses. Do not blacklist
        // those pieces for the real outfit when only the preview omitted them.
        WearSet fit;
        const auto left = su_tryon_on() ? std::vector<uint32_t>{} : g_wd_copy_skip.note(g_wd_copy_last, cur, hairwear::visible(d.who, w, fit));
        if (!left.empty())
            logf("wardrobe: the copy of %s does not show %s - not put on again for it until the next change", wd_who().c_str(), wd_names(left).c_str());
        if (!g_pe.on && d.mir_ok && !d.mirror.empty()) {  // (note 7i) a piece of the played one's that did not go on the copy: said, still listed as worn
            std::vector<uint32_t> gone;
            for (const auto& m : d.mirror)
                if (contains(g_wd_copy_last, m.h) && !contains(cur, m.h))
                    gone.push_back(m.h);
            static std::vector<uint32_t> said;
            if (!gone.empty() && gone != said)
                logf("wardrobe: the copy of %s does not show %zu of the played one's own pieces (%s) - the game did not take them on the copy; still listed as worn",
                     wd_who().c_str(), gone.size(), wd_names(gone).c_str());
            said = gone;
        }
    }
    const bool player_hair = wd_played_copy(d) && hairwear::played(d.who);
    bool undoing_cap = false, returning_cover = false;
    if (restoring) {
        if (changed)
            logf("wardrobe: restoring %zu equipped pieces after cancelling preview", want.size());
    } else if (g_pe.on) {
        g_wd_seen = cur;
        const WdSkip sw = wd_swapped(g_wd_copy_skip, cur);
        want = wd_merge(g_pe.look ? g_pe.look_items : npc_own(), wd_without_swapped(w, sw), false, false);
        bool missing = false;  // the game dropped a piece of the set
        for (const auto& [k, v] : w.kinds)
            for (const auto& x : v)
                missing = missing || (!contains(cur, x.h) && !g_wd_copy_skip.has(x.h));
        if (wd_same(want, g_wd_copy_last) && !missing)
            return;
        if (w.empty() && g_wd_copy_last.empty())
            return;  // nothing picked, nothing put on
    } else {
        // Note 7i (12-11): the played Lucia's own copy wears all of her pieces (the stand-in put the played one's list on
        // it). Her look's base read off the copy left 7 of her 43 pieces out (her brow and hair colours among them): the
        // menu showed her without them. A piece of the played one's that the copy still wears stays in its base (not one
        // something else took off since: Back to the original puts the default outfit on, and that one stays).
        const bool own = !rec && d.who == PERSCHAR_LUCIA && d.mir_ok && !d.mirror.empty() && !g_subj.cross && g_subj.real_who == d.who;
        auto base = rec ? d.look_items : wd_main_base(d.who, cur);
        if (own)
            for (const auto& i : cur)
                if (!contains(base, i.h) && contains(d.mirror, i.h))
                    base.push_back(i);
        if (!rec && g_dv2_copy_base)
            g_dv2_copy_base(d, base);  // dress2 (dress_v2=1): the copy starts from the list the played one is given
        WearSet we = gt_main_set(d.who);  // a kind the game made a new choice in gives way
        if (history) g_wd_accessory_history.preserve(cur, we);
        const WdSkip sw = wd_swapped(g_wd_copy_skip, cur);
        want = wd_merge(base, wd_without_swapped(we, sw), player_hair);
        // A different jacket or colour also ends the temporary gap.
        // A later removal is a new choice, even with the same menu picks.
        if (g_wd_covers.current(d) && wd_satisfied(cur, we, player_hair)) {
            auto& c = g_wd_covers;
            std::erase_if(c.layers, [&](Item x) {
                const auto worn = wd_worn_in(cur, wd_kind_of(x.h));
                // Keep the exact comparison valid for a second hover
                // when the new jacket arrived ahead of the hoodie.
                if (!c.preview.empty())
                    for (const auto& item : worn)
                        if (!contains(c.preview, item.h)) c.preview.push_back(item);
                return !worn.empty();
            });
        }
        returning_cover = g_wd_covers.restore(d, want);
        const bool trimmed = wd_played_copy(d) && hairwear::trim(d.who, want, we);
        if (pending)
            wd_apply_wrist(want);
        if (wd_cap_pending(d)) {
            undoing_cap = wd_apply_cap_undo(want, cur);
            if (!undoing_cap) g_wd_cap_undo = {};
        }
        static std::vector<uint32_t> sw_said;
        if (!sw.skip.empty() && sw.skip != sw_said)
            logf("wardrobe: the game shows only one of two picked pieces on the copy of %s and swapped them at every put-on - %s (not on now) "
                 "no longer asked for until the clothing changes", wd_who().c_str(), wd_names(sw.skip).c_str());
        sw_said = sw.skip;
        g_wd_seen = rec ? want : base;  // (his look machine's and her look's lists come with the set laid over them already)
        // The next hover can start before the hidden jacket is back.
        if (returning_cover) g_wd_covers.restore(d, g_wd_seen);
        // a look of the other sex: what the change of the set left on the copy comes off (wd_cross_left)
        auto left = g_wd_copy_left_due ? wd_cross_left(rec || wd_cross_look(d.who), cur, want, w, g_wd_copy_kept) : std::vector<uint32_t>{};
        if (!left.empty() && just_put) {  // still on after a put-on without them: the game keeps them on this copy
            g_wd_copy_kept.insert(g_wd_copy_kept.end(), left.begin(), left.end());
            logf("wardrobe: the copy of %s keeps %s on though neither the look nor the set has it - left to the game until the next change", wd_who().c_str(),
                 wd_names(left).c_str());
            left.clear();
        }
        if (left.empty()) {
            g_wd_copy_left_due = false;
            // A late preview can appear on the first read after Undo.
            // Give the return one retry before treating missing parts as hidden.
            const bool late = history && just_put && g_wd_accessory_history.needs_retry(cur);
            if (!late && (!rec || d.look_put) && !removing && !returning && !undoing_cap && !trimmed && !returning_cover &&
                wd_satisfied_but(cur, we, g_wd_copy_skip, player_hair))
                return;  // (his record goes on once whatever the set: a fresh copy wears what the game gave it)
        } else if (g_wd_copy_tries == 0 && !(rec && !d.look_put))  // (not what a fresh copy of his wears before his record goes on)
            logf("wardrobe: %s left on the copy of %s by the change of the set - taken off with this put-on", wd_names(left).c_str(), wd_who().c_str());
    }
    if (++g_wd_copy_tries > 3 && !(retry_wrist && wd_exact_same(want, g_wd_copy_last))) {
        if (wd_played_copy(d) && wd_check_fitting(cur,true)) return;
        if (g_wd_copy_tries == 4)
            logf("wardrobe: the copy of %s does not take all of the set after three tries - left as it is until the next change", wd_who().c_str());
        return;
    }
    // Snapshot before ask: a refusal leaves the previous request in place.
    const int hat = wd_hat_pick(w);
    const auto& covers = g_wd_covers;
    const int pick = covers.trial_gen == g_wd_gen && covers.following_pick(d) ? covers.trial_kind : hat;
    if (changed && saved && su_tryon_on() && !g_wd_bake_saved && !real.asked && real.who == d.who &&
        g_wd_request_actor == d.ptr && pick && w.has(pick) && real.set.has(pick) && real.set.kinds.at(pick) != w.kinds.at(pick) &&
        wd_exact_same(cur, g_wd_copy_last))
        g_wd_pending_preview = {d.ptr, d.who, g_wd_gen, w, cur};
    if (same_preview && saved)
        real.preview_gen = g_wd_gen;  // even a refused second try-on leaves the first on the copy
    std::string why;
    if (g_wd_copy.ask(want, &why)) {
        g_wd_ticket = g_wd_delivery.begin(target, g_wd_gen,want);
        // A first try-on or thumbnail can beat the second outfit sample.
        // The copy still wears its starting outfit until the request is polled.
        // If the saved outfit needed its own request, the game has applied it:
        // keep what the copy shows of it, or the accepted list if not read yet.
        // A list settled under the set from before the latest change cannot restore or close.
        WdReal request{!g_pe.on && !rec && d.who == g_cc_who && !su_tryon_on() && !g_wd_bake_saved, false, d.who, wd_cur()};
        if (undoing_cap || undoing_shirt || history) request.undo_before = cur;
        // Even the normal merge can remove the trial via a saved wrist.
        if (returning_cover || covers.backing_out() || covers.following_pick(d) ||
            (covers.returning_trial() && covers.current(d)))
            request.cover_before = cur;
        // Undo needs the other kind's variant, even through a wrist try-on.
        const int other = hat == 17 ? 18 : 17;
        if (hat && wd_played_copy(d) && !w.has(other) && wd_worn_in(want, other).empty()) {
            const auto displaced = wd_worn_in(cur, other);
            const auto& u = g_wd_cap_undo;
            if (displaced.size() == 1 && !(real.set.has(other) && !real.asked))
                request.displaced_hat = displaced.front();
            else if (displaced.empty() && u.kind == hat && u.displaced.h && std::find(cur.begin(), cur.end(), u.picked) != cur.end())
                request.displaced_hat = u.displaced;
        }
        if (request.asked && removing && w.has(23) && w.kinds.at(23).empty() && g_wd_copy_tries == 3) {
            auto without = cur;
            std::erase_if(without, wd_omit_wrist);
            if (wd_exact_same(without, want))
                request.wrist_before = cur;
        } else if (retry_wrist) {
            request.wrist_before = cur;
            request.retry_wrist = true;
        }
        // A single request can take off the watch and uncover a shirt.
        // Remember only layers this hover hides, never an explicit None.
        if (removing && saved && su_tryon_on() && wd_played_copy(d) && !g_wear_cross)
            for (const auto& item : cur) {
                const int k = wd_kind_of(item.h);
                if (wd_cloth(k) && w.has(k) && w.kinds.at(k).empty() && !saved->has(k) && !contains(want, item.h))
                    request.wrist_covers.push_back(item);
            }
        const bool own_request = saved && real.on && g_wd_request_actor == d.ptr && real.who == d.who && wd_set_same(real.set, *saved);
        if (same_preview) {
            request.preview_gen = real.preview_gen;
            request.other_fit = std::move(real.other_fit);
        } else if (saved && (settled.items.empty() || settled.who != d.who || !wd_set_same(settled.set, *saved))) {
            // Check the mesh worn before the preview, even for an unmodified shop thumbnail.
            // Keep the original cut in the saved set so cancellation still matches it.
            WearSet fit;
            const WearSet& visible = hairwear::visible(d.who, *saved, fit);
            if (own_request)
                g_wd_copy_settled = {d.who, wd_satisfied_but(cur, visible, g_wd_copy_skip, player_hair) ? cur : g_wd_copy_last, *saved, g_now};
            else if (g_wd_copy_last.empty() && wd_satisfied(cur, visible, player_hair))
                g_wd_copy_settled = {d.who, cur, *saved, g_now};
            // A change the copy already showed asked for nothing, and the next read is up to 1 s away. If the
            // copy still wears exactly the list it settled in, and that list shows the new set, it holds under it.
            else if (settled.who == d.who && !settled.items.empty() && wd_same(cur, settled.items) &&
                     wd_satisfied_but(cur, visible, g_wd_copy_skip, player_hair))
                g_wd_copy_settled = {d.who, cur, *saved, g_now};
            else if (pending && ((w.has(23) && !saved->has(23) && saved->was.count(23)) || !request.wrist_covers.empty())) {
                // Cancellation needs the outfit without the watch but
                // before the preview displaces a bracelet or hides a layer.
                auto before = cur;
                std::erase_if(before, wd_omit_wrist);
                if (!request.wrist_covers.empty())
                    std::erase_if(before, [&](const Item& item) {
                        const int k = wd_kind_of(item.h);
                        return wd_cloth(k) && visible.has(k) && visible.kinds.at(k).empty();
                    });
                if (wd_satisfied(before, visible, player_hair))
                    g_wd_copy_settled = {d.who, std::move(before), *saved, g_now};
            }
            else if (settled.items.empty() && hairwear::available(d.who, *saved) &&
                     (g_wd_copy_last.empty() || (real.asked && g_wd_request_actor == d.ptr &&
                                                 real.who == d.who && wd_set_same(real.set, *saved)))) {
                // Check that only the cut differs. Never promote the refused
                // request or a previous preview to the settled outfit.
                auto adjusted = cur;
                if (hairwear::switch_fit(adjusted, hairwear::enabled(d.who)) && wd_satisfied(adjusted, visible, player_hair)) {
                    request.preview_gen = g_wd_gen;
                    request.other_fit = {d.who, cur, *saved, g_now};
                }
            }
        }
        // The 0.6 s check can skip the requested cut while the copy still
        // shows its other fit. During the dwell the cut can catch up and
        // the game can reorder pieces. Keep every other settled item as is.
        if (own_request && !g_wd_copy_skip.skip.empty() && hairwear::available(d.who, *saved)) {
            const bool fitted = hairwear::enabled(d.who);
            const Item cut{fitted ? hairwear::choppy : hairwear::undercut, WD_BASE};
            if (g_wd_copy_skip.has(cut.h) && std::find(g_wd_copy_last.begin(), g_wd_copy_last.end(), cut) != g_wd_copy_last.end()) {
                auto adjusted = settled.items;
                if (hairwear::switch_fit(adjusted, fitted) && (wd_exact_same(cur, settled.items) || wd_exact_same(cur, adjusted)))
                    g_wd_copy_settled.items = std::move(adjusted);
            }
        }
        if (saved && su_tryon_on() && !g_wd_bake_saved && g_wd_covers.trial_gen != g_wd_gen) {
            g_wd_covers = {d.ptr, d.who, g_load_over_gen, g_wd_gen, g_wear_cross};
            const auto& original = settled.who == d.who && wd_set_same(settled.set, *saved) ? settled.items : cur;
            for (const auto& x : original) {
                const int k = wd_kind_of(x.h);
                if (wd_garment(k) && !saved->has(k) && w.has(k) && w.kinds.at(k).empty())
                    g_wd_covers.layers.push_back(x);
            }
        }
        // A wrist click can cancel this preview before the next tick.
        // A second shirt can start from the first shirt instead of the jacket.
        if (!pending && saved && su_tryon_on() && wd_played_copy(d) && !g_wear_cross &&
            settled.who == d.who && wd_set_same(settled.set, *saved)) {
            for (const auto& [k, picks] : w.kinds) {
                if (!picks.empty() || !wd_cloth(k) || (saved->has(k) && saved->kinds.at(k).empty()) ||
                    wd_worn_in(settled.items, k).empty())
                    continue;
                if (wd_exact_same(cur, settled.items))
                    request.uncover_gen = g_wd_gen;
                else if (real.uncover_gen == g_wd_gen && g_wd_request_actor == d.ptr && real.who == d.who &&
                         wd_showing_uncovered(cur)) {
                    request.uncover_gen = g_wd_gen;
                    request.prior_preview = cur;
                }
                break;
            }
        }
        request.shirt = wd_shirt_change(d, cur, want);
        g_wd_copy_real = std::move(request);
        if (w.has(19))
            for (const auto& x : w.kinds.at(19))
                if (g_wd_mask_ids.count(x.h))
                    logf("mask preview: %08x included in preview request=%d", x.h, contains(want, x.h) ? 1 : 0);
        g_wd_request_actor = d.ptr;
        g_wd_request_first_look = rec && !d.look_put;
        g_wd_copy_last = want;
        if (rec && !d.look_put)
            d.look_put = true, logf("wardrobe: the copy of %s is the body of %s look's own person - their record (%zu pieces) goes on it with the set", wd_who().c_str(),
                                    d.who == PERSCHAR_JASON ? "his" : "her", d.look_items.size());
        if (changed)
            logf("wardrobe: %zu pieces asked for on the copy of %s", want.size(), wd_who().c_str());
    } else {
        g_wd_copy_next = g_now + 2.0;
        logf("wardrobe: the copy's pieces were refused (%s)", why.c_str());
        if (g_wd_copy_tries >= 3)  // the last try: said in the panel too (a try-on read "Trying on" over a body that had not changed)
            g_cc_note = "The game did not take these pieces just now: nothing was put on " + wd_who() + ".";
    }
}

// Note 7i (12-11, the owner's close at 00:49:45 local): the editor closed 0.45 s after a try-on was given back - the copy
// still wore the helmet only tried on, its put-back on the way, and the one write put that helmet on the played Lucia. The
// list at the close is the one the copy settled in: read now when nothing is on its way to it; else the list it last
// settled in under this same set; else the copy's pieces with the set laid over them, as its keeper would put them.
bool wd_same_kinds(const std::map<int, std::vector<Item>>& a, const std::map<int, std::vector<Item>>& b)
{
    if (a.size() != b.size())
        return false;
    for (const auto& [k, v] : a) {
        const auto it = b.find(k);
        if (it == b.end() || !wd_same(v, it->second))
            return false;
    }
    return true;
}
bool wd_set_same(const WearSet& a, const WearSet& b) { return a.tattoo_off == b.tattoo_off && wd_same_kinds(a.kinds, b.kinds) && wd_same_kinds(a.was, b.was); }
// A changed appearance sends the whole copy to the player. During an
// accessory retry the copy can briefly list zero or two jackets. Preserve
// only the player's own jacket and bind the write to that exact live read.
bool wd_close_jacket(uint32_t who, std::vector<Item>& items, std::vector<Item>& before)
{
    if (!wd_copy_asking() || g_wd_copy.expired() || !g_wd_copy_real.asked || g_wd_copy_real.who != who ||
        !g_subj.ptr || g_wd_request_actor != g_subj.ptr || g_wd_copy_gen != g_wd_gen || g_cc.cmp ||
        su_tryon_on() || g_wd_bake_saved || g_wear.has(4) || !gt_active(who) ||
        wd_worn_in(items, 4).size() == 1)
        return true;
    const auto queued = wd_worn_in(g_wd_copy_last, 4);
    if (queued.size() != 1 || queued != wd_worn_in(g_wd_seen, 4)) return true;
    const auto& effective = gt_main_set(who);
    for (int k : {21, 35, 40}) {
        const auto pick = effective.kinds.find(k);
        if (pick == effective.kinds.end() || pick->second.size() != 1 ||
            contains(g_wd_seen, pick->second.front().h) || !contains(items, pick->second.front().h))
            continue;
        auto out = items;
        std::erase_if(out, [](Item x) { return wd_in_kind(4, x.h); });
        auto expected = g_wd_copy_last;
        std::erase(expected, queued.front());
        if (!wd_exact_same(out, expected)) return true;

        const auto me = real_player_ped();
        if (!me.valid() || !exists(me)) return false;
        auto live = capture(me);
        if (live.size() < 8 || live.size() >= 255 || !story_ok(who, live)) return false;
        const auto jacket = wd_worn_in(live, 4);
        // Never infer a colour from the queue, or restore a removed layer.
        if (jacket.size() > 1 || (!jacket.empty() && jacket.front().h != queued.front().h)) return false;
        if (!jacket.empty()) out.push_back(jacket.front());
        items = std::move(out);
        before = std::move(live);
        break;
    }
    return true;
}
std::vector<Item> wd_close_outfit(const CcDoll& d, const std::vector<Item>& cur)
{
    const bool history = g_wd_accessory_history.current(d);
    const char* why = su_tryon_on()        ? "a piece only tried on"
                      : g_wd_bake_saved     ? "a piece only put on for its picture"
                      : g_wd_copy.st == 1   ? "a put-on on its way"
                      : g_wd_copy_gen != g_wd_gen ? "the set changed a moment ago"
                      : g_wd_cancel_gen && g_wd_cancel_gen == g_wd_gen ? "a cancelled preview awaiting restore"
                      : g_wd_covers.next && g_wd_covers.current(d) ? "a new pick awaiting its layers"
                      : history && g_wd_accessory_history.still_worn(cur) ? "an accessory Undo awaiting readback"
                      : wd_previous_preview(d, cur) ? "a kept piece awaiting retry"
                                            : nullptr;
    const WearSet& set_now = g_wd_bake_saved ? *g_wd_bake_saved : wd_cur();  // (a bake: the set from before it)
    if (!why)
        return cur;
    auto diff = [&](const std::vector<Item>& to) {
        std::string o;
        char b[16];
        for (const auto& i : to)
            if (!contains(cur, i.h))
                snprintf(b, sizeof b, " +%08x", i.h), o += b;
        for (const auto& i : cur)
            if (!contains(to, i.h))
                snprintf(b, sizeof b, " -%08x", i.h), o += b;
        return o.empty() ? std::string(" the same") : o;
    };
    if (g_wd_pending_preview.read_until && wd_previous_preview(d, cur)) {
        // Replace just the old accessory on the complete current read.
        // Never fill gaps or replay a different outfit from the request.
        const int k = g_wd_pending_preview.retry_kind;
        const auto old = wd_worn_in(cur, k);
        const auto& pick = g_wear.kinds.at(k);
        if (old.size() == 1 && pick.size() == 1) {
            auto out = cur;
            *std::find(out.begin(), out.end(), old.front()) = pick.front();
            if (wd_exact_same(out, g_wd_copy_last)) return out;
        }
        return cur;
    }
    if (g_wd_covers.backing_out()) return g_wd_covers.back(d, cur);
    const WdSettled& s = g_wd_copy_settled;
    // Keep can still be returning a jacket over a newer game outfit.
    if (!wd_cap_pending(d) && !history && !g_wd_covers.current(d) && s.who == d.who && !s.items.empty() && wd_set_same(s.set, set_now)) {
        logf("wardrobe: the editor closed while the copy's pieces were changing (%s) - the list it settled in %.1f s ago under the same set "
             "goes on her (%zu pieces; against what it wore this moment:%s)", why, g_now - s.at, s.items.size(), diff(s.items).c_str());
        return s.items;
    }
    const WdSkip sw = wd_swapped(g_wd_copy_skip, cur);
    const auto& set = g_wd_bake_saved ? *g_wd_bake_saved : gt_main_set(d.who);
    auto picks = wd_without_swapped(set, sw);
    if (history) g_wd_accessory_history.preserve(cur, picks);
    auto out = wd_merge(cur, picks, wd_played_copy(d) && hairwear::played(d.who));
    logf("wardrobe: the editor closed while the copy's pieces were changing (%s), no settled list under this set - the copy's pieces with the "
         "set laid over them go on her (%zu pieces:%s)", why, out.size(), diff(out).c_str());
    return out;
}

// Closing before the removal finishes can return an older snapshot.
std::vector<Item> wd_close_list(const CcDoll& d)
{
    const auto cur = capture(d.h);
    const auto* shirt = wd_shirt_target(d, cur);
    auto out = shirt ? *shirt : wd_close_outfit(d, cur);
    g_wd_covers.restore(d, out);
    if (wd_wrist_pending(d))
        wd_apply_wrist(out);
    if (wd_cap_pending(d))
        wd_apply_cap_undo(out, cur);
    if (wd_played_copy(d) && !su_tryon_on())
        hairwear::trim(d.who, out, gt_main_set(d.who));
    return out;
}

// ---- Note 7i (12-11): the menu is what the played one gets. At the close of the editor on the played Lucia's own copy
// the list of pieces the copy wears (read off it at the close, creator.inc) is put on her as it is, in one write - not
// the set laid over her own base again (that base kept pieces the copy no longer wore: 12-11 00:26, a jacket and
// runners only on her, and the jersey of the set did not show under them). While the list is fresh the dress gate
// answers the game's re-dress that follows our own put-on with this list, never with an older outfit of ours, and the
// keeper puts nothing else on her. The match line 3 s after the close compares; not equal: the list goes on once more.
struct WdExact {
    std::vector<Item> before;
    uint32_t who = 0;
    std::vector<Item> items;
    double at = 0;
    uint32_t gen = 0;    // the set at the close: a change after it ends the list
    uintptr_t actor = 0;
    uint32_t load = 0;
    int puts = 0;        // our writes of it
    bool again = false;  // the match line was not equal: once more
    modmee::wardrobe::LayerRepair repair;
    double verify_at = 0;
    bool current(uint32_t player) const {
        return who && who == player && gen == g_wd_gen && load == g_load_over_gen &&
               actor && actor == real_player_ptr() && !g_cc.open;
    }
};
WdExact g_wd_exact;
void orig_match_close(const WdExact& e);  // orig.inc: comparison only, never requests a write
bool wd_exact_same(const std::vector<Item>& a, const std::vector<Item>& b)
{
    // Preserve duplicate counts and variants. The game may reorder items.
    return std::is_permutation(a.begin(), a.end(), b.begin(), b.end());
}
bool wd_exact_live(uint32_t who)
{
    WdExact& e = g_wd_exact;
    if (!e.who)
        return false;
    if (!e.current(who) || g_now - e.at > 30.0) {
        logf("wardrobe: closing request expired or superseded");
        e = WdExact{};
        return false;
    }
    return true;
}
void wd_exact_note(uint32_t who, std::vector<Item> items)
{
    g_wd_exact = WdExact{};
    const char* name = who == PERSCHAR_JASON ? "Jason" : "Lucia";
    if (orig_due_for(who) || g_story_manual == who || g_own_back_real || !story_ok(who, items)) {
        logf("wardrobe: skipped %s's closing copy - reset or repair pending, or incomplete or stale body", name);
        return;
    }
    if (items.size() < 8) {
        logf("wardrobe: the copy of %s read only %zu pieces at the close - its list is not put on her (the set goes on as before)", name, items.size());
        return;
    }
    if (who == PERSCHAR_LUCIA && g_cfg.enabled && g_stage == Stage::Ready && g_src_head && !contains(items, g_src_head) && !wd_face_place(g_src_head)) {
        logf("wardrobe: the copy of %s was read without the look's head at the close - its list is not put on her (the set goes on as before)", name);
        return;
    }
    if (!wd_prepare_close(who, items, g_wd_exact.before)) {
        g_wd_exact = {};
        return;
    }
    g_wd_exact.who = who, g_wd_exact.items = std::move(items), g_wd_exact.at = g_now, g_wd_exact.gen = g_wd_gen;
    g_wd_exact.actor = real_player_ptr();
    g_wd_exact.load = g_load_over_gen;
    orig_match_close(g_wd_exact);
    g_wd_keep_kick = g_now;  // the keeper at once
    logf("wardrobe: the editor closed - the %zu pieces the copy of %s wears go on the played one as they are, in one write", g_wd_exact.items.size(), name);
}
// orig.inc's match line at the close was not equal: the list once more (once)
bool wd_exact_again(uint32_t who)
{
    if (!wd_exact_live(who) || g_wd_exact.puts != 1 || g_wd_exact.again)
        return false;
    g_wd_exact.again = true;
    g_wd_exact.at = g_now;  // (its 30 s from here)
    g_wd_keep_kick = g_now;
    return true;
}
// ---- The played Lucia or Jason: their set stays on, in every look and through the story. The game's own changes in a
// shop or at a barber's (a piece of a picked kind that is new, neither the set's nor what was worn before) go into the set.
WdPut g_wd_keep;
bool bs_body_ours_now();  // bodyswap.inc: the played one is on the other body, and this tick runs in the script that made it
// The wardrobe is at work on the body his look machine looks at (the editor's copy, or the played one): a put-on is
// asked for, or the set changed a moment ago and the put-on for it comes next. Until that is through, a piece of
// clothing his look does not have is the wardrobe's to take off (wd_cross_left) - no reason to put the whole look on
// again (12-10, a try-on that ended: the look went on again 7 ms after the wardrobe had asked for the right pieces).
bool wd_at_work()
{
    static uint32_t gen = 0;
    static double at = -1e9;
    if (gen != g_wd_gen)
        gen = g_wd_gen, at = g_now;
    return (g_subj.on ? g_wd_copy.st == 1 : g_wd_keep.st == 1) || g_now - at < 2.5;
}
double g_wd_keep_done_at = -1e9;  // SMOOTH (close hold): when the keeper last looked at the played one and found nothing to put on
// A hair tint, beard or nail can be accepted by the game and omitted by
// its equipped-item reader. Such omissions do not invalidate confirmed clothes.
struct WdReadback {
    uint32_t who=0, gen=0, load=0;
    uintptr_t actor=0;
    std::vector<Item> worn;
    WdSkip missing;
    bool hidden(int kind, uint32_t h, const std::vector<Item>& now) const {
        return kind >= 0 && static_cast<size_t>(kind) < std::size(wd::CATS) &&
               wd::CATS[kind].group == 1 && missing.has(h) && who == g_who_played &&
               actor && actor == real_player_ptr() && gen == g_wd_gen && load == g_load_over_gen &&
               worn == now;
    }
};
WdReadback g_wd_readback;
namespace garment { void tick(bool preserve); bool pending(); }
void wd_keep_tick()
{
    // Reopening releases the request, but a visit without edits can still
    // resume the saved set. Keep only the player read it was based on.
    static std::vector<Item> resume_before;
    // The keeper may not have seen this close yet. Bind its player read
    // to the interrupted visit, independently of the last keeper tick.
    struct Visit {
        uintptr_t actor;
        uint32_t who, load, gen;
        uint64_t look;
        double kick;
    };
    static Visit resume{};
    // #112 (thedarkthrust): right after the closing write the game asks once more with the list it was just given. That
    // hands the clothes to the game, and the check of the close (a layer or a tattoo it left out) was dropped with it:
    // in the players' logs it ran after 7 of 71 closes. It may finish while the game's latest outfit is our own list.
    // Any other outfit of the game's ends it at once, as before.
    const bool close_check=!g_cc.open && !g_subj.on && !g_game_cut && g_wd_exact.verify_at &&
        g_now<g_wd_exact.verify_at+2.0 && g_wd_exact.current(g_who_played) &&
        !g_wd_yield.holds(real_player_ptr(),g_who_played,g_load_over_gen) &&
        gt_only_ours(g_who_played,g_wd_exact.items,g_wd_exact.at);
    // A new complete game outfit cancels a delayed editor request as well.
    const bool preserve=!g_cc.open && !g_subj.on && !game_style_due(g_who_played) && !close_check &&
        (game_layers(g_who_played) || g_wd_yield.holds(real_player_ptr(),g_who_played,g_load_over_gen));
    // Defer even an already queued fit while the game owns the bed or shower outfit.
    garment::tick(preserve && !g_wd_kind_slots.empty() && !shower_active(g_who_played));
    if (!g_cc.open && !g_subj.on && (preserve || g_wd_kind_slots.empty())) {
        if (g_wd_keep.st == 1 && !garment::pending()) g_wd_keep.drop();
        g_wd_keep_done_at = g_now;  // the close hold has no saved set to wait for
        g_wd_exact = WdExact{};
        resume_before.clear();
        return;
    }
    if (shower_active(g_who_played)) return;
    // bodyswap.inc: the played one is on the body of their look's person. The set for that body (picked with the look
    // on: nails, hair, clothes) goes onto it too (12-10: nails picked for Jason as a woman showed in the editor only) -
    // from the body's own script, the only one that may dress it.
    if (g_bs_on && !bs_body_ours_now())
        return;
    static double next = 0;
    static int fails = 0;  // put on (or asked) without the set showing afterwards
    static std::map<uint32_t, double> fresh_since;  // a new piece of a picked kind: since when it is worn
    static vise::NativeHandle fresh_on{};
    static uint32_t adopted_gen = 0;                // last change made by this keeper
    static WdSkip skip;                             // pieces of the set this body does not show
    static std::vector<Item> asked;                 // the last put-on
    static bool check = false;                      // it went through: what is missing next does not show
    static uint32_t gen_seen = 0, who_seen = 0, load_seen = 0;
    static uint64_t look_seen = 0;
    static double kick_seen = 0;
    static const char* held_said = nullptr;
    static vise::NativeHandle asked_on{};           // the body the last put-on was asked for
    static bool asked_exact = false, asked_mixed = false, asked_initial = false;
    static bool left_due = false;                   // the set changed: clothing it left on him comes off with the next put-on (wd_cross_left)
    static std::vector<uint32_t> kept;              // such pieces that stayed on through a put-on: the game's own on this body
    // nopoll N5 (12-11): what the body wore at the first look after each put-on that went through (the game's answer to
    // it). The set is put on again only when the body wears something else than an answer (the game dressed it anew)
    // or the set, the look, the character or a load changed - never again for the same answer, and no try a minute
    // (12-11: "wears the set again" every 1-3 s on a body whose answer never changed).
    static std::vector<std::vector<Item>> answers;
    static bool answer_said = false;
    static std::vector<Item> tried_on;  // what the body wore when the set was last asked for (review 12-11 #5)
    const bool guarded = g_wd_keep.st == 1 && asked_exact && !g_wd_exact.before.empty();
    auto cancel_close = [] {
        g_wd_keep.drop();
        g_wd_exact = {};
        resume_before.clear();
        finish_outfit(g_who_played);
    };
    const uint64_t look = g_who_played == PERSCHAR_JASON && g_ol.st != OlState::Off && g_ol.who == g_who_played ? g_ol.model
                          : g_who_played == PERSCHAR_LUCIA && g_cfg.enabled                                     ? g_cfg.src_model + 1
                                                                                                                : 0;
    // Do not carry a pending close into another editor visit.
    if (g_cc.open) {
        // A missing player read or a look still loading can delay even
        // the first request. A completed write needs no such protection.
        if (guarded || (!g_wd_exact.puts && !g_wd_exact.before.empty())) {
            resume_before = std::move(g_wd_exact.before);
            resume = {g_wd_exact.actor, g_wd_exact.who, g_wd_exact.load, g_wd_exact.gen, look, g_wd_keep_kick};
            g_wd_exact = {};
        }
        if (!resume_before.empty() && g_wd_keep.st == 1) g_wd_keep.drop();
        return;
    }
    {  // the set, the played one or the look changed, or the editor closed with a changed set: afresh and at once
        // (12-09: after three tries that did not show in full the keeper waited a minute - also for a new set)
        // (the look put on again is the same look: what does not show stays known)
        const bool new_context = who_seen != g_who_played || look_seen != look || kick_seen != g_wd_keep_kick;
        static uint32_t whose_seen = 0;
        const bool changed = gen_seen != g_wd_gen || new_context || whose_seen != g_wd_whose_gen;
        whose_seen = g_wd_whose_gen;
        if (!resume_before.empty()) {
            // Cancelling a try-on advances the generation but restores the
            // opening picks. It does not authorize replacing a newer outfit.
            const bool edited = resume.gen != g_wd_gen &&
                (g_game_open_who != g_who_played || g_game_open_set != g_wear.kinds ||
                 g_game_open_tattoo_off != g_wear.tattoo_off);
            if (edited || resume.who != g_who_played || resume.load != g_load_over_gen ||
                resume.look != look || resume.kick != g_wd_keep_kick ||
                resume.actor != real_player_ptr() || g_wd_exact.who) {
                if (g_wd_keep.st == 1) g_wd_keep.drop();
                resume_before.clear();
            }
        }
        // Check the request deadline before the longer close receipt can
        // expire and let the keeper build the same outfit a second time.
        if (g_wd_keep.st == 1 && g_wd_keep.expired() &&
            (!resume_before.empty() || (guarded && !changed && g_wd_exact.current(g_who_played)))) {
            cancel_close();
            return;
        }
        if (g_wd_keep.st == 1 && (changed || load_seen != g_load_over_gen ||
            (asked_exact && !wd_exact_live(g_who_played)))) {
            // A request may have become ready during F5. Polling it after a
            // new selection would acknowledge the OLD outfit as the new one.
            g_wd_keep.drop();
            next = 0;
            logf("wardrobe: dropped an older outfit before applying the new selection");
        }
        if (changed) {
            // A different lead, look or editor selection needs its own four seconds.
            // Keep other timers running when we accept one piece from the same visit.
            if (new_context || g_wd_gen != adopted_gen)
                fresh_since.clear();
            if (kick_seen != g_wd_keep_kick)
                next = 0, held_said = nullptr;
            gen_seen = g_wd_gen, who_seen = g_who_played, look_seen = look, kick_seen = g_wd_keep_kick;
            g_wd_readback = {};
            fails = 0, check = false, skip.clear();
            left_due = true, kept.clear();
            answers.clear(), answer_said = false, tried_on.clear();
        }
        if (load_seen != g_load_over_gen)  // a loading or black screen is over (sleep, a cut, a save): looked at afresh
            load_seen = g_load_over_gen, fails = 0, check = false, skip.clear(), fresh_since.clear(), kept.clear(),  // (a piece from before it is no choice)
                answers.clear(), answer_said = false, tried_on.clear();
    }
    if (g_wd_keep.st != 1) asked_exact = false;
    const bool rush = g_wd_keep_kick > 0 && g_now - g_wd_keep_kick < 20.0;  // the editor just closed with a changed set
    if (g_now < next)
        return;
    next = g_now + (rush ? 0.25 : 1.0);
    auto held = [&](const char* why) {  // why the new set is not on him yet: written once per reason
        if (rush && held_said != why)
            held_said = why, logf("wardrobe: %s's new set waits - %s", wd_who().c_str(), why);
    };
    if (!g_who_played || g_cc_who != g_who_played || g_subj.on) {
        if (!g_subj.on)
            g_wd_keep_done_at = g_now;
        held("the set is not the played character's");
        return;
    }
    // The body that is dressed must be the character the set is for (who_fresh, plugin.cpp). 12-09 23:23, the log: the
    // editor closed on Jason's copy with Lucia played, and in that pass she was still taken for him - his look with his
    // set laid over it, his body hair with them, was asked for and put on her a second later.
    // A failed read can hide a cancelled preview. Time the next valid choice from scratch.
    if (!who_fresh()) {
        fresh_since.clear();
        static double said = -1e9;
        if (g_now - said > 10.0)
            said = g_now, logf("wardrobe: the game plays another character than the set is for - nothing is put on until that is read (%s)",
                               g_wd_keep.st == 1 ? "a put-on asked for the one before is dropped" : "nothing was asked");
        if (g_wd_keep.st == 1)
            g_wd_keep.drop();  // asked for the one played before: never put on this one
        return;
    }
    if (g_who_played == PERSCHAR_JASON && g_ol.who != g_who_played)
        return;  // his look is not read yet: which body he shows (and so which set is his now) is not known
    if (g_wear.empty() && !g_wd_exact.who) {
        g_wd_keep_done_at = g_now;
        held("the set is not the played character's");
        return;
    }
    const auto me = player_ped();
    if (!me.valid()) {
        fresh_since.clear();
        return;
    }
    // The same lead can get a new body without a load. Start timing its pieces from its own first read.
    if (me.lo != fresh_on.lo || me.hi != fresh_on.hi) {
        fresh_since.clear();
        fresh_on = me;
    }
    if (g_wd_keep.st == 1) {
        if (g_ol_put_at >= g_wd_keep.at) {  // his look machine dressed him after this was asked: it was built from the body before
            g_wd_keep.drop();
            next = g_now + 0.5;
            logf("wardrobe: %s's set was asked for before his look machine dressed him - dropped, built again from the body after it", wd_who().c_str());
            return;
        }
        if (me.lo != asked_on.lo || me.hi != asked_on.hi) {  // another body is played by now: what was asked is not its
            g_wd_keep.drop();
            logf("wardrobe: the set was asked for another body than the one played now - dropped, not put on");
            return;
        }
        if (guarded || !resume_before.empty()) {
            // A failed capture cannot confirm or supersede this request.
            const auto live = capture(me);
            if (live.empty()) return;
            if (!wd_exact_same(live, guarded ? g_wd_exact.before : resume_before)) {
                cancel_close();
                return;
            }
        }
        // A later native change wins even when the first preset request
        // is still loading. Never carry it into a cut or over another set.
        if (!asked_exact && asked_initial && (g_game_cut || !wd_exact_same(tried_on, capture(me)))) {
            g_wd_keep.drop();
            if (fails > 0) --fails;
            return;
        }
        // The barber may have finished the change while the correction
        // was loading. Never replay a mixed sample over a newer outfit.
        if (!asked_exact && asked_mixed &&
            (!wd_exact_same(tried_on, capture(me)) || (gt_active(g_who_played) && !gt_main_set(g_who_played).has(31)))) {
            g_wd_keep.drop();
            if (fails > 0) --fails;
            return;
        }
        const int r = g_wd_keep.poll(me, &asked);
        if (r>0 && asked_exact && g_wd_exact.current(g_who_played)) {
            g_wd_exact.verify_at=g_now+0.45;
            g_wd_exact.repair={};
        }
        if (r > 0) resume_before.clear();
        if (r > 0 && !wd_exact_live(g_who_played)) finish_outfit(g_who_played);
        if (r < 0 && wd_exact_live(g_who_played)) {
            const bool partial = !g_wd_exact.before.empty();
            g_wd_exact = {};
            if (partial) finish_outfit(g_who_played);
        }
        if (r != 0) {
            check = r > 0;
            logf("wardrobe: %s wears the set again=%d%s", wd_who().c_str(), r > 0, rush ? " (the set from the editor)" : "");
        }
        return;
    }
    {
        vise::NativeCall nc{};
        if (call(0x5729033625EDA6F2ULL, nc) && nc.return_bool()) {  // _IS_CUTSCENE_PLAYING: the game dresses for its cut
            held("a cutscene plays");
            return;
        }
    }
    if (ol_busy() || (g_cfg.enabled && (g_who_played == PERSCHAR_LUCIA) && g_stage != Stage::Ready)) {
        held("the look is going on (the set goes with it)");
        return;
    }
    // (12-11 01:35, the "monster" Jason) His own look going back on him at the editor's close: the set goes on after it,
    // built from the body it left - never from the body before it (that one still wore the person's head and body).
    if (g_who_played == PERSCHAR_JASON && (g_ol_back_real || g_ol_backing_real)) {
        held("his own look is going back on him (the set goes on after it)");
        return;
    }
    if (g_now - g_ol_put_at < 0.5) {
        held("his look machine has just dressed him (the set is built from the body after it)");
        return;
    }
    // No "the game has the player" gate (12-09): the native thought to say so (0xBF3072E0CFFAE89E) says 0 all the time
    // in this game, so the keeper never put a set on - a new set reached him only when something else re-dressed him
    // (~30 s). In a shop or at a barber's the game's new piece of a picked kind is left alone for its 4 s (below) and
    // then kept; kinds not picked are the game's anyway.
    if (wd_hold_look(g_who_played) == 0) {
        held("the look's person is still coming into memory");
        return;
    }
    wd_whose_tick();
    if (wd_hold_set(g_wear) == 0) {
        held("the owner of a person's piece in the set is still coming into memory");
        return;
    }
    bool completeRead=false;
    const auto cur = capture(me,&completeRead);
    g_layer_trace.record("played",g_who_played,me,g_load_over_gen,g_wd_gen,g_story_dresses.load(),
                         g_wear,cur,completeRead);
    if (cur.empty()) {
        fresh_since.clear();
        return;
    }
    if (!resume_before.empty() && !wd_exact_same(cur, resume_before)) {
        cancel_close();
        return;
    }
    if (wd_exact_live(g_who_played)) {  // note 7i: the copy's list from the close, as it is
        WdExact& e = g_wd_exact;
        if(e.verify_at && g_now>=e.verify_at && !g_bs_on && !g_game_cut){
            if(g_now-e.verify_at<2.0 && wd_repair_layers(e.repair,me,e.actor,e.items,cur)){
                next=g_now+0.08;
                return;
            }
            logf("layers: player confirmed=%d individual=%zu expected=%zu actual=%zu",
                 wd_exact_same(cur,e.items),e.repair.sent.size(),e.items.size(),cur.size());
            e.verify_at=0;
        }
        const bool due = e.puts == 0 || (e.again && e.puts == 1);
        if (!due) {
            g_wd_keep_done_at = g_now;
            return;  // on her (or asked for): nothing else goes on her while it is fresh
        }
        if (wd_exact_same(cur, e.items)) {
            finish_outfit(g_who_played);
            e.puts = 1;
            g_wd_keep_done_at = g_now;
            logf("wardrobe: %s already wears the %zu pieces of the copy - nothing put on", wd_who().c_str(), e.items.size());
            return;
        }
        std::string why;
        if (!e.before.empty() && !wd_exact_same(cur, e.before)) {
            e = {};
            finish_outfit(g_who_played);
            return;
        }
        if (!g_wd_keep.ask(e.items, &why)) {
            logf("wardrobe: the copy's list (%zu pieces) was refused by the game (%s)", e.items.size(), why.c_str());
            const bool partial = !e.before.empty();
            e = WdExact{};
            if (partial) finish_outfit(g_who_played);
            return;
        }
        ++e.puts;
        asked_exact = true;
        asked = e.items, asked_on = me;
        g_layer_trace.record("close-request",g_who_played,me,g_load_over_gen,g_wd_gen,g_story_dresses.load(),
                             g_wear,{},false,asked);
        fails = 0;
        // the set's pieces the copy did not show are not missed on her either (else the keeper would lay the set over
        // her base again once the list is done with, and the menu would not be what she wears)
        WearSet fit;
        for (const auto& [k, v] : hairwear::visible(g_who_played, g_wear, fit).kinds)
            for (const auto& x : v)
                if (!contains(e.items, x.h) && !skip.has(x.h))
                    skip.skip.push_back(x.h);
        logf("wardrobe: the copy's %zu pieces asked for on %s in one write%s:%s", e.items.size(), wd_who().c_str(), e.puts > 1 ? " (once more)" : "",
             gt_diff(cur, e.items).c_str());
        return;
    }
    if (g_wear.empty()) {
        g_wd_keep_done_at = g_now;
        return;  // (an empty set with the copy's list done with: nothing of the wardrobe's to put on)
    }
    // With the dress gate (dressgate.inc) the game's own outfits already come with the set, and a kind in which the
    // game shows a new choice of its own (a shop's, the wardrobe's, a cutscene's) gives way to it: the set as it goes on
    // now is that one, and nothing is taken into the set by waiting (the 4 s rule below took a shop's previews in).
    wd_cross_was_fix(g_who_played);  // before the set is taken as it goes on now: nothing of another body's clothes is "given back"
    const bool gate = gt_active(g_who_played);
    WearSet fit;
    const WearSet eff = (gate || game_layers(g_who_played)) ? gt_main_set(g_who_played) : hairwear::visible(g_who_played, g_wear, fit);
    if (g_who_played == PERSCHAR_JASON && ol_on() && g_ol.who == g_who_played) {
        // his own pieces back on him (bed, a shop, the game's wardrobe): the look itself is gone - his look machine puts
        // it back with the set laid over it (both at once re-dressed him twice)
        const auto want = wd_merge(wd_main_base(g_who_played, cur), eff, hairwear::played(g_who_played));
        for (const auto& i : g_ol.own)
            if (!ol_clothing(i.h) && contains(cur, i.h) && !contains(g_ol.items, i.h) && !contains(want, i.h) &&
                std::find(g_ol.stays.begin(), g_ol.stays.end(), i.h) == g_ol.stays.end() &&
                std::find(g_ol.kept.begin(), g_ol.kept.end(), i.h) == g_ol.kept.end()) {  // (kept: the game puts it on him whatever he wears - his look machine no longer acts on it)
                held("his own look is back on him - his look machine puts the look on again, with the set");
                return;
            }
    }
    if (g_who_played == PERSCHAR_LUCIA && g_cfg.enabled && g_stage == Stage::Ready && !g_src_items.empty() && g_src_head && !contains(cur, g_src_head) && !wd_face_place(g_src_head)) {  // (GUESS T-FC11: a copied face over the look)
        held("her own look is back on her - her look puts the person's look on again, with the set");
        return;  // the same for Lucia: her look's own checks put it right
    }
    const bool just_put = check;  // the last put-on went through, and this is the first look at him since
    if (check) {  // just put on: a piece of the set not on him now does not show on this body
        check = false;
        if (answers.size() >= 4)
            answers.erase(answers.begin());
        answers.push_back(cur);
        answer_said = false;
        const auto left = skip.note(asked, cur, hairwear::visible(g_who_played, g_wear, fit));
        g_wd_readback = {g_who_played,g_wd_gen,g_load_over_gen,real_player_ptr(),cur,skip};
        if (!left.empty())
            logf("wardrobe: %s's body does not show %s - the set is not put on again for it", wd_who().c_str(), wd_names(left).c_str());
    }
    // a shop or a barber's: a catalog piece of a picked kind that is new (not the set's, not worn before it was
    // picked) and stays on for 4 s with the player in control is the player's choice: it goes into the set
    // Only the first matching pre-close read is exempt, and only for picked
    // kinds. A new body, load or actual wardrobe change ends that exemption.
    const auto& pick = g_outfit_pick;
    const bool initial = !pick.before.empty() && rush && !g_game_cut &&
        pick.actor == real_player_ptr() && pick.who == g_who_played && pick.load == g_load_over_gen &&
        pick.revision == g_wd_gen && wd_exact_same(cur, pick.before);
    g_outfit_pick.before.clear();
    bool took = false, waiting = false;
    for (const auto& i : cur) {
        // Missing baseline at startup is not evidence of a deliberate shop choice.
        if (gate || g_gt_on || g_wear_cross)
            break;  // the game's own choices are known from its outfits: they give way by themselves
                    // (and with a look of the other sex on, the game's shops sell for the character's own body: nothing is taken in)
        const wd::Piece* p = wd_find(i.h);
        if (i.h == hairwear::choppy && hairwear::available(g_who_played, g_wear)) continue;
        if (p && p->cat == 38 && wd_item_in(g_wear.tattoo_off, i.h)) continue;
        if (!p || !g_wear.has(p->cat) || wd_item_in(g_wear.kinds.at(p->cat), i.h) || (g_wear.was.count(p->cat) && wd_item_in(g_wear.was.at(p->cat), i.h)))
            continue;
        if (initial && pick.includes(p->cat)) continue;
        if (p->cat == 31 && hairwear::mixed_cut(g_who_played, g_wear, cur, i)) {
            fresh_since.erase(i.h);  // a later replacement must have its own four seconds
            continue;
        }
        auto& since = fresh_since[i.h];
        if (since <= 0)
            since = g_now;
        if (g_now - since < 4.0) {
            waiting = true;  // a new piece: not put back over it before it has had its 4 s
            continue;
        }
        auto& v = g_wear.kinds[p->cat];
        if (wd_stack(p->cat)) {
            if (p->cat == 38 && v.size() >= 64) continue;
            const auto pl = wd_places(i.h);
            if (p->cat != 38 && !pl.empty())
                v.erase(std::remove_if(v.begin(), v.end(), [&](const Item& x) { return wd_share_place(wd_places(x.h), pl); }), v.end());
            v.push_back(i);
        } else
            v.assign(1, i);
        took = true;
        logf("wardrobe: %s chose %s (%s) in the game - kept", wd_who().c_str(), wd_label(*p).c_str(), wd::CATS[p->cat].name);
    }
    for (auto it = fresh_since.begin(); it != fresh_since.end();)
        it = contains(cur, it->first) ? std::next(it) : fresh_since.erase(it);
    if (took) {
        adopted_gen = ++g_wd_gen;
        cc_touch();
        return;
    }
    if (waiting)
        return;
    // what was worn before is on again where the set gave a kind back: nothing more to keep for it
    bool done = false;
    for (auto it = g_wear.was.begin(); it != g_wear.was.end();) {
        const int k = it->first;
        const auto& was = it->second;
        const bool back = !g_wear.has(k) && std::all_of(was.begin(), was.end(), [&](const Item& x) { return contains(cur, x.h); }) &&
                          std::none_of(cur.begin(), cur.end(), [&](const Item& i) {
                              const wd::Piece* q = wd_find(i.h);
                              return q && q->cat == k && !wd_item_in(was, i.h);
                          });
        if (back)
            it = g_wear.was.erase(it), done = true;
        else
            ++it;
    }
    if (done)
        cc_touch();
    auto want = wd_merge(wd_main_base(g_who_played, cur), eff, hairwear::played(g_who_played));
    const bool trimmed = hairwear::trim(g_who_played, want, eff);
    {  // a look of the other sex: what the change of the set left on him comes off (wd_cross_left)
        auto left = left_due ? wd_cross_left(wd_cross_look(g_who_played), cur, want, g_wear, kept) : std::vector<uint32_t>{};
        if (!left.empty() && just_put) {  // still on after a put-on without them: the game keeps them on this body
            kept.insert(kept.end(), left.begin(), left.end());
            logf("wardrobe: %s's body keeps %s on though neither the look nor the set has it - left to the game until the next change", wd_who().c_str(),
                 wd_names(left).c_str());
            left.clear();
        }
        if (left.empty()) {
            left_due = false;
            if (!trimmed && wd_satisfied_but(cur, eff, skip, hairwear::played(g_who_played))) {
                finish_outfit(g_who_played);
                fails = 0;
                g_wd_keep_done_at = g_now;
                return;
            }
        } else if (fails == 0)
            logf("wardrobe: %s left on %s by the change of the set - taken off with this put-on", wd_names(left).c_str(), wd_who().c_str());
    }
    if (std::any_of(answers.begin(), answers.end(), [&](const std::vector<Item>& a) { return wd_same(cur, a); })) {
        if (!answer_said) {  // what the game made of our put-on: not a change of the game's - never put on again for it
            answer_said = true;
            logf("wardrobe: %s wears what the game made of the set (%zu pieces) - not put on again until the body, the set, the look or the character changes",
                 wd_who().c_str(), cur.size());
        }
        g_wd_keep_done_at = g_now;
        return;
    }
    if (fails >= 3 && !tried_on.empty() && !wd_same(cur, tried_on)) {
        // given up, and the body now wears something new - not an answer to a put-on of ours (those returned above), not
        // what it wore at the last try: the game dressed it anew (a real event), so the set goes on again (review 12-11:
        // three refused or timed-out tries had stopped the keeper until the set, the look or the character changed)
        logf("wardrobe: %s was dressed anew by the game after the three tries - the set is put on again", wd_who().c_str());
        fails = 0;
    }
    if (fails >= 3) {  // the game keeps answering with something new: left until it dresses the body anew, or the set, the look, the character or a load changes
        g_wd_keep_done_at = g_now;
        held("three tries did not show it in full: put on again at the game's next re-dress or a change of the set, the look or the character");
        if (fails == 3)
            ++fails, logf("wardrobe: %s's set does not show in full after three tries - left until the game dresses the body anew or the set, the look or the character changes", wd_who().c_str());
        return;
    }
    std::string why;
    ++fails;  // counted until the set shows (wd_satisfied resets it)
    tried_on = cur;
    if (!g_wd_keep.ask(want, &why))
        logf("wardrobe: %s's set was refused by the game (%s)", wd_who().c_str(), why.c_str());
    else {
        asked = want;
        asked_on = me;
        g_layer_trace.record("played-request",g_who_played,me,g_load_over_gen,g_wd_gen,g_story_dresses.load(),
                             g_wear,{},false,asked);
        asked_initial = initial;
        asked_mixed = eff.has(31) && std::any_of(cur.begin(), cur.end(), [&](Item i) {
            return !contains(want, i.h) && hairwear::mixed_cut(g_who_played, g_wear, cur, i);
        });
    }
}
