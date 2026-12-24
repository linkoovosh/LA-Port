// The whole game side of the game wardrobe (vise_wardrobe.inc, as it is built) in a small game of its own: a clothing list,
// the wardrobe menu's lists, stored outfits, the save's writer behind its function table, a load that leaves out what it does
// not know, and the fake VISE. Every game start is a process of its own; only the save and Modmee's files stay.
#include "vise_wardrobe_fake.hpp"
#include "garment_studio/gs_library.hpp"
#include "garment_studio/gs_reference.hpp"

#include <sys/mman.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <unistd.h>

#include <csetjmp>
#include <csignal>
#include <cstdarg>

namespace fs = std::filesystem;

// ---- what vise_wardrobe.inc uses of the rest of Modmee, as small as it can be --------------------------------------------------
struct FILETIME {
    uint32_t lo = 0, hi = 0;
};
long CompareFileTime(const FILETIME* a, const FILETIME* b) { return a->lo < b->lo ? -1 : a->lo > b->lo; }
int g_ini_reads = 0;
bool g_ini_held = false;
FILE* _wfopen(const char* p, const wchar_t*) { return ++g_ini_reads, g_ini_held ? nullptr : fopen(p, "rb"); }
void Sleep(unsigned ms) { usleep(ms * 1000); }

std::vector<std::string> g_log;
void logf(const char* f, ...)
{
    char b[2048];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    g_log.push_back(b);
}
int said(const char* s) { return int(std::count_if(g_log.begin(), g_log.end(), [&](const auto& l) { return l.find(s) != l.npos; })); }

double g_now = 1000;
uintptr_t g_base = 0;
fs::path g_dir;
#define MM_BASE L"modmee"

bool safe_read(uintptr_t a, void* out, size_t n)  // (never faults: the kernel copies)
{
    iovec l{out, n}, r{reinterpret_cast<void*>(a), n};
    return process_vm_readv(getpid(), &l, 1, &r, 1, 0) == ssize_t(n);
}
template <class T>
bool rd(uintptr_t a, T& out) { return safe_read(a, &out, sizeof out); }
struct Site {
    uint32_t rva;
    std::vector<uint8_t> bytes;
};
bool site_ok(const Site& s)
{
    std::vector<uint8_t> b(s.bytes.size());
    return safe_read(g_base + s.rva, b.data(), b.size()) && b == s.bytes;
}

struct Item {
    uint32_t h = 0, v = 0;
    bool operator==(const Item&) const = default;
    bool operator<(const Item& o) const { return h != o.h ? h < o.h : v < o.v; }
};
constexpr uint32_t WD_BASE = BASE;
std::unordered_map<uint32_t, uint32_t> g_wd_slot;
std::unordered_map<uint32_t, int> g_wd_slot_kind;
std::map<int, int> g_wd_kind_slots;
bool g_wd_slots_done = false, g_wd_extra_done = false;
uint32_t wd_slot(uint32_t h)
{
    const auto it = g_wd_slot.find(h);
    return it == g_wd_slot.end() ? 0 : it->second;
}
bool wd_one_piece_base(int kind) { return kind == 8 || kind == 9 || kind == 29; }

// the game's pieces of this test: {piece, kind, place, lead}
constexpr uint32_t PLACE_VEST = 0xAC641C9A, PLACE_LEGS = 0x917311A8, PLACE_FEET = 0xD7C6BADD;
constexpr uint32_t JASON_PANTS = 0x1301, JASON_SHOES = 0x1401, JASON_OVERALL = 0x1201, JASON_VEST = 0x1501, LUCIA_PANTS = 0x2301, LUCIA_DRESS = 0x2201, LUCIA_BRA = 0x2401,
                   LUCIA_CAP = 0x2501, LUCIA_VEST = 0x2601, HAIR = 0x7001, DONOR = 0x9001, COAT = 0x9002;
struct GamePiece {
    uint32_t h;
    int kind;
    uint32_t place;
    int lead;  // whose wardrobe menu has it (3: both, 0: none)
};
constexpr GamePiece PIECES[] = {
    {BOTH_TEE, 0, PLACE_TOP, 3},        {JASON_SHIRT, 1, PLACE_TOP, 1},    {JASON_TEE, 0, PLACE_TOP, 1},    {LUCIA_TEE, 0, PLACE_TOP, 2},
    {JASON_CAP, 17, PLACE_HAT, 1},      {JASON_PANTS, 10, PLACE_LEGS, 1},  {JASON_SHOES, 15, PLACE_FEET, 1}, {JASON_OVERALL, 9, PLACE_TOP, 1},
    {JASON_VEST, 5, PLACE_VEST, 1},     {LUCIA_PANTS, 10, PLACE_LEGS, 2},  {LUCIA_DRESS, 8, PLACE_TOP, 2},  {LUCIA_BRA, 6, 0x77, 2},
    {LUCIA_CAP, 17, PLACE_HAT, 2},      {LUCIA_VEST, 5, PLACE_VEST, 2},    {HAIR, 31, 0x99, 0},             {DONOR, 0, PLACE_TOP, 0},
    {COAT, 4, 0x88, 0},
};
namespace wd {
struct Piece {
    uint32_t h;
    uint16_t cat;
};
}  // namespace wd
const wd::Piece* wd_find(uint32_t h)
{
    static wd::Piece p;
    for (const auto& x : PIECES)
        if (x.h == h)
            return p = {h, uint16_t(x.kind)}, &p;
    return nullptr;
}
std::string wd_names(const std::vector<uint32_t>& v) { return v.size() == 1 && v[0] == JASON_SHIRT ? "Striped shirt" : "~s~A cap"; }

namespace vise {
struct NativeCall {
    std::vector<uint64_t> a;
    uint64_t r = 0;
    void push_u64(uint64_t v) { a.push_back(v); }
    void push_u32(uint32_t v) { a.push_back(v); }
    uint64_t return_u64() const { return r; }
    bool return_bool() const { return r & 0xFF; }
};
}  // namespace vise

// ---- the game ----------------------------------------------------------------------------------------------------------------
constexpr uint32_t WHO[3] = {0, vw::WHO_JASON, vw::WHO_LUCIA}, KEY[3] = {0, 0x9D26590D, 0xEBB951C3};
struct Save {  // what a save file holds, shared by the processes of one scenario
    uint32_t n_owned[3], n_pieces[3];
    vw::Pair owned[3][64];  // {item, slot}
    vw::Pair pieces[3][64];
    bool ours_seen;  // a piece of Modmee's was in it once
};
Save* g_save = nullptr;

struct Record {  // the game's entry of a piece, the fields that are read
    alignas(8) uint8_t b[0x58]{};
    std::vector<uint8_t> states;
    Record() = default;
    Record(uint32_t h, uint32_t place, std::vector<uint32_t> state)
    {
        states.resize(state.size() * 0xB8);
        for (size_t i = 0; i < state.size(); ++i)
            memcpy(&states[i * 0xB8], &state[i], 4);
        const uint32_t n = uint32_t(state.size());
        const uint8_t* p = states.data();
        memcpy(b, &h, 4), memcpy(b + 0x0C, &n, 4), memcpy(b + 0x10, &p, 8), memcpy(b + 0x18, &place, 4);
    }
};
struct Game {
    Fake vise;
    std::map<uint32_t, std::unique_ptr<Record>> list;  // the clothing list
    std::map<uint32_t, uint32_t> place;
    std::vector<Item> stored[3], body[3];
    int lead = 1;
    int natives = 0, dresses = 0, copies = 0, captures = 0;
    bool own_clothes_only = false;     // the game dresses the lead from the stored outfit again after each put-on
    bool dress_refused = false, copy_refused = false;
    bool bad_copy = false;             // the save's copy points nowhere for Lucia (its second part)
    int room = 74;
    std::vector<Item> want;            // a put-on under way
    std::vector<std::vector<uint8_t>> tables;  // the item sets in memory (old ones stay: a new one gets a new address)
    void sets(bool fresh = false);
    void save();
    void load();
    void wear(uint32_t item);
    void dressed_as_stored() { body[lead] = stored[lead], seen(); }  // the game puts the stored outfit on
    void take_off(uint32_t item) { std::erase_if(stored[lead], [&](const Item& i) { return i.h == item; }), body[lead] = stored[lead], seen(); }
    void seen();
    void frame();
    bool wears(uint32_t h) const { return std::any_of(body[lead].begin(), body[lead].end(), [&](const Item& i) { return i.h == h; }); }
    bool keeps(uint32_t h) const { return std::any_of(stored[lead].begin(), stored[lead].end(), [&](const Item& i) { return i.h == h; }); }
};
Game* g_game = nullptr;

struct Block {
    const void* p;
    uint64_t n;
};
void Game::sets(bool fresh)  // the item sets of both wardrobe menus: db +0x10 records of 0x28, own entries (0x18 each) at +0x18
{
    static uint8_t* db = nullptr;
    const auto room_for = [&](size_t n) { return tables.emplace_back(n + 8).data(); };
    if (!db || fresh)
        db = room_for(0x20);
    uint8_t* const recs = room_for(3 * 0x28);
    const uint32_t name[3] = {0x11223344, vw::SET_JASON, vw::SET_LUCIA};
    for (int l = 0; l < 3; ++l) {
        const auto& m = vise.menu[l];
        uint8_t *const e = room_for(m.size() * 0x18), *const r = recs + l * 0x28;
        for (size_t i = 0; i < m.size(); ++i)
            memcpy(e + i * 0x18, &m[i], 4);
        const Block own{e, m.size()};
        memcpy(r, &name[l], 4), memcpy(r + 0x18, &own, 16);
    }
    const Block all{recs, 3};
    memcpy(db + 0x10, &all, 16);
    memcpy(reinterpret_cast<void*>(g_base + 0x0ABB8E50), &db, 8);
}

std::atomic<uint32_t> g_outfit_epoch{0}, g_gt_seen_seq{0};
uint32_t g_load_over_gen = 0, g_who_played = 0;
uintptr_t g_player = 0x10000;
struct Ped {
    int h = 0;
    bool valid() const { return h != 0; }
};
Ped real_player_ped() { return {g_game->lead}; }
uintptr_t real_player_ptr() { return g_player; }
int g_fresh_asked = 0;
bool who_fresh() { return ++g_fresh_asked, true; }
struct {
    bool on = false;
} g_subj;
bool g_bs_on = false, g_stack_clothes = true, g_dress_soft = false;
struct {
    bool additem = true;
} g_cfg;
FILETIME g_cfg_time;
std::map<std::string, std::string> g_ini_wait;
std::vector<Item> capture(Ped p) { return ++g_game->captures, g_game->body[p.h]; }
bool dress(Ped, const std::vector<Item>& v, const char*)
{
    CHECK(g_dress_soft);
    ++g_game->dresses;
    if (g_game->dress_refused)
        return false;
    g_game->want = v;
    return true;
}
std::vector<Item> orig_sorted(std::vector<Item> v) { return std::sort(v.begin(), v.end()), v; }
int lead_of(uint32_t who) { return who == WHO[1] ? 1 : who == WHO[2] ? 2 : 0; }
uint32_t orig_active_key(uint32_t who) { return KEY[lead_of(who)]; }
std::vector<Item> orig_stored(uint32_t who, uint32_t key) { return key && key == orig_active_key(who) ? g_game->stored[lead_of(who)] : std::vector<Item>{}; }
bool g_orig_busy = false;
bool orig_busy() { return g_orig_busy; }
std::map<uint32_t, std::vector<Item>> g_collections;
struct OrigCollection {
    uint32_t id = uint32_t(g_collections.size()) + 1;
    OrigCollection() { g_collections[id]; }
    bool build(const std::vector<Item>& v)
    {
        for (const auto& i : v)
            if (!g_game->list.count(i.h))
                return false;
        return g_collections[id] = v, !v.empty();
    }
};
bool call(uint64_t hash, vise::NativeCall& nc)
{
    CHECK(hash == 0xFE3B247C095DE5E5ULL && nc.a.size() == 3);
    ++g_game->copies;
    const int l = lead_of(uint32_t(nc.a[0]));
    if (!l || nc.a[2] != KEY[l])
        return false;
    if (!g_game->copy_refused)
        g_game->stored[l] = g_game->body[l] = g_collections[uint32_t(nc.a[1])];
    else if (g_game->copies == 1)  // half of it arrives
        g_game->stored[l].pop_back();
    else
        g_game->stored[l] = g_game->body[l] = g_collections[uint32_t(nc.a[1])];
    nc.r = 0x7700000000000000ull | (g_game->copies != 1 || !g_game->copy_refused);
    return true;
}
struct {
    int invoke_native(uint64_t h, vise::NativeCall& nc)
    {
        ++g_game->natives;
        int64_t v = 0;
        const auto a = g_game->vise.native(h, nc.a.data(), uint32_t(nc.a.size()), v);
        nc.r = h == vw::ITEM_INFO_FIND ? uint64_t(v) : 0xDEADBEEF00000000ull | uint32_t(v);  // (an int result: the upper half is not set)
        if (h == vw::ITEM_SET_ADD_LIKE && v > 0)  // (a list has changed)
            g_game->sets();
        return a == vw::Env::Ok ? 0 : a == vw::Env::NoSuch ? 6 : 1;
    }
} g_host;

namespace ai {
struct Added {
    std::string name, label;
    uint32_t kit = 0, donor = 0, place = 0, v = 0;
    int kind = -1;
    bool in_cat = false;
};
std::vector<Added> g_items;
std::string g_add_why, g_next_why;
int g_adds = 0;
fs::path plan_dir(const std::string& a) { return mgs::from_u8(a); }
// garment_ahead.inc (tests/puton_steps.py): a kit is ready after g_not_ready more questions
namespace ahead {
int g_not_ready = 0, g_wants = 0;
bool want(const fs::path&, uint32_t) { return ++g_wants, g_not_ready <= 0 || g_not_ready-- <= 0; }
}  // namespace ahead
const Added* added(uint32_t kit)
{
    for (const auto& a : g_items)
        if (a.kit == kit)
            return &a;
    return nullptr;
}
struct Lock {
    bool held = true;
};
struct Cat {};
bool cat_read(Cat&) { return true; }
uintptr_t cat_find(const Cat&, uint32_t h)
{
    const auto it = g_game->list.find(h);
    return it == g_game->list.end() ? 0 : reinterpret_cast<uintptr_t>(it->second->b);
}
void add(const std::string& folder, int, bool)  // the kit's manifest of this test: "<kind> <place>"
{
    ++g_adds;
    if (!g_next_why.empty())
        return g_add_why = std::exchange(g_next_why, {}), void();
    const fs::path dir = mgs::from_u8(folder);
    const std::string kit = mgs::u8(dir.filename()).substr(8), text = mgs::read_text(dir / "manifest.txt", 4096);
    const uint32_t item = mgs::joaat("modmee_imp_" + kit + (folder.find("lucia") != folder.npos ? "_f" : "_m"));
    if (int(g_items.size()) >= g_game->room)
        return g_add_why = kit + ": no host passed (see the gates line; add hosts to kit\\additem-hosts.txt)", void();
    Added a;
    a.name = "modmee_imp_" + kit, a.label = kit, a.kit = item, a.donor = DONOR, a.v = 0x5A5A, a.in_cat = true;
    sscanf(text.c_str(), "%d %x", &a.kind, &a.place);
    g_game->list[item] = std::make_unique<Record>(item, a.place, std::vector<uint32_t>{a.v});
    g_game->place[item] = g_wd_slot[item] = a.place;
    for (auto& x : g_items)
        if (x.kit == item)
            return x = a, void();
    g_items.push_back(a);
}
}  // namespace ai
namespace imp {
bool g_known = true;
bool build_ok(std::string& why) { return g_known || (why = "1.0.3.0 is not known", false); }
}  // namespace imp
namespace iu {
bool g_busy = false;
bool busy(std::string& why) { return g_busy && (why = "busy", true); }
}  // namespace iu
namespace gstudio {
struct Worn {
    uint32_t item = 0;
    std::array<uint32_t, 8> colours{};
    int regions = 0;
    uint32_t block = 0;
    int tries = 0;
    double next = 0, check = 0;
    std::string label;
    int lead = 0;
};
std::vector<Worn> g_worn;
struct {
    fs::path plugins() const { return g_dir; }
    int lead() const { return g_game->lead; }
} g_host;
uint32_t item_of(const mgs::lib::Entry& e) { return mgs::joaat("modmee_imp_" + e.kit_name + "_" + (e.sex == 2 ? "f" : "m")); }
const char* g_way = nullptr;
const char* put_on_its_way(uint32_t, bool&) { return g_way; }
}  // namespace gstudio
namespace mgs::ui {
enum class Page { Home, Fit };
}
namespace gstudio {
struct {
    mgs::ui::Page page = mgs::ui::Page::Home;
} g_studio;
}  // namespace gstudio

struct CcRow {
    int kind = 0;
    std::string text, value;
    int act = 0, arg = 0;
    bool on = false;
};
struct CcView {
    std::vector<CcRow> rows;
};
constexpr int P_WD = -7;
struct {
    bool open = false;
    int page = P_WD - 3;
} g_cc;
std::string g_cc_note;
void cc_row(CcView& v, int kind, const std::string& text, int act = 0, int arg = 0, const std::string& value = {}, bool on = false)
{
    v.rows.push_back(CcRow{kind, text, value, act, arg, on});
}
fs::path ini() { return g_dir / "modmee.ini"; }
void ini_set(const char* key, const std::string& value)
{
    std::string t;
    try {
        t = mgs::read_text(ini(), 1 << 20);
    } catch (const mgs::Error&) {
    }
    mgs::write_text_atomic(ini(), t + key + "=" + value + "\n");
    ++g_cfg_time.lo;
}

// vise_wardrobe.inc keeps these two behind #ifdef _WIN32: Windows' guard against a fault (a signal here, which leaves the
// function in the same way), and its write to a read-only page
namespace vw {
void save_patch(uintptr_t self, volatile bool& noting);
void save_patch_failed(bool noting);
sigjmp_buf g_out;
bool g_entry_refused = false;
void save_patch_guarded(uintptr_t self)
{
    volatile bool noting = false;
    struct sigaction mine{}, before{};
    mine.sa_handler = [](int) { siglongjmp(g_out, 1); };
    sigemptyset(&mine.sa_mask);
    sigaction(SIGSEGV, &mine, &before);
    if (!sigsetjmp(g_out, 1))
        save_patch(self, noting);
    else
        save_patch_failed(noting);
    sigaction(SIGSEGV, &before, nullptr);
}
bool entry_swap(uintptr_t at, uintptr_t was, uintptr_t now)
{
    auto& e = *reinterpret_cast<uintptr_t*>(at);
    return !g_entry_refused && e == was && (e = now, true);
}
}  // namespace vw
#include "vise_wardrobe.inc"

// ---- the save's writer and the loads ------------------------------------------------------------------------------------------
struct Copy {  // the save's private copy of the stored outfits
    alignas(8) uint8_t self[0x40]{}, rec[3 * 0x130]{}, of[3 * 0x30]{};
    vw::Pair pairs[3][64];
};
uintptr_t writer(uintptr_t self, uintptr_t b, uintptr_t c, uintptr_t d)  // the game's 0x02882F40: fills the copy
{
    CHECK(b == 2 && c == 3 && d == 4);
    auto& k = *reinterpret_cast<Copy*>(self);
    const auto put = [](void* at, auto v) { memcpy(at, &v, sizeof v); };
    put(k.self + 0x10, uintptr_t(k.rec)), put(k.self + 0x18, uint16_t(2));
    for (int l = 1; l <= 2; ++l) {
        uint8_t *const r = k.rec + (l - 1) * 0x130, *const o = k.of + l * 0x30;
        const auto& v = g_game->stored[l];
        put(r, WHO[l]), put(r + 0x10, uintptr_t(o)), put(r + 0x18, uint16_t(1));
        put(o, KEY[l]), put(o + 0x08, uint32_t(64)), put(o + 0x0C, uint32_t(v.size())), put(o + 0x10, uintptr_t(k.pairs[l]));
        for (size_t i = 0; i < v.size(); ++i)
            k.pairs[l][i] = {v[i].h, v[i].v};
        if (l == 2 && g_game->bad_copy)
            put(o + 0x10, g_base + 0x10000);  // (a page nobody can read)
    }
    return 0x1234;
}
bool is_ours(uint32_t h) { return ai::added(h) || g_game->vise.mod.count(h); }
void Game::save()
{
    static Copy k;
    k = {};
    const auto f = *reinterpret_cast<vw::SaveFn*>(g_base + vw::RVA_SAVE_OUTFITS_SLOT);
    SAME(double(f(reinterpret_cast<uintptr_t>(&k), 2, 3, 4)), double(0x1234));
    for (int l = 1; l <= 2; ++l) {
        uint32_t n = 0;
        memcpy(&n, k.of + l * 0x30 + 0x0C, 4);
        g_save->n_pieces[l] = n;
        for (uint32_t i = 0; i < n; ++i)
            g_save->pieces[l][i] = k.pairs[l][i], g_save->ours_seen |= ai::added(k.pairs[l][i].item) != nullptr;
        g_save->n_owned[l] = 0;
        for (const auto& [item, slot] : vise.owned[l])
            g_save->owned[l][g_save->n_owned[l]++] = {item, slot};
    }
}
void Game::load()
{
    for (int l = 1; l <= 2; ++l) {
        stored[l].clear(), vise.owned[l].clear();
        for (uint32_t i = 0; i < g_save->n_pieces[l]; ++i)  // a piece the clothing list does not have is left out
            if (list.count(g_save->pieces[l][i].item))
                stored[l].push_back({g_save->pieces[l][i].item, g_save->pieces[l][i].state});
        for (uint32_t i = 0; i < g_save->n_owned[l]; ++i)  // an item nobody has a record for is dropped
            if (vise.records.count(g_save->owned[l][i].item) || vise.mod.count(g_save->owned[l][i].item))
                vise.owned[l][g_save->owned[l][i].item] = g_save->owned[l][i].state;
        body[l] = stored[l];
    }
    vise.reload();
    sets(true);
    ++g_outfit_epoch, ++g_load_over_gen, g_player += 0x1000;
}
void Game::seen() { ++g_gt_seen_seq; }
void Game::wear(uint32_t item)  // chosen in the game's wardrobe: only what is owned, listed and drawn
{
    const auto rec = list.find(item);
    CHECK(rec != list.end() && vise.owned[lead].count(item) == 1 && std::count(vise.menu[lead].begin(), vise.menu[lead].end(), item) == 1);
    if (rec == list.end())
        return;
    uint32_t state = 0;
    memcpy(&state, rec->second->states.data(), 4);
    std::erase_if(stored[lead], [&](const Item& i) { return place[i.h] == place[item]; });
    stored[lead].push_back({item, state});
    body[lead] = stored[lead];
    seen();
}
void Game::frame()
{
    g_who_played = WHO[lead], vise.played = lead;
    if (!want.empty()) {
        const auto v = std::exchange(want, {});
        if (std::all_of(v.begin(), v.end(), [&](const Item& i) { return list.count(i.h); }))
            body[lead] = v;
        if (own_clothes_only)
            body[lead] = stored[lead], seen();
    }
}

// one start of the game, with or without Modmee
struct Start {
    Game game;
    bool modmee;
    explicit Start(bool with_modmee = true) : modmee(with_modmee)
    {
        g_game = &game;
        for (auto& m : game.vise.menu)
            m.clear();
        game.vise.records.clear();
        for (const auto& p : PIECES) {
            game.list[p.h] = std::make_unique<Record>(p.h, p.place, p.h == JASON_SHIRT ? std::vector<uint32_t>{0x31, BASE} : std::vector<uint32_t>{BASE});
            game.place[p.h] = p.place;
            if (p.lead)
                game.vise.records[p.h] = uint32_t(p.kind);
            for (int l = 1; l <= 2; ++l)
                if (p.lead & l)
                    game.vise.menu[l].push_back(p.h);
            if (modmee)
                g_wd_slot[p.h] = p.place, g_wd_slot_kind.emplace(p.place, p.kind), g_wd_kind_slots[p.kind] = 1;
        }
        g_wd_slots_done = g_wd_extra_done = true;
        // the exe's pages that are used
        const size_t size = 0x0AC00000;
        void* const m = mmap(nullptr, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        CHECK(m != MAP_FAILED);
        g_base = reinterpret_cast<uintptr_t>(m);
        for (const uint32_t rva : {vw::RVA_SAVE_OUTFITS, vw::RVA_SAVE_OUTFITS_SLOT, 0x0ABB8E50u})
            CHECK(!mprotect(reinterpret_cast<void*>((g_base + rva) & ~uintptr_t(4095)), 4096, PROT_READ | PROT_WRITE | (rva == vw::RVA_SAVE_OUTFITS ? PROT_EXEC : 0)));
        uint8_t code[64], *c = code;
        for (const uint8_t b : vw::SAVE_OUTFITS.bytes)
            *c++ = b;
        for (const uint8_t b : {0x48, 0x81, 0xC4, 0x98, 0x03, 0, 0, 0x5B, 0x5D, 0x5F, 0x5E, 0x41, 0x5C, 0x41, 0x5D, 0x41, 0x5E, 0x41, 0x5F, 0x48, 0xB8})  // undone again
            *c++ = b;
        const uintptr_t to = reinterpret_cast<uintptr_t>(&writer);
        memcpy(c, &to, 8), c += 8, *c++ = 0xFF, *c++ = 0xE0;  // and on to writer
        memcpy(reinterpret_cast<void*>(g_base + vw::RVA_SAVE_OUTFITS), code, size_t(c - code));
        entry() = g_base + vw::RVA_SAVE_OUTFITS;
        game.load();
        g_cfg_time.lo = fs::exists(ini());  // (plugin.cpp: the time of modmee.ini, 0 without one)
    }
    static uintptr_t& entry() { return *reinterpret_cast<uintptr_t*>(g_base + vw::RVA_SAVE_OUTFITS_SLOT); }
    void run(double seconds, bool read = true)  // 20 frames a second
    {
        for (const double end = g_now + seconds; g_now < end;) {
            g_now += 0.05;
            game.frame();
            if (modmee)
                vw_tick();
            for (int i = 0; i < 50000 && read && vw::g_reader.th.joinable() && !vw::g_reader.done; ++i)
                usleep(200);  // (the garments are read in real time)
        }
    }
    static CcView rows()
    {
        CcView v;
        cc_row(v, 2, "Custom clothing");
        cc_row(v, 0, "Import a garment file", 2301);
        cc_row(v, 2, "Saved for Jason");
        cc_row(v, 6, "a garment", 2302);
        vw_rows(v);
        return v;
    }
    static void press(int chip = -1)
    {
        const CcView v = rows();
        CHECK(v.rows.size() == 6);
        CHECK(vw_press(v.rows[2], chip));
        CHECK(!vw_press(v.rows[1], chip));
    }
    static std::string text() { return rows().rows[3].text; }
    void close_f5(double before = 1)
    {
        g_cc.open = true;
        run(before);
        g_cc.open = false;
    }
};

// a garment as F5 saves it (the real library reads it): kind and place are what the test's add() takes
uint32_t garment(int sex, const std::string& label, const std::string& kit, int kind, uint32_t place, uint64_t created = 1000, int regions = 1)
{
    const std::string id = "g-" + kit;
    const fs::path dir = mgs::lib::lead_dir(g_dir, sex) / id;
    fs::create_directories(dir / ("additem-" + kit));
    char m[64];
    snprintf(m, sizeof m, "%d %08x\n", kind, place);
    mgs::write_text_atomic(dir / ("additem-" + kit) / "manifest.txt", m);
    mgs::Fitted f;
    f.sex = sex;
    for (int i = 0; i < regions; ++i)
        f.colours.push_back({uint8_t(0x10 + i), 0x20, 0x30}), f.auto_colours.push_back({0, 0, 0}), f.region_area.push_back(1);
    const auto fit = mgs::mgf_write(f);
    mgs::write_file_atomic(dir / "fit.mgf", fit);
    mgs::write_text_atomic(dir / "plan.txt", "a plan\n");
    mgs::lib::Entry e;
    e.id = id, e.label = label, e.sex = sex, e.source_name = "a.glb", e.source_sha256 = e.plan_sha256 = std::string(64, 'a');
    e.fit_sha256 = mgs::sha256_hex(fit), e.regions = regions, e.created = created, e.kit_name = kit, e.kit_manifest_sha256 = mgs::sha256_hex(std::string(m));
    mgs::write_text_atomic(dir / "entry.txt", mgs::lib::entry_text(e));
    return gstudio::item_of(e);
}
void remove_garment(int sex, const std::string& kit) { fs::remove_all(mgs::lib::lead_dir(g_dir, sex) / ("g-" + kit)); }
uint32_t item(int sex, const std::string& kit) { return mgs::joaat("modmee_imp_" + kit + (sex == 2 ? "_f" : "_m")); }

std::vector<uint32_t> saved(int lead)
{
    std::vector<uint32_t> v;
    for (uint32_t i = 0; i < g_save->n_pieces[lead]; ++i)
        v.push_back(g_save->pieces[lead][i].item);
    return std::sort(v.begin(), v.end()), v;
}
using V = std::vector<uint32_t>;
std::string say(const V& v)
{
    std::string s;
    char b[16];
    for (const uint32_t x : v)
        snprintf(b, sizeof b, " %x", x), s += b;
    return s;
}
V sorted(V v) { return std::sort(v.begin(), v.end()), v; }

template <class F>
void start(const char* what, F&& f)  // a start of the game in a process of its own
{
    fflush(stdout);
    const pid_t p = fork();
    if (!p) {
        g_bad = 0;
        f();
        if (g_bad) {
            printf("  in: %s\n", what);
            for (const auto& l : g_log)
                printf("    | %s\n", l.c_str());
        }
        fflush(stdout);
        _exit(g_bad ? 1 : 0);
    }
    int st = 0;
    waitpid(p, &st, 0);
    if (st)
        printf("  %s: %s %d\n", what, WIFSIGNALED(st) ? "signal" : "ended with", WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st)), ++g_bad;
}
void fresh()  // a new save and no files: a lead owns the whole own list, not what is in both
{
    fs::remove_all(g_dir);
    fs::create_directories(g_dir);
    mgs::write_text_atomic(ini(), "height=1.05\r\n");
    *g_save = {};
    for (const auto& p : PIECES)
        if (p.lead == 1 || p.lead == 2)
            g_save->owned[p.lead][g_save->n_owned[p.lead]++] = {p.h, 0x50 + p.h};
    const auto wear = [](int l, std::initializer_list<uint32_t> v) {
        for (const uint32_t h : v)
            g_save->pieces[l][g_save->n_pieces[l]++] = {h, BASE};
    };
    wear(1, {JASON_SHIRT, JASON_PANTS, JASON_SHOES, HAIR});
    wear(2, {LUCIA_TEE, LUCIA_PANTS, HAIR});
}
constexpr size_t JASON_OWNS = 7;
std::string memory_text()
{
    try {
        return mgs::read_text(g_dir / "modmee_game_wardrobe.txt", 1 << 20);
    } catch (const mgs::Error&) {
        return {};
    }
}

// ---- the scenarios --------------------------------------------------------------------------------------------------------------

void off()
{
    fresh();
    garment(1, "Blue shirt", "blue", 0, PLACE_TOP);
    start("off: nothing at all", [] {
        Start s;
        s.run(600);
        SAME(double(s.game.natives + s.game.dresses + s.game.captures + ai::g_adds + g_fresh_asked), 0.0);
        CHECK(s.entry() == g_base + vw::RVA_SAVE_OUTFITS && g_log.empty() && !vw::g_reader.th.joinable() && g_ini_reads == 1);
        s.game.save();
        CHECK(memory_text().empty());
        SAME(s.text(), "Experimental. Adds your saved garments, with their names, to the wardrobe at home. The game saves these items with your progress.");
        const auto v = s.rows();
        CHECK(v.rows[2].kind == 7 && v.rows[2].value == "10" && !v.rows[2].on && v.rows[4].text == "Saved for Jason" && v.rows[5].kind == 6);
        SAME(v.rows[2].text, std::string("Show my imported clothes in the game's wardrobe\x1f" "Off|On"));
        g_cc.page = -22;  // the Models page draws the same rows
        CcView m;
        cc_row(m, 2, "Saved for Jason");
        vw_rows(m);
        CHECK(m.rows.size() == 1);
        g_cc.page = P_WD - 3;
        gstudio::g_studio.page = mgs::ui::Page::Fit;
        vw_rows(m);
        gstudio::g_studio.page = mgs::ui::Page::Home;
        CcView nobody;
        cc_row(nobody, 4, "Open this on Lucia or Jason in free roam.");
        vw_rows(nobody);
        CHECK(m.rows.size() == 1 && nobody.rows.size() == 1);
        vw_shutdown();
        CHECK(s.entry() == g_base + vw::RVA_SAVE_OUTFITS);
    });
    start("off: no modmee.ini", [] {
        fs::remove(ini());
        Start s;
        s.run(60);
        CHECK(g_ini_reads == 0 && s.game.natives == 0 && g_log.empty());
        s.press();  // the switch makes one
        s.run(60);
        CHECK(s.game.vise.mod.size() == 1 && g_ini_reads == 1);
    });
    fresh();
    start("off: an ini that says nothing, or 0, or is held by another program", [] {
        mgs::write_text_atomic(ini(), "game_wardrobe=0\ngame_wardrobe_back=2\n");
        g_ini_held = true;
        Start s;
        s.run(10);
        CHECK(g_ini_reads >= 9 && g_ini_reads <= 12);
        g_ini_held = false;
        s.run(10);
        CHECK(s.game.natives == 0 && g_log.empty() && vw::g_set.back == 2);
    });
}

// the whole life: listed with its name, worn from the game's wardrobe, saved, back on after a load, gone without Modmee, back again
void life()
{
    fresh();
    const uint32_t blue = garment(1, "Blue shirt ~r~", "blue", 0, PLACE_TOP, 1000, 3), robe = garment(2, "Evening dress", "robe", 0, PLACE_TOP, 1001);
    start("switch on, worn, saved", [&] {
        Start s;
        s.run(1);
        g_cc.open = true;
        s.press();
        CHECK(vw::g_set.on && s.rows().rows[2].value == "01");
        SAME(g_cc_note, "Your saved garments go into the game's wardrobe when F5 is closed.");
        s.run(5);
        SAME(s.text(), "Close F5 to add your saved garments. The game saves these items with your progress.");
        CHECK(s.game.vise.mod.empty() && ai::g_adds == 0);
        g_cc.open = false;
        s.run(30);
        SAME(s.game.vise.names[blue], "Blue shirt -r-");
        CHECK(s.game.vise.owned[1].count(blue) && !s.game.vise.mod.count(robe) && !s.game.vise.owned[1].count(robe));
        SAME(s.game.vise.mod[blue], uint32_t(JASON_SHIRT));
        CHECK(std::count(s.game.vise.menu[1].begin(), s.game.vise.menu[1].end(), blue) == 1 && !std::count(s.game.vise.menu[2].begin(), s.game.vise.menu[2].end(), blue));
        SAME(s.text(), "1 of 1 garment in Jason's wardrobe. The game saves these items with your progress.");
        SAME(said("game wardrobe: listed 'Blue shirt -r-' ("), 1);
        SAME(said(") for Jason like 00001002 'Striped shirt', slot "), 1);
        CHECK(s.entry() != g_base + vw::RVA_SAVE_OUTFITS);
        s.game.save();  // nothing of ours is worn: the save is as the game writes it
        CHECK(saved(1) == sorted({JASON_SHIRT, JASON_PANTS, JASON_SHOES, HAIR}) && memory_text().empty());
        s.run(1);
        s.game.save();  // (said once)
        s.game.wear(blue);
        s.run(3);
        SAME(said("game wardrobe: save: 2 outfit(s) looked through, no imported piece in them"), 1);
        SAME(said("game wardrobe: Jason wears 'Blue shirt -r-' ("), 1);
        CHECK(gstudio::g_worn.size() == 1 && gstudio::g_worn[0].item == blue && gstudio::g_worn[0].regions == 3 && gstudio::g_worn[0].colours[2] == 0x122030);
        s.game.save();
        SAME(say(saved(1)), say(sorted({JASON_SHIRT, JASON_PANTS, JASON_SHOES, HAIR})));  // the shirt stands in for ours
        CHECK(s.game.keeps(blue) && s.game.wears(blue));                                 // and nobody was touched
        s.run(1);
        CHECK(memory_text().find("ours") != std::string::npos);
        SAME(said("save: 1 imported piece(s) in 1 outfit(s) are saved as game clothes (0 left out)"), 1);
        // Lucia
        CHECK(vw::steady_lead() == 1);
        s.game.lead = 2, g_player += 8, s.game.frame();
        CHECK(vw::steady_lead() == 0);  // nothing in the first moments of a switch
        s.run(30);
        CHECK(vw::steady_lead() == 2);
        SAME(s.game.vise.names[robe], "Evening dress");
        CHECK(s.game.vise.owned[2].count(robe) && !s.game.vise.owned[1].count(robe) && !s.game.vise.owned[2].count(blue));
        s.game.save();
        vw_shutdown();
        CHECK(s.entry() == g_base + vw::RVA_SAVE_OUTFITS);
    });
    CHECK(!g_save->ours_seen);
    start("the next start: listed again and back on", [&] {
        Start s;
        CHECK(!s.game.vise.owned[1].count(blue) && s.game.wears(JASON_SHIRT));  // VISE has no record of it yet: the game dropped it
        s.run(40);
        CHECK(s.game.vise.owned[1].count(blue) && s.game.wears(blue) && !s.game.wears(JASON_SHIRT) && s.game.wears(JASON_PANTS) && s.game.dresses == 1);
        CHECK(s.game.keeps(JASON_SHIRT) && !s.game.keeps(blue) && s.game.copies == 0);  // on the body only
        SAME(said("game wardrobe: 'Blue shirt -r-' ("), 1);
        SAME(said("is back on Jason"), 1);
        CHECK(!gstudio::g_worn.empty() && gstudio::g_worn[0].item == blue && gstudio::g_worn[0].check > 0);
        const std::string was = memory_text();
        s.game.save();
        s.run(1);
        SAME(memory_text(), was);  // it is still worn: a save of the same evening keeps the note
        // the game dresses him from the stored outfit (a door, a cutscene): once more
        s.game.body[1] = s.game.stored[1], s.game.seen();
        s.run(10);
        CHECK(s.game.wears(blue) && s.game.dresses == 2);
        const int d = s.game.dresses, n = s.game.natives, c = s.game.captures, w = g_fresh_asked;
        s.run(300);
        CHECK(s.game.dresses == d && s.game.natives == n && s.game.captures == c && g_fresh_asked == w);  // nothing is done over and over
    });
    start("a start without Modmee: whole game clothes, and the save is fine", [&] {
        Start s(false);
        CHECK(s.game.wears(JASON_SHIRT) && s.game.wears(JASON_PANTS) && s.game.stored[1].size() == 4 && !s.game.vise.owned[1].count(blue));
        s.run(5);
        s.game.save();
    });
    start("Modmee again: the same outfit, so it goes back on", [&] {
        Start s;
        s.run(40);
        CHECK(s.game.wears(blue));
        s.game.wear(JASON_TEE);  // the player takes something else, and the game saves at once
        s.game.save();
        s.run(0.1);
        CHECK(memory_text().find("ours") == std::string::npos);
        s.run(5);
        CHECK(!s.game.wears(blue));
        s.game.wear(blue);  // and it again, this time from the menu, with a load after that
        s.run(3);
        s.game.save();
        s.run(1);
        s.game.load();
        CHECK(s.game.wears(JASON_SHIRT));
        s.run(40);
        CHECK(s.game.wears(blue) && s.game.vise.owned[1].count(blue) && said("is back on Jason") == 2);
    });
    start("another outfit was saved without Modmee: nothing goes on by itself", [&] {
        Start s(false);
        s.game.wear(JASON_TEE);
        s.game.save();
    });
    start("then with Modmee", [&] {
        Start s;
        s.run(40);
        CHECK(s.game.wears(JASON_TEE) && !s.game.wears(blue) && s.game.dresses == 0 && said("not the one of the last save") == 1);
        CHECK(s.game.vise.owned[1].count(blue));
    });
    CHECK(!g_save->ours_seen);
}

// taken out again: the switch, a removed garment, a renamed one
void out_again()
{
    fresh();
    const uint32_t blue = garment(1, "Blue shirt", "blue", 0, PLACE_TOP), cap = garment(1, "Cap", "cap", 17, PLACE_HAT, 1001);
    start("switched off while it is worn", [&] {
        mgs::write_text_atomic(ini(), "game_wardrobe=1\n");
        Start s;
        s.run(40);
        CHECK(s.game.vise.owned[1].count(blue) && s.game.vise.owned[1].count(cap));
        s.game.wear(blue), s.game.wear(cap);
        g_cc.open = true;
        s.press(0);
        CHECK(!vw::g_set.on);
        SAME(g_cc_note, "Nothing more goes into the game's wardrobe.");
        SAME(s.text(), "Off. What is in the wardrobe already leaves it when the game starts again. The game saves these items with your progress.");
        g_cc.open = false;
        const int n = s.game.natives;
        s.run(60);
        CHECK(s.game.natives == n);
        s.game.save();  // still protected
        SAME(say(saved(1)), say(sorted({JASON_SHIRT, JASON_PANTS, JASON_SHOES, HAIR})));
        s.run(1);
        SAME(said("1 outfit(s) are saved as game clothes (1 left out)"), 1);
        CHECK(mgs::ref::ini_value(mgs::read_text(ini(), 1 << 20), "game_wardrobe") == "0");
    });
    start("the next start: gone", [&] {
        Start s;
        s.run(60);
        CHECK(s.game.natives == 0 && !s.game.vise.owned[1].count(blue) && s.game.wears(JASON_SHIRT) && s.game.dresses == 0);
        CHECK(!std::count(s.game.vise.menu[1].begin(), s.game.vise.menu[1].end(), blue));
        s.press(1);
        s.run(60);  // on again: what was worn at that save goes back on, the cap too (nothing is on his head)
        CHECK(s.game.wears(blue) && s.game.wears(cap) && s.game.dresses == 1);
    });
    start("renamed and removed in F5", [&] {
        Start s;
        s.run(40);
        CHECK(s.game.vise.names[blue] == "Blue shirt" && s.game.wears(cap));
        garment(1, "Sky shirt", "blue", 0, PLACE_TOP);
        remove_garment(1, "cap");
        s.close_f5();
        s.run(40);
        SAME(s.game.vise.names[blue], "Sky shirt");
        SAME(s.game.vise.names[cap], "Cap (removed)");
        SAME(s.text(), "1 of 1 garment in Jason's wardrobe. The game saves these items with your progress.");
        const uint32_t second = garment(1, "Second", "second", 1, PLACE_TOP, 1002);
        s.close_f5();
        s.run(40);
        CHECK(s.game.vise.owned[1].count(second) && s.game.vise.mod[second] == JASON_SHIRT);
        const int n = s.game.natives;
        s.close_f5();
        s.run(40);
        SAME(s.game.natives, n);  // nothing changed in F5: nothing is done
    });
    start("a removed garment is not listed any more", [&] {
        Start s;
        s.run(40);
        CHECK(!s.game.vise.owned[1].count(cap) && s.game.vise.owned[1].count(blue) && !s.game.wears(cap));
    });
    CHECK(!g_save->ours_seen);
}

// what cannot be done says so and changes nothing
void not_here()
{
    fresh();
    garment(1, "Blue shirt", "blue", 0, PLACE_TOP);
    mgs::write_text_atomic(ini(), "game_wardrobe=1\n");
    const auto nothing = [](Start& s) {
        CHECK(s.game.vise.mod.empty() && s.game.vise.owned[1].size() == JASON_OWNS && s.game.dresses == 0 && ai::g_adds == 0);
        const int n = s.game.natives;
        s.run(600);
        SAME(s.game.natives, n);
    };
    start("an older VISE", [&] {
        Start s;
        s.game.vise.old = true;
        s.run(20);
        SAME(s.text(), "Needs VISE 0.9.5 or newer.");
        SAME(said("off - this VISE does not have the functions"), 1);
        CHECK(s.entry() == g_base + vw::RVA_SAVE_OUTFITS);
        nothing(s);
        s.press(0), s.press(1);
        s.run(20);
        SAME(s.text(), "Needs VISE 0.9.5 or newer.");
        SAME(double(g_log.size()), 4.0);
    });
    start("another version of the game", [&] {
        Start s;
        imp::g_known = false;
        s.run(20);
        SAME(s.text(), "Not for this version of the game.");
        nothing(s);
        SAME(s.game.natives, 0);
    });
    start("the save's writer is not the known one", [&] {
        Start s;
        reinterpret_cast<uint8_t*>(g_base + vw::RVA_SAVE_OUTFITS)[3] ^= 1;
        s.run(20);
        SAME(s.text(), "Not possible here: the save cannot be protected.");
        nothing(s);
    });
    start("another mod is in front of the writer", [&] {
        Start s;
        s.entry() = reinterpret_cast<uintptr_t>(&writer);
        s.run(20);
        SAME(s.text(), "Not possible here: the save cannot be protected.");
        nothing(s);
        CHECK(s.entry() == reinterpret_cast<uintptr_t>(&writer));
    });
    start("the page cannot be written", [&] {
        Start s;
        vw::g_entry_refused = true;
        s.run(20);
        SAME(s.text(), "Not possible here: the save cannot be protected.");
        nothing(s);
    });
    start("the wardrobe is not read yet, Layered is off, busy", [&] {
        Start s;
        const char* const LINE = "game wardrobe: nothing goes in at the moment - ";  // (one for each reason, when it lasts)
        g_wd_slots_done = false;
        s.run(170);
        SAME(s.text(), "Getting ready. This takes about a minute after the game starts. The game saves these items with your progress.");
        CHECK(s.game.vise.mod.empty() && said(LINE) == 0);
        s.run(300);
        CHECK(said(LINE) == 1 && said("- Modmee has not read the game's pieces yet") == 1);
        g_wd_slots_done = true;
        const uintptr_t sets = std::exchange(*reinterpret_cast<uintptr_t*>(g_base + vw::RVA_ITEM_SETS), 0);
        s.run(80);
        CHECK(said(LINE) == 1);
        s.run(200);
        CHECK(said(LINE) == 2 && said("- the lists of the game's wardrobe menu cannot be read") == 1);
        *reinterpret_cast<uintptr_t*>(g_base + vw::RVA_ITEM_SETS) = sets;
        iu::g_busy = true;
        s.run(80);
        CHECK(s.game.vise.mod.empty() && said(LINE) == 2);
        s.run(200);
        CHECK(s.game.vise.mod.empty() && said(LINE) == 3 && said("- busy") == 1);
        g_stack_clothes = false;
        SAME(s.text(), "Needs Clothing fit: Layered.");
        g_stack_clothes = true, iu::g_busy = false;
        g_subj.on = true;  // somebody else is played or edited
        s.run(80);
        CHECK(s.game.vise.mod.empty() && said(LINE) == 3);
        s.run(200);
        CHECK(s.game.vise.mod.empty() && said(LINE) == 4 && said("- the played person is not Jason or Lucia as they are") == 1);
        g_subj.on = false;
        s.run(60);
        SAME(double(s.game.vise.mod.size()), 1.0);
        for (int i = 0; i < 20; ++i) {  // short waits do not add up
            iu::g_busy = true, ++g_outfit_epoch;
            s.run(20);
            iu::g_busy = false;
            s.run(20);
        }
        SAME(said(LINE), 4);
    });
    start("VISE fails: off, once", [&] {
        Start s;
        s.game.vise.always[vw::WARDROBE_GRANT_V] = {vw::Env::Ok, -6};
        s.run(60);
        CHECK(vw::g_keeper.mode() == vw::Keeper::Faulted && said("OFF until the game starts again") == 1);
        SAME(s.text(), "Off until the game starts again: _WARDROBE_GRANT_V failed inside the game. Your saved garments are not touched.");
        const int n = s.game.natives;
        s.run(300);
        s.press(0), s.press(1);
        s.run(300);
        SAME(s.game.natives, n);
        CHECK(s.entry() != g_base + vw::RVA_SAVE_OUTFITS);  // the save stays protected
    });
    start("VISE refuses: a few times, slower each time, then no more", [&] {
        Start s;
        s.game.vise.always[vw::ITEM_INFO_ADD] = {vw::Env::Refused, 0};
        s.run(600);
        const int n = s.game.natives, w = g_fresh_asked;
        s.run(600);
        CHECK(s.game.natives == n && g_fresh_asked == w && s.game.vise.owned[1].size() == JASON_OWNS);
        SAME(s.text(), "0 of 1 garment in Jason's wardrobe. 'Blue shirt' is not in: VISE did not take it (its list of 256 mod items may be full). The game saves these items with your progress.");
    });
    start("damaged files", [&] {
        mgs::write_text_atomic(mgs::lib::lead_dir(g_dir, 1) / "g-blue" / "additem-blue" / "manifest.txt", "0 3f50f104 changed\n");
        fs::create_directories(mgs::lib::lead_dir(g_dir, 1) / "no-entry");
        fs::create_directories(mgs::lib::lead_dir(g_dir, 1) / "Not An Id");
        Start s;
        s.run(60);
        CHECK(s.game.vise.mod.empty() && ai::g_adds == 0);
        SAME(said("0 garment(s) of Jason and 0 of Lucia are saved with a kit (damaged ones left out)"), 1);
        SAME(s.text(), "No saved garment for Jason yet. Import one under Custom clothing. The game saves these items with your progress.");
    });
}

// what stands in for our pieces in the save
void stands()
{
    fresh();
    const uint32_t dress = garment(1, "Long robe", "robe", 8, PLACE_TOP), vest = garment(1, "Open vest", "vest", 5, PLACE_VEST, 1001),
                   pants = garment(1, "Jeans", "jeans", 10, PLACE_LEGS, 1002), shoes = garment(1, "Boots", "boots", 15, PLACE_FEET, 1003),
                   tee = garment(1, "Tee", "tee", 0, PLACE_TOP, 1004), her_vest = garment(2, "Waistcoat", "waist", 5, PLACE_VEST, 1005),
                   her_dress = garment(2, "Gown", "gown", 8, PLACE_TOP, 1006);
    mgs::write_text_atomic(ini(), "game_wardrobe=1\n");
    start("each kind of garment", [&] {
        Start s;
        s.run(60);
        for (const uint32_t h : {dress, vest, pants, shoes, tee})
            CHECK(s.game.vise.owned[1].count(h));
        CHECK(s.game.vise.mod[pants] == JASON_PANTS && s.game.vise.mod[shoes] == JASON_SHOES && s.game.vise.mod[vest] == JASON_VEST);
        const auto save_with = [&](V v, int lead = 1) {
            s.game.stored[lead].clear();
            for (const uint32_t h : v)
                s.game.stored[lead].push_back({h, is_ours(h) ? 0x5A5Au : BASE});
            s.game.body[lead] = s.game.stored[lead];
            s.game.save();
            for (uint32_t i = 0; i < g_save->n_pieces[lead]; ++i)  // every state is one the piece has
                CHECK(g_save->pieces[lead][i].state == BASE);
            s.run(0.1);
            return saved(lead);
        };
        SAME(say(save_with({tee, pants, shoes, HAIR})), say(sorted({JASON_SHIRT, JASON_PANTS, JASON_SHOES, HAIR})));
        SAME(say(save_with({dress, shoes})), say(sorted({JASON_OVERALL, JASON_SHOES})));           // nothing on the legs: a one-piece
        SAME(say(save_with({dress, JASON_PANTS})), say(sorted({JASON_SHIRT, JASON_PANTS})));
        SAME(say(save_with({JASON_TEE, vest, JASON_PANTS})), say(sorted({JASON_TEE, JASON_PANTS})));  // an open vest over a tee
        SAME(say(save_with({vest, JASON_PANTS})), say(sorted({JASON_VEST, JASON_PANTS})));         // over nothing
        SAME(say(save_with({JASON_OVERALL, vest})), say(V{JASON_OVERALL}));
        SAME(say(save_with({tee, vest, pants})), say(sorted({JASON_SHIRT, JASON_PANTS})));
        SAME(say(save_with({JASON_OVERALL, tee})), say(sorted({JASON_OVERALL, JASON_SHIRT})));  // (it covers the legs)
        s.game.lead = 2, g_player += 8;
        s.run(60);
        CHECK(s.game.vise.owned[2].count(her_vest) && s.game.vise.owned[2].count(her_dress));
        SAME(say(save_with({LUCIA_BRA, her_vest, LUCIA_PANTS}, 2)), say(sorted({LUCIA_BRA, LUCIA_VEST, LUCIA_PANTS})));  // a bra is not a top
        SAME(say(save_with({LUCIA_TEE, her_vest, LUCIA_PANTS}, 2)), say(sorted({LUCIA_TEE, LUCIA_PANTS})));
        SAME(say(save_with({her_dress, HAIR}, 2)), say(sorted({LUCIA_DRESS, HAIR})));
        s.game.lead = 1, g_player += 8;
        CHECK(!g_save->ours_seen);
        s.game.stored[1] = {{tee, 0x5A5A}, {JASON_PANTS, BASE}};
        std::thread([&] { s.game.save(); }).join();  // the game may write from a thread of its own
        CHECK(!g_save->ours_seen);
    });
    start("a piece that never was in the wardrobe is protected as well", [&] {  // an import that is worn through F5 only
        fs::create_directories(g_dir / "kit" / "additem-loose");
        mgs::write_text_atomic(g_dir / "kit" / "additem-loose" / "manifest.txt", "0 3f50f104\n");
        Start s;
        s.run(60);
        ai::add(mgs::u8(g_dir / "kit" / "additem-loose"), 0, false);
        s.run(0.1);
        s.game.stored[1] = {{item(1, "loose"), 0x5A5A}, {JASON_PANTS, BASE}};
        s.game.save();
        SAME(say(saved(1)), say(sorted({DONOR, JASON_PANTS})));
        CHECK(!g_save->ours_seen);
        s.run(1);
        SAME(said("save: 1 imported piece(s) in 1 outfit(s)"), 1);
        // a fault in the middle of the copy: counted, said once, and the next save is as good as any
        s.game.bad_copy = true;
        s.game.save();
        s.run(1);
        s.run(1);
        CHECK(said("could not be looked through (1)") == 1 && said("save: 1 imported piece(s) in 1 outfit(s)") == 1);
        CHECK(!g_save->ours_seen);
        s.game.bad_copy = false;
        s.game.save();
        s.run(1);
        CHECK(said("could not be looked through") == 1 && said("save: 1 imported piece(s) in 1 outfit(s)") == 2);
    });
}

// a garment's way back on, and when it is left alone
void way_back()
{
    fresh();
    const uint32_t blue = garment(1, "Blue shirt", "blue", 0, PLACE_TOP, 1000, 2), cap = garment(1, "Cap", "cap", 17, PLACE_HAT, 1001);
    mgs::write_text_atomic(ini(), "game_wardrobe=1\n");
    start("worn and saved", [&] {
        Start s;
        s.run(40);
        s.game.wear(blue), s.game.wear(cap);
        s.game.save();
        s.run(1);
    });
    const Save evening = *g_save;
    const std::string note = memory_text();
    const auto again = [&](const char* what, auto&& f) {
        *g_save = evening;
        mgs::write_text_atomic(g_dir / "modmee_game_wardrobe.txt", note);
        start(what, f);
    };
    again("the game keeps its own clothes on", [&] {
        Start s;
        s.game.own_clothes_only = true;
        s.run(300);
        CHECK(s.game.dresses == 3 && !s.game.wears(blue) && said("the game keeps its own clothes on Jason - left like that") == 1);
        s.game.own_clothes_only = false;
        s.game.load();  // and after the next load it is tried again
        s.run(40);
        CHECK(s.game.dresses == 4 && s.game.wears(blue) && s.game.wears(cap));
    });
    again("a put-on that is refused", [&] {
        Start s;
        s.game.dress_refused = true;
        s.run(300);
        CHECK(s.game.dresses == 3 && !s.game.wears(blue));
    });
    again("not while something else is going on", [&] {
        Start s;
        g_orig_busy = true;
        s.run(60);
        g_orig_busy = false, gstudio::g_way = "Wear";
        s.run(60);
        gstudio::g_way = nullptr;
        CHECK(s.game.dresses == 0);
        s.run(1);
        CHECK(s.game.dresses == 0);
        s.run(3);
        CHECK(s.game.dresses == 1 && s.game.wears(blue) && s.game.wears(cap));
    });
    again("the garments take a while to read", [&] {
        mgs::write_text_atomic(ini(), "game_wardrobe=1\n");
        Start s;
        s.run(30, false);  // half a minute of the game, next to no time for the reader
        CHECK(said("wore is gone") == 0);
        s.run(40);
        CHECK(s.game.dresses == 1 && s.game.wears(blue) && s.game.wears(cap));
    });
    again("he wears another hat: the cap stays off", [&] {
        Start s;
        s.game.body[1].push_back({JASON_CAP, BASE});
        s.run(40);
        CHECK(s.game.wears(blue) && !s.game.wears(cap) && s.game.wears(JASON_CAP));
    });
    again("he wears another top already, from F5: that stays, and the garments come with the saved outfit", [&] {
        Start s;
        std::replace(s.game.body[1].begin(), s.game.body[1].end(), Item{JASON_SHIRT, BASE}, Item{JASON_TEE, BASE});
        CHECK(!s.game.wears(JASON_SHIRT) && s.game.wears(JASON_TEE));
        s.run(40);
        CHECK(s.game.wears(JASON_TEE) && !s.game.wears(blue) && !s.game.wears(cap) && s.game.dresses == 0);
        s.game.dressed_as_stored();  // taken off again
        s.run(10);
        CHECK(s.game.wears(blue) && s.game.wears(cap) && s.game.dresses == 1);
    });
    again("a mission's clothes stay as they are, hat or no hat, and after it the garments go back on", [&] {
        const char* const LINE = "game wardrobe: Jason wears other clothes now - the garment goes back on with the outfit of the last save";
        Start s;
        const std::vector<Item> uniforms[] = {
            {{JASON_OVERALL, BASE}, {JASON_SHOES, BASE}, {HAIR, BASE}},
            {{JASON_TEE, BASE}, {JASON_PANTS, BASE}, {JASON_SHOES, BASE}, {HAIR, BASE}},                           // only the top is another one
            {{JASON_SHIRT, BASE}, {JASON_SHOES, BASE}, {HAIR, BASE}},                                              // his own shirt and no pants
            {{JASON_SHIRT, BASE}, {COAT, BASE}, {JASON_PANTS, BASE}, {JASON_SHOES, BASE}, {HAIR, BASE}},           // a coat over his own clothes
            {{JASON_PANTS, BASE}, {JASON_SHOES, BASE}, {HAIR, BASE}},                                              // no top
        };
        int n = 0;
        for (const auto& u : uniforms) {  // (the first one right after the load, before anything went back on)
            const bool shirt = std::count(u.begin(), u.end(), Item{JASON_SHIRT, BASE});
            s.game.body[1] = u, s.game.seen();
            s.run(60);
            CHECK(!s.game.wears(cap) && s.game.wears(blue) == shirt && s.game.dresses == n + shirt);  // (his own shirt is on: ours is due for it)
            CHECK(s.game.wears(COAT) == std::count(u.begin(), u.end(), Item{COAT, BASE}));
            n += shirt;
            s.game.save();  // a checkpoint
            s.run(1);
            SAME(memory_text(), note);
            s.game.seen(), s.run(10);
            CHECK(!s.game.wears(cap) && s.game.dresses == n);
            s.game.dressed_as_stored();  // the mission is over
            s.run(100);
            CHECK(s.game.wears(blue) && s.game.wears(cap) && s.game.dresses == ++n);
        }
        SAME(said(LINE), 1);
        SAME(say(saved(1)), say(sorted({JASON_SHIRT, JASON_PANTS, JASON_SHOES, HAIR})));
    });
    again("game_wardrobe_back=0", [&] {
        mgs::write_text_atomic(ini(), "game_wardrobe=1\ngame_wardrobe_back=0\n");
        Start s;
        s.run(60);
        CHECK(s.game.dresses == 0 && s.game.vise.owned[1].count(blue) && s.game.wears(JASON_SHIRT));
        const int w = g_fresh_asked;
        s.run(60);
        SAME(g_fresh_asked, w);
    });
    again("game_wardrobe_back=2: the stored outfit too", [&] {
        mgs::write_text_atomic(ini(), "game_wardrobe=1\ngame_wardrobe_back=2\n");
        Start s;
        s.run(60);
        CHECK(s.game.dresses == 0 && s.game.copies == 1 && s.game.wears(blue) && s.game.keeps(blue) && s.game.keeps(cap) && !s.game.keeps(JASON_SHIRT) && s.game.keeps(JASON_PANTS));
        s.game.save();
        s.run(1);
        CHECK(!g_save->ours_seen && memory_text() == note);
    });
    again("game_wardrobe_back=2 and half of it arrives", [&] {
        Start s;
        s.game.copy_refused = true;
        s.run(60);
        CHECK(s.game.copies == 2 && s.game.keeps(JASON_SHIRT) && s.game.keeps(HAIR) && s.game.stored[1].size() == 4 && said("as it was before") == 1);
        CHECK(s.game.dresses == 1 && s.game.wears(blue));  // then on the body only
    });
    mgs::write_text_atomic(ini(), "game_wardrobe=1\n");
    again("its kit is gone", [&] {
        remove_garment(1, "blue");
        Start s;
        s.run(60);
        CHECK(s.game.wears(JASON_SHIRT) && s.game.wears(cap));
        remove_garment(1, "cap");
    });
    again("both kits are gone", [&] {
        Start s;
        s.run(60);
        CHECK(s.game.wears(JASON_SHIRT) && s.game.dresses == 0 && said("game wardrobe: the garment Jason wore is gone, or something else is in its place - nothing goes back on") == 1);
    });
    CHECK(!g_save->ours_seen);
}

// the calls themselves: refusals of the clothing list, no room, a reload of the game's tables, 200 garments, the cost
void calls()
{
    fresh();
    for (int i = 0; i < 100; ++i)
        for (const int sex : {1, 2})
            garment(sex, "Garment " + std::to_string(i), "k" + std::to_string(1000 + i), i % 2 ? 0 : 17, i % 2 ? PLACE_TOP : PLACE_HAT, uint64_t(1000 + i));
    mgs::write_text_atomic(ini(), "game_wardrobe=1\n");
    start("200 garments, a reload, the cost", [&] {
        Start s;
        s.run(200);
        SAME(double(vw::g_keeper.count(1, vw::Garment::Done)), double(vw::CAP_JASON));
        CHECK(s.game.vise.owned[1].count(item(1, "k1099")) && !s.game.vise.owned[1].count(item(1, "k1000")));  // the newest
        SAME(s.text(), "32 of 100 garments in Jason's wardrobe. There is room for 32; the newest go in first when the game starts. The game saves these items with your progress.");
        s.game.lead = 2, g_player += 8;
        s.run(200);
        SAME(double(vw::g_keeper.count(2, vw::Garment::Done)), double(vw::CAP_LUCIA));
        // the game reads its item sets again (another table): the rows come back by themselves
        s.game.vise.reload();
        s.game.sets(true);
        CHECK(!std::count(s.game.vise.menu[2].begin(), s.game.vise.menu[2].end(), item(2, "k1099")));
        s.run(60);
        CHECK(std::count(s.game.vise.menu[2].begin(), s.game.vise.menu[2].end(), item(2, "k1099")) == 1);
        const int n = s.game.natives, w = g_fresh_asked;
        const auto cost = [&] {
            const int ticks = 200000;
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < ticks; ++i)
                g_now += 0.001, vw_tick();
            return std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / ticks;
        };
        const double settled = cost();
        CHECK(s.game.natives == n && g_fresh_asked == w);
        s.press(0);
        const double off_in_session = cost();
        printf("  a tick with 52 garments in: %.0f ns, switched off then: %.0f ns", settled, off_in_session);
        CHECK(settled < 20000);
    });
    start("the cost while off", [&] {
        mgs::write_text_atomic(ini(), "\n");
        Start s;
        s.run(1);
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 200000; ++i)
            vw_tick();
        printf(", never switched on: %.1f ns\n", std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / 200000);
        CHECK(s.game.natives == 0);
    });
    fresh();
    const uint32_t a = garment(1, "One", "one", 0, PLACE_TOP, 1000), b = garment(1, "Two", "two", 0, PLACE_TOP, 1001);
    mgs::write_text_atomic(ini(), "game_wardrobe=1\n");
    start("the clothing list says later, then no", [&] {
        Start s;
        ai::g_next_why = "a remove is still waiting";
        s.run(60);
        CHECK(s.game.vise.owned[1].count(a) && s.game.vise.owned[1].count(b) && ai::g_adds == 3);
    });
    start("their files are still being made ready", [&] {  // (0.42.3, import_steps: later, not no; no put-on is begun for them)
        Start s;
        ai::ahead::g_not_ready = 3, ai::ahead::g_wants = 0;
        s.run(60);
        CHECK(s.game.vise.owned[1].count(a) && s.game.vise.owned[1].count(b) && ai::g_adds == 2 && ai::ahead::g_wants == 5);
        SAME(said("is not in the game's wardrobe"), 0);
    });
    start("the clothing list refuses one", [&] {
        Start s;
        ai::g_next_why = "the donor entry cannot be read";
        s.run(60);
        CHECK(s.game.vise.owned[1].size() == JASON_OWNS + 1 && ai::g_adds == 2);
        SAME(said("is not in the game's wardrobe: the donor entry cannot be read"), 1);
    });
    start("no room in the clothing list", [&] {
        Start s;
        s.game.room = 1;
        s.run(60);
        CHECK(s.game.vise.owned[1].size() == JASON_OWNS + 1 && s.game.vise.owned[1].count(b) && said("the game has no room for more imported clothes") == 1);
        CHECK(s.text().find("1 of 2 garments in Jason's wardrobe.") == 0);
    });
    start("the core goes while the garments are read, and with another mod in front", [&] {
        Start s;
        for (int i = 0; i < 40 && !vw::g_reader.th.joinable(); ++i)
            g_now += 0.05, s.game.frame(), vw_tick();
        CHECK(vw::g_reader.th.joinable());
        vw_shutdown();
        CHECK(!vw::g_reader.th.joinable() && s.entry() == g_base + vw::RVA_SAVE_OUTFITS);
    });
    start("another mod went in front later", [&] {
        Start s;
        s.run(60);
        const auto ours = s.entry();
        s.entry() = reinterpret_cast<uintptr_t>(&writer);
        vw_shutdown();
        CHECK(s.entry() == reinterpret_cast<uintptr_t>(&writer) && said("another mod is in front of the save's outfits now") == 1);
        Copy k{};
        s.game.stored[1] = {{a, 0x5A5A}, {JASON_PANTS, BASE}};
        CHECK(reinterpret_cast<vw::SaveFn>(ours)(reinterpret_cast<uintptr_t>(&k), 2, 3, 4) == 0x1234);  // it can still be called through that mod
        CHECK(k.pairs[1][0].item == a);
    });
}

int main(int argc, char** argv)
{
    g_dir = fs::current_path() / ("game-" + std::to_string(getpid()));
    g_save = static_cast<Save*>(mmap(nullptr, sizeof(Save), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
    const std::pair<const char*, void (*)()> all[] = {{"off", off},       {"life", life},         {"out-again", out_again}, {"not-here", not_here},
                                                      {"stands", stands}, {"way-back", way_back}, {"calls", calls}};
    for (const auto& [name, f] : all) {
        if (argc > 1 && std::none_of(argv + 1, argv + argc, [n = name](const char* a) { return !strcmp(a, n); }))
            continue;
        const int before = g_bad;
        const auto t0 = std::chrono::steady_clock::now();
        f();
        printf("%-10s %s  %.1f s\n", name, g_bad == before ? "ok" : "WRONG", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    }
    fs::remove_all(g_dir);
    printf("%d wrong\n", g_bad);
    return g_bad != 0;
}
