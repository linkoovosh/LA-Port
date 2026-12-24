#!/usr/bin/env python3
"""F5 shows a copy of the character, and that copy can only be touched from the game script that made it.

#133 (0.42): "opened the menu with Jason selected and the camera is focused on a random NPC". When the script that made
the copy had ended, the copy's record stood for the rest of the game start: the view followed the copy's old place in the
people pool, whoever the game put there next, and no later visit got a copy of its own (a player's log of 0.31.0: 14
visits without one). The handlers here are the plugin's own text (creator.inc, plugin.cpp); the game - its scripts, its
people pool and what each call may be used for - is a small stand-in that stops the test where the game would crash.
"""
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(__file__).resolve().parents[1]
creator = (root / "source/src/creator.inc").read_text()
plugin = (root / "source/src/plugin.cpp").read_text()


def cut(text, first, end, keep_end=False):
    i = text.index(first)
    j = text.index(end, i)
    return text[i:j + len(end) if keep_end else j]


def body(first):
    return cut(creator, first, "\n}\n", True)


def line(text, first):
    return cut(text, first, "\n", True)


tick = body("void cc_doll_tick()\n{")
alone = body("void cc_doll_alone(CcDoll& d)\n{") if "void cc_doll_alone(CcDoll& d)\n{" in creator else ""
whom = body("const char* cc_cam_whom(") if "const char* cc_cam_whom(" in creator else ""
opened = cut(creator, "        if (g_ccam_doll_auto && (g_who_played == PERSCHAR_LUCIA", ";\n", True)
leave = "        if (!d.want || !g_cc.open || gone || !d.ptr || (d.who && !g_subj.on && !g_pe.on)"

fixture = r'''
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>
namespace vise { struct NativeHandle { uint64_t lo = 0, hi = 0; bool valid() const { return lo || hi; } }; struct Vec3 { float x = 0, y = 0, z = 0; }; }
using vise::NativeHandle;
using DWORD = unsigned long;
struct Item { uint32_t h = 0; };
struct SpawnTask { uintptr_t prog = 0; };
constexpr uint32_t PERSCHAR_LUCIA = 0xd058819f, PERSCHAR_JASON = 0xd15ea5e0;
constexpr uint64_t CC_DOLL_MODEL = 0x6B13, CC_DOLL_JASON = 0xFBF1;

int checks = 0, wrong = 0;
std::string scene;
std::vector<std::string> said_lines;
#define WANT(x) (++checks, (x) ? 0 : (++wrong, printf("  WRONG %s: line %d: %s\n", scene.c_str(), __LINE__, #x)))
void logf(const char* f, ...) { char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); said_lines.push_back(b); }
bool said(const char* t) { for (const auto& l : said_lines) if (l.find(t) != l.npos) return true; return false; }

// ---- the game: scripts that run one after the other, and a people pool whose places are given out again
double g_now = 100;
uintptr_t running = 0;   // the script the mod's tick runs in now
struct Body { uintptr_t at = 0; NativeHandle h; uint64_t model = 0; uintptr_t script = 0; bool ours = false, seen = true; };
std::vector<Body> pool;
uint64_t next_id = 1;
Body* at_place(uintptr_t p) { for (auto& b : pool) if (b.at == p) return &b; return nullptr; }
Body* by_handle(NativeHandle h) { for (auto& b : pool) if (b.h.lo == h.lo && b.h.hi == h.hi) return &b; return nullptr; }
Body& arrives(uint64_t model, uintptr_t script, bool ours) {   // the first free place, as the game's pool does it
    uintptr_t p = 0x1000;
    while (at_place(p)) p += 0x1000;
    pool.push_back({p, {next_id++, 7}, model, script, ours, true});
    return pool.back();
}
void goes(uintptr_t p) { std::erase_if(pool, [&](const Body& b) { return b.at == p; }); }
constexpr uintptr_t JASON = 0x1000;   // the played one stands at the first place
int deletes = 0, touched_strangers = 0;
bool exists(NativeHandle h) { return h.valid() && by_handle(h); }
bool gt_ped_live(uintptr_t p) { return at_place(p) != nullptr; }
NativeHandle entity_guid(uintptr_t p) { Body* b = at_place(p); assert(b && "a freed place was handed to the game's routine: the game froze on that (12-09)"); return b->h; }
uintptr_t ped_ptr_by_handle(NativeHandle h) { Body* b = by_handle(h); return b ? b->at : 0; }
uint64_t entity_model(NativeHandle h) { Body* b = by_handle(h); return b ? b->model : 0; }
bool in_owner_script(uintptr_t o) { return o && running == o; }
uintptr_t current_program(int& slot) { slot = 0; return running; }
void delete_ped(NativeHandle& h) {
    if (Body* b = by_handle(h)) { assert(b->script == running && "deleted from another script: the game crashed on that (0.4.0)"); assert(b->ours); ++deletes; goes(b->at); }
}
int cc_q(uint64_t what, NativeHandle h) {
    Body* b = by_handle(h);
    if (what == 0x341ECCCD9DD4E67FULL) return b && b->script == running;
    if (what == 0xA848BFF0F7C2B682ULL) return b && b->ours;
    return b && b->ours ? 0 : 1;
}
void ent_call(uint64_t what, NativeHandle h, int v) { Body* b = by_handle(h); if (!b) return; if (!b->ours) ++touched_strangers; if (what == 0x37B27ED0E86B4B03ULL) b->seen = v; }
NativeHandle real_player_ped() { return at_place(JASON)->h; }
uintptr_t real_player_ptr() { return JASON; }
std::vector<std::pair<uintptr_t, NativeHandle>> peds_of_model(uint64_t m, NativeHandle me) {
    std::vector<std::pair<uintptr_t, NativeHandle>> v;
    for (auto& b : pool) if (b.model == m && b.h.lo != me.lo) v.push_back({b.at, b.h});
    return v;
}
DWORD GetEnvironmentVariableA(const char*, char*, DWORD) { return 0; }
void SetEnvironmentVariableA(const char*, const char*) {}

// ---- the rest of the plugin, as far as these handlers call it
struct { bool editor_copy_watch = true; } g_cfg;
struct { bool open = false; } g_cc;
struct CcCamera { bool held = false; } g_ccam;
int g_ccam_show = 0;
uint32_t g_who_played = PERSCHAR_JASON;
uint32_t g_cc_who = PERSCHAR_JASON;
struct Subj { bool on = false, tick = false, cross = false; uintptr_t ptr = 0, owner = 0; NativeHandle h; uint32_t who = 0, real_who = 0; double seen = 0, since = 0; } g_subj;
uintptr_t player_ptr() { return g_subj.on && g_subj.ptr ? g_subj.ptr : real_player_ptr(); }
uintptr_t cc_show_ptr() { return 0; }
struct IdOut {};
struct PeSession {
    bool on = false, dirty = false, saved = false; int session = 0; std::string label; uint64_t look = 0, model = 0;
    uint32_t look_coll = 0xFFFFFFFF, mid = 0; uint16_t word = 0; IdOut oid;
    void leave() { if (on) session = -1; }
} g_pe;
struct { uint64_t model = 0; uint32_t who = 0; } g_npc;
int guards = 0, adopted = 0, released = 0, holds_ended = 0, copy_resets = 0;
namespace sharing { bool guard() { ++guards; return true; } }
void hold_adopt(uint64_t, uint16_t&, uint32_t, const IdOut&) { ++adopted; }
bool coll_valid(uint32_t c) { return c != 0xFFFFFFFF; }
void coll_release(uint32_t& c) { ++released; c = 0xFFFFFFFF; }
void su_prev_back(const char*) {}
namespace editor_pose { void stop() {} }
void hh_clear_targets() {}
bool tw_other_thread() { return false; }
void cc_cam_lamp() {}
void wd_copy_reset() { ++copy_resets; }
std::map<uintptr_t, double> g_editor_peds;
uintptr_t g_doll_leaving = 0;
void doll_forget(uintptr_t) {}
struct { NativeHandle src; } g_ol;
NativeHandle g_mped, g_tw_h;
double g_show_until = 0;
std::string g_cc_env_last;
void cc_env_sync(NativeHandle, uintptr_t, uint64_t) {}
void cc_env_resync() {}
struct CcMade { uintptr_t ptr, owner; uint64_t model; };
std::vector<CcMade> g_cc_made;
bool same_h(NativeHandle a, NativeHandle b) { return a.valid() && a.lo == b.lo && a.hi == b.hi; }
bool g_ccam_doll_auto = true;
extern float g_ccam_doll_up;
''' + cut(creator, "struct CcDoll {\n", "} g_doll;\n", True) + r'''
void ch_left(const CcDoll&, bool, bool) { ++holds_ended; }
''' + cut(creator, "struct CcOrphan {", "std::vector<CcOrphan> g_cc_orphans;", True) + "\n" + body("void cc_orphan_add(") + \
    line(creator, "double g_cc_made_sweep_at = 0;") + body("void cc_made_note(") + body("uintptr_t cc_doll_ptr()\n{") + alone + whom + \
    body("void cc_orphan_tick()\n{") + r'''
float g_ccam_doll_up = 0.f;

// one pass of the mod inside the running script
uintptr_t shown = 0;   // whom the view follows
void view(uintptr_t custom = 0)
{
''' + line(creator, "    const uintptr_t pp = custom ? custom : cc_doll_ptr()") + r'''    shown = pp;
    if (!g_ccam.held) {
        g_ccam.held = true;
''' + ('        logf("the view shows %s", cc_cam_whom(pp, custom != 0));\n' if whom else "") + r'''    }
}
void copy_tick()
{
    CcDoll& d = g_doll;
''' + cut(tick, "    if (d.st == CcDoll::Off) {\n", "    if (d.st == CcDoll::Ask) {\n") + r'''
    if (d.st == CcDoll::Ask) {   // the stand-in makes the copy at once, in the script that runs now
        if (!d.want || !g_cc.open) { d.st = CcDoll::Off; return; }
        Body& b = arrives(d.made_of(), running, true);
        d.h = b.h, d.owner = running, d.ptr = b.at, d.at = g_now, d.st = CcDoll::On, d.ptr_next = g_now + 0.25;
        g_ccam.held = false;
        if (d.model) g_pe = PeSession{}, g_pe.on = true, g_pe.session = 1, g_pe.model = d.model, g_pe.label = "a person";
        else g_subj = Subj{}, g_subj.on = g_subj.tick = true, g_subj.ptr = d.ptr, g_subj.owner = d.owner, g_subj.h = d.h, g_subj.who = d.who,
             g_subj.real_who = g_who_played, g_subj.seen = g_subj.since = g_now;
        return;
    }
''' + cut(tick, "    if (!in_owner_script(d.owner))", "    if (d.st == CcDoll::Setup) {\n") + r'''
    if (d.st == CcDoll::On) {
        const bool gone = !exists(d.h), relook = false;
        const uint64_t look_to = 0;
''' + cut(tick, "        if (!gone && g_now >= d.ptr_next) {\n", "        // A look of the other sex came or went") + line(tick, leave) + r'''
            g_pe = PeSession{};
            if (g_subj.on) g_subj = Subj{}, g_ccam.held = false;
''' + cut(tick, "            if (coll_valid(d.coll))\n                coll_release(d.coll);\n            ch_left(d, relook, gone);", "            d = n;\n        }\n", True) + r'''
    }
}
double g_last_check = 0;
void mod_tick()
{
''' + cut(plugin, "    if (g_subj.on) {\n        // (12-11, the owner's fight", "    if (g_now - g_cfg_check >= 1.0) {\n") + r'''
    copy_tick();
    cc_orphan_tick();
    if (g_cc.open) view();
}
void toggle()
{
    if (g_cc.open) { g_pe.leave(); g_doll.want = false; g_ccam = CcCamera{}; g_ccam_show = 0; }
    g_cc.open = !g_cc.open;
    if (g_cc.open) {
''' + opened + r'''
    }
}
std::vector<uintptr_t> scripts;
void runs(double seconds, double frame = 1.0 / 30)
{
    for (double t = 0; t < seconds; t += frame) {
        g_now += frame;
        for (uintptr_t s : scripts) running = s, mod_tick();
    }
    running = 0;
}
void ends(uintptr_t s, bool bodies_go)   // the script ends; the game takes its people out of the world, or leaves them standing
{
    std::erase(scripts, s);
    if (bodies_go) std::erase_if(pool, [&](const Body& b) { return b.script == s; });
}
void fresh(const char* name)
{
    scene = name;
    g_now += 1000;   // a new game start: nothing of the last one is remembered in the handlers' own counters
    pool.clear(), said_lines.clear(), g_cc_orphans.clear(), g_cc_made.clear(), g_editor_peds.clear();
    g_doll = CcDoll{}, g_subj = Subj{}, g_pe = PeSession{}, g_cc.open = false, g_ccam = CcCamera{}, g_cfg.editor_copy_watch = true;
    g_cc_made_sweep_at = 0, g_doll_leaving = 0, g_who_played = PERSCHAR_JASON, g_ccam_show = 0;
    deletes = touched_strangers = guards = adopted = released = holds_ended = copy_resets = 0;
    shown = 0;
    scripts = {0xB1};
    arrives(0x1A50, 0, false);   // Jason himself
    runs(0.2);
}
bool on_a_copy() { Body* b = at_place(shown); return b && b->ours && b->script && std::count(scripts.begin(), scripts.end(), b->script); }

int main()
{
    fresh("an ordinary visit");
    toggle(); runs(1);
    WANT(on_a_copy() && shown == g_doll.ptr && g_subj.on);
    toggle(); runs(1);
    WANT(g_doll.st == CcDoll::Off && deletes == 1 && pool.size() == 1);

    // the copy is made in script A1, which ends while F5 is open; the game gives the copy's place to a passer-by
    for (int with_stranger : {1, 0}) {
        fresh(with_stranger ? "its script ends with F5 open, somebody else gets the place" : "its script ends with F5 open, the place stays empty");
        scripts = {0xA1};
        toggle(); runs(1);
        const uintptr_t place = g_doll.ptr;
        WANT(on_a_copy() && place != JASON);
        scripts = {0xB1};
        ends(0xA1, true);
        if (with_stranger) WANT(arrives(0x57A4, 0, false).at == place);
        runs(10.1);   // the ten seconds the editor waits for the script
        WANT(shown == JASON);
        runs(1.4);
        WANT(on_a_copy() && g_subj.on && g_subj.owner == 0xB1);   // a copy of his own again, in a script that runs
        toggle(); runs(1);
        WANT(g_doll.st == CcDoll::Off && pool.size() == (with_stranger ? 2u : 1u) && !touched_strangers);
        for (int visit = 0; visit < 3; ++visit) {
            toggle(); runs(1);
            WANT(on_a_copy());
            toggle(); runs(1);
        }
        WANT(!touched_strangers);
    }

    // the player's log of 0.31.0: a load with F5 open. Nothing runs for eleven seconds, all people are new, F5 stays open
    fresh("the game loads while F5 is open");
    scripts = {0xA1};
    toggle(); runs(1);
    {
        const uintptr_t place = g_doll.ptr;
        scripts = {0xB1}, ends(0xA1, true);
        g_now += 11;
        for (int i = 0; i < 5; ++i) arrives(0x57A4, 0, false);
        runs(0.1);
        WANT(shown == JASON);
        runs(1.5);
        WANT(on_a_copy() && shown != place && g_subj.on);
        toggle(); runs(1);
        toggle(); runs(1);
        WANT(on_a_copy() && !touched_strangers);
    }

    // the same, but F5 is closed in the moment the script ends: every later visit looked at that place
    fresh("its script ends as F5 closes");
    scripts = {0xA1};
    toggle(); runs(1);
    {
        const uintptr_t place = g_doll.ptr;
        toggle();
        scripts = {0xB1}, ends(0xA1, true);
        arrives(0x57A4, 0, false);
        runs(20);
        for (int visit = 0; visit < 3; ++visit) {
            toggle(); runs(1);
            WANT(shown != place || on_a_copy());
            WANT(on_a_copy());
            toggle(); runs(1);
        }
        WANT(at_place(place) && at_place(place)->model == 0x57A4 && !touched_strangers);
    }

    // F5 is opened again before the copy could leave, and its script never runs again
    fresh("opened again while the old copy is stuck");
    scripts = {0xA1};
    toggle(); runs(1);
    toggle();
    scripts = {0xB1}, ends(0xA1, true);
    runs(0.1);
    toggle(); runs(15);
    WANT(on_a_copy());

    // the script ends and the game leaves the copy standing: out of sight, and deleted once the script runs again
    fresh("its script ends, the copy still stands");
    scripts = {0xA1};
    toggle(); runs(1);
    {
        const NativeHandle old = g_doll.h;
        scripts = {0xB1}, ends(0xA1, false);
        runs(20);
        WANT(on_a_copy() && !same_h(g_doll.h, old));
        WANT(exists(old) && !by_handle(old)->seen && deletes == 0);
        scripts.push_back(0xA1);
        toggle(); runs(1);   // other scripts wait while the editor works on a copy, so it goes at the close
        WANT(!exists(old) && deletes == 2 && pool.size() == 1);
    }

    // a script that only paused keeps its copy: nothing is made twice
    fresh("its script pauses for eight seconds");
    scripts = {0xA1, 0xB1};
    toggle(); runs(1);
    {
        const NativeHandle old = g_doll.h;
        const uintptr_t own = g_doll.owner;
        std::erase(scripts, own);
        runs(8);
        scripts.push_back(own);
        runs(1);
        WANT(same_h(g_doll.h, old) && on_a_copy() && deletes == 0 && g_subj.on);
        // the whole game stands still for a minute, and another script comes first after it (12 of 13 saved logs)
        g_now += 60;
        runs(1);
        WANT(on_a_copy() && pool.size() == 2 && g_cc_orphans.empty() && g_subj.on);
        WANT(!said("let go of"));
    }

    // a person picked in the editor: their body and size are written from every script, so never on whoever came next
    fresh("a person's edit, its script ends");
    scripts = {0xA1};
    toggle(); runs(1);
    g_npc.model = 0x9999, g_npc.who = 0x99;
    g_doll.model = 0x9999, g_doll.want_who = 0x99, g_doll.want = true;
    runs(1);
    WANT(g_pe.on && on_a_copy() && at_place(shown)->model == 0x9999);
    {
        const uintptr_t place = g_doll.ptr;
        g_pe.dirty = true, g_pe.look_coll = 5;
        scripts = {0xB1}, ends(0xA1, true);
        arrives(0x57A4, 0, false);
        runs(0.5);
        WANT(g_doll.ptr != place && shown != place);   // pe_tick writes to g_doll.ptr
        runs(11);
        WANT(guards == 1 && adopted == 1 && released == 1);   // the draft kept for recovery, nothing of the game's left held
        WANT(on_a_copy() && at_place(shown)->model == 0x9999 && g_pe.on);
        WANT(!touched_strangers);
    }

    // a copy that was not even set up
    fresh("its script ends before the copy is set up");
    scripts = {0xA1};
    toggle(); runs(1);
    g_subj = Subj{}, g_doll.st = CcDoll::Setup, g_doll.ptr = 0;
    scripts = {0xB1}, ends(0xA1, true);
    runs(12);
    WANT(on_a_copy());

    // whatever the game does: not one copy after the other
    fresh("every script that makes a copy ends at once");
    toggle();
    {
        int made = 0;
        uintptr_t s = 0xC0, last = 0;
        for (int i = 0; i < 110; ++i) {
            scripts = {s, 0xB1};
            running = s, g_now += 1.0 / 30, mod_tick();
            running = s, mod_tick();
            if (g_doll.owner == s && g_doll.ptr && g_doll.h.lo != last) ++made, last = g_doll.h.lo, ends(s, true), ++s;
            scripts = {0xB1};
            runs(1);
            if (g_doll.owner == 0xB1) break;
        }
        WANT(made + (g_doll.owner == 0xB1) <= 5);
    }

    // editor_copy_watch=0: as 0.42.1
    fresh("editor_copy_watch=0");
    g_cfg.editor_copy_watch = false;
    scripts = {0xA1};
    toggle(); runs(1);
    {
        const uintptr_t place = g_doll.ptr;
        scripts = {0xB1}, ends(0xA1, true);
        arrives(0x57A4, 0, false);
        runs(30);
        WANT(shown == place && g_doll.st == CcDoll::On);
    }
    printf("editor_copy: %d checks, %d wrong\n", checks, wrong);
    return wrong ? 1 : 0;
}
'''

with tempfile.TemporaryDirectory(prefix="editor_copy_") as tmp:
    source, exe = pathlib.Path(tmp) / "editor_copy.cpp", pathlib.Path(tmp) / "editor_copy"
    source.write_text(fixture)
    subprocess.run(["clang++", "-std=c++20", "-O1", "-g", "-fsanitize=address,undefined", "-Wno-everything", source, "-o", exe], check=True)
    ok = subprocess.run([exe], timeout=60).returncode == 0
# a player can turn it off, and the next log names whom the view shows
readme = (root / "README.md").read_text()
for text, needle in ((plugin, '"editor_copy_watch=1\\n"'), (plugin, 'k == "editor_copy_watch"'), (plugin, "config: editor_copy_watch=%d (GUESS"), (readme, "| `editor_copy_watch` |"),
                     (creator, 'logf("editor view: on (the character faces %.0f degrees) - it shows %s"')):
    if needle not in text:
        print("  WRONG missing:", needle)
        ok = False
sys.exit(0 if ok else 1)
