"""Wear at the F5 close (0.41.2): the garment goes on Jason, a Wear pressed long before the close is not dropped,
two Wears in one visit both go on, and (GUESS wear_waits=1) a Wear waits for the changed set the close puts on.

Player report (0.41.1, Vodka 0.8.1, Jason): Wear said "Close F5 to put it on Jason.", F5 closed, nothing appeared and no
message showed. Read from the code (and a 12-11 log of the owner's: "dress(additem: wear) ... requested" and 12 ms later
"the player changed before the look loaded - dropped (not applied)" with Jason played):
  1. plugin.cpp finished an outfit request only for Lucia, so a Wear's put-on on Jason was always dropped;
  2. a Wear's 30 s for the close's transition counted from the press of Wear (made while F5 is open), so a Wear pressed
     30 s or more before the close was dropped in the first pass after it (the editor's copy still stands then);
  3. dress() takes one request at a time, so of two Wears in one F5 visit only the second went on;
  4. GUESS: the set a changed-set close puts on is built from the body before the Wear and can take the garment off.
This replays the production world_tick and put_on_its_way (garment_studio.inc) and the request finishing (plugin.cpp
on_tick) against a small game: the played body, one request slot, the wardrobe keeper's own put-on. Each case also runs
the 0.41.1 code (the same text with the old lines) to show the failure it fixes.

After 0.42.0 (GUESS garment_picture=1): a garment saved with its own picture goes on from the kit that shows it; where the
game does not take that kit, or shows something else on it at the third look, the plain kit goes on, once, and takes its place
in F5's sets; nothing is taken out of the game's list for that, so the next Wear does not wait, and the same garment then goes
on in one colour at once. A second Wear asks again for the picture and its name. A take-off finds either piece. The note in F5
says why a garment is worn in one colour. Region colours that do not go on say why, one line for each reason. put(), retire()
and picture_again() are the real ones (local_garment.inc).
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import re
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
src = root / 'source/src'
failures = []


def check(name, ok):
    print(('PASS ' if ok else 'FAIL ') + name)
    if not ok:
        failures.append(name)


studio = (src / 'garment_studio.inc').read_text()
local = (src / 'local_garment.inc').read_text()
plugin = (src / 'plugin.cpp').read_text()
readme = (root / 'README.md').read_text()


def cut(text, start, end, inclusive=True):
    i = text.index(start)
    j = text.index(end, i)
    return text[i:j + (len(end) if inclusive else 0)]


structs = cut(studio, 'struct Pending {', 'std::vector<Worn> g_worn;\n') + 'std::set<uint32_t> g_not_drawn;\n'
pieces = cut(local, 'bool picture_again(', '\n}\n') + cut(local, '// take_off_back: what each import took off', 'void remove(const std::string& arg)\n', inclusive=False)
pieces += cut(local, 'void retire(uint32_t kit, const Added& now)\n', '\n}\n')
note = cut(studio, 'void world_note(const Pending& p,', '\n}\n')
ways = cut(studio, 'const char* put_on_its_way(uint32_t who, bool& guess)', '\n}\n')
looks = cut(studio, 'void picture_look(Worn& w)\n{', '\n}\n') + cut(studio, 'const ai::Added* listed(const std::filesystem::path& kit, uint32_t item)\n{', '\n}\n')
tick = cut(studio, 'void world_tick()\n{', '\n}\n')
ready = cut(studio, 'bool made_ready(const Pending& p)', '\n')  # 0.42.3: the kit is read and copied before it goes on
finish = cut(plugin, '    // request-mode apply finishing\n', '        g_pending=0xFFFFFFFF;\n        return;\n    }\n')
hold = cut(tick, '        {  // 0.41.2: a put-on still on its way goes first', '        if (!p.on) {', inclusive=False)

# 0.41.1's lines, for the before/after runs
old_tick = tick.replace(hold, '').replace('mgs::wear::may_wait(p.at, closed, g_now)', 'g_now - p.at < 30')
old_finish = finish.replace('(is_lucia || g_pending_soft) &&', 'is_lucia &&')
check('extract: the production world_tick waits in two places and the finisher takes a Wear\'s request on either lead',
      hold and 'g_now - p.at < 30' in old_tick and 'may_wait' not in old_tick and old_finish != finish and
      'const bool same=(is_lucia || g_pending_soft) && ped.lo==g_pending_ped.lo && ped.hi==g_pending_ped.hi;' in finish)

code = r'''
#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "garment_studio/gs_wear.hpp"
constexpr uint32_t PERSCHAR_LUCIA = 0xD058819Fu, PERSCHAR_JASON = 0x072B3FF4u;
namespace vise { struct NativeHandle { uint64_t lo = 0, hi = 0; bool valid() const { return lo || hi; } }; }
struct Item { uint32_t h = 0, v = 0; };
double g_now = 0, g_next = 0;
struct { bool open = false; } g_cc;
struct { bool on = false; } g_subj;
struct { bool enabled = false; bool wear_waits = true, take_off_back = true; uint64_t src_model = 0; } g_cfg;
uint32_t g_who_played = PERSCHAR_JASON, g_cc_who = PERSCHAR_JASON, g_load_over_gen = 3;
bool g_stack_clothes = true;
uintptr_t player_ptr() { return 0x5000; }
uintptr_t real_player_ptr() { return 0x5000; }
vise::NativeHandle g_me{0x77, 0x1};
vise::NativeHandle real_player_ped() { return g_me; }
std::vector<std::string> g_log;
void logf(const char* f, ...) { char b[600]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); g_log.push_back(b); }
bool logged(const char* s) { return std::any_of(g_log.begin(), g_log.end(), [&](const std::string& l) { return l.find(s) != std::string::npos; }); }
namespace mgs { std::string u8(const std::filesystem::path& p) { return p.string(); } }
// ---- the game: the played body and its one outfit request (plugin.cpp dress(): a new request replaces one that waits)
std::vector<Item> g_body;
bool has(uint32_t h) { return std::any_of(g_body.begin(), g_body.end(), [&](const Item& i) { return i.h == h; }); }
std::vector<Item> capture(vise::NativeHandle) { return g_body; }
uint32_t g_pending = 0xFFFFFFFF, g_coll = 0;
bool g_pending_soft = false, g_dress_soft = false, g_own_back_real = false;
vise::NativeHandle g_pending_ped{};
std::pair<uint64_t, uint64_t> g_pending_id{};
double g_pending_at = 0;
std::vector<Item> g_pending_reset;
std::map<uint32_t, std::vector<Item>> g_asked;
int g_replaced = 0, g_applied = 0, g_dropped = 0;
bool coll_valid(uint32_t c) { return c != 0xFFFFFFFF; }
void coll_release(uint32_t) {}
void dress(const std::vector<Item>& w)  // the request path, as plugin.cpp dress() with apply_mode=1
{
    if (coll_valid(g_pending)) coll_release(g_pending), ++g_replaced;
    g_pending = ++g_coll;
    g_asked[g_pending] = w;
    g_pending_ped = g_me;
    g_pending_id = {g_coll, 1};
    g_pending_at = g_now;
    g_pending_soft = g_dress_soft;
}
bool request_loaded(std::pair<uint64_t, uint64_t>) { return g_now - g_pending_at >= 0.3; }
bool gt_same_clothes(const std::vector<Item>&, const std::vector<Item>&) { return true; }
bool full_reselect(uint32_t) { return false; }
struct { uintptr_t submitted = 0; } g_lc;
struct LookBackend1021 {
    enum class Decision { Wait, Discard, Apply };
    struct { void reset() {} } delivery;
    Decision poll(bool same, double elapsed, bool loaded) const
    {
        if (!same || !(elapsed >= 0 && elapsed <= 30.0)) return Decision::Discard;
        return loaded ? Decision::Apply : Decision::Wait;
    }
    bool apply(vise::NativeHandle, uint32_t c, const std::pair<uint64_t, uint64_t>&) { g_body = g_asked[c]; ++g_applied; return true; }
} g_look_backend;
// ---- Modmee's own put-ons for the close, as a Wear sees them
double g_wd_keep_kick = 0, g_wd_keep_done_at = -1e9;
bool g_ol_kick_real = false, g_ol_kick_force = false, g_ol_back_real = false, g_ol_backing_real = false, g_ol_stuck = false;
struct { uint32_t who = PERSCHAR_JASON; uint64_t model = 0; } g_ol;
bool ol_busy() { return g_ol_stuck; }
enum class Stage { Init, Ready };
Stage g_stage = Stage::Ready;
bool orig_due_for(uint32_t) { return false; }
// the wardrobe keeper (wear_ui.inc wd_keep_tick) after a close with a changed set: its first look comes 0.2 s after the
// kick (its cadence, or a look machine that has just dressed him); it asks for the set over the body as it is then (an
// import it sees stays), its own request (WdPut) goes on 0.5 s later as asked, then it looks again and finds nothing to
// put on (done_at)
struct Keeper { int st = 0; double asked = 0; std::vector<Item> want; } g_keep;
std::vector<Item> g_set;
void keeper_tick()
{
    if (!g_wd_keep_kick || g_now - g_wd_keep_kick < 0.2 || g_wd_keep_done_at >= g_wd_keep_kick) return;
    if (g_keep.st == 0 && g_keep.want.empty()) {
        g_keep.want = g_set;
        for (const auto& i : g_body) if (i.h >= 0xA000) g_keep.want.push_back(i);  // (the imports it sees on him)
        g_keep.st = 1, g_keep.asked = g_now;
        return;
    }
    if (g_keep.st == 1 && g_now - g_keep.asked >= 0.5) { g_body = g_keep.want; g_keep.st = 0; return; }
    if (g_keep.st == 0) g_wd_keep_done_at = g_now;
}
namespace iu {
bool g_copy = false;  // the editor's copy, which leaves in the pass after the close
bool busy(std::string& why)
{
    if (!g_cc.open && (g_copy || g_keep.st)) { why = "Wait for free roam with Layered fit enabled."; return true; }
    return false;
}
}
// ---- places (0xA00x and 0xB00x stand on the same one) and F5's sets of the two leads
uint32_t wd_slot(uint32_t h) { return h >= 0xA000 ? 0x50 + (h & 0xF) : 0; }
struct WearSet { std::map<int, std::vector<Item>> kinds, was, base; } g_wear, g_wear_alt;
int g_touched = 0;
void cc_touch() { ++g_touched; }
bool dress(vise::NativeHandle, const std::vector<Item>& w, const char*) { dress(w); return true; }
// ---- whose clothes they are (tests/steady_dress.py): here everybody wears their own
constexpr uint32_t OUTFIT_MAX_ITEMS = 255;
uint64_t g_src_active = 0;
std::vector<Item> g_src_items;
bool ol_on() { return false; }
bool ol_cross() { return false; }
bool src_clothes() { return false; }
bool full_pick(uint32_t, uint64_t) { return false; }
bool ol_clothing(uint32_t) { return true; }
bool src_never(uint32_t) { return false; }
int wd_kind_of(uint32_t) { return -1; }
bool wd_full_body(int) { return false; }
const std::vector<Item>& person_cloth(uint64_t) { return g_src_items; }
bool contains(const std::vector<Item>& v, uint32_t h) { return std::any_of(v.begin(), v.end(), [&](const Item& i) { return i.h == h; }); }
namespace zt { constexpr uint32_t CHILD_ITEMS[] = {1}; }
template <size_t N> bool in(const uint32_t (&a)[N], uint32_t h) { return std::find(a, a + N, h) != a + N; }
// ---- the picture code (garment_picture.inc, tests/garment_name.py): asked for one garment's picture
namespace garment_name { struct Look { uint64_t picture = 0; }; }
namespace garment_picture {
int g_ready = 0, g_seen = 0;
std::string g_lost;      // why the picture cannot be put back
uint64_t g_other = 0;    // the kit holds this one now
struct Checked {};
bool ready(const std::filesystem::path& kit, const std::string&, uint64_t, garment_name::Look& look, std::string& why, const Checked* = nullptr)
{
    ++g_ready;
    if (!g_lost.empty()) return why = g_lost, false;
    look.picture = g_other ? g_other : 0x7700000000ull + std::stoul(kit.string(), nullptr, 16);
    return true;
}
void seen_on() { ++g_seen; }
}
namespace ai {
struct Added { uint32_t kit = 0; uint32_t v = 0; bool in_cat = true; std::string label, kit_name; uint64_t picture = 0; uint32_t place = 0, donor = 0xD0; int kind = 3; };
std::vector<Added> g_items;
std::string g_add_why;
Added* added(uint32_t h) { for (auto& a : g_items) if (a.kit == h) return &a; return nullptr; }
int g_adds = 0;
std::string g_refuse_picture;  // why the game does not take a kit with a picture (from 0xB000 on)
std::vector<uint32_t> g_out;   // pieces that left F5's cards
// garment_ahead.inc (tests/puton_steps.py): a kit is ready g_ready_after s after the first question
namespace ahead {
double g_ready_after = 0;
std::map<std::string, double> g_asked;
bool want(const std::filesystem::path& dir, uint32_t) { return g_now - g_asked.emplace(dir.string(), g_now).first->second >= g_ready_after; }
const garment_picture::Checked* picture(const std::filesystem::path&) { return nullptr; }
}
void list_out(const Added& a) { g_out.push_back(a.kit); }
uint64_t picture_of(uint32_t h) { return h; }
void add(const std::string& kit, int, bool)
{
    const uint32_t h = uint32_t(std::stoul(kit, nullptr, 16));
    ++g_adds;
    if (h >= 0xB000 && !g_refuse_picture.empty()) { g_add_why = g_refuse_picture; return; }
    g_items.push_back(Added{h, 0, true, "kit " + kit, "gs" + kit, h >= 0xB000 ? 0x7700000000ull + h : 0, wd_slot(h)});
}
/*PIECES*/
}
namespace garment_picture {
int g_drawn = 1, g_looks = 0;
int drawn(uintptr_t ped, uint32_t item, uint64_t key, std::string& how) { ++g_looks; how = "asked"; return ped && key == 0x7700000000ull + item ? g_drawn : -7; }
std::string state(uint64_t) { return "its state"; }
}
int g_colour_tries = 0;
std::string (*g_colours)(int) = [](int) { return std::string("no block"); };  // why the colours do not go on, per try ("": they do)
'''
colours = 'bool apply_regions(Worn& w, std::string& why) { why = g_colours(g_colour_tries++); if (why.empty()) w.block = 1; return why.empty(); }\n'
code = code.replace('/*PIECES*/', pieces)
code += 'namespace now_ {\nnamespace gstudio {\n' + structs + '\nmgs::wear::Notes g_notes;\n' + note + '\n' + colours + ways + '\n' + looks + ready + tick + '\n}\n'
code += 'void finish(bool is_lucia)\n{\n    const auto ped = g_me;\n' + finish + '}\n}\n'
code += 'namespace old_ {\nnamespace gstudio {\n' + structs + '\nmgs::wear::Notes g_notes;\n' + note + '\n' + colours + looks + ready + old_tick + '\n}\n'
code += 'void finish(bool is_lucia)\n{\n    const auto ped = g_me;\n' + old_finish + '}\n}\n'
code += r'''
int failed = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++failed; } } while (0)
std::vector<Item> base() { return {{0x101, 0}, {0x102, 0}, {0x103, 0}}; }
template <class P> P wear(uint32_t item, double at, bool on = true)
{
    P p;
    p.id = "imp" + std::to_string(item & 0xF), p.kit = std::to_string(0) , p.item = item, p.lead = g_who_played == PERSCHAR_LUCIA ? 2 : 1;
    char k[16]; snprintf(k, sizeof k, "%x", item); p.kit = k;
    p.identity = (uint64_t(g_cc_who) << 32 | g_load_over_gen) ^ (uint64_t(real_player_ptr()) * 0x9E3779B97F4A7C15ull);
    p.on = on, p.at = at;
    return p;
}
void reset(uint32_t who)
{
    g_now = 100, g_next = 0, g_cc.open = true, g_subj.on = false, g_cfg = {}, g_cfg.wear_waits = true;
    g_who_played = g_cc_who = who, g_body = base(), g_set.clear(), g_pending = 0xFFFFFFFF, g_pending_soft = false;
    g_asked.clear(), g_replaced = g_applied = 0, g_wd_keep_kick = 0, g_wd_keep_done_at = -1e9, g_keep = {}, g_ol_stuck = false;
    iu::g_copy = false, ai::g_items.clear(), g_log.clear(), g_ol.who = who;
    ai::ahead::g_ready_after = 0, ai::ahead::g_asked.clear();
    ai::g_adds = 0, ai::g_refuse_picture.clear(), ai::g_out.clear(), g_colour_tries = 0, g_wear = {}, g_wear_alt = {}, g_touched = 0;
    garment_picture::g_ready = 0, garment_picture::g_lost.clear(), garment_picture::g_other = 0;
    g_colours = [](int) { return std::string("no block"); };
    garment_picture::g_drawn = 1, garment_picture::g_looks = garment_picture::g_seen = 0;
    now_::gstudio::g_pending.clear(), now_::gstudio::g_worn.clear(), old_::gstudio::g_pending.clear(), old_::gstudio::g_worn.clear();
    now_::gstudio::g_notes.clear(), old_::gstudio::g_notes.clear(), now_::gstudio::g_not_drawn.clear(), ai::g_under.clear();
    now_::gstudio::world_tick(), old_::gstudio::world_tick();  // (F5 open: the close stamp starts again)
}
// F5 closes at 100 s; passes every 0.1 s: the studio first (gs_tick), then the keeper (cc_tick), then the request
// finishing (on_tick). The copy leaves in the pass after the close.
template <class Tick, class Finish> void run(Tick tick, Finish fin, double until = 115.0)
{
    g_cc.open = false;
    iu::g_copy = true;
    for (int n = 0; g_now < until; ++n) {
        tick();
        if (n == 0) iu::g_copy = false;
        keeper_tick();
        if (coll_valid(g_pending)) fin(g_who_played == PERSCHAR_LUCIA);
        g_now += 0.1;
    }
}
#define NOW now_::gstudio::world_tick, now_::finish
#define OLD old_::gstudio::world_tick, old_::finish
int main()
{
    // 1. Jason: the Wear's request goes on him (0.41.1: dropped in the next pass)
    reset(PERSCHAR_JASON);
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA001, 95));
    run(NOW);
    CHECK(has(0xA001) && g_applied == 1 && now_::gstudio::g_notes.text() == "Wearing 'kit a001' on Jason.");
    reset(PERSCHAR_JASON);
    old_::gstudio::g_pending.push_back(wear<old_::gstudio::Pending>(0xA001, 95));
    run(OLD);
    // said, never on (0.41.1 stopped there, without a word; 0.41.2's look 5 s later at least tells it)
    CHECK(!has(0xA001) && g_applied == 0 &&
          old_::gstudio::g_notes.text() == "Wearing 'kit a001' on Jason. Not worn: 'kit a001' went on Jason, but the game took it off again within "
                                           "seconds. See modmee.log.");
    // Lucia: as before (her requests were always finished)
    reset(PERSCHAR_LUCIA);
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA002, 95));
    run(NOW);
    CHECK(has(0xA002) && g_applied == 1);
    // a request that is not a Wear's is still finished for Lucia only
    reset(PERSCHAR_JASON);
    g_cc.open = false;
    dress(base());
    now_::finish(false);
    CHECK(!coll_valid(g_pending) && g_applied == 0);
    puts("PASS a Wear goes on Jason; the request finishing still takes no other request on him");

    // 2. pressed 45 s before the close: the close's first pass (the copy still standing) waits, it goes on after it
    reset(PERSCHAR_LUCIA);
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA003, 55));
    run(NOW);
    CHECK(has(0xA003));
    reset(PERSCHAR_LUCIA);
    old_::gstudio::g_pending.push_back(wear<old_::gstudio::Pending>(0xA003, 55));
    run(OLD);
    CHECK(!has(0xA003) && old_::gstudio::g_notes.text() == "Not worn: Wait for free roam with Layered fit enabled.");
    // still given up 30 s after the close when the transition does not end
    reset(PERSCHAR_LUCIA);
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA003, 55));
    g_cc.open = false, iu::g_copy = true;
    for (; g_now < 135; g_now += 0.1) now_::gstudio::world_tick();
    CHECK(!has(0xA003) && now_::gstudio::g_pending.empty() &&
          now_::gstudio::g_notes.text() == "Not worn: Wait for free roam with Layered fit enabled.");
    puts("PASS a Wear pressed long before F5 closes goes on (0.41.1: dropped at the close); still given up 30 s after it");

    // 3. two Wears in one visit: both go on (0.41.1: the second request replaced the first)
    reset(PERSCHAR_LUCIA);
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA004, 95));
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA005, 96));
    run(NOW);
    CHECK(has(0xA004) && has(0xA005) && g_replaced == 0 && logged("imp5 waits - the garment put on before it is still on its way (at most 10 s)"));
    CHECK(!logged("GUESS wear_waits"));  // (a fix, not the GUESS switch)
    reset(PERSCHAR_LUCIA);
    g_cfg.wear_waits = false;  // the fix does not depend on the switch
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA004, 95));
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA005, 96));
    run(NOW);
    CHECK(has(0xA004) && has(0xA005) && g_replaced == 0);
    reset(PERSCHAR_LUCIA);
    old_::gstudio::g_pending.push_back(wear<old_::gstudio::Pending>(0xA004, 95));
    old_::gstudio::g_pending.push_back(wear<old_::gstudio::Pending>(0xA005, 96));
    run(OLD);
    CHECK(!has(0xA004) && has(0xA005) && g_replaced == 1);
    // a Wear and a take-off in one visit: the take-off waits for the Wear's request too
    reset(PERSCHAR_LUCIA);
    g_body.push_back({0xA006, 0});
    ai::g_items.push_back(ai::Added{0xA006, 0, true, "kit a006"});
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA007, 95));
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA006, 96, false));
    run(NOW);
    CHECK(has(0xA007) && !has(0xA006) && g_replaced == 0);
    // 0.42.3: what an import took off comes back with its take-off, also when the F5 copy had other clothes on by then
    reset(PERSCHAR_LUCIA);
    g_body.push_back({0xC00B, 4});  // (her own piece, on the import's place)
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA00B, 95));
    run(NOW);
    CHECK(has(0xA00B) && !has(0xC00B));
    g_cc.open = true, now_::gstudio::world_tick();
    g_set = {{0x201, 0}, {0x202, 0}}, g_wd_keep_kick = g_now;
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA00B, g_now - 5, false));
    run(NOW, g_now + 15);
    CHECK(!has(0xA00B) && has(0xC00B) && has(0x201) && has(0x202) && !has(0x101) && now_::gstudio::g_notes.text().find("Taken off.") != std::string::npos);
    puts("PASS two Wears (or a Wear and a take-off) in one F5 visit both happen (0.41.1: only the second)");

    // 3b. 0.42.3, import_steps: a kit is made ready first, from the press of Wear on (F5 still open)
    reset(PERSCHAR_JASON);
    ai::ahead::g_ready_after = 1.0;
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA004, 95));
    now_::gstudio::world_tick();  // F5 is open: asked for, nothing put on
    CHECK(ai::ahead::g_asked.count("a004") && ai::g_adds == 0 && now_::gstudio::g_pending.size() == 1);
    g_now = 102;                  // closed two seconds later: it goes on at once
    run(NOW, 103);
    CHECK(has(0xA004) && g_applied == 1);
    // not ready at the close, and two of them: both wait, the first stays the first, each is put on once
    reset(PERSCHAR_LUCIA);
    ai::ahead::g_ready_after = 1.0;
    ai::ahead::g_asked["a005"] = 0;  // (the second one is ready already)
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA004, 95));
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA005, 96));
    run(NOW, 100.9);
    CHECK(!has(0xA004) && !has(0xA005) && ai::g_adds == 0 && now_::gstudio::g_pending.size() == 2 && now_::gstudio::g_pending[0].item == 0xA004);
    run(NOW, 110);
    CHECK(has(0xA004) && has(0xA005) && g_body[g_body.size() - 2].h == 0xA004 && ai::g_adds == 2 && g_replaced == 0);
    // a take-off does not wait for a kit; the game refuses the kit with the picture: the plain one is made ready, then worn
    reset(PERSCHAR_LUCIA);
    ai::ahead::g_ready_after = 1.0;
    ai::g_refuse_picture = "the table is full";
    g_body.push_back({0xA006, 0});
    ai::g_items.push_back(ai::Added{0xA006, 0, true, "kit a006"});
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA006, 95, false));
    auto twice = wear<now_::gstudio::Pending>(0xA001, 96);
    twice.picture_kit = "b001", twice.picture_item = 0xB001;
    now_::gstudio::g_pending.push_back(twice);
    run(NOW, 100.8);
    CHECK(!has(0xA006) && ai::g_adds == 0);
    run(NOW, 101.8);
    CHECK(ai::g_adds == 1 && !has(0xA001) && ai::ahead::g_asked.count("a001"));
    run(NOW, 110);
    CHECK(has(0xA001) && ai::g_adds == 2 && now_::gstudio::g_notes.text().find("Wearing 'kit a001' on Lucia, in one colour: the table is full.") != std::string::npos);
    puts("PASS a kit that is still being made ready waits, in its order; ready before the close it goes on at once");

    // 4. GUESS wear_waits=1: a close with a changed set - the Wear waits for the set, then goes on over it
    for (int variant = 0; variant < 3; ++variant) {
        reset(PERSCHAR_JASON);
        g_set = {{0x201, 0}, {0x202, 0}};
        g_cfg.wear_waits = variant != 1;
        g_wd_keep_kick = 100.0;  // creator.inc: the editor closed with a changed set
        if (variant < 2) {
            now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA008, 95));
            run(NOW);
        } else {
            old_::gstudio::g_pending.push_back(wear<old_::gstudio::Pending>(0xA008, 95));
            run(OLD);
        }
        const bool set = has(0x201) && has(0x202) && !has(0x101);
        if (variant == 0)
            CHECK(set && has(0xA008) && logged("imp8 waits - the changed set is still going on (at most 10 s) (GUESS wear_waits=1)") &&
                  logged("imp8 waited"));
        else
            CHECK(set && !has(0xA008));  // the set, asked from the body before the Wear went on, took it off again
    }
    // capped: something stays busy - the Wear goes on after 10 s anyway, and says so
    reset(PERSCHAR_JASON);
    g_ol_stuck = true;
    now_::gstudio::g_pending.push_back(wear<now_::gstudio::Pending>(0xA009, 95));
    run(NOW);
    CHECK(has(0xA009) && logged("imp9 waits - his look machine is still at work (at most 10 s) (GUESS wear_waits=1)") &&
          logged("imp9 goes on after 10 s though his look machine is still at work"));
    puts("PASS GUESS wear_waits=1: a Wear waits for the changed set the close puts on (0: the set took it off); capped at 10 s");

    // 5. GUESS garment_picture=1: the kit with the garment's own picture first (0xB00x), the plain one (0xA00x) in its place
    auto both = [](uint32_t plain, uint32_t picture, int regions = 3) {
        auto p = wear<now_::gstudio::Pending>(plain, 95);
        char k[16];
        snprintf(k, sizeof k, "%x", picture);
        p.picture_kit = k, p.picture_item = picture, p.regions = regions;
        return p;
    };
    auto lines = [](const char* s) { return std::count_if(g_log.begin(), g_log.end(), [&](const std::string& l) { return l.find(s) != std::string::npos; }); };
    for (const uint32_t who : {PERSCHAR_JASON, PERSCHAR_LUCIA}) {  // shown: it stays, one look, no colours put on over it
        reset(who);
        now_::gstudio::g_pending.push_back(both(0xA001, 0xB001));
        run(NOW, 140);
        CHECK(has(0xB001) && !has(0xA001) && g_applied == 1 && ai::g_adds == 1 && garment_picture::g_looks == 1 && garment_picture::g_seen == 1 && !g_colour_tries);
        CHECK(logged("imp1 worn as 0000b001 (its own picture)") && logged("0000b001 shows its own picture (asked; its state)") && logged("0000b001 still on"));
        CHECK(now_::gstudio::g_pending.empty() && !now_::gstudio::g_worn.back().picture && !now_::gstudio::g_worn.back().plain);
    }
    // the game does not take it: the plain one in the same pass, and the log says why
    reset(PERSCHAR_LUCIA);
    ai::g_refuse_picture = "the table is full";
    now_::gstudio::g_pending.push_back(both(0xA001, 0xB001));
    run(NOW, 140);
    CHECK(has(0xA001) && !has(0xB001) && g_applied == 1 && ai::g_adds == 2 && !garment_picture::g_looks &&
          logged("imp1 goes on in one colour, without its own picture - the table is full") && logged("imp1 worn as 0000a001") && !logged("(its own picture)") &&
          now_::gstudio::g_notes.text() == "Wearing 'kit a001' on Lucia, in one colour: the table is full.");
    // the game shows something else on it: looked at 5, 10 and 15 s after, then the plain one goes on, once
    reset(PERSCHAR_LUCIA);
    garment_picture::g_drawn = 0;
    now_::gstudio::g_pending.push_back(both(0xA001, 0xB001));
    run(NOW, 114);
    CHECK(has(0xB001) && !has(0xA001) && garment_picture::g_looks == 2 && !garment_picture::g_seen);
    run(NOW, 170);
    CHECK(!has(0xB001) && has(0xA001) && g_body.size() == base().size() + 1);
    CHECK(g_applied == 2 && ai::g_adds == 2 && garment_picture::g_looks == 3 && lines("does NOT show its own picture (asked; its state) - worn in one colour instead") == 1);
    CHECK(now_::gstudio::g_pending.empty() && !logged("0000a001 shows") && now_::gstudio::g_not_drawn.count(0xB001) &&
          now_::gstudio::g_notes.text().find("Wearing 'kit a001' on Lucia, in one colour: the game did not draw its own colours.") != std::string::npos);
    // that piece left F5's cards, and it stays in the game's list: nothing waits for a remove
    CHECK(ai::g_out == std::vector<uint32_t>{0xB001} && ai::added(0xB001) && ai::added(0xB001)->in_cat && ai::added(0xB001)->kind == -1 && !g_touched);
    // F5 was open in between and its set holds the piece: the plain one takes its place there, on both leads' sets
    reset(PERSCHAR_JASON);
    garment_picture::g_drawn = 0;
    now_::gstudio::g_pending.push_back(both(0xA001, 0xB001));
    run(NOW, 104);
    g_wear.kinds[3] = {{0x101, 0}, {0xB001, 0}}, g_wear.was[3] = {{0x102, 0}}, g_wear_alt.base[3] = {{0xB001, 0}};
    run(NOW, 170);
    CHECK(has(0xA001) && !has(0xB001) && g_wear.kinds[3].size() == 2 && g_wear.kinds[3][0].h == 0x101 && g_wear.kinds[3][1].h == 0xA001 && g_wear.was[3][0].h == 0x102 &&
          g_wear_alt.base[3][0].h == 0xA001 && g_touched == 1 && logged("0000b001 is out of F5, 0000a001 stands in its place (in the sets too)"));
    // it cannot be read: it stays as it is
    reset(PERSCHAR_LUCIA);
    garment_picture::g_drawn = -1;
    now_::gstudio::g_pending.push_back(both(0xA001, 0xB001));
    run(NOW, 170);
    CHECK(has(0xB001) && !has(0xA001) && g_applied == 1 && garment_picture::g_looks == 3 && ai::g_out.empty() &&
          lines("whether it shows its own picture cannot be read") == 1);
    // something else is worn by then: nothing is put on
    reset(PERSCHAR_LUCIA);
    garment_picture::g_drawn = 0;
    now_::gstudio::g_pending.push_back(both(0xA001, 0xB001));
    run(NOW, 103);
    g_body = base();
    run(NOW, 170);
    CHECK(!has(0xB001) && !has(0xA001) && g_applied == 1 && !garment_picture::g_looks && lines("0000b001 is not worn any more") == 1);
    puts("PASS GUESS garment_picture=1: the kit with the picture goes on; refused, or shown without it at the third look, the plain kit goes on once, in the sets too");
    // a second Wear: the piece is in the list already; the picture and its name are asked for again (a load may have lost them)
    for (int k = 0; k < 3; ++k) {
        reset(PERSCHAR_LUCIA);
        now_::gstudio::g_pending.push_back(both(0xA001, 0xB001));
        run(NOW, 110);
        CHECK(has(0xB001) && ai::g_adds == 1 && !garment_picture::g_ready);
        g_body = base();  // (a load: the game dresses her itself)
        if (k == 1) garment_picture::g_lost = "the game's table of picture names is full (9 of 9)";
        if (k == 2) garment_picture::g_other = 5;
        const int seen = garment_picture::g_seen;
        now_::gstudio::g_pending.push_back(both(0xA001, 0xB001));
        now_::gstudio::g_pending.back().at = g_now;
        run(NOW, 130);
        CHECK(garment_picture::g_ready == 1 && has(k ? 0xA001 : 0xB001) && !has(k ? 0xB001 : 0xA001) && ai::g_adds == (k ? 2 : 1));
        CHECK(garment_picture::g_looks == (k ? 1 : 2) && garment_picture::g_seen == seen + (k == 1 ? 0 : 1));
        CHECK(!k || logged(k == 1 ? "without its own picture - the game's table of picture names is full (9 of 9)" : "without its own picture - its kit holds another picture now"));
    }
    puts("PASS a second Wear asks again for the picture and its name; what cannot be put back is worn in one colour");
    // take-off: whichever of the two is worn
    for (const uint32_t worn : {0xA001u, 0xB001u}) {
        reset(PERSCHAR_LUCIA);
        g_body.push_back({worn, 0});
        ai::g_items.push_back({worn, 0, true, "kit", "gs", 0});
        auto p = both(0xA001, 0xB001);
        p.on = false;
        now_::gstudio::g_pending.push_back(p);
        run(NOW);
        CHECK(!has(worn) && g_body.size() == 3 && g_applied == 1 && now_::gstudio::g_notes.text() == "Taken off.");
    }
    puts("PASS a take-off finds the piece with the picture and the plain one");

    // 6. region colours of the plain piece: also with one region, six tries, one line for each reason
    for (const int regions : {1, 3}) {
        reset(PERSCHAR_LUCIA);
        g_colours = [](int n) { return n < 2 ? std::string("no played body") : std::string("the game gives it no colour block"); };
        auto p = wear<now_::gstudio::Pending>(0xA001, 95);
        p.regions = regions;
        now_::gstudio::g_pending.push_back(p);
        run(NOW, 170);
        CHECK(g_colour_tries == 6 && lines("the colours of 0000a001 did not go on") == 2 && lines("(try 1 of 6) - no played body") == 1 &&
              lines("(try 3 of 6) - the game gives it no colour block") == 1);
    }
    reset(PERSCHAR_LUCIA);
    g_colours = [](int n) { return n < 1 ? std::string("no played body") : std::string(); };
    auto p = wear<now_::gstudio::Pending>(0xA001, 95);
    p.regions = 2;
    now_::gstudio::g_pending.push_back(p);
    run(NOW, 170);
    CHECK(g_colour_tries == 2 && lines("did not go on") == 1);
    puts("PASS region colours that do not go on say why, one line for each reason (0.42.0: silence)");
    return failed ? 1 : 0;
}
'''
with TemporaryDirectory() as directory:
    exe = Path(directory) / 'wear_close'
    build = subprocess.run(['clang++', '-std=c++20', '-O0', '-fsanitize=address,undefined', '-I', src,
                            '-x', 'c++', '-', '-o', exe], cwd=directory, input=code, text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    check('replay: builds (production world_tick, put_on_its_way, world_note, request finishing; 0.41.1 variants)',
          build.returncode == 0)
    if build.returncode:
        print(build.stdout[-6000:])
    else:
        run = subprocess.run([exe], cwd=directory, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        print(run.stdout.rstrip())
        check('replay: every case passed under ASan/UBSan', run.returncode == 0 and 'FAIL' not in run.stdout)

# Wiring: the request flag, the switch, README
dress = cut(plugin, 'bool dress(vise::NativeHandle ped, const std::vector<Item>& items, const char* why)\n{', '\n}\n')
check('dress(): a request remembers whether it is a Wear\'s (soft), next to the slot it takes',
      'bool g_pending_soft = false;' in plugin and
      'g_pending = c;\n        g_pending_ped = ped;\n        g_pending_id = g_look_backend.id;\n        g_pending_at = g_now;\n        g_pending_soft = g_dress_soft;\n' in dress)
soft = [f.name for f in [*src.rglob('*.inc'), src / 'plugin.cpp'] for _ in range(f.read_text().count('g_dress_soft = true'))]
check('the only soft dress() calls: local_garment.inc put() and the game wardrobe\'s back_on(), each with g_dress_soft set around its own call',
      sorted(soft) == ['local_garment.inc', 'vise_wardrobe.inc'] and
      all((src / f).read_text().count('const bool soft = g_dress_soft;\n') == 1 and (src / f).read_text().count('g_dress_soft = soft;\n') == 1 for f in soft))
check('ini: wear_waits defaults on, is read, written to a new ini and logged',
      'bool wear_waits = true;' in plugin and 'k == "wear_waits"' in plugin and '"wear_waits=1\\n"' in plugin and
      'config: wear_waits=%d (GUESS, 0.41.2' in plugin and 'int(g_cfg.wear_waits)' in plugin)
check('put_on_its_way: the Wear\'s own request first and always; the GUESS list only with wear_waits',
      ways.index('coll_valid(::g_pending) && g_pending_soft') < ways.index('if (!g_cfg.wear_waits)\n        return nullptr;') <
      ways.index('guess = true;'))
check('world_tick: no polling - nothing is put on again; the hold re-queues the Wear, the cap is 10 s',
      'q.hold.step(busy ? busy : "", g_now, 10.0, fresh)' in tick and tick.count('ai::put(') == 2)
# (the game test decides whether it goes out as 1 or 0: code, new ini and README have to say the same)
picture_on = 'bool garment_picture = true;' in plugin
check('ini: garment_picture is on or off by default (GUESS), is read, written to a new ini and logged',
      picture_on != ('bool garment_picture = false;' in plugin) and 'k == "garment_picture"' in plugin and '"garment_picture=%d\\n"' % picture_on in plugin and
      'config: garment_picture=%d (GUESS' in plugin and 'int(g_cfg.garment_picture)' in plugin)
check('a garment the game did not draw in its own colours goes on in one colour at once the next time; the note in F5 says why',
      'g_not_drawn.count(picture_item_of(e))' in studio and studio.count('p.one_colour = no_picture = ') == 3 and 'g_not_drawn.insert(w.item);' in looks and
      'ai::put(*a, true, p.gave_up)' in tick and 'ai::retire(p.gave_up, *a);' in tick and 'ai::remove(' not in studio)
check('README: the garment_picture row', '| `garment_picture` | %d (the default; new in 0.42.1)' % picture_on in readme)
check('ini: garment_fit defaults on, is read, written to a new ini and logged; Garment Studio reads the same line',
      'bool garment_fit = true;' in plugin and 'k == "garment_fit"' in plugin and '"garment_fit=1\\n"' in plugin and
      'config: garment_fit=%d (' in plugin and 'int(g_cfg.garment_fit)' in plugin and
      'ini_on(plugins, "garment_fit", true)' in (src / 'garment_studio/helper_main.cpp').read_text())
check('README: the garment_fit row', '| `garment_fit` | 1 (the default; new in 0.42.1)' in readme)
# (the game test decides whether it goes out as 1 or 0: code, the helper, new ini and README have to say the same)
muscles_on = 'bool garment_muscles = true;' in plugin
check('ini: garment_muscles is on or off by default (GUESS), is read, written to a new ini and logged; Garment Studio reads the same line',
      muscles_on != ('bool garment_muscles = false;' in plugin) and 'k == "garment_muscles"' in plugin and '"garment_muscles=%d\\n"' % muscles_on in plugin and
      'config: garment_muscles=%d (GUESS' in plugin and 'int(g_cfg.garment_muscles)' in plugin and
      'ini_on(plugins, "garment_muscles", %s)' % ('true' if muscles_on else 'false') in (src / 'garment_studio/helper_main.cpp').read_text())
check('README: the garment_muscles row', '| `garment_muscles` | %d (the default; new in 0.42.2)' % muscles_on in readme)
check('README: the wear_waits row', '| `wear_waits` | 1 (the default; new in 0.41.2)' in readme)
if failures:
    print('wear_close: FAILED ' + ', '.join(failures))
    sys.exit(1)
print('wear_close: all passed')
