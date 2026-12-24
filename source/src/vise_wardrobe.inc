// vise_wardrobe.inc - clothes imported in Modmee, in the game's own wardrobe. Needs VISE 0.9.5 or newer.
// F5 -> Clothes -> Custom clothing, or game_wardrobe=1 in modmee.ini. Off by default, and then nothing here runs.
//
// vise_wardrobe.hpp decides what happens (tests/vise_wardrobe.cpp runs it without the game). This file does it: VISE's
// functions, our pieces (local_garment.inc), the list of the saved garments (read on a thread of its own), the outfits
// in the save, and a garment's way back on after a load.
//
// GUESS game_wardrobe=1: made from VISE's documentation and from reading the game's code, not tried in the game.
// GUESS game_wardrobe_back: what happens after a load with a garment that was worn when the game saved (the save has a
// game item in its place): 0 nothing, 1 it goes back on the body, 2 into the game's stored outfit too.
// Credit: VISE by letilav0 (MIT, NOTICE-wardrobe.md), docs/native-wardrobe-store.md.
#include "vise_wardrobe.hpp"

namespace vw {

constexpr uint32_t RVA_SAVE_OUTFITS = 0x02882F40;       // the save's part for the stored outfits: fills a private copy of them
constexpr uint32_t RVA_SAVE_OUTFITS_SLOT = 0x062FBE28;  // its place in that part's function table, the only way to it
constexpr uint32_t RVA_ITEM_SETS = 0x0ABB8E50;          // the game's item sets: the lists of its menus
const Site SAVE_OUTFITS{RVA_SAVE_OUTFITS, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57,
                                           0x55, 0x53, 0x48, 0x81, 0xec, 0x98, 0x03, 0x00, 0x00}};

struct Settings {
    bool on = false;
    int back = 1;
    FILETIME read{};  // of the modmee.ini these are from
    double again = 0;
} g_set;

// ---- the outfits in the save ----------------------------------------------------------------------------------------
// The game's own function runs first, then the stand-ins go into the copy it made. This stays in until the game or this
// core ends, also after the switch was turned off: an imported piece can still be worn then.
SaveTable g_table;                           // every imported piece of this session
std::atomic<const Cover*> g_cover{nullptr};  // never freed: a save may read it at any moment
Handoff g_saves;
std::atomic<int> g_saving{0};  // calls under way
std::atomic<uint32_t> g_save_faults{0};
bool g_guard = false;

using SaveFn = uintptr_t (*)(uintptr_t, uintptr_t, uintptr_t, uintptr_t);
void save_patch(uintptr_t self, volatile bool& noting)
{
    Handoff::Batch* const b = g_saves.begin();
    noting = b != nullptr;
    const Patched sum = patch_copy(self, g_table, *g_cover.load(), [b](const SavedOutfit& o) {
        if (b && b->n < Handoff::MAX)
            b->v[b->n++] = o;
    });
    if (b) {
        b->sum = sum;
        noting = false;
        g_saves.end();
    }
}
void save_patch_failed(bool noting)
{
    g_save_faults.fetch_add(1);
    if (noting)  // (the next save can note again)
        g_saves.drop();
}
#ifdef _WIN32
void save_patch_guarded(uintptr_t self)
{
    volatile bool noting = false;
    __try {
        save_patch(self, noting);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        save_patch_failed(noting);
    }
}
// one entry of a function table in the game's read-only data (no code on that page)
bool entry_swap(uintptr_t at, uintptr_t was, uintptr_t now)
{
    DWORD old = 0, back = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(at), sizeof(void*), PAGE_READWRITE, &old))
        return false;
    void* const got = InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(at), reinterpret_cast<void*>(now), reinterpret_cast<void*>(was));
    VirtualProtect(reinterpret_cast<void*>(at), sizeof(void*), old, &back);
    return got == reinterpret_cast<void*>(was);
}
#endif
uintptr_t save_outfits(uintptr_t self, uintptr_t b, uintptr_t c, uintptr_t d)
{
    g_saving.fetch_add(1);
    const uintptr_t r = reinterpret_cast<SaveFn>(g_base + RVA_SAVE_OUTFITS)(self, b, c, d);
    if (g_cover.load() && self)
        save_patch_guarded(self);
    g_saving.fetch_sub(1);
    return r;
}
bool guard_in()
{
    uintptr_t now = 0;
    if (g_guard)
        return true;
    const uintptr_t at = g_base + RVA_SAVE_OUTFITS_SLOT, was = g_base + RVA_SAVE_OUTFITS;
    return g_guard = site_ok(SAVE_OUTFITS) && rd(at, now) && now == was && entry_swap(at, was, reinterpret_cast<uintptr_t>(&save_outfits));
}
void guard_out()
{
    if (!g_guard)
        return;
    g_guard = false;
    if (!entry_swap(g_base + RVA_SAVE_OUTFITS_SLOT, reinterpret_cast<uintptr_t>(&save_outfits), g_base + RVA_SAVE_OUTFITS)) {
        logf("game wardrobe: another mod is in front of the save's outfits now - this core stays in memory for it");
        g_cover = nullptr;
#ifdef _WIN32
        HMODULE m = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&save_outfits), &m);
#endif
        return;
    }
    for (int i = 0; i < 500 && g_saving.load(); ++i)
        Sleep(10);
    Sleep(20);  // (the last few instructions of a call that has just counted itself out)
}

// what a saved outfit cannot be without
Part part_of(int kind)
{
    return kind == 5 ? Part::Outer                                     // vests: open, worn over something
           : (kind >= 0 && kind <= 9) || kind == 29 ? Part::Upper      // tops to coveralls, outfits
           : kind >= 10 && kind <= 14               ? Part::Legs       // pants to leggings
           : kind == 15                             ? Part::Feet       // shoes
                                                    : Part::Extra;
}
// every piece local_garment.inc has added (AutoFit kits too): the guard knows it before it can be worn
void guard_list()
{
    static size_t seen = 0;
    if (ai::g_items.size() == seen)  // (it only grows: a piece added again takes its old entry)
        return;
    seen = ai::g_items.size();
    for (const auto& a : ai::g_items) {
        Part part{};
        Pair stand{};
        if (!g_table.find(a.kit, part, stand))  // its donor stands in until the wardrobe step has found an item (chosen)
            g_table.set(a.kit, part_of(a.kind), Pair{a.donor, a.v});
    }
}

// ---- the wardrobe menu's lists --------------------------------------------------------------------------------------
std::vector<uint32_t> g_menu[2];  // the items of Jason's and Lucia's wardrobe menu
bool g_menu_read = false;
bool menu_read()
{
    const auto read = [](uintptr_t a, void* out, size_t n) { return safe_read(a, out, n); };
    uintptr_t db = 0;
    return g_menu_read = rd(g_base + RVA_ITEM_SETS, db) && db && set_items(read, db, SET_JASON, g_menu[0]) &&
                         set_items(read, db, SET_LUCIA, g_menu[1]) && !g_menu[0].empty() && !g_menu[1].empty();
}
// the first state of a piece, "base" when it has one; 0: none
uint32_t first_state(uintptr_t rec)
{
    uint32_t n = 0, first = 0;
    uintptr_t states = 0;
    if (!rec || !rd(rec + 0x0C, n) || !n || n > 4096 || !rd(rec + 0x10, states) || !states)
        return 0;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t h = 0;
        if (!rd(states + size_t(i) * 0xB8, h))
            return 0;
        if (h == WD_BASE)
            return h;
        first = first ? first : h;
    }
    return first;
}
// pieces for an outfit that has nothing on the legs, and which pieces cover what (patch_copy)
bool cover_ready()
{
    if (g_cover.load())
        return true;
    if (!g_menu_read && !menu_read())
        return false;
    auto c = std::make_unique<Cover>();
    for (const auto& [h, place] : g_wd_slot) {
        const wd::Piece* const p = wd_find(h);  // its own kind (a dress takes the tops' place), else the kind of its place
        const auto k = g_wd_slot_kind.find(place);
        const int kind = p ? p->cat : k == g_wd_slot_kind.end() ? -1 : k->second;
        if (wd_one_piece_base(kind))
            c->upper.push_back(h), c->legs.push_back(h);
        else if (part_of(kind) == Part::Legs)
            c->legs.push_back(h);
        else if (part_of(kind) == Part::Upper && kind != 6)  // a bra alone is not a top: an open vest over it keeps its stand-in
            c->upper.push_back(h);
    }
    for (auto* v : {&c->upper, &c->legs})
        std::sort(v->begin(), v->end());
    {
        const ai::Lock lk;
        ai::Cat cat;
        if (!lk.held || !ai::cat_read(cat))
            return false;
        for (int l = 0; l < 2; ++l)
            for (const int outfits : {0, 1})  // a dress or coveralls, else a whole outfit
                for (uint32_t h : g_menu[l]) {
                    const wd::Piece* const p = c->one_piece[l].item ? nullptr : wd_find(h);
                    if (!p || !wd_one_piece_base(p->cat) || (p->cat == 29) != (outfits == 1))
                        continue;
                    if (const uint32_t state = first_state(ai::cat_find(cat, h)))
                        c->one_piece[l] = Pair{h, state};
                }
    }
    if (c->upper.empty() || c->legs.empty())
        return false;
    logf("game wardrobe: %zu items in Jason's wardrobe menu, %zu in Lucia's; one-pieces for bare legs %08x / %08x", g_menu[0].size(), g_menu[1].size(),
         c->one_piece[0].item, c->one_piece[1].item);
    g_cover = c.release();
    return true;
}

// ---- the saved garments, read on a thread of their own -----------------------------------------------------------------
struct File {
    std::string kit;  // its kit folder (UTF-8)
    int regions = 1;
    std::array<uint32_t, 8> colours{};
};
struct Library {
    bool same = false;  // nothing has changed since the last one
    std::string sign;
    std::vector<Garment> list;  // of both leads, the newest first
    std::unordered_map<uint32_t, File> files;
    int bad = 0;
};
struct Reader {
    std::thread th;
    std::atomic<bool> stop{false}, done{false};
    Library out;
} g_reader;
bool g_read_due = false;
Library g_lib;

Library read_library(const std::filesystem::path& plugins, const std::string& before, const std::atomic<bool>& stop)
{
    namespace fs = std::filesystem;
    Library lib;
    std::vector<mgs::lib::Entry> all[2];
    for (int sex = 1; sex <= 2; ++sex) {
        auto& v = all[sex - 1];
        const fs::path dir = mgs::lib::lead_dir(plugins, sex);
        std::error_code ec;
        if (!fs::is_directory(dir, ec) || mgs::is_link(dir))
            continue;
        for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator() && v.size() < 256 && !stop; it.increment(ec)) {
            try {
                const std::string id = mgs::u8(it->path().filename());
                if (!mgs::lib::valid_id(id) || mgs::is_link(it->path()))
                    continue;
                auto e = mgs::lib::parse_entry(mgs::read_text(it->path() / "entry.txt", 1 << 16));
                if (e.id != id || !e.has_kit())  // (without a kit it cannot be worn yet)
                    continue;
                e.dir = it->path(), e.sex = sex;
                v.push_back(std::move(e));
            } catch (const std::exception&) {  // F5 shows it as damaged
            }
        }
        std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.created != b.created ? a.created > b.created : a.id < b.id; });
        for (const auto& e : v)
            lib.sign += std::to_string(sex) + " " + e.id + "\n" + e.label + "\n" + e.kit_name + "\n" + std::to_string(e.created) + "\n";
    }
    lib.sign += "end";
    if (lib.sign == before) {
        lib.same = true;
        return lib;
    }
    for (int sex = 1; sex <= 2; ++sex) {
        int good = 0;
        for (const auto& e : all[sex - 1]) {
            if (stop)
                return lib;
            File f;
            f.kit = mgs::u8(e.dir / ("additem-" + e.kit_name)), f.regions = e.regions;
            if (good < cap_of(sex)) {  // the files of those there is room for: complete and unchanged
                try {
                    if (!mgs::lib::check(e.dir).ok) {
                        ++lib.bad;
                        continue;
                    }
                    if (e.regions > 1) {
                        const auto colours = mgs::mgf_read(mgs::read_file(e.dir / "fit.mgf", 64 << 20)).colours;
                        for (size_t r = 0; r < colours.size() && r < f.colours.size(); ++r)
                            f.colours[r] = uint32_t(colours[r][0]) << 16 | uint32_t(colours[r][1]) << 8 | colours[r][2];
                    }
                } catch (const std::exception&) {
                    ++lib.bad;
                    continue;
                }
                ++good;
            }
            Garment g;
            g.item = gstudio::item_of(e), g.lead = sex, g.label = e.label;
            lib.files[g.item] = std::move(f);
            lib.list.push_back(std::move(g));
        }
    }
    return lib;
}
void reader_stop()
{
    g_reader.stop = true;
    if (g_reader.th.joinable())
        g_reader.th.join();
    g_reader.stop = false, g_reader.done = false;
}

// ---- the calls ----------------------------------------------------------------------------------------------------------
struct GameEnv final : Env {
    Answer native(uint64_t hash, const uint64_t* args, uint32_t n, int64_t& value) override
    {
        vise::NativeCall nc{};
        for (uint32_t i = 0; i < n; ++i)
            nc.push_u64(args[i]);
        const int st = static_cast<int>(g_host.invoke_native(hash, nc));
        const uint64_t r = nc.return_u64();
        value = hash == ITEM_INFO_FIND ? static_cast<int64_t>(r) : static_cast<int32_t>(static_cast<uint32_t>(r));
        return st == 0 ? Ok : st == 3 || st == 6 || st == 7 ? NoSuch : Refused;  // not supported, not found, unavailable
    }
    int piece(Garment& g, bool& added, std::string& why) override
    {
        const ai::Added* a = ai::added(g.item);
        if (!a || !a->in_cat) {
            const auto f = g_lib.files.find(g.item);
            if (f == g_lib.files.end()) {
                why = "its files are gone";
                return -1;
            }
            if (!ai::ahead::want(ai::plan_dir(f->second.kit), g.item)) {  // (import_steps; asked again in 2 s)
                why = "its files are still being made ready";
                return 0;
            }
            ai::g_add_why.clear();
            ai::add(f->second.kit, 0, false);
            a = ai::added(g.item);
            added = a && a->in_cat;
            guard_list();
        }
        if (!a || !a->in_cat) {
            const std::string& w = ai::g_add_why;
            const auto says = [&](const char* t) { return w.find(t) != std::string::npos; };
            if (says("no host passed")) {
                why = "the game has no room for more imported clothes";
                return -2;
            }
            why = w.empty() ? std::string("the game's list did not take it") : w;
            return w.empty() || says("still waiting") || says("not ready") || says("is busy") || says("not read the game's pieces") || says("F5") ? 0 : -1;
        }
        g.place = a->place, g.state = a->v;
        return 1;
    }
    std::vector<Stand> stand_ins(int lead, uint32_t place) override
    {
        std::vector<Stand> out;
        if (!place || (!g_menu_read && !menu_read()))
            return out;
        const ai::Lock lk;
        ai::Cat cat;
        if (!lk.held || !ai::cat_read(cat))
            return out;
        const auto &own = g_menu[lead == 2], &other = g_menu[lead != 2];
        for (uint32_t h : own)
            if (wd_slot(h) == place && !ai::added(h))
                if (const uint32_t state = first_state(ai::cat_find(cat, h)))
                    out.push_back(Stand{Pair{h, state}, std::find(other.begin(), other.end(), h) != other.end()});
        return out;
    }
    bool in_wardrobe(int lead, uint32_t item) override
    {
        const auto has = [&] { return std::find(g_menu[lead == 2].begin(), g_menu[lead == 2].end(), item) != g_menu[lead == 2].end(); };
        return (g_menu_read && has()) || (menu_read() && has());
    }
    void chosen(const Garment& g) override
    {
        if (const ai::Added* a = ai::added(g.item))
            g_table.set(g.item, part_of(a->kind), g.stand);
    }
    void log(const std::string& line) override { logf("game wardrobe: %s", line.c_str()); }
    std::string name_of(uint32_t item) override { return wd_names({item}); }
} g_env;
Keeper g_keeper{g_env};

// ---- after a load -------------------------------------------------------------------------------------------------------
Memory g_memory;
struct Back {
    bool look = false;              // the game has loaded, or dressed the lead anew: see whether a garment is due
    double since = 0, quiet = 0, next = 0;
    int times = 0;                  // put on in a row, less than a minute apart
    double last = -1e9;
    uint32_t event = 0;
} g_back;
void look_again(bool load)
{
    g_back.look = g_set.back && !g_memory.v.empty();
    g_back.since = g_back.quiet = g_now, g_back.next = g_now + 1.0;
    if (load)
        g_back.times = 0;
}
std::filesystem::path memory_file() { return g_dir / MM_BASE L"_game_wardrobe.txt"; }
void memory_read()
{
    try {
        g_memory.v = Memory::parse(mgs::read_text(memory_file(), 1 << 20));
    } catch (const std::exception&) {  // none yet
        g_memory.v.clear();
    }
    g_memory.loaded();
}
std::vector<uint32_t> hashes(const std::vector<Item>& v)
{
    std::vector<uint32_t> h;
    for (const auto& i : v)
        h.push_back(i.h);
    return h;
}
template <class T>
bool holds(const std::vector<T>& v, const T& h) { return std::find(v.begin(), v.end(), h) != v.end(); }
std::string label_of(uint32_t item)  // its name in F5, for the log
{
    const auto g = std::find_if(g_lib.list.begin(), g_lib.list.end(), [&](const Garment& x) { return x.item == item; });
    const ai::Added* const a = g == g_lib.list.end() ? ai::added(item) : nullptr;
    return clean_name(g != g_lib.list.end() ? g->label : a ? a->label : std::string(), 60);
}
// the lead has that outfit's clothes on: the same tops and legs, a garment of ours for its stand-in. A mission puts its own
// on and leaves the stored outfit as it is.
bool in_outfit(const Memory::Outfit& o, const std::vector<uint32_t>& worn)
{
    const Cover& c = *g_cover.load();
    const auto clothes = [&](uint32_t h) {
        if (const ai::Added* a = ai::added(h))
            return part_of(a->kind) == Part::Upper || part_of(a->kind) == Part::Legs;
        return Cover::in(c.upper, h) || Cover::in(c.legs, h);
    };
    const auto ours = [&](auto&& f) { return std::any_of(o.ours.begin(), o.ours.end(), f); };
    return std::all_of(o.with.begin(), o.with.end(), [&](uint32_t h) {
               return !clothes(h) || holds(worn, h) || ours([&](const Pair& p) { return p.state == h && holds(worn, p.item); });
           }) &&
           std::all_of(worn.begin(), worn.end(), [&](uint32_t h) { return !clothes(h) || holds(o.with, h) || ours([&](const Pair& p) { return p.item == h; }); });
}
// a garment that is back on the body only: still the same stored outfit, and the played one still wears it
bool still_on(const Memory::Outfit& o)
{
    if (!Memory::same(o, hashes(orig_stored(o.who, o.key))))
        return false;
    if (o.who != g_who_played)
        return true;
    const auto me = real_player_ped();
    const auto worn = me.valid() ? hashes(capture(me)) : std::vector<uint32_t>{};
    return std::any_of(o.ours.begin(), o.ours.end(), [&](const Pair& p) { return holds(worn, p.item); });
}
// what the last save put into its copy
void save_notes()
{
    static uint32_t faults = 0;
    static bool odd = false, first = true;
    if (const uint32_t n = g_save_faults.load(); n != faults) {
        faults = n;
        logf("game wardrobe: the save's outfits could not be looked through (%u) - an imported piece may be in that save, the game leaves it out when it loads", n);
    }
    if (!g_saves.waiting())
        return;
    std::vector<Memory::Outfit> now;
    Patched sum;
    g_saves.take([&](const Handoff::Batch& b) {
        sum = b.sum;
        for (uint32_t i = 0; i < b.n && i < Handoff::MAX; ++i)
            now.push_back(Memory::from(b.v[i]));
    });
    if (sum.changed)
        logf("game wardrobe: save: %u imported piece(s) in %u outfit(s) are saved as game clothes (%u left out)", sum.replaced + sum.left_out, sum.changed,
             sum.left_out);
    else if (first)
        logf("game wardrobe: save: %u outfit(s) looked through, no imported piece in them", sum.outfits);
    first = false;
    if (sum.odd && !odd) {
        odd = true;
        logf("game wardrobe: a part of the save's outfits does not look as expected - not touched");
    }
    if (g_memory.saved(now, still_on)) {
        try {
            mgs::write_text_atomic(memory_file(), g_memory.text());
        } catch (const std::exception& e) {
            logf("game wardrobe: what was worn cannot be noted down (%s) - it does not go back on by itself after a load", e.what());
        }
    }
}
// its region colours, and the one look whether the game kept it on (garment_studio.inc world_tick)
void on_the_body(uint32_t item, int lead, bool look)
{
    const auto f = g_lib.files.find(item);
    const ai::Added* a = ai::added(item);
    if (f == g_lib.files.end() || !a)
        return;
    auto& worn = gstudio::g_worn;
    worn.erase(std::remove_if(worn.begin(), worn.end(), [&](const auto& w) { return w.item == item; }), worn.end());
    gstudio::Worn w;
    w.item = item, w.colours = f->second.colours, w.regions = f->second.regions, w.next = g_now + 1.5;
    w.check = look ? g_now + 5.0 : 0, w.label = a->label, w.lead = lead;
    worn.push_back(w);
}
// the lead has been dressed, in the game's wardrobe for one: a garment that is new on the body gets a line in the log, one
// with several colours gets them
void seen_on(int lead)
{
    static std::vector<uint32_t> before[2];
    const auto me = real_player_ped();
    if (!me.valid() || g_lib.files.empty())
        return;
    std::vector<uint32_t> now;
    for (const auto& i : capture(me)) {
        const auto f = g_lib.files.find(i.h);
        if (f == g_lib.files.end() || !ai::added(i.h))
            continue;
        now.push_back(i.h);
        if (!holds(before[lead == 2], i.h))
            logf("game wardrobe: %s wears '%s' (%08x)", lead == 2 ? "Lucia" : "Jason", label_of(i.h).c_str(), i.h);
        if (f->second.regions > 1)
            on_the_body(i.h, lead, false);
    }
    before[lead == 2] = std::move(now);
}
// GUESS game_wardrobe_back=2: the game's own function for a changed outfit. It writes the stored outfit and dresses the lead.
bool store_back(uint32_t who, uint32_t key, const std::vector<Item>& old, const std::vector<Item>& want)
{
    OrigCollection fresh, undo;
    if (!fresh.build(want) || !undo.build(old) || orig_busy() || orig_active_key(who) != key || orig_stored(who, key) != old)
        return false;
    const auto copy = [&](uint32_t collection) {
        vise::NativeCall nc{};
        nc.push_u32(who);
        nc.push_u32(collection);
        nc.push_u32(key);
        return call(0xFE3B247C095DE5E5ULL, nc) && nc.return_bool();
    };
    const bool copied = copy(fresh.id);
    const auto got = orig_stored(who, key);
    if (copied && orig_sorted(got) == orig_sorted(want))
        return true;
    const bool undone = got == old || (copy(undo.id) && orig_sorted(orig_stored(who, key)) == orig_sorted(old));
    logf("game wardrobe: the stored outfit did not take the garment (copy=%d, %zu pieces) - %s", copied, got.size(), undone ? "as it was before" : "NOT as it was before");
    return false;
}
void back_on(int lead)
{
    if (!g_back.look || !g_set.back || g_now < g_back.next)
        return;
    g_back.next = g_now + 0.5;
    const uint32_t who = g_who_played;
    const char* const name = lead == 2 ? "Lucia" : "Jason";
    bool guess = false;
    if (orig_busy() || gstudio::put_on_its_way(who, guess)) {
        g_back.quiet = g_now;
        return;
    }
    if (g_now - g_back.quiet < 2.0)  // the game and the editor are done with the lead's clothes
        return;
    const uint32_t key = orig_active_key(who);
    Memory::Outfit* const o = g_memory.of(who, key);
    if (!o) {
        g_back.look = false;
        return;
    }
    const auto stored = orig_stored(who, key);
    if (!Memory::same(*o, hashes(stored))) {
        if (o->due)
            logf("game wardrobe: %s's outfit is not the one of the last save - nothing goes back on", name);
        o->due = o->on = false, g_back.look = false;
        return;
    }
    const auto me = real_player_ped();
    const auto body = capture(me);
    const auto worn = hashes(body);
    struct Due {
        const ai::Added* a;
        Pair p;
    };
    std::vector<Due> due;
    const bool dressed = in_outfit(*o, worn);
    bool wait = false, there = false, other = false;
    for (const Pair& p : o->ours) {
        if (holds(worn, p.item)) {
            there = true;
            continue;
        }
        if (p.state ? !holds(worn, p.state) : !dressed) {  // other clothes are on, a mission's or F5's: they stay, ours waits
            other = true;
            continue;
        }
        const ai::Added* const a = ai::added(p.item);
        if (!a || !a->in_cat) {
            const auto& v = g_keeper.garments();
            const auto g = std::find_if(v.begin(), v.end(), [&](const Garment& x) { return x.item == p.item; });
            if (g_lib.sign.empty() || (g != v.end() && g->step != Garment::GivenUp))  // (not read yet, or on its way)
                wait = true, g_keeper.first(p.item);
            continue;
        }
        // (left out of the save: a hat or glasses go on only where nothing is now)
        if (!p.state && std::any_of(body.begin(), body.end(), [&](const Item& i) { return wd_slot(i.h) == a->place; }))
            continue;
        due.push_back(Due{a, p});
    }
    if (wait && g_now - g_back.since < 300)
        return;
    if (due.empty()) {
        if (other && !o->told)
            logf("game wardrobe: %s wears other clothes now - the garment goes back on with the outfit of the last save", name);
        else if (o->due && !there && !other)
            logf("game wardrobe: the garment %s wore is gone, or something else is in its place - nothing goes back on", name);
        o->told |= other;
        o->on = there, o->due = other, g_back.look = false;
        return;
    }
    if (g_now - g_back.last >= 60)
        g_back.times = 0;
    if (g_back.times >= 3) {
        logf("game wardrobe: the game keeps its own clothes on %s - left like that", name);
        o->due = o->on = false, g_back.look = false;
        return;
    }
    const auto with = [&](const std::vector<Item>& from) {
        std::vector<Item> v;
        for (const auto& i : from)
            if (std::none_of(due.begin(), due.end(), [&](const Due& d) { return i.h == d.a->kit || i.h == d.p.state || (d.a->place && wd_slot(i.h) == d.a->place); }))
                v.push_back(i);
        for (const auto& d : due)
            v.push_back(Item{d.a->kit, d.a->v});
        return v;
    };
    ++g_back.times, g_back.last = g_now, g_back.next = g_now + 3.0;
    const bool in_store = g_set.back == 2 && store_back(who, key, stored, with(stored));
    if (!in_store) {
        const bool soft = g_dress_soft;
        g_dress_soft = true;
        const bool ok = dress(me, with(body), "game wardrobe: back on");
        g_dress_soft = soft;
        if (!ok)
            return;  // (once more in 3 s, three times)
    }
    for (const auto& d : due) {
        logf("game wardrobe: '%s' (%08x) is back on %s%s", label_of(d.a->kit).c_str(), d.a->kit, name, in_store ? ", in the game's outfit too (GUESS game_wardrobe_back=2)" : "");
        on_the_body(d.a->kit, lead, true);
    }
    o->due = other, o->on = !in_store, g_back.look = false;
}

// ---- the switch and the tick ----------------------------------------------------------------------------------------------
enum class Run { Idle, Wait, On, No };
Run g_run = Run::Idle;
std::string g_no;  // why it cannot run in this session, as F5 shows it
double g_run_at = 0;

// why nothing goes in, when that lasts: one line in the log for each reason
void waits(const std::string& why, double after = 90)
{
    static std::string now;
    static double since = 0, last = 0;
    static std::vector<std::string> said;
    if (why != now || g_now - last > 5 || g_now < last)
        now = why, since = g_now;
    last = g_now;
    if (why.empty() || g_now - since < after || holds(said, why))
        return;
    said.push_back(why);
    logf("game wardrobe: nothing goes in at the moment - %s", why.c_str());
}
void switched(bool on)
{
    if (g_set.on == on)
        return;
    g_set.on = on;
    if (on) {
        g_read_due = true;
        if (g_run == Run::Idle)
            g_run = Run::Wait, g_run_at = g_now;
        if (g_run == Run::On)
            g_keeper.on(true);
    } else
        g_keeper.on(false);
    logf("game wardrobe: switched %s%s", on ? "on" : "off", !on && g_run == Run::On ? " - what is in the wardrobe leaves it when the game starts again" : "");
}
void settings()
{
    FILE* f = _wfopen((g_dir / MM_BASE L".ini").c_str(), L"rb");
    if (!f) {  // held by another program: again in a second
        g_set.again = g_now + 1.0;
        return;
    }
    std::string t;
    char b[8192];
    for (size_t n; t.size() < (1u << 20) && (n = fread(b, 1, sizeof b, f)) > 0;)
        t.append(b, n);
    fclose(f);
    g_set.read = g_cfg_time;
    const auto value = [&](const char* key) {
        const auto w = g_ini_wait.find(key);  // (chosen in F5, not in the file yet)
        return w != g_ini_wait.end() ? w->second : mgs::ref::ini_value(t, key);
    };
    const std::string back = value("game_wardrobe_back");
    g_set.back = back == "0" ? 0 : back == "2" ? 2 : 1;
    switched(value("game_wardrobe") == "1" && g_cfg.additem);
}
// what has to be there before the first garment goes in
bool running()
{
    if (g_run == Run::On || g_run == Run::No)
        return g_run == Run::On;
    if (g_now < g_run_at)
        return false;
    g_run_at = g_now + 0.5;
    const auto no = [](const char* text, const std::string& why) {
        g_run = Run::No, g_no = text;
        logf("game wardrobe: off - %s", why.c_str());
        return false;
    };
    std::string why;
    if (!g_base || !imp::build_ok(why))
        return no("Not for this version of the game.", why.empty() ? "this version of the game is not known" : why);
    if (!g_keeper.offered())
        return no("Needs VISE 0.9.5 or newer.", "this VISE does not have the functions (0.9.5 or newer has them)");
    if (!g_wd_slots_done || g_wd_kind_slots.empty() || !g_wd_extra_done) {  // (creator.inc reads them, about a minute after the start)
        waits("Modmee has not read the game's pieces yet", 180);
        return false;
    }
    if (!cover_ready()) {
        waits("the lists of the game's wardrobe menu cannot be read");
        return false;
    }
    guard_list();
    if (!guard_in())
        return no("Not possible here: the save cannot be protected.", "the game's save is not the one this was made for - nothing goes into the wardrobe");
    memory_read();
    look_again(true);
    g_run = Run::On;
    g_keeper.on(true);
    logf("game wardrobe: ready - VISE has the functions, imported pieces are saved as game clothes (%zu outfit(s) noted, game_wardrobe_back=%d)", g_memory.v.size(),
         g_set.back);
    return true;
}
void library()
{
    if (g_reader.th.joinable()) {
        if (!g_reader.done)
            return;
        g_reader.th.join();
        g_reader.done = false;
        if (g_reader.out.same)
            return;
        g_lib = std::move(g_reader.out);
        g_reader.out = {};
        const auto of = [](int lead) { return std::count_if(g_lib.list.begin(), g_lib.list.end(), [&](const Garment& g) { return g.lead == lead; }); };
        logf("game wardrobe: %d garment(s) of Jason and %d of Lucia are saved with a kit%s", static_cast<int>(of(1)), static_cast<int>(of(2)),
             g_lib.bad ? " (damaged ones left out)" : "");
        g_keeper.list(g_lib.list);
        return;
    }
    if (g_cc.open || !g_read_due)
        return;
    g_read_due = false;
    try {
        g_reader.th = std::thread([plugins = gstudio::g_host.plugins(), before = g_lib.sign] {
#ifdef _WIN32
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
            try {
                g_reader.out = read_library(plugins, before, g_reader.stop);
            } catch (...) {
                g_reader.out = {};
                g_reader.out.same = true;
            }
            g_reader.done = true;
        });
    } catch (const std::exception& e) {
        logf("game wardrobe: the saved garments cannot be read now (%s)", e.what());
    }
}
// a new number after each load and each reload of the game's lists
uint64_t tables()
{
    static uint64_t n = 1;
    static uint32_t load = 0;
    static uintptr_t db = 0;
    static double at = 0;
    uintptr_t now = db;
    if (g_now >= at || g_now < at - 1.0)
        at = g_now + 0.5, rd(g_base + RVA_ITEM_SETS, now);
    if (load != g_load_over_gen || db != now)
        load = g_load_over_gen, db = now, g_menu_read = false, ++n;
    return n;
}
// 1 Jason, 2 Lucia, played as themselves for two seconds; 0 not sure (a garment must never go into the other's wardrobe)
int steady_lead()
{
    static uint32_t who = 0;
    static uintptr_t body = 0;
    static double since = 0;
    const uintptr_t me = real_player_ptr();
    if (who != g_who_played || body != me)
        who = g_who_played, body = me, since = g_now;
    if (!me || g_now - since < 2.0 || g_subj.on || g_bs_on || !who_fresh())
        return 0;
    return who == WHO_JASON ? 1 : who == WHO_LUCIA ? 2 : 0;
}
void tick()
{
    if (CompareFileTime(&g_cfg_time, &g_set.read) != 0 && g_now >= g_set.again)
        settings();
    if (!g_set.on && !g_guard)
        return;  // off: the line above is all there is
    save_notes();
    guard_list();
    if (!g_set.on || !running())
        return;
    if (g_cc.open)
        g_read_due = true;  // garments may be made, renamed and deleted there
    library();
    static uint32_t loads = g_outfit_epoch.load(), dresses = g_gt_seen_seq.load();
    static double dressed_at = 0, next = 0;
    static uint64_t done = 0;
    static uint32_t done_who = 0;
    if (const uint32_t n = g_outfit_epoch.load(); n != loads) {
        loads = n;
        g_memory.loaded();
        look_again(true);
    }
    if (const uint32_t n = g_gt_seen_seq.load(); n != dresses) {
        dresses = n;
        dressed_at = g_now + 1.0;
        if (!g_back.look)
            look_again(false);
    }
    const uint64_t epoch = tables();
    if (g_cc.open || g_now < next || (g_keeper.settled() && !g_back.look && !dressed_at && done == epoch && done_who == g_who_played))
        return;
    next = g_now + 0.1;
    std::string why;
    const int lead = steady_lead();
    if (!lead)
        why = "the played person is not Jason or Lucia as they are";
    if (!lead || iu::busy(why)) {
        waits(why);
        return;
    }
    waits({});
    if (dressed_at && g_now >= dressed_at) {
        dressed_at = 0;
        seen_on(lead);
    }
    g_keeper.tick(g_now, lead, epoch);
    done = epoch, done_who = g_who_played;
    back_on(lead);
}
void shutdown()
{
    reader_stop();
    guard_out();
}
std::string line()
{
    const std::string saved = " The game saves these items with your progress.";
    if (!g_set.on)
        return (g_run == Run::On ? "Off. What is in the wardrobe already leaves it when the game starts again."
                                 : "Experimental. Adds your saved garments, with their names, to the wardrobe at home.") + saved;
    if (g_run == Run::No)
        return g_no;
    if (!g_stack_clothes)
        return "Needs Clothing fit: Layered.";
    if (g_run != Run::On)
        return "Getting ready. This takes about a minute after the game starts." + saved;
    if (g_lib.sign.empty())
        return "Close F5 to add your saved garments." + saved;
    const std::string s = g_keeper.status(gstudio::g_host.lead());
    return g_keeper.mode() == Keeper::On ? s + saved : s;
}

}  // namespace vw

constexpr int A_GAME_WARDROBE = 18700;
void vw_tick()  // local_garment.inc ai_tick
{
    try {
        vw::tick();
    } catch (const std::exception& e) {
        if (vw::g_run != vw::Run::No)
            logf("game wardrobe: OFF until the game starts again - %s", e.what());
        vw::g_run = vw::Run::No, vw::g_no = "Off until the game starts again.";
    }
}
void vw_shutdown() { vw::shutdown(); }  // import_ui.inc iu_shutdown
bool vw_on() { return vw::g_set.on; }   // garment_studio.inc: the switch, whether or not it runs in this session
// garment_studio.inc gs_rows: on the Custom clothing page, above the saved garments
void vw_rows(CcView& v)
{
    if (g_cc.page != P_WD - 3 || gstudio::g_studio.page != mgs::ui::Page::Home)
        return;
    const auto at = std::find_if(v.rows.begin(), v.rows.end(), [](const CcRow& r) { return r.kind == 2 && r.text.starts_with("Saved for "); }) - v.rows.begin();
    const auto end = static_cast<decltype(at)>(v.rows.size());
    if (at == end)  // (nobody to dress here)
        return;
    const bool on = vw::g_set.on;
    cc_row(v, 7, "Show my imported clothes in the game's wardrobe\x1f" "Off|On", A_GAME_WARDROBE, 0, on ? "01" : "10", on);
    cc_row(v, 4, vw::line());
    std::rotate(v.rows.begin() + at, v.rows.begin() + end, v.rows.end());
}
// creator.inc cc_press_do (true: done)
bool vw_press(const CcRow& r, int chip)
{
    if (r.act != A_GAME_WARDROBE)
        return false;
    const bool on = chip < 0 ? !vw::g_set.on : chip == 1;
    if (on != vw::g_set.on) {
        ini_set("game_wardrobe", on ? "1" : "0");
        vw::switched(on);
    }
    g_cc_note = on ? "Your saved garments go into the game's wardrobe when F5 is closed." : "Nothing more goes into the game's wardrobe.";
    return true;
}
