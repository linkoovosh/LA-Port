"""An eye colour that came off, or could not go on yet, goes on again by itself (0.42.4, #138, modmee.ini: eye_again).

A player wrote that the colour of the eyes goes back to brown with a mask, with other clothes and when the character is switched, and
stays brown. In players' logs a colour was gone for 15 seconds to 12 minutes, until F5 was closed or the game dressed the character:
every change of the look gave the colour one try, and nothing asked again when that try came too early or the game wrote its own
texture a moment later. The cases below are the ones in those logs.

The real scan(), drawing(), step_lease(), prepare(), editor(), tick() and press() run on a small piece of memory that is laid out
like the game's: an actor, its drawing, three materials for the eyes. What the game does to it, and when, is written in each case.
Also: a game that takes the colour off every time is left alone after eight tries, a look that is built all the time does not
keep Modmee busy, a refusal that is final is not repeated, and eye_again=0 is 0.42.3.
"""
from pathlib import Path
import subprocess
import tempfile
from _steady_fixture import faults

root = Path(__file__).resolve().parents[1]
src = root / "source/src"
live = (src / "iris_live.inc").read_text()
surface = (src / "iris_surface.inc").read_text()
new = (src / "core/eye_again.hpp").exists()


def cut(text, a, b):
    i = text.index(a)
    return text[i:text.index(b, i)]


names = cut(surface, "constexpr uint64_t TAG", "// SETTER ends in gbuf_material")
drawings = cut(surface, "struct Material {", "uint64_t key_for(")
lease = cut(surface, "struct Lease {", "// Resolve the actual worn state")
prepare = cut(surface, "bool prepare(", "} // namespace surface")
asks = cut(live, "struct Ask {", '#include "iris_surface.inc"')
press = cut(live, "void let_go()", "}  // namespace iris_live")

fixture = r"""
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>
""" + ('#include "core/eye_again.hpp"\n' if new else "") + faults + r"""
double g_now = 100;
std::vector<std::string> lines;
void logf(const char* f, ...) {
    char b[2048]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    char t[32]; snprintf(t, sizeof t, "[%8.2f] ", g_now); lines.push_back(std::string(t) + b);
}
int said(const char* what, size_t from = 0) { int n = 0; for (size_t i = from; i < lines.size(); ++i) n += lines[i].find(what) != std::string::npos; return n; }

// ---- the game's memory: what can be read lies in here, everything else is not there
alignas(16) uint8_t memory[48 << 20];
size_t used = 0x200;
uintptr_t room(size_t n) { used = (used + 15) & ~size_t(15); const auto a = uintptr_t(memory) + used; used += n; assert(used < sizeof memory); return a; }
template<class T> bool rd(uintptr_t a, T& v) {
    if (a < uintptr_t(memory) || a + sizeof v > uintptr_t(memory) + sizeof memory) return false;
    memcpy(&v, reinterpret_cast<void*>(a), sizeof v); return true;
}
template<class T> void put(uintptr_t a, T v) { assert(a >= uintptr_t(memory) && a + sizeof v <= uintptr_t(memory) + sizeof memory); memcpy(reinterpret_cast<void*>(a), &v, sizeof v); }
struct RawPool { uintptr_t storage; uint32_t stride, capacity, used, reserved; uintptr_t pages; uint64_t free_head; uintptr_t slots; uint32_t mask, padding; };
constexpr uintptr_t RVA_PED_POOL = 0x100;
const uintptr_t g_base = uintptr_t(memory);
RawPool peds{};
template<class F> void visit_ped_pool(F f) {
    for (uint32_t i = 0; i < peds.capacity; ++i) { uint32_t tag = 0; rd(peds.slots + 4 * i, tag); if (tag) f(peds, size_t(i), tag, peds.storage + size_t(i) * peds.stride, uint64_t(0)); }
}
int writes;                              // the game's own function that puts a texture on a material, called by Modmee
uint32_t next_id = 1;
void on_material(uintptr_t sh, uintptr_t tagged) {
    uintptr_t par = 0, desc = 0, words = 0;
    rd(sh + 16, par); rd(sh + 48, desc); rd(desc, words);
    put(par + 32, tagged); put(words, next_id++);
}
void game_sets(uintptr_t sh, uint32_t, uint32_t, uintptr_t tagged, uintptr_t) { ++writes; on_material(sh, tagged); }
#define IRIS_AT(rva) uintptr_t(&game_sets)

// ---- the rest of the plugin, as far as this code sees it
constexpr uint32_t PERSCHAR_LUCIA = 1, PERSCHAR_JASON = 2;
constexpr int P_FACE = 3;
uint32_t g_who_played = 1, g_cc_who = 1, g_load_over_gen = 1, g_wd_gen = 1;
bool g_load_now, g_load_screen, g_npc_browse, coll_pending, cloth_busy, held;
struct { bool open = false, cmp = false; int page = P_FACE; } g_cc;
struct { bool on = false; } g_pe, g_subj;
int g_pending;
bool coll_valid(int) { return coll_pending; }
namespace vise { struct NativeHandle { uint64_t lo = 0, hi = 0; }; }
bool same_h(vise::NativeHandle a, vise::NativeHandle b) { return a.lo == b.lo && a.hi == b.hi; }
struct { uint32_t who = 1; vise::NativeHandle h{7, 7}; double mir_at = 0; } g_doll;
uintptr_t doll, me;
uintptr_t cc_doll_ptr() { return doll; }
uintptr_t cc_pose_target() { return doll; }
uintptr_t real_player_ptr() { return me; }
bool who_fresh() { return true; }
namespace clothing_rgb { bool busy() { return cloth_busy; } bool eligibleWorld() { return !held; } }
namespace material_rgb { bool irisOpen = true; struct { int rgb = 0; void reset() { rgb = 0; } } irisColour; }
struct Cfg { bool eye_worker = true, eye_again = true; } g_cfg;
namespace story_body {
constexpr uint32_t face = 0x77;
std::set<uint32_t> known;                // the eye pieces whose place the game's tables have now
uint32_t place(uint32_t h) { return known.count(h) ? face : 0x10; }
}
namespace dv2 { uint32_t baked_slot(uint32_t) { return 0; } }

namespace iris_live {
constexpr int A_APPLY = 7621, A_RESET = 7622, A_PREVIEW_RGB = 7623, A_RESET_PREVIEW = 7624;
std::map<uint32_t, int> saved;
int saved_rgb(uint32_t who) { auto i = saved.find(who); return i == saved.end() ? -1 : i->second; }
void saved_set(uint32_t who, int rgb) { if (rgb < 0) saved.erase(who); else saved[who] = rgb; }
int stores;
bool saved_store() { ++stores; return true; }
void saved_load() {}
std::vector<int> g_saved;
std::atomic<uint32_t> g_seen{0};
bool pools_again;
namespace pool {
bool g_fault; int g_mounts; std::set<uint64_t> in;
bool resolves(uint64_t k) { return in.count(k); }
int mount(const std::string&, uint64_t k, std::string&) { in.insert(k); ++g_mounts; return 1; }
}
enum class EyeMade { here, later, yes, no };
std::map<uint64_t, int> asked_for;       // the picture of a colour takes a few pictures of the game to make, beside it
bool eye_making() { return false; }
EyeMade eye_beside(uint64_t, uint32_t, uint64_t key, bool, std::filesystem::path& file, std::string&) { file = "eye.ttpf"; return ++asked_for[key] < 4 ? EyeMade::later : EyeMade::yes; }
bool own_pool(uint64_t, uint32_t, uint64_t, std::filesystem::path&, std::string&, bool) { return true; }
std::string narrow(const std::filesystem::path& p) { return p.string(); }
""" + asks + r"""
namespace surface {
""" + names + r"""
constexpr uintptr_t LUCIAS = 0x5000, JASONS = 0x5100, OTHER = 0x6000;  // the textures of the game: each lead's own, one that is on for a moment
const char* renderer_why = ""; uint8_t renderer_seen[4]{};
const char* cannot;                      // this game's code is not the one Modmee knows
const char* incompatible() { return cannot; }
bool abi_ok() { return !cannot; }
std::string probe_line() { return ""; }
std::string probe_advice(const char*) { return "Eye colours are off."; }
void note_front() {}
namespace tex {
struct T { uintptr_t entry = 0; bool known = true; int mip_c = 4, mip_e = 4; bool moves_a = false, moves_b = false; unsigned refs = 1; bool ready() const { return entry != 0; } };
int loads;
T read(uint64_t k) { T t; t.entry = k == LUCIA_MAP ? LUCIAS : k == JASON_MAP ? JASONS : pool::in.count(k) ? uintptr_t(0x9000000 + (k & 0xffffff)) : 0; return t; }
std::string text(const T&) { return ""; }
int warm(uint64_t k, uintptr_t& e) { ++loads; e = read(k).entry; return e ? 1 : 0; }
int bind(uint64_t, uintptr_t& b) { b = 1; return 1; }
void unbind(uintptr_t) {} void unwarm(uintptr_t) {}
}
""" + drawings + r"""
// ---- the game draws somebody: a new list of pieces, new materials, `texture` on the eyes
std::map<uintptr_t, uint32_t> eye_of;    // actor -> its eye piece
void build(uintptr_t p, std::vector<uint32_t> pieces, uintptr_t texture, bool whole = true) {
    const unsigned n = unsigned(pieces.size());
    const auto data = room(128), list = room(272 * n), rows = room(80 * n);
    put(data + 24, n); put(data + 28, n); put(data + 32, list); put(data + 40, n); put(data + 44, whole ? n : 0u); put(data + 48, rows);
    for (unsigned i = 0; i < n; ++i) {
        const bool eye = pieces[i] == LUCIA_EYE || pieces[i] == JASON_EYE;
        put(list + 272 * i + 16, pieces[i]); put(list + 272 * i + 28, eye ? story_body::face : 0x10u);
        if (eye) eye_of[p] = pieces[i];
        for (unsigned k = 0; k < 3; ++k) {
            const auto row = rows + 80 * i + 24 * k, mesh = room(32), group = room(32), shp = room(16), sh = room(64), effp = room(16), eff = room(96), par = room(48),
                       desc = room(32), words = room(16), map = room(16), defs = room(16);
            put(row, mesh); put(row + 8, group); put(mesh + 16, room(16)); put(group + 24, uint16_t(1)); put(group + 16, shp); put(shp, sh);
            put(sh, effp); put(effp, eff); put(sh + 16, par); put(sh + 48, desc); put(desc, words);
            put(eff, uint8_t(0)); put(eff + 1, uint8_t(7)); put(eff + 4, uint8_t(1)); put(eff + 8, map); put(eff + 80, defs);
            put(defs, 0xc8e8c282u); put(defs + 8, uint16_t(4)); put(defs + 12, uint8_t(0)); put(map + 4, uint8_t(0));
            put(par + 32, TAG | (eye ? texture : 0x7000)); put(words, next_id++);
        }
    }
    put(ptr(p + 40) + 0x150, data);
}
template<class F> bool each_eye(uintptr_t p, F f) {
    const auto data = ptr(ptr(p + 40) + 0x150), list = ptr(data + 32), rows = ptr(data + 48);
    bool found = false;
    for (unsigned i = 0; i < at<uint32_t>(data + 28); ++i)
        if (at<uint32_t>(list + 272 * i + 16) == eye_of[p]) for (unsigned k = 0; k < 3; ++k) found = true, f(ptr(ptr(ptr(rows + 80 * i + 24 * k + 8) + 16)));
    return found;
}
void game_puts(uintptr_t p, uintptr_t texture) { each_eye(p, [&](uintptr_t sh) { on_material(sh, TAG | texture); }); }
bool wears(uintptr_t p, uintptr_t texture) { bool all = true; return each_eye(p, [&](uintptr_t sh) { all = all && (ptr(ptr(sh + 16) + 32) & ~TAG) == texture; }) && all; }
void whole(uintptr_t p, bool yes) { const auto data = ptr(ptr(p + 40) + 0x150); put(data + 44, yes ? at<uint32_t>(data + 28) : 0u); }

Source source_for(uint32_t who, bool preview, bool explain = false) {
    const auto p = preview ? cc_doll_ptr() : real_player_ptr();
    const auto item = p ? eye_of[p] : 0;
    if (!item || story_body::place(item) != story_body::face) { if (explain) logf("IRIS: %s missing, ambiguous or unrecognised eye state pieces 20 eyes 0", preview ? "F5" : "player"); return {}; }
    return {who, item, BASE_EYE, item == LUCIA_EYE ? LUCIA_MAP : JASON_MAP};
}
uint64_t key_for(const Source& s, uint32_t rgb) { return (uint64_t(s.item) << 32) | rgb; }
""" + lease + r"""
bool dressed = true;                     // the preview has all its clothes
bool editor_ready() { return dressed; }
std::string editor_state() { return ""; }
std::string world_state() { return ""; }
""" + prepare + r"""
}
void tick() { surface::tick(); }
bool editing() { return g_cc.open && material_rgb::irisOpen; }
""" + press + r"""
}
using namespace iris_live;
using namespace iris_live::surface;

int bad;
void want(bool ok, const char* what) { printf("    %s: %s\n", ok ? "ok" : "FAILED", what); if (!ok) ++bad; }
std::multimap<double, std::function<void()>> steps;  // what the game does later
template<class F> void in(double s, F f) { steps.emplace(g_now + s, f); }
void one() {                             // one picture of the game, 60 in a second
    g_now += 1 / 60.0;
    while (!steps.empty() && steps.begin()->first <= g_now) { auto f = steps.begin()->second; steps.erase(steps.begin()); f(); }
    iris_live::tick();
}
void seconds(double s) { for (const double t = g_now + s; g_now < t;) one(); }
bool shows(uintptr_t p, int rgb) { return wears(p, uintptr_t(0x9000000 + rgb)); }
// Seconds until the colour is on and stays on for two seconds; < 0: not within `most`
double back(uintptr_t& p, int rgb, double most) {
    double since = -1; const double t = g_now;
    while (g_now - t < most) { one(); if (!shows(p, rgb)) since = -1; else if (since < 0) since = g_now; else if (g_now - since > 2) return since - t; }
    return -1;
}
void told(const char* what, double s) { if (s < 0) printf("  %s: not on again in two minutes\n", what); else printf("  %s: on again after %.1f s\n", what, s); }
std::vector<uint32_t> clothes(uint32_t who, bool mask) { std::vector<uint32_t> v{0x101, 0x102, who == 1 ? LUCIA_EYE : JASON_EYE, 0x103}; if (mask) v.push_back(0x777); return v; }
uintptr_t own(uint32_t who) { return who == 1 ? LUCIAS : JASONS; }
const char* lead(uint32_t who) { return who == 1 ? "Lucia" : "Jason"; }
uintptr_t bodies[5];                     // [1] Lucia, [2] Jason, [3] and [4] copies in F5
const int COLOUR[3] = {0, 0x3b7dd8, 0x5a9e46};
void game_starts(uint32_t who) {
    peds = {room(8 * 0x100), 0x100, 8, 5, 0, 0, 0, room(4 * 8), 0x40000000, 0};
    const auto raw = room(sizeof peds); put(raw, peds); put(g_base + RVA_PED_POOL, raw);
    for (unsigned i = 0; i < 5; ++i) { bodies[i] = peds.storage + 0x100 * i; put(peds.slots + 4 * i, 0x40000000u | i); put(bodies[i] + 40, room(0x200)); }
    story_body::known = {LUCIA_EYE, JASON_EYE};
    build(bodies[1], clothes(1, false), LUCIAS); build(bodies[2], clothes(2, false), JASONS);
    build(bodies[3], clothes(who, false), own(who)); build(bodies[4], clothes(who, false), own(who));
    saved = {{1, COLOUR[1]}, {2, COLOUR[2]}};
    g_who_played = g_cc_who = g_doll.who = who; me = bodies[who]; doll = bodies[3];
    seconds(6);
    want(shows(me, COLOUR[who]), "the saved colour is on after the start");
}
void f5(bool open) { g_cc.open = open; }
size_t mark() { return lines.size(); }

// A mask from the game's own wheel: new eyes, and a moment later the game writes its own texture on them. Nobody tells Modmee.
void mask(uint32_t who) {
    game_starts(who);
    for (const bool on : {true, false}) {
        build(me, clothes(who, on), own(who));
        in(0.7, [] { game_puts(me, OTHER); }); in(0.85, [who] { game_puts(me, own(who)); });
        seconds(1.1);                    // (Modmee had the colour on the new eyes, the game took it off)
        const double s = back(me, COLOUR[who], 120);
        told((std::string(lead(who)) + ", mask " + (on ? "on" : "off")).c_str(), s);
        want(s >= 0 && s < 3, "the colour comes back within three seconds, nobody opened F5");
    }
}
// The game writes its own texture on the same eyes (a wardrobe closes, a save).
void refresh(uint32_t who) {
    game_starts(who);
    game_puts(me, OTHER); in(0.1, [who] { game_puts(me, own(who)); });
    const double s = back(me, COLOUR[who], 120);
    told((std::string(lead(who)) + ", the game refreshes the look").c_str(), s);
    want(s >= 0 && s < 3, "the colour comes back within three seconds");
}
// Clothes change while Modmee itself is still dressing: the new eyes cannot be taken over in that moment.
void dressing(uint32_t who) {
    game_starts(who);
    coll_pending = true; build(me, clothes(who, true), own(who)); in(0.9, [] { coll_pending = false; });
    const double s = back(me, COLOUR[who], 120);
    told((std::string(lead(who)) + ", other clothes while Modmee dresses").c_str(), s);
    want(s >= 0 && s < 4, "the colour comes on when that is done");
}
// A large look: its eyes are not drawn for longer than the second Modmee waits.
void slow(uint32_t who) {
    game_starts(who);
    build(me, clothes(who, true), own(who), false); in(2.4, [] { whole(me, true); });
    const double s = back(me, COLOUR[who], 120);
    told((std::string(lead(who)) + ", eyes not drawn for 2.4 s").c_str(), s);
    want(s >= 0 && s < 6, "the colour comes on once the eyes are drawn");
}
// The other character: the only try comes after a second, their eyes are drawn later than that.
void change(uint32_t from) {
    const uint32_t to = 3 - from;
    game_starts(from);
    g_who_played = g_cc_who = g_doll.who = to; me = bodies[to];
    build(me, clothes(to, false), own(to), false); in(2.2, [] { whole(me, true); });
    const double s = back(me, COLOUR[to], 120);
    told((std::string("switched to ") + lead(to)).c_str(), s);
    want(s >= 0 && s < 6, "their own colour comes on");
}
// After a load the game's tables do not have the eye piece yet.
void tables(uint32_t who) {
    game_starts(who);
    g_load_now = true; seconds(1); g_load_now = false; ++g_load_over_gen;
    story_body::known.clear(); in(3.5, [] { story_body::known = {LUCIA_EYE, JASON_EYE}; });
    build(me, clothes(who, false), own(who));
    const double s = back(me, COLOUR[who], 120);
    told((std::string(lead(who)) + ", a load, the eye piece known after 3.5 s").c_str(), s);
    want(s >= 0 && s < 9, "the colour comes on once the game knows the piece");
}
// Somebody else's look brings another eye piece; the game makes the drawing anew, or the whole body (a wake-up, a mission).
void anew(uint32_t who) {
    game_starts(who);
    build(me, clothes(3 - who, true), own(3 - who));
    double s = back(me, COLOUR[who], 120);
    told((std::string(lead(who)) + ", somebody else's eyes").c_str(), s);
    want(s >= 0 && s < 4, "the colour comes onto the other eyes");
    seconds(10); put(me + 40, room(0x200)); build(me, clothes(who, false), own(who));
    s = back(me, COLOUR[who], 120);
    told((std::string(lead(who)) + ", a new drawing").c_str(), s);
    want(s >= 0 && s < 4, "the colour comes onto the new drawing");
    seconds(10); me = bodies[4]; build(me, clothes(who, false), own(who));
    s = back(me, COLOUR[who], 120);
    told((std::string(lead(who)) + ", a new body").c_str(), s);
    want(s >= 0 && s < 4, "the colour comes onto the new body");
}
// F5: the copy's eyes are refreshed, or built anew, without a change of the wardrobe.
void preview(uint32_t who) {
    game_starts(who);
    f5(true); seconds(4);
    want(shows(doll, COLOUR[who]), "F5 shows the saved colour");
    game_puts(doll, OTHER); in(0.2, [who] { game_puts(doll, own(who)); });
    double s = back(doll, COLOUR[who], 120);
    told((std::string("F5, ") + lead(who) + ", the copy is refreshed").c_str(), s);
    want(s >= 0 && s < 3, "the preview gets the colour back");
    material_rgb::irisColour.rgb = 0x101010; press(A_PREVIEW_RGB); seconds(3);
    want(shows(doll, 0x101010), "another colour is tried on");
    game_puts(doll, OTHER); in(0.2, [who] { game_puts(doll, own(who)); });
    s = back(doll, 0x101010, 120);
    told("F5, a colour that is only tried on", s);
    want(s >= 0 && s < 3 && saved_rgb(who) == COLOUR[who], "it comes back too and is still not saved");
}
// Apply in F5, and the copy is built anew before the colour is on it: the choice is not lost.
void apply(uint32_t who) {
    game_starts(who);
    f5(true); seconds(4);
    material_rgb::irisColour.rgb = 0x202020; press(A_APPLY); one(); one();
    build(doll, clothes(who, false), own(who), false); in(2.8, [] { whole(doll, true); });
    const double s = back(doll, 0x202020, 120);
    told((std::string("Apply for ") + lead(who) + " while the copy is built").c_str(), s);
    want(s >= 0 && s < 6, "the colour comes onto the preview");
    want(saved_rgb(who) == 0x202020 && stores == 1, "and is saved, once");
    f5(false);
    want(back(me, 0x202020, 20) >= 0, "the character has it after F5 closed");
#ifdef NEW
    // closed too early: said
    f5(true); seconds(4); build(doll, clothes(who, false), own(who), false);
    material_rgb::irisColour.rgb = 0x303030; press(A_APPLY); seconds(1.5);
    f5(false); seconds(1);
    want(saved_rgb(who) == 0x202020 && g_left.text.find("Not saved") != std::string::npos, "F5 closed before it was on: not saved, and F5 says so next time");
#endif
}
#ifdef NEW
// The game takes the colour off every time: a few tries, then quiet, and again only with another look.
void every_time() {
    game_starts(1);
    bool fights = true; int taken = 0;
    std::function<void()> game = [&] { if (fights && shows(me, COLOUR[1])) { ++taken; in(0.2, [] { game_puts(me, LUCIAS); }); } in(0.5, game); };
    game();
    const int before = writes; const auto from = mark();
    seconds(400);
    printf("  the game takes it off every time: taken off %d times, %d writes, %d lines in the log in 400 s\n", taken, writes - before, int(lines.size() - from));
    want(taken <= 9 && writes - before <= 3 * 8, "eight tries at most");
    want(said("still not on after 8 tries", from) == 1, "the log says once that it gave up");
    const int quiet = writes; seconds(600);
    want(writes == quiet, "then the eyes are left alone");
    fights = false; build(me, clothes(1, true), LUCIAS);
    const double s = back(me, COLOUR[1], 120);
    told("another look after that", s);
    want(s >= 0 && s < 3, "another look gets the colour again");
}
// A look that is built anew all the time and whose eyes are never complete: twenty tries, then one in five seconds.
void restless() {
    game_starts(1);
    std::function<void()> game = [&] { build(me, clothes(1, true), LUCIAS, false); in(0.3, game); };
    game();
    const auto from = mark(); const int loads = tex::loads;
    seconds(300);
    const int tries = said("asked again", from);
    printf("  a look built three times a second for 300 s: asked %d times, %d textures loaded\n", tries, tex::loads - loads);
    want(tries <= 81 && tex::loads == loads, "twenty tries, then one in five seconds, and nothing is loaded for them");
    steps.clear(); build(me, clothes(1, true), LUCIAS);
    const double s = back(me, COLOUR[1], 40);
    told("and when the look stays", s);
    want(s >= 0 && s < 7, "the colour comes on");
}
// A refusal that is final in this start of the game: one line for each event, as in 0.42.3.
void final_refusal() {
    game_starts(1);
    cannot = "texture lookup"; f5(true); seconds(1); f5(false); build(me, clothes(1, true), LUCIAS); seconds(1);
    const auto from = mark(); seconds(300);
    want(said("asked again", from) == 0 && said("refused", from) <= 1, "nothing is asked again when this game cannot do it");
    cannot = nullptr;
}
// A colour that is not wanted any more, a hold of the game, many changes in a row, one refusal told once.
void others() {
    game_starts(1);
    game_puts(me, OTHER); seconds(0.55);                      // lost, the next try is planned
    held = true; in(0.1, [] { game_puts(me, LUCIAS); }); const int before = writes; seconds(60);
    want(writes == before && !shows(me, COLOUR[1]), "nothing is written while the game holds the character");
    held = false;
    want(back(me, COLOUR[1], 10) >= 0, "and the try is made right after");
    seconds(10);
    double worst = 0; bool all = true;
    for (int i = 0; i < 20; ++i) {
        build(me, clothes(1, i % 2 == 0), LUCIAS); in(0.7, [] { game_puts(me, OTHER); }); in(0.85, [] { game_puts(me, LUCIAS); }); seconds(1.1);
        const double s = back(me, COLOUR[1], 60); all = all && s >= 0; worst = std::max(worst, s);
    }
    printf("  twenty changes in a row: at most %.1f s without the colour\n", worst);
    want(all && worst < 2, "every one of many changes in a row gets it back at once");
    seconds(10);
    const auto from = mark();
    whole(me, false); seconds(100);
    printf("  eyes not drawn for 100 s: %d lines in the log\n", int(lines.size() - from));
    want(said("refused: eye drawing incomplete", from) == 1 && said("asked again", from) == 8, "a refusal is told once, each try has one line");
    whole(me, true); build(me, clothes(1, false), LUCIAS); want(back(me, COLOUR[1], 20) >= 0, "the next look has it");
    game_puts(me, OTHER); seconds(0.55); in(0.05, [] { game_puts(me, LUCIAS); });
    saved.erase(1); const int now = writes; seconds(100);
    want(writes == now && wears(me, LUCIAS), "a colour that was taken out of the file meanwhile does not come back");
}
// eye_again=0: as 0.42.3
void off() {
    g_cfg.eye_again = false;
    game_starts(1);
    game_puts(me, OTHER); in(0.1, [] { game_puts(me, LUCIAS); });
    want(back(me, COLOUR[1], 120) < 0 && said("asked again") == 0, "eye_again=0: one try per change, it stays off");
    f5(true); seconds(2); f5(false);
    want(back(me, COLOUR[1], 10) >= 0, "until F5 is opened and closed");
}
#endif

int main(int, char** v) {
    const std::string c = v[1]; const uint32_t who = uint32_t(atoi(v[2]));
    const std::map<std::string, void (*)(uint32_t)> each{{"mask", mask}, {"refresh", refresh}, {"dressing", dressing}, {"slow", slow}, {"change", change}, {"tables", tables}, {"anew", anew}, {"preview", preview}, {"apply", apply}};
    if (const auto i = each.find(c); i != each.end()) i->second(who);
#ifdef NEW
    else if (c == "every_time") every_time();
    else if (c == "restless") restless();
    else if (c == "final") final_refusal();
    else if (c == "others") others();
    else if (c == "off") off();
#endif
    else return 9;
    if (bad || (v[3] && !strcmp(v[3], "log"))) for (const auto& l : lines) printf("      %s\n", l.c_str());
    return bad != 0;
}
"""


def main():
    import os
    import sys
    from concurrent.futures import ThreadPoolExecutor
    cases = [(c, w) for c in ("mask", "refresh", "dressing", "slow", "change", "tables", "anew", "preview", "apply") for w in (1, 2)]
    if new:
        cases += [(c, 1) for c in ("every_time", "restless", "final", "others", "off")]
    wanted = sys.argv[1:]
    with tempfile.TemporaryDirectory(prefix="modmee-eye-again-") as tmp:
        t = Path(tmp)
        (t / "t.cpp").write_text(fixture)
        subprocess.run(["clang++", "-std=c++20", "-O1", "-Wall", "-Wextra", "-Wno-unused-function", "-Wno-unused-parameter", "-Wno-unused-variable", "-Wno-unused-but-set-variable",
                        "-Wno-missing-field-initializers", "-Wno-ignored-attributes", "-Wno-return-type", "-Wno-dangling-else", "-I", str(src),
                        "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", *(["-DNEW"] if new else []), str(t / "t.cpp"), "-o", str(t / "eye"), "-lpthread"], check=True)

        def run(case):
            return case, subprocess.run([str(t / "eye"), case[0], str(case[1]), *(["log"] if wanted else [])], capture_output=True, text=True, timeout=100)
        with ThreadPoolExecutor(min(4, os.cpu_count() or 1)) as jobs:
            done = list(jobs.map(run, [c for c in cases if not wanted or c[0] in wanted]))
    red = 0
    for (name, who), r in done:
        print(f"{'ok' if not r.returncode else 'FAILED'} {name} {who}")
        print(r.stdout + r.stderr, end="")
        red += r.returncode != 0
    if red:
        raise SystemExit(f"{red} of {len(done)} cases failed" + ("" if new else " (0.42.3 and earlier: nothing asks again)"))
    print(f"eye again: PASS, {len(done)} cases")


main()
