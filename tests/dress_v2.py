"""Outfit composition and per-piece fit checks.

Two programs, compiled from the shipped code:
 1. the core (dress_v2.inc, namespace dv2) with the real baked table (people_slots.inc) and the real CHILD_ITEMS:
    composer order and places, the invariant (same inputs -> same list for the F5 copy and the played body),
    admission (a refused piece leaves the rest on), drop-and-retry of a refused request, Ali's five pieces get kinds
    from the baked table, cross-sex pieces admitted, children's items never.
 2. the glue (dress_v2_game.inc, whole) and the gate's gt_out_make over stubs of the game: dress_v2=0 leaves every
    path as before (hooks do nothing), the own-body path keeps an unchanged game outfit as the same list (the gate
    leaves it), puts anatomy before garments, the copy starts from the played one's list, a refused piece drops out
    alone in the real gt_out_make, a child's piece never gets a wardrobe entry.
Then the wiring (ini key off by default, hooks null by default, call sites guarded) and the baked table's tool check.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import re
import subprocess

root = Path(__file__).resolve().parents[1]
src = root / 'source' / 'src'
core = (src / 'dress_v2.inc').read_text()
glue = (src / 'dress_v2_game.inc').read_text()
gate = (src / 'dressgate.inc').read_text()
wear_ui = (src / 'wear_ui.inc').read_text()
creator = (src / 'creator.inc').read_text()
plugin = (src / 'plugin.cpp').read_text()
tables = (src / 'zrox_tables.hpp').read_text()
slots = (src / 'people_slots.inc').read_text()


def cut(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]


def fn(text, start):
    return cut(text, start, '\n}\n') + '\n}\n'


def must(text, needle, what):
    assert needle in text, 'missing: ' + what
    return 1


child = [int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{8})u', cut(tables, 'CHILD_ITEMS[', '};'))]
assert child, 'no CHILD_ITEMS'
baked = {int(a, 16): int(b, 16) for a, b in re.findall(r'\{0x([0-9A-F]{8})u, 0x([0-9A-F]{8})u\}', cut(slots, 'PIECES[', '};'))}
assert not (set(child) & set(baked)), 'a child\'s piece in the baked table'

prelude = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <iterator>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
struct Item {
    uint32_t h = 0, v = 0;
    bool operator==(const Item& o) const { return h == o.h && v == o.v; }
};
#include "zrox_tables.hpp"
'''

# ---- program 1: the core ---------------------------------------------------------------------------------------------
unit1 = prelude + r'''
#define DV2_OFFLINE
#include "dress_v2.inc"
using namespace dv2;
using L = std::vector<Item>;
// a small world: places 1..9; 100.. body parts (essential), 200.. appearance, 300.. anatomy, 400.. garments
static std::map<uint32_t, uint32_t> SLOT;
static std::map<uint32_t, uint64_t> OWNER;
static std::map<uint64_t, bool> IN;
static bool TAG = false;
uint32_t slot(uint32_t h) { auto it = SLOT.find(h); return it == SLOT.end() ? 0 : it->second; }
bool stack(uint32_t h) { return h >= 500 && h < 600; }  // jewellery
bool essential(uint32_t h) { return h >= 100 && h < 200; }
bool childp(uint32_t h) { return std::binary_search(std::begin(zt::CHILD_ITEMS), std::end(zt::CHILD_ITEMS), h); }
uint64_t owner(uint32_t h) { auto it = OWNER.find(h); return it == OWNER.end() ? 0 : it->second; }
bool owner_in(uint64_t m) { return IN[m]; }
bool tagged(uint32_t h) { return h == 301; }
bool tag_on() { return TAG; }
Hooks hooks() { Hooks k; k.slot = slot; k.stack = stack; k.essential = essential; k.child = childp; k.owner = owner; k.owner_in = owner_in; k.tagged = tagged; k.tag_on = tag_on; return k; }
bool has(const L& l, uint32_t h) { return std::any_of(l.begin(), l.end(), [&](const Item& i) { return i.h == h; }); }
int pos(const L& l, uint32_t h) { for (size_t i = 0; i < l.size(); ++i) if (l[i].h == h) return int(i); return -1; }
int main()
{
    int checks = 0;
    SLOT = {{100, 1}, {101, 2}, {200, 3}, {201, 3}, {300, 4}, {301, 4}, {400, 5}, {401, 6}, {402, 3}, {403, 1}, {500, 7}, {501, 7}, {600, 8}};
    const Hooks k = hooks();
    // -- composer order: body -> anatomy -> wardrobe -> extra; the base (game) order kept, new pieces after it by layer
    {
        L layers[NLAYERS];
        layers[BODY] = {{100, 1}, {101, 1}, {200, 1}};
        layers[ANATOMY] = {{300, 1}};
        layers[WARDROBE] = {{400, 1}, {401, 1}};
        layers[EXTRA] = {{600, 1}};
        const L game = {{401, 1}, {100, 1}, {101, 1}, {200, 1}};
        auto c = compose(layers, game, k);
        assert(!c.child && c.items.size() == 7); ++checks;
        assert(pos(c.items, 401) == 0 && pos(c.items, 100) == 1 && pos(c.items, 200) == 3); ++checks;  // the game's order
        assert(pos(c.items, 300) < pos(c.items, 400) && pos(c.items, 400) < pos(c.items, 600)); ++checks;  // then layers
        assert(c.layer[size_t(pos(c.items, 300))] == ANATOMY && c.layer[size_t(pos(c.items, 600))] == EXTRA); ++checks;
        // an unchanged game outfit: the very same list (the gate then leaves the game's outfit as it is)
        L same[NLAYERS];
        same[BODY] = {{100, 1}, {101, 1}, {200, 1}};
        same[WARDROBE] = {{401, 1}};
        auto u = compose(same, game, k);
        assert(u.items == game); ++checks;
    }
    // -- places: a later layer takes a place from an earlier one; never a body part's; stackable pieces share
    {
        L layers[NLAYERS];
        layers[BODY] = {{100, 1}, {200, 1}};
        layers[WARDROBE] = {{402, 1}, {403, 1}, {500, 1}};
        layers[EXTRA] = {{501, 1}};
        auto c = compose(layers, {}, k);
        assert(!has(c.items, 200) && has(c.items, 402)); ++checks;       // the garment took the appearance piece's place
        assert(has(c.items, 100) && !has(c.items, 403)); ++checks;       // a body part's place is never taken
        assert(has(c.items, 500) && has(c.items, 501)); ++checks;        // jewellery stacks
        bool said = false;
        for (const auto& d : c.dropped) said = said || (d.h == 403 && std::string(d.why).find("body part") != std::string::npos);
        assert(said); ++checks;
        // the same piece in two layers: one entry, the later layer's variant
        Hooks upper=k;
        upper.layers=[](uint32_t,uint32_t){return true;};
        auto mix=compose(layers,{},upper);
        assert(has(mix.items,200) && has(mix.items,402));++checks;
        assert(has(mix.items,100) && !has(mix.items,403));++checks;
        L twice[NLAYERS];
        twice[BODY] = {{200, 1}};
        twice[WARDROBE] = {{200, 9}};
        auto t = compose(twice, {}, k);
        assert(t.items.size() == 1 && t.items[0].v == 9 && t.layer[0] == WARDROBE); ++checks;
        // two pieces of the game's own outfit in one place: the game wears them together, neither is dropped
        auto g = compose(layers, {{200, 1}, {402, 1}}, k);
        assert(has(g.items, 200) && has(g.items, 402)); ++checks;
        // the anatomy layer takes no place by slot (skin layers stack on the body)
        L an[NLAYERS];
        an[BODY] = {{100, 1}};
        an[ANATOMY] = {{300, 1}, {301, 1}};
        auto a = compose(an, {}, k);
        assert(has(a.items, 300) && has(a.items, 301)); ++checks;
    }
    // -- the invariant: the F5 copy and the played body from the same inputs get the same list, whatever the base order
    {
        L layers[NLAYERS];
        layers[BODY] = {{100, 1}, {101, 1}, {200, 1}};
        layers[ANATOMY] = {{300, 1}};
        layers[WARDROBE] = {{400, 1}};
        auto played = compose(layers, {{101, 1}, {100, 1}}, k).items;
        auto copy = compose(layers, {}, k).items;
        assert(same_list(copy, played)); ++checks;
        assert(list_diff(copy, played) == "only on the copy: none; only on the played one: none"); ++checks;
        L other[NLAYERS];
        for (int l = 0; l < NLAYERS; ++l) other[l] = layers[l];
        other[WARDROBE] = {{401, 1}};
        auto differs = compose(other, {}, k).items;
        assert(!same_list(differs, played)); ++checks;
        assert(list_diff(differs, played).find("00000191:00000001") != std::string::npos); ++checks;
        Memo m;
        m.items = played, m.actor = 7, m.load = 3, m.set = 5;
        assert(m.fresh(7, 3, 5) && !m.fresh(8, 3, 5) && !m.fresh(7, 4, 5)); ++checks;  // another body or a load: not that list
    }
    // -- admission: a refused piece leaves the rest on; owner out, tag off, child: held alone
    {
        Memory mem;
        OWNER = {{401, 0xA11}, {600, 0xB22}};
        IN = {{0xA11, true}, {0xB22, false}};
        const L want = {{100, 1}, {200, 1}, {301, 1}, {400, 1}, {401, 1}, {600, 1}};
        mem.refused(400, 10.0);
        auto a = admit(want, {}, k, mem, 20.0);
        assert(!has(a.items, 400) && has(a.items, 401) && has(a.items, 200) && has(a.items, 100)); ++checks;
        assert(!has(a.items, 600) && !has(a.items, 301)); ++checks;  // owner out; tag off
        int why400 = 0, why600 = 0, why301 = 0;
        for (const auto& x : a.held) { if (x.h == 400) why400 = x.why; if (x.h == 600) why600 = x.why; if (x.h == 301) why301 = x.why; }
        assert(why400 == REFUSED && why600 == OWNER_OUT && why301 == TAG_OFF); ++checks;
        TAG = true;
        IN[0xB22] = true;
        auto b = admit(want, {}, k, mem, 20.0 + 61.0);  // its wait is over, the owner came in, the tag is on
        assert(b.items.size() == want.size() && b.held.empty()); ++checks;
        // a piece the body wears already is in memory whatever its owner
        IN[0xB22] = false;
        auto c = admit(want, {{600, 1}}, k, mem, 100.0);
        assert(has(c.items, 600)); ++checks;
        // a body part always goes, even refused (without it the list is not that body)
        mem.refused(100, 100.0);
        assert(has(admit(want, {}, k, mem, 101.0).items, 100)); ++checks;
        // a person's piece whose place is not known: held
        OWNER[402] = 0xA11;
        SLOT.erase(402);
        auto d = admit({{100, 1}, {402, 1}}, {}, k, mem, 101.0);
        assert(!has(d.items, 402) && d.held.size() == 1 && d.held[0].why == PLACE_UNKNOWN); ++checks;
        Hooks kl = k;  // ... unless the wardrobe lists it with a kind (an appearance page told it)
        kl.listed = [](uint32_t h) { return h == 402; };
        assert(has(admit({{100, 1}, {402, 1}}, {}, kl, mem, 101.0).items, 402)); ++checks;
        SLOT[402] = 3;
        // backoff: 1 min, then 2 min for a piece refused again right after its wait
        Memory bo;
        bo.refused(7, 0.0);
        assert(!bo.usable(7, 59.0) && bo.usable(7, 60.0)); ++checks;
        bo.refused(7, 61.0);
        assert(!bo.usable(7, 180.0) && bo.usable(7, 181.0)); ++checks;
    }
    // -- a request the game refuses at piece i: that piece drops out alone, the rest is asked for
    {
        Memory mem;
        L want = {{100, 1}, {400, 1}, {401, 1}, {200, 1}};
        std::vector<uint32_t> dropped;
        int tries = 0;
        auto r = make_dropping(want, [&](const L& w, uint32_t& bad) {
            ++tries;
            for (size_t i = 0; i < w.size(); ++i) if (w[i].h == 401) { bad = uint32_t(i); return -1; }
            return 5;
        }, k, mem, 50.0, &dropped);
        assert(r == 5 && tries == 2 && dropped == std::vector<uint32_t>{401}); ++checks;
        assert(want.size() == 3 && !has(want, 401) && has(want, 400) && has(want, 200)); ++checks;
        assert(!mem.usable(401, 51.0)); ++checks;
        // a body part refused: no retry, the outfit is not ours
        L body = {{100, 1}, {400, 1}};
        tries = 0;
        auto rb = make_dropping(body, [&](const L&, uint32_t& bad) { ++tries; bad = 0; return -1; }, k, mem, 50.0, nullptr);
        assert(rb < 0 && tries == 1 && body.size() == 2); ++checks;
        // not one piece's fault (could not be put together): no retry
        L any = {{400, 1}};
        tries = 0;
        assert(make_dropping(any, [&](const L&, uint32_t& bad) { ++tries; bad = ~0u; return -1; }, k, mem, 50.0, nullptr) < 0 && tries == 1); ++checks;
    }
    // -- the baked table: Ali's five pieces (log 12-15: "kind -1") get their places and kinds without Ali in memory
    {
        const uint32_t ali[5] = {0xc17afbd3u, 0xf8ac3699u, 0x9bf9244du, 0x7c87664au, 0xc41bac1au};
        const uint32_t place[5] = {0xd7c6baddu, 0x7fe84e9eu, 0xb82d0dbau, 0x1d4c528au, 0x3f50f104u};
        const int kind[5] = {15, 23, 4, 10, 0};  // Shoes, Watches, Jackets & Coats, Pants, T-Shirts & Tops
        for (int i = 0; i < 5; ++i) {
            assert(baked_slot(ali[i]) == place[i]);
            assert(baked_place_kind(baked_slot(ali[i])) == kind[i]);
            ++checks;
        }
        assert(baked_slot(0x12345678u) == 0 && baked_place_kind(0) == -1); ++checks;
        for (uint32_t c : zt::CHILD_ITEMS) assert(baked_slot(c) == 0);  // never a child's piece
        ++checks;
        // Copy clothes from Ali onto a woman's body: all five picked, made for men (cross), none skipped
        ClothHooks ch;
        ch.clothing = [](uint32_t) { return true; };
        ch.child = childp;
        ch.kind = [](uint32_t h) { return baked_place_kind(baked_slot(h)); };
        ch.outfit_kind = [](int k) { return k >= 0 && k <= 30; };
        ch.sex = [](uint32_t) { return 1; };  // the people list: Ali is a man
        L donor;
        for (uint32_t h : ali) donor.push_back({h, 0x44e21c90u});
        donor.push_back({zt::CHILD_ITEMS[0], 0x44e21c90u});  // a child's piece: never
        auto p = pick_clothes(donor, ch, 1);
        assert(p.n == 5 && p.cross == 5 && p.kinds.size() == 5); ++checks;
        for (const auto& [kk, v] : p.kinds) for (const auto& i : v) assert(!std::binary_search(std::begin(zt::CHILD_ITEMS), std::end(zt::CHILD_ITEMS), i.h));
        assert(p.skipped.empty()); ++checks;
        // the same donor on a man's body: nothing is cross
        assert(pick_clothes(donor, ch, 2).cross == 0); ++checks;
    }
    // -- children's items never: in the composer (a child's body part: nothing at all), in admission, in Copy clothes
    {
        const uint32_t c0 = zt::CHILD_ITEMS[0];
        L layers[NLAYERS];
        layers[BODY] = {{100, 1}};
        layers[WARDROBE] = {{c0, 1}, {400, 1}};
        auto c = compose(layers, {}, k);
        assert(!c.child && !has(c.items, c0) && has(c.items, 400)); ++checks;
        L kid[NLAYERS];
        kid[BODY] = {{c0, 1}, {100, 1}};
        kid[WARDROBE] = {{400, 1}};
        auto kc = compose(kid, {}, k);
        assert(kc.child && kc.items.empty()); ++checks;
        Memory mem;
        auto a = admit({{100, 1}, {c0, 1}}, {{c0, 1}}, k, mem, 0.0);
        assert(!has(a.items, c0) && has(a.items, 100)); ++checks;  // even when worn
    }
    printf("dress_v2 core: %d checks passed\n", checks);
}
'''

# ---- program 2: the glue, whole, and the gate's gt_out_make, over stubs ------------------------------------------------
out_make = fn(gate, 'int gt_out_make(const std::vector<Item>& want, std::string* why, uint32_t* refused = nullptr)')
gtout = cut(gate, 'struct GtOut {', 'std::vector<GtOut> g_gt_outs;')
unit2 = prelude + r'''
#include <atomic>
#include <set>
#include <functional>
constexpr uint32_t PERSCHAR_LUCIA = 0x111, PERSCHAR_JASON = 0x222;
constexpr uint32_t GT_MAX = 255;
constexpr int WD_N = 43;
double g_now = 100.0;
uint32_t g_load_over_gen = 4, g_wd_gen = 9;
bool g_bs_on = false, g_wd_extra_done = true;
struct Config { bool dress_v2 = false; } g_cfg;
std::vector<std::string> LOG;
void logf(const char* f, ...) { char b[2048]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); LOG.push_back(b); }
template <size_t N> bool in(const uint32_t (&a)[N], uint32_t h) { return std::binary_search(a, a + N, h); }
bool contains(const std::vector<Item>& v, uint32_t h) { return std::any_of(v.begin(), v.end(), [&](const Item& i) { return i.h == h; }); }
// places and kinds
std::unordered_map<uint32_t, uint32_t> LIVE;
uint32_t wd_slot(uint32_t h) { auto it = LIVE.find(h); return it == LIVE.end() ? 0 : it->second; }
int wd_kind_of(uint32_t h) { return h >= 400 && h < 500 ? 0 : h >= 500 && h < 600 ? 22 : -1; }
bool ol_clothing(uint32_t h) { return h >= 700 && h < 800; }  // stub: game-filed clothing of no kind
#include "core/wardrobe.hpp"
inline bool wd_layers(int a,int b){return modmee::wardrobe::layers(a,b);}
inline bool wd_stack(int k) { return k == 22; }
namespace wd { struct Cat { const char* name; int group; }; Cat CATS[43]; }
const char* const WD_ONE[43] = {"top", "shirt", "sweatshirt", "hoodie", "jacket", "vest", "bra", "bodysuit", "dress", "coverall",
    "pants", "shorts", "skirt", "bikini bottom", "leggings", "shoes", "socks", "hat", "helmet", "mask", "glasses", "headphones",
    "necklace", "watch", "bracelet", "ring", "gloves", "bag", "armour", "outfit", "other", "hair", "hair colour", "beard",
    "beard colour", "eyebrows", "makeup", "nails", "tattoo", "piercing", "grill", "chest hair", "other"};
std::string wd_lower(std::string s) { for (auto& c : s) c = char(tolower(c)); return s; }
void wd_kept_copied(size_t) {}  // wardrobe_kept.inc (tests/kept_rows.py)
struct WdExtra { uint32_t h = 0, v = 0; int kind = -1; uint8_t sex = 0; uint64_t model = 0; std::string label, low; };
std::vector<WdExtra> g_wd_extra;
std::unordered_map<uint32_t, uint32_t> g_wd_extra_of;
std::vector<std::vector<uint32_t>> g_wd_extra_kind(43);
const WdExtra* wd_extra(uint32_t h) { auto it = g_wd_extra_of.find(h); return it == g_wd_extra_of.end() ? nullptr : &g_wd_extra[it->second]; }
struct WdOwner { double since = 0, last = -100; bool in = false; };
std::map<uint64_t, WdOwner> g_wd_owner;
std::vector<uint32_t> REFUSED_EXTRA;
void wd_extra_refused(uint32_t h) { REFUSED_EXTRA.push_back(h); }
bool wd_extra_usable(uint32_t h) { return std::find(REFUSED_EXTRA.begin(), REFUSED_EXTRA.end(), h) == REFUSED_EXTRA.end(); }
bool model_child(uint64_t m) { return m == 0xC41Dull; }
namespace story_body { uint32_t place(uint32_t h) { return h; } bool essential(uint32_t sl) { return sl >= 100 && sl < 200; } }
// anatomy
#define MODMEE_ANATOMY
namespace zb { constexpr uint64_t BARE_LOWER_TAG = 1; }
bool TAG = true;
int bn_tag_on(uint64_t) { return TAG ? 1 : 0; }
bool bn_tagged(uint32_t h) { return h == 301; }
bool bn_ours(uint32_t h) { return h >= 300 && h < 400; }
std::vector<Item> ANAT_ADD;
void bn_dress(std::vector<Item>& w, const std::vector<Item>*, uint32_t, int, uint64_t, const char*) { for (auto i : ANAT_ADD) if (!contains(w, i.h)) w.push_back(i); }
// the old composer's parts
std::vector<Item> SET_ADD;
std::vector<Item> wd_on_main(std::vector<Item> w, uint32_t) { for (auto i : SET_ADD) if (!contains(w, i.h)) w.push_back(i); return w; }
bool gt_keep_native_jason(uint32_t, const std::vector<Item>&, const std::vector<Item>&) { return false; }
std::vector<Item> retain_layers(uint32_t, std::vector<Item> look, const std::vector<Item>&, const std::vector<Item>* = nullptr) { return look; }
bool gt_preview_piece(const Item& i) { return i.h >= 400 && i.h < 600; }
bool story_ok(uint32_t, const std::vector<Item>& l) { return contains(l, 100); }
uintptr_t PLAYER = 0x5000;
uintptr_t real_player_ptr() { return PLAYER; }
void gt_whole_hair(uint32_t,const std::vector<Item>&,std::vector<Item>&,const std::vector<Item>*){} // see barber_swaps.py
std::vector<Item> COPY_WANT;
std::vector<Item> gt_copy_want(uint32_t, const std::vector<Item>&) { return COPY_WANT; }
struct CcDoll { uintptr_t ptr = 0x6000; uint32_t who = PERSCHAR_LUCIA; };
struct { bool cross = false; } g_subj;
bool PLAYED_COPY = true;
bool wd_played_copy(const CcDoll&) { return PLAYED_COPY; }
// the gate's outfits
''' + gtout + r'''
std::vector<GtOut> g_gt_outs;
bool gt_out_busy(int) { return false; }
void gt_out_drop(size_t i) { g_gt_outs.erase(g_gt_outs.begin() + long(i)); }
uint32_t REFUSE = 0;   // the game refuses this piece
int MAKES = 0;
template <class List> void ct_allow_all(const List&) {}
int gt_make_raw(const Item* items, uint32_t n, uint8_t* look12, uint32_t* state_out, uint32_t* refused_at)
{
    ++MAKES;
    *state_out = 0;
    for (uint32_t i = 0; i < n; ++i) if (REFUSE && items[i].h == REFUSE) { *refused_at = i; return -1; }
    look12[0] = uint8_t(n);
    *state_out = 7;
    return 1;
}
// the hooks dressgate.inc / wear_ui.inc define (null until the core loads)
bool (*g_dv2_own)(uint32_t who, const std::vector<Item>& game, std::vector<Item>& out) = nullptr;
std::vector<Item> (*g_dv2_admit)(uint32_t who, std::vector<Item> want, const std::vector<Item>& game) = nullptr;
bool (*g_dv2_copy_base)(const CcDoll& d, std::vector<Item>& base) = nullptr;
namespace body_preset { bool body_of(uint32_t, int&, uint64_t&) { return false; } }  // bodysteal (body_presets.inc): no stolen body here
#include "dress_v2.inc"
''' + glue + r'''
int dv2_make(std::vector<Item>& want, GtOut& o, std::string* why);
''' + out_make + r'''
using L = std::vector<Item>;
bool has(const L& l, uint32_t h) { return contains(l, h); }
int main()
{
    int checks = 0;
    assert(g_dv2_own == dv2_own && g_dv2_admit == dv2_admit_hook && g_dv2_copy_base == dv2_copy_base); ++checks;  // armed when loaded
    const L game = {{100, 1}, {200, 1}, {401, 1}, {101, 1}};
    LIVE = {{100, 100}, {101, 101}, {200, 3}, {401, 6}, {402, 3}, {403, 100}, {500, 7}};
    // ---- dress_v2=0: every hook does nothing, the old path runs untouched
    {
        L out = {{1, 1}};
        assert(!dv2_own(PERSCHAR_LUCIA, game, out) && out.size() == 1); ++checks;
        L w = {{100, 1}, {400, 1}};
        assert(dv2_admit_hook(PERSCHAR_LUCIA, w, game) == w); ++checks;
        CcDoll d;
        L base = {{100, 1}};
        dv2_note_played(PERSCHAR_LUCIA, PLAYER, game);
        assert(!dv2_copy_base(d, base) && base.size() == 1); ++checks;
        assert(dv2_extra_add(0xC17AFBD3u, 1, 0xE51C07D47574E857ull, 15, "Ali") == -1); ++checks;
        assert(!dv2_on() && dv2_slot(0xC17AFBD3u) == 0 && dv2_kind(0xC17AFBD3u) == -1); ++checks;  // no baked places while off
        REFUSE = 401;
        MAKES = 0;
        std::string why;
        assert(gt_out_make(game, &why) == -1 && MAKES == 1 && why.find("00000191") != std::string::npos); ++checks;  // whole or nothing, as before
        assert(REFUSED_EXTRA == std::vector<uint32_t>{401}); ++checks;
        REFUSE = 0;
        REFUSED_EXTRA.clear();
    }
    g_cfg.dress_v2 = true;
    // ---- the baked places while on
    assert(dv2_slot(0xC17AFBD3u) == 0xD7C6BADDu); ++checks;
    LIVE[0xC17AFBD3u] = 0x1234u;
    assert(dv2_slot(0xC17AFBD3u) == 0x1234u); ++checks;  // the live place wins
    LIVE.erase(0xC17AFBD3u);
    assert(dv2_kind(0x7C87664Au) == 10); ++checks;  // Ali's pants: the kind of its baked place
    // ---- the own-body path: an unchanged game outfit stays the very same list (the gate leaves it as it is)
    {
        L out;
        assert(dv2_own(PERSCHAR_LUCIA, game, out) && out == game); ++checks;
        // the set and the anatomy add pieces: anatomy before the garments, the game's order kept
        SET_ADD = {{402, 1}, {500, 1}};
        ANAT_ADD = {{300, 1}};
        assert(dv2_own(PERSCHAR_LUCIA, game, out)); ++checks;
        auto at = [&](uint32_t h) { for (size_t i = 0; i < out.size(); ++i) if (out[i].h == h) return int(i); return -1; };
        assert(at(100) == 0 && at(401) >= 0 && at(300) > at(401) && at(402) > at(300) && at(500) > at(300)); ++checks;
        assert(!has(out, 200)); ++checks;  // the set's 402 took the place of the appearance piece 200 (same place)
        // the anatomy piece the game refused lately: held out alone, the rest goes on
        g_dv2_mem.refused(300, g_now);
        assert(dv2_own(PERSCHAR_LUCIA, game, out) && !has(out, 300) && has(out, 402) && has(out, 100)); ++checks;
        bool said = false;
        for (const auto& l : LOG) said = said || l.find("held out of the request, the rest goes on: 0000012c (the game refused it lately)") != std::string::npos;
        assert(said); ++checks;
        g_dv2_mem.clear();
        SET_ADD.clear();
        ANAT_ADD.clear();
    }
    // ---- the gate's gt_out_make: a refused piece drops out alone, the rest is made; the next list without it is found
    {
        REFUSE = 401;
        MAKES = 0;
        std::string why;
        const int i = gt_out_make(game, &why);
        assert(i >= 0 && MAKES == 2 && !has(g_gt_outs[size_t(i)].want, 401) && g_gt_outs[size_t(i)].want.size() == 3); ++checks;
        assert(!g_dv2_mem.usable(401, g_now) && REFUSED_EXTRA == std::vector<uint32_t>{401}); ++checks;
        // the next composition holds 401 out before the request: the same list as the outfit made
        auto again = dv2_admit_hook(PERSCHAR_LUCIA, game, {});
        assert(again == g_gt_outs[size_t(i)].want); ++checks;
        // a body part refused: not ours (no retry)
        REFUSE = 100;
        MAKES = 0;
        assert(gt_out_make(L{{100, 1}, {400, 1}}, &why) == -1 && MAKES == 1); ++checks;
        // the wheel's own caller asks with `refused`: whole or nothing as before
        REFUSE = 400;
        MAKES = 0;
        uint32_t ref = 0;
        assert(gt_out_make(L{{100, 1}, {400, 1}}, &why, &ref) == -1 && ref == 400 && MAKES == 1); ++checks;
        REFUSE = 0;
    }
    // ---- the invariant: the copy starts from the played one's list; the game's re-dress of the copy keeps its body layers
    {
        const L played = {{100, 1}, {101, 1}, {300, 1}, {401, 1}};
        dv2_note_played(PERSCHAR_LUCIA, PLAYER, played);
        CcDoll d;
        L base = {{100, 1}, {200, 1}, {400, 1}};  // the copy's own read: another "own clothes" list
        assert(dv2_copy_base(d, base) && base == played); ++checks;
        bool said = false;
        for (const auto& l : LOG) said = said || (l.find("dress v2: invariant Lucia at the open (lists)") != std::string::npos && l.find("equal=0") != std::string::npos);
        assert(said); ++checks;
        // another body (a load, another actor): the copy's own list as before
        L b2 = {{100, 1}};
        ++g_load_over_gen;
        assert(!dv2_copy_base(d, b2) && b2.size() == 1); ++checks;
        --g_load_over_gen;
        // the game re-dresses the copy with a shop preview: the played one's body layers, the preview's garments
        COPY_WANT = {{100, 1}, {200, 1}, {402, 1}};
        auto w = dv2_copy_want(PERSCHAR_LUCIA, COPY_WANT);
        assert(has(w, 101) && has(w, 300) && has(w, 402) && !has(w, 200) && !has(w, 401)); ++checks;
        // a cross look on the copy (a man's look on her): not the played list
        g_subj.cross = true;
        L b3 = {{100, 1}};
        assert(!dv2_copy_base(d, b3)); ++checks;
        g_subj.cross = false;
    }
    // ---- a person's piece refused while its owner was out is tried again once the wardrobe's hold sees the owner in
    {
        g_dv2_mem.clear();
        const uint32_t own = 0x9BF9244Du;  // Ali's jacket
        g_wd_extra_of[own] = uint32_t(g_wd_extra.size());
        g_wd_extra.push_back(WdExtra{own, 1, 4, 1, 0xE51C07D47574E857ull, "Ali's jacket", "ali's jacket"});
        g_dv2_mem.refused(own, g_now);
        g_wd_owner[0xE51C07D47574E857ull] = WdOwner{g_now - 5, g_now, false};
        assert(!has(dv2_admit_hook(PERSCHAR_LUCIA, L{{100, 1}, {own, 1}}, {}), own)); ++checks;  // owner out: still waits
        g_wd_owner[0xE51C07D47574E857ull].in = true;
        assert(has(dv2_admit_hook(PERSCHAR_LUCIA, L{{100, 1}, {own, 1}}, {}), own)); ++checks;   // owner in: tried again
        g_wd_owner.clear();
        g_dv2_mem.clear();
    }
    // ---- Copy clothes: a piece no list has gets an entry with its owner; never a child's piece or a child's model
    {
        const int first = int(g_wd_extra.size());
        assert(dv2_extra_add(0xC17AFBD3u, 0x44E21C90u, 0xE51C07D47574E857ull, 15, "Ali") == first); ++checks;
        assert(wd_extra(0xC17AFBD3u)->model == 0xE51C07D47574E857ull && wd_extra(0xC17AFBD3u)->label == "Ali's shoes"); ++checks;
        assert(g_wd_extra_kind[15].size() == 1); ++checks;
        assert(dv2_extra_add(0xC17AFBD3u, 0x44E21C90u, 0xE51C07D47574E857ull, 15, "Ali") == first); ++checks;  // once
        assert(dv2_extra_add(zt::CHILD_ITEMS[0], 1, 0xE51C07D47574E857ull, 0, "Ali") == -1); ++checks;
        assert(dv2_extra_add(0x0BADu, 1, 0xC41Dull, 0, "a child") == -1); ++checks;
    }
    printf("dress_v2 glue: %d checks passed\n", checks);
}
'''

cc = next(c for c in ('clang++', 'g++') if subprocess.run(['which', c], capture_output=True).returncode == 0)
with TemporaryDirectory() as d:
    for name, unit in (('core', unit1), ('glue', unit2)):
        p = Path(d) / (name + '.cpp')
        p.write_text(unit)
        exe = Path(d) / name
        r = subprocess.run([cc, '-std=c++20', '-O0', '-g', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-unused-function',
                            '-Wno-unused-variable', '-I', str(src), str(p), '-o', str(exe)], capture_output=True, text=True)
        if r.returncode:
            print(r.stderr[-6000:])
            raise SystemExit(name + ': does not compile')
        warn = [l for l in r.stderr.splitlines() if 'dress_v2' in l and 'warning' in l]
        assert not warn, warn
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        print(r.stdout.strip())
        assert r.returncode == 0, r.stderr[-3000:]

# ---- the wiring -------------------------------------------------------------------------------------------------------
n = 0
cfg = cut(plugin, 'struct Config {', 'bool src_default()')
n += must(cfg, 'bool dress_v2 = false;', 'dress_v2 off by default')
n += must(plugin, 'else if (k == "dress_v2") c.dress_v2 = on;', 'ini key read')
n += must(plugin, '"dress_v2=0\\n"', 'the default ini says 0')
n += must(plugin, 'dress_v2=%d', 'the config line says it')
inc = plugin.index('#include "dress_v2.inc"')
assert plugin.index('#include "haircol.inc"') < inc < plugin.index('#include "creator.inc"'), 'dress_v2.inc before creator.inc'
assert plugin.index('#include "dress_v2_game.inc"') < plugin.index('#include "rig_actor.inc"')
n += 2
n += must(gate, 'bool (*g_dv2_own)(uint32_t who, const std::vector<Item>& game, std::vector<Item>& out) = nullptr;', 'own hook null')
n += must(gate, 'std::vector<Item> (*g_dv2_admit)(uint32_t who, std::vector<Item> want, const std::vector<Item>& game) = nullptr;', 'admit hook null')
n += must(wear_ui, 'bool (*g_dv2_copy_base)(const CcDoll& d, std::vector<Item>& base) = nullptr;', 'copy hook null')
compose = fn(gate, 'std::vector<Item> gt_compose(uint32_t who, const std::vector<Item>& game)')
n += must(compose, 'return admitted(ol_want(game));', 'Jason look admitted')
n += must(compose, 'return admitted(want_from(game));', 'Lucia look admitted')
n += must(compose, 'g_dv2_own && g_dv2_own(who, game, v)', 'own body through the stack')
n += must(out_make, 'if (!refused && dv2_on()) {', 'drop-and-retry only with dress_v2=1, never for the wheel')
n += must(gate, '    if (dv2_on())  // dress2: the list the played one is given', 'played list noted')
n += must(gate, 'auto want = dv2_on() ? dv2_copy_want(who, game) : gt_copy_want(who,game);', 'copy re-dress')
n += must(wear_ui, '        if (!rec && g_dv2_copy_base)\n            g_dv2_copy_base(d, base);', 'copy tick base')
n += must(wear_ui, 'return g_wd_wear_any ? 0 : wd_clothing_body();', 'body-fit preference wins over alternate outfit composer')
n += must(wear_ui, 'static const bool useBaked = dv2_on();', 'baked places respect dress_v2')
n += must(wear_ui, 'while (useBaked && baked < std::size(ps::PIECES))', 'baked places resume under the same switch')
n += must(wear_ui, 'const auto& b = ps::PIECES[baked++];\n        g_wd_slot.try_emplace(b.h, b.slot);', 'baked places fill gaps only')
n += must(wear_ui, 'const int k = dv2_on() ? dv2_kind(p.h) : wd_kind_of(p.h);', 'people pieces get a kind')
n += must(creator, 'const int dk = dv2_kind_any(i.h);', 'Copy clothes: every piece of theirs gets a kind (body chains, Other)')
n += must(creator, '(v2 ? !held.count(k) : (!outfit && pg == 3 && !blind && !held.count(k)))', 'Copy clothes (v2): what they do not wear comes off, both pages')
n += must(creator, 'if (v2 ? (in(zt::HEADS, i.h) || is_body_mesh(i.h) || in(zt::BARE_LAYERS, i.h) || in(zt::PUBIC, i.h)) : !ol_clothing(i.h))', 'Copy clothes (v2): only their body stays out')
put = fn(creator, 'void lc_put(uint64_t model, const std::string& name, const std::vector<Item>* outfit=nullptr)')
n += must(put, 'ok = (g_wd_wear_any || wd_fits(*p, sex)) && wd_usable(*p);', 'catalogue honours the selected clothing filter')
n += must(put, 'ok = (g_wd_wear_any || wd_fits_sex(x->sex, sex)) && wd_extra_usable(x->h);', 'people pieces honour the selected clothing filter')
n += must(put, 'if (g_wd_wear_any && dk >= 0 && su_outfit_kind(dk))', 'unverified donor cuts require All clothes')
n += must(put, 'std::binary_search(std::begin(zt::CHILD_ITEMS), std::end(zt::CHILD_ITEMS), i.h)', 'children never')
n += must(creator, 'su_pp_pick(o, sex, &picks, &words)', "People's outfits use the same body when displayed and worn")
# every hook of the glue does nothing while dress_v2=0
for name in ('bool dv2_own(', 'std::vector<Item> dv2_admit_list(', 'bool dv2_copy_base(', 'void dv2_note_played(', 'int dv2_extra_add('):
    body = fn(glue, name)
    assert '!g_cfg.dress_v2' in body.split('\n', 3)[2] or '!g_cfg.dress_v2' in body.split('\n', 4)[3], name + ': not off first'
    n += 1
print(f'dress_v2: wiring OK ({n} checks)')

# ---- the baked table is what the tool makes from the dump (when the dump is on this machine)
dump = root.parent / 'deepdive-places/a/modmee_places.txt'
if dump.exists():
    r = subprocess.run(['python3', '-I', str(root / 'tools/bake_people_slots.py'), '--check'], capture_output=True, text=True)
    print(r.stdout.strip())
    assert r.returncode == 0, 'people_slots.inc is not what tools/bake_people_slots.py makes'
else:
    print('dress_v2: people dump not here - table check skipped')
print('PASS dress_v2: composer order, invariant, admission, drop-alone, baked kinds for Ali, cross-sex, children never, off = as before')
