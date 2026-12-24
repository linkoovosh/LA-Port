"""Walking style (walkstyle.inc, 12-15) - no game needed.

Part 1 reads the sources: the ini keys (walk_style=1 default on, walk_style_fight, walk_motion off), the F5 group on the
"Fit and motion" page (help line, Own, the nearest person, search, the game's styles, the people), the Copy page's
Walk chip and Everything, the character file line, the Undo step, the press and tick hooks, the native hashes, the
MSVC traps; with the game's exe next to the worktree (workspace/gta6-mod/bin) also every checked site's bytes.
Part 2 builds the real walkstyle.inc with stand-ins for the game and runs it: a pick puts the style on with the native,
Own clears it (or puts the game's own back), it goes on again at the game's events only (F5 closing, a new body, a load,
a cutscene ending, alive again) and never by itself, a fight takes ours off and its end puts it back (combat stays the
game's), a mission's own style is left alone, the Undo step, the file line, refusals, the rows."""
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "source" / "src"
EXE = ROOT.parent / "bin" / "game_scarlett_master.exe"
results = []


def check(name, ok, why=""):
    results.append((name, bool(ok)))
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else " - " + why), flush=True)


def read(name):
    p = SRC / name
    return p.read_text(encoding="utf-8", errors="replace") if p.exists() else ""


def between(text, start, end):
    a = text.find(start)
    if a < 0:
        return None
    b = text.find(end, a + len(start))
    return text[a:b] if b > 0 else None


ws, creator, plugin, cm = (read(n) for n in ("walkstyle.inc", "creator.inc", "plugin.cpp", "copy_modes.inc"))

# ---- Part 1: the sources
check("walkstyle.inc exists and creator.inc includes it after copy_modes.inc (it uses the people list, cc_mark, g_lc)",
      ws and creator.find('#include "walkstyle.inc"') > creator.find('#include "copy_modes.inc"') > 0, "not included")
check("modmee.ini walk_style: default on in the code and in the default ini, read as a switch",
      "bool walk_style = true;" in plugin and '"walk_style=1\\n"' in plugin and 'k == "walk_style") c.walk_style = on;' in plugin, "key missing")
check("walk_style_fight (GUESS T-WS6) default on, walk_motion (GUESS T-WM2: their loco set) default off",
      "bool walk_style_fight = true;" in plugin and '"walk_style_fight=1\\n"' in plugin and "bool walk_motion = false;" in plugin and '"walk_motion=0\\n"' in plugin
      and 'k == "walk_style_fight")' in plugin and 'k == "walk_motion")' in plugin, "keys missing")
extra = between(creator, "    } else if (g_cc.page == P_EXTRA) {", "    } else if (g_cc.page == P_SETTINGS)") or ""
check("F5: the Walking style group is on the 'Fit and motion' page, after Motion",
      "walk_rows(v);" in extra and extra.find('cc_row(v, 2, "Motion");') < extra.find("walk_rows(v);"), "not on the page")
rows = between(ws, "void rows(CcView& v)", "\n}\n") or ""
order = [rows.find(s) for s in ('cc_row(v, 2, "Walking style")',
                                '"Walk, run and jump like someone else. Fighting, aiming and weapons stay yours."',
                                "A_OWN", "A_NEAREST", "A_SEARCH", "A_DATA", "A_PERSON")]
check("the group: heading, the one help line, Own, the nearest person, search, the game's styles, the people - in that order",
      all(x > 0 for x in order) and order == sorted(order), f"order {order}")
check("the page's tab is marked changed while another's walk is picked", "|| (!g_pe.on && walk::pick().kind != 0);" in creator, "tab not marked")
check("the people are the Copy page's list (cc_face_people: its search and filters)", "cc_face_people()" in rows and "g_cc.search" in rows, "not the list")
check("Lucia and Jason only (not a person of the world)", "bool here()" in ws and "!g_pe.on" in (between(ws, "bool here()", "\n}\n") or ""), "no guard")
check("Copy page: a Walk chip (copy just their walk) and Everything copies the walk too",
      '"Everything|Clothes|Body|Head|Hair|Makeup & tattoos|Walk"' in cm and "case CPY_WALK:" in cm and "walk_copy_person(r, false);" in cm
      and "cpy_everything(r);" in cm and "walk_copy_person(r, true);" in cm and "!lc_unconfirmed()" in cm and "walk_own_press();" in cm, "chip or Everything missing")
check("the People page's own row knows the Walk mode", '"makeup and tattoos", "walk"}' in creator and "mode == CPY_WALK ? walk_now_text()" in creator, "own row")
save = between(creator, "bool cc_save_to(", "\n}\n") or ""
load = between(creator, "void cc_apply_profile(", "\n}\n") or ""
check("saved with the character: the walkstyle line written (not for the own walk), read back, reset before a file is read",
      'std::string g_walk_pick = "walkstyle 0";' in creator and 'if (g_walk_pick.rfind("walkstyle 0", 0) != 0)' in save
      and 'fprintf(f, "%s\\n", g_walk_pick.c_str());' in save and 'g_walk_pick = "walkstyle 0";' in load
      and '!strncmp(line, "walkstyle ", 10)) {' in load and "g_walk_pick = trim(line);" in load, "not in the file")
check("one Undo step: the pick is in each snapshot as text; Undo / Redo put it back (not Compare, not the base look); a press makes a named step",
      "s.walk = g_walk_pick;" in creator and "if (save && !orig_pe_on() && !s.walk.empty())\n        g_walk_pick = s.walk;" in creator
      and "cc_mark(-77)" in ws and "g_cc_undo.back().what = what;" in ws, "no undo")
check("creator.inc needs nothing of walkstyle.inc for the file and Undo (other suites build those parts alone)",
      not re.search(r"walk_(snap|unsnap|write|read_line|load_reset)\(", creator), "a walkstyle.inc function in the file or Undo path")
check("the presses reach walkstyle.inc and the tick runs from cc_tick",
      "case walk::A_OWN: case walk::A_NEAREST: case walk::A_PERSON: case walk::A_DATA:" in creator and "walk_press(r, chip);" in creator
      and "walk_tick();" in (between(creator, "void cc_tick()", "\n}\n") or ""), "not wired")
nat = {"SET_PED_WALK_STYLE": "0x8FF7D24E3A0C8899", "CLEAR_PED_WALK_STYLE": "0xBA5FD42BD0178906",
       "SET_DESIRED_LOCO_MOTION_TYPE": "0x13334B63760A1852", "CLEAR_DESIRED_LOCO_MOTION_TYPE": "0x2705DD77A70824A4",
       "REQUEST_MOTION_TYPE_ASSET": "0x656E61FC0815DAF4", "HAS_MOTION_TYPE_ASSET_LOADED": "0x5E332FCB7AB4364E",
       "IS_PED_AIMING": "0x4A3021953243129D", "IS_PED_SHOOTING": "0x32F80E5ECB9E97D7", "IS_PED_IN_MELEE_COMBAT": "0xE152AEA6B1DF64D3",
       "IS_PED_GOING_INTO_COVER": "0xC81A652A609A243A", "IS_PED_DEAD_OR_DYING": "0x7736AFC7CCE82124", "IS_CUTSCENE_PLAYING": "0x5729033625EDA6F2",
       "IS_PED_ARMED": "0xF5C1568E3496F097", "IS_PED_STRAFING": "0xD21B81F61BA480DD",
       "IS_PED_IN_ANY_VEHICLE": "0xE2DA35F466854298", "IS_ENTITY_ATTACHED": "0x40A63F48119529C5"}
bad = [k for k, v in nat.items() if f"{k} = {v}ULL;" not in ws]
check("the natives by their VISE 0.5.2 hashes for 1.0.2.1 (arguments read from the handlers)", not bad, f"wrong: {bad}")
check("combat is never changed: no brawling, combat style, melee moveset or action mode native",
      not re.search(r"BRAWLING|COMBAT_STYLE|MELEE_MOVESET|ACTION_MODE|0xD7732A927457C33B|0x8BC575A37533FAF9|0x68915BF02FAFDE5E", ws), "a combat native is used")
check("log lines: 'walk style: <who> -> <style> (from <person>|named)', what was read from a person, refusals",
      '"walk style: %s -> %08x (%s)' in ws and '"from " + k.name' in ws and '"named"' in ws and "walk style: read from %s" in ws
      and "walk style: refused" in ws, "log lines missing")
# MSVC traps: windows.h macros, designated initialisers, VLAs, __try beside C++ objects
code = re.sub(r"[ \t]*//[^\n]*", "", ws)
bodies = re.findall(r"(?<=\n)([A-Za-z_][^\n;{}]*\))\n\{\n(.*?)\n\}(?=\n)", code, re.S)
guarded = [b for _, b in bodies if "__try" in b]
bare = re.sub(r'"(?:\\.|[^"\\])*"', '""', code)  # (words in the strings are not identifiers)
check("MSVC: no identifier near/far, no designated initialisers, no VLA, __try only in functions without C++ objects",
      not re.search(r"\b(near|far)\b", bare) and not re.search(r"[{,]\s*\.\w+\s*=", bare)
      and len(guarded) == 9 and all("std::" not in g and "logf" not in g for g in guarded), f"{len(guarded)} __try functions")
check("<cmath>/<algorithm> come with plugin.cpp (isfinite not needed here); no new includes in the .inc", "#include" not in ws, "an include in the .inc")

# the game's code: every site's bytes and the table's address, when the exe is next to the worktree (data only)
if EXE.exists():
    import struct
    data = EXE.read_bytes()
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    opt = struct.unpack_from("<H", data, pe + 20)[0]
    secs = []
    for i in range(nsec):
        o = pe + 24 + opt + 40 * i
        vsz, va, rsz, rptr = struct.unpack_from("<IIII", data, o + 8)
        secs.append((va, max(vsz, rsz), rptr))

    def at(rva, n):
        for va, sz, rp in secs:
            if va <= rva < va + sz:
                return data[rp + rva - va: rp + rva - va + n]
        return b""
    sites = re.findall(r"const Site (S_\w+)\{0x([0-9A-Fa-f]+), \{([^}]*)\}\};", ws)
    wrong = []
    for name, rva, body in sites:
        want = bytes(int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{2})", body))
        if at(int(rva, 16), len(want)) != want or len(want) > 32:
            wrong.append(name)
    check(f"the exe: {len(sites)} sites' bytes match 1.0.2.1 (resolver, style and motion components, desired motion, table reader, "
          "a ped's loco set, loco set / group by hash, the group's pick, the motion type table, the game's switch)",
          len(sites) == 11 and not wrong, f"wrong: {wrong}")
    # the table reader's count address (movzx edx, word [rip+disp] at +0x1F) and table (mov rcx, [rip+disp] at +0x2B)
    rd_ = at(0x05407060, 0x40)
    cnt = 0x05407060 + 0x26 + struct.unpack_from("<i", rd_, 0x22)[0]
    tab = 0x05407060 + 0x32 + struct.unpack_from("<i", rd_, 0x2E)[0]
    check("the exe: the speed-data table at +0x7612C88 with its count at +0x7612C90 (as walkstyle.inc reads them)",
          cnt == 0x07612C90 and tab == 0x07612C88 and "RVA_TABLE = 0x07612C88, RVA_TABLE_N = 0x07612C90" in ws, f"{cnt:x} {tab:x}")
    h = at(0x04BDFEB0, 0x80)
    check("the exe: _SET_PED_WALK_STYLE writes component +0x1610 (mov [rax+0x1610], esi) after a 0-style refusal",
          bytes.fromhex("89b010160000") in h and bytes.fromhex("85f6") in h and "OFF_STYLE = 0x1610" in ws, "not found")
    # walkmotion (round 2): the Loco::Archetype layout from the game's own parser data, the switch and the motion type setter
    info = 0x06AD23C8
    lst = struct.unpack_from("<Q", at(info, 8))[0] - 0x140000000
    name, size = struct.unpack_from("<II", at(info + 8, 8))
    cnt = struct.unpack_from("<H", at(lst + 1, 2))[0]
    members = {}
    for i in range(cnt):
        rel = struct.unpack_from("<H", at(lst + 3 + 2 * i, 2))[0]
        members[struct.unpack_from("<I", at(lst + rel + 0x18, 4))[0]] = struct.unpack_from("<I", at(info + 0x12 + 4 * i, 4))[0]
    check("the exe: Loco::Archetype (parser 0xF479EE77, 0x220 bytes): Name +0x08, DefaultMotionTypeName +0x10, UpperBodyName +0x2C "
          "(the game's own parser data)", name == 0xF479EE77 and size == 0x220 and members.get(0xACEC22BE) == 8 and members.get(0xF2D36B2D) == 0x10
          and members.get(0x9CF6C2AA) == 0x2C and "LA_NAME = 0x08, LA_DEFAULT_MOTION = 0x10" in ws, f"{name:x} {size:x} {members.get(0xF2D36B2D)}")
    sw = at(0x0087B1A0, 0x58)
    pk = at(0x0087B710, 0x88)
    check("the exe: the game's own switch reads +0x150 / +0x158 / [+0x158]+8, looks the hash up (+0x4F8BC0) and stores the archetype at "
          "+0x158; the model's pick writes +0x150 and clears +0x43F9",
          bytes.fromhex("8b8950010000") in sw and bytes.fromhex("488b8658010000") in sw and bytes.fromhex("3b4808") in sw
          and bytes.fromhex("48898658010000") in sw and 0x0087B1BF + 5 + struct.unpack_from("<i", sw, 0x20)[0] == 0x004F8BC0
          and bytes.fromhex("898e50010000") in pk and bytes.fromhex("c686f943000000") in pk
          and "LOCO_WANT = 0x150" in ws and "LOCO_NOW = 0x158" in ws and "LOCO_REPICK = 0x43F9" in ws, "bytes differ")
    st = at(0x031F88B0, 0x60)
    check("the exe: _SET_PED_DESIRED_LOCO_MOTION_TYPE's +0x31F88B0 looks the name up in the ped's OWN archetype's table "
          "([[+0x158]+0x50] -> +0x424830) and does nothing when it is not there",
          bytes.fromhex("488b8158010000") in st and bytes.fromhex("488b4850") in st and 0x031F88CC + 5 + struct.unpack_from("<i", st, 0x1D)[0] == 0x00424830
          and bytes.fromhex("4885c0743f") in st, "bytes differ")
    pl = at(0x004F8B30, 0x90)
    check("the exe: a ped's loco set +0x4F8B30: motion component +0x1FD0 -> +0x117EE0, else the model's group [+0x1FC] (+0x4F8C00)",
          bytes.fromhex("4805d01f0000") in pl and 0x004F8BA7 + 5 + struct.unpack_from("<i", pl, 0x78)[0] == 0x00117EE0
          and bytes.fromhex("8b87fc010000") in at(0x004F8C00, 0x50) and "OFF_MODEL_LOCO_GROUP = 0x1FC" in ws, "bytes differ")
else:
    print("(the game's exe is not next to the worktree: site bytes not checked)")

# ---- Part 2: the real walkstyle.inc with stand-ins
CPP = r'''
#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#define WALK_TEST_SEAM 1
std::string trim(std::string s) { while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back(); size_t a = 0; while (a < s.size() && s[a] == ' ') ++a; return s.substr(a); }
double g_now = 100;
std::vector<std::string> g_log;
void logf(const char* fmt, ...) { char b[2048]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); g_log.push_back(b); }
bool logged(const char* s) { for (auto& l : g_log) if (l.find(s) != std::string::npos) return true; return false; }
constexpr uint32_t PERSCHAR_LUCIA = 0xD058819Fu, PERSCHAR_JASON = 0x072B3FF4u;
constexpr uint64_t CC_DOLL_JASON = 0xFBF1DAE41545B75Dull;
constexpr uint32_t INVALID_MODEL_ID = 0x3FFFFF;
struct Site { uint32_t rva; std::vector<uint8_t> bytes; };
const Site S_ARCHETYPE_FROM_HASH{0x000BF810, {0x56}};
std::set<uint32_t> g_bad_sites;
bool site_ok(const Site& s) { return !g_bad_sites.count(s.rva); }
uintptr_t g_base = 0x140000000ull;
std::map<uintptr_t, uint64_t> g_mem;  // the game's memory: address -> value
template <class T> bool rd(uintptr_t a, T& v) { auto it = g_mem.find(a); if (it == g_mem.end()) return false; v = static_cast<T>(it->second); return true; }
struct Cfg { bool walk_style = true, walk_style_fight = true, walk_motion = false, walk_hold = true; } g_cfg;
struct { bool open = false; std::string search; } g_cc;
struct { bool on = false; } g_pe;
uint32_t g_who_played = PERSCHAR_LUCIA, g_cc_who = PERSCHAR_LUCIA, g_load_over_gen = 1;
std::string g_walk_pick = "walkstyle 0";  // creator.inc's (the file line and each Undo step carry it)
bool g_loading = false;
bool in_load() { return g_loading; }
namespace vise {
struct NativeHandle { uint64_t lo = 0, hi = 0; bool valid() const { return lo != 0; } };
struct NativeCall {
    std::vector<uint64_t> args;
    bool ret = false;
    bool push_handle(NativeHandle h) { args.push_back(h.lo); args.push_back(h.hi); return true; }
    bool push_u32(uint32_t v) { args.push_back(v); return true; }
    bool push_i32(int32_t v) { args.push_back(static_cast<uint64_t>(v)); return true; }
    bool return_bool() const { return ret; }
};
namespace game { uint64_t model_hash64(const char* s) { return s[0] == 'a' ? 0xA11CEull : s[0] == 'b' ? 0xB0Bull : s[0] == 'k' ? 0xC41Dull : s[0] == 'd' ? 0xDEFull : 0; } }
}  // namespace vise
// the played one and the people of the world: a ped pointer, its entity id (+0x9C), archetype (+0x20), component of the style
constexpr uintptr_t PLAYER = 0x10000000, PLAYER2 = 0x10100000, NPC = 0x20000000, COMP_P = 0x30000000, COMP_P2 = 0x30100000, COMP_N = 0x31000000;
constexpr uintptr_t MCOMP_N = 0x32000000, ARCH_A = 0x40000000, ARCH_B = 0x40100000, ARCH_D = 0x40200000, TABLE = 0x50000000;
// walkmotion: the loco parts (motion component +0x1FD0), the game's Loco::Archetypes and groups, a motion type table
constexpr uintptr_t MCOMP_P = 0x33000000, MCOMP_P2 = 0x33100000;
constexpr uintptr_t LA_LUCIA = 0x60000000, LA_BOB = 0x60100000, LA_ALICE = 0x60200000, LA_MISSION = 0x60300000;
constexpr uintptr_t GRP_A = 0x61000000, GRP_B = 0x61100000, GRP_D = 0x61200000, TBL_BOB = 0x62000000, TBL_OTHER = 0x62100000;
constexpr uint32_t H_LUCIA = 0x1AC1A000, H_BOB = 0xB0B10C00, H_ALICE = 0xA11C10C0, H_MISSION = 0x3155100C, DRUNK = 0x5C819700;
std::map<uint32_t, uintptr_t> g_registry, g_groups;
std::map<uintptr_t, uint32_t> g_group_pick;
std::set<std::pair<uintptr_t, uint32_t>> g_knows;
int g_loco_writes = 0;
bool g_switching = true;  // the game's own update switches the loco part to the archetype wanted (+0x87B1A0)
uint32_t loco_want(uintptr_t mc) { return static_cast<uint32_t>(g_mem[mc + 0x1FD0 + 0x150]); }
uint32_t loco_now(uintptr_t mc) { const uintptr_t la = g_mem[mc + 0x1FD0 + 0x158]; return la ? static_cast<uint32_t>(g_mem[la + 8]) : 0; }
uintptr_t g_player = PLAYER;
uint32_t g_resolve_npc = 0xA1A1A1A1;  // what the game's resolver says the person in the world walks with
uint32_t g_desired_npc = 0;  // a motion type a script asked for on Bob (0 none)
std::map<uint64_t, std::map<std::string, bool>> g_state;  // native name -> answer
std::vector<std::pair<std::string, std::vector<uint64_t>>> g_calls;
std::map<uint64_t, std::string> g_names = {{0x8FF7D24E3A0C8899ULL, "SET"}, {0xBA5FD42BD0178906ULL, "CLEAR"}, {0x13334B63760A1852ULL, "SET_MOTION"},
    {0x2705DD77A70824A4ULL, "CLEAR_MOTION"}, {0x656E61FC0815DAF4ULL, "REQ_MOTION"}, {0x5E332FCB7AB4364EULL, "HAS_MOTION"},
    {0x4A3021953243129DULL, "AIMING"}, {0x32F80E5ECB9E97D7ULL, "SHOOTING"}, {0xE152AEA6B1DF64D3ULL, "MELEE"}, {0xC81A652A609A243AULL, "COVER"},
    {0x7736AFC7CCE82124ULL, "DEAD"}, {0x5729033625EDA6F2ULL, "CUTSCENE"}, {0xF5C1568E3496F097ULL, "ARMED"}, {0xD21B81F61BA480DDULL, "STRAFING"},
    {0xE2DA35F466854298ULL, "VEHICLE"}, {0x40A63F48119529C5ULL, "ATTACHED"}};
std::map<std::string, bool> g_ans;
uintptr_t comp_of_player() { return g_player == PLAYER ? COMP_P : COMP_P2; }
bool call(uint64_t h, vise::NativeCall& nc)
{
    const std::string n = g_names.count(h) ? g_names[h] : "?";
    g_calls.push_back({n, nc.args});
    if (n == "SET" && nc.args.size() == 3 && nc.args[2])  // the game: a style of 0 does nothing
        g_mem[comp_of_player() + 0x1610] = nc.args[2];
    if (n == "CLEAR")
        g_mem[comp_of_player() + 0x1610] = 0;
    nc.ret = g_ans[n];
    return true;
}
int count(const char* n) { int c = 0; for (auto& x : g_calls) c += x.first == n; return c; }
int writes() { return count("SET") + count("CLEAR") + count("SET_MOTION") + count("CLEAR_MOTION"); }
uint32_t field() { uint64_t v = 0; auto it = g_mem.find(comp_of_player() + 0x1610); if (it != g_mem.end()) v = it->second; return static_cast<uint32_t>(v); }
uintptr_t real_player_ptr() { return g_player; }
vise::NativeHandle real_player_ped() { return {g_player == PLAYER ? 11u : 12u, 0}; }
std::vector<std::pair<uintptr_t, vise::NativeHandle>> peds_of_model(uint64_t m, vise::NativeHandle) {
    std::vector<std::pair<uintptr_t, vise::NativeHandle>> out;
    if (m == 0xB0Bull) out.push_back({NPC, {21, 0}});  // Bob is in the world
    return out;
}
namespace walk {
uintptr_t comp_guarded(uintptr_t fn, uint32_t id)
{
    const uintptr_t rva = fn - g_base;
    if (rva == 0x04DD79F0) return id == 0x60001 ? COMP_P : id == 0x60002 ? COMP_P2 : id == 0x60003 ? COMP_N : 0;
    if (rva == 0x04D9F7C0) return id == 0x60001 ? MCOMP_P : id == 0x60002 ? MCOMP_P2 : id == 0x60003 ? MCOMP_N : 0;
    return 0;
}
bool resolve_guarded(uintptr_t fn, uint32_t* out, uintptr_t ped) { if (fn - g_base != 0x008A17A0 || ped != NPC) return false; *out = g_resolve_npc; return true; }
bool desired_guarded(uintptr_t fn, uint32_t id, uint32_t* out) { if (fn - g_base != 0x00746EC0) return false; *out = id == 0x60003 ? g_desired_npc : 0; return true; }
uintptr_t arch_guarded(uintptr_t fn, uint64_t m) { if (fn - g_base != 0x000BF810) return 0; return m == 0xA11CEull ? ARCH_A : m == 0xB0Bull ? ARCH_B : m == 0xDEFull ? ARCH_D : 0; }
uintptr_t ped_loco_guarded(uintptr_t fn, uintptr_t ped)  // +0x4F8B30: the archetype in use at the ped's loco part
{
    if (fn - g_base != 0x004F8B30) return 0;
    const uintptr_t mc = ped == NPC ? MCOMP_N : ped == PLAYER ? MCOMP_P : ped == PLAYER2 ? MCOMP_P2 : 0;
    return mc ? g_mem[mc + 0x1FD0 + 0x158] : 0;
}
uintptr_t by_hash_guarded(uintptr_t fn, uint32_t h)
{
    const uintptr_t rva = fn - g_base;
    const auto& m = rva == 0x004F8BC0 ? g_registry : g_groups;
    if (rva != 0x004F8BC0 && rva != 0x004F8BE0) return 0;
    const auto it = m.find(h);
    return it == m.end() ? 0 : it->second;
}
uint32_t group_pick_guarded(uintptr_t fn, uintptr_t g, uint16_t) { if (fn - g_base != 0x004F8C60) return 0; return g_group_pick.count(g) ? g_group_pick[g] : 0; }
uintptr_t map_guarded(uintptr_t fn, uintptr_t table, uint32_t h) { return fn - g_base == 0x00424830 && g_knows.count({table, h}) ? 0x70000000 : 0; }
bool put_guarded(uintptr_t a, uint32_t v, int bytes)
{
    if (!g_mem.count(a) || (bytes != 1 && bytes != 4)) return false;
    g_mem[a] = v;
    ++g_loco_writes;
    return true;
}
}  // namespace walk
// the game's own loco update (+0x87B130): the model's pick when flagged (+0x87B710), then the switch (+0x87B1A0)
void game_update(uintptr_t mc)
{
    const uintptr_t loco = mc + 0x1FD0;
    if (g_mem[loco + 0x43F9] == 1) g_mem[loco + 0x150] = H_LUCIA, g_mem[loco + 0x43F9] = 0;
    if (!g_switching) return;
    const uint32_t want = static_cast<uint32_t>(g_mem[loco + 0x150]);
    const uintptr_t cur = g_mem[loco + 0x158];
    if (!cur || static_cast<uint32_t>(g_mem[cur + 8]) != want)
        if (const auto it = g_registry.find(want); it != g_registry.end()) g_mem[loco + 0x158] = it->second;
}
// F5 stand-ins
enum { A_NONE, A_PERSON, A_NEAREST, A_OWN, A_SEARCH };
struct CcRow { std::string text, value; int kind = 0, act = A_NONE, arg = 0; bool on = false; };
struct CcView { std::vector<CcRow> rows; };
void cc_row(CcView& v, int kind, const std::string& text, int act = A_NONE, int arg = 0, const std::string& value = {}, bool on = false)
{ CcRow r; r.kind = kind, r.text = text, r.act = act, r.arg = arg, r.value = value, r.on = on; v.rows.push_back(r); }
std::string cc_lower(std::string s) { for (auto& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c))); return s; }
std::vector<std::pair<std::string, std::string>> g_people = {{"a_f_y_alice", "Alicia"}, {"b_m_y_bob", "Bob"}, {"k_child", "Kid"}, {"d_m_dave", "Dave"}};
const std::vector<uint64_t>& cc_people_hashes() { static std::vector<uint64_t> h = {0xA11CEull, 0xB0Bull, 0xC41Dull, 0xDEFull}; return h; }
std::vector<int> cc_face_people() { std::vector<int> o; for (int i = 0; i < 4; ++i) if (i != 2 && (g_cc.search.empty() || cc_lower(g_people[i].second).find(cc_lower(g_cc.search)) != std::string::npos)) o.push_back(i); return o; }
bool model_child(uint64_t m) { return m == 0xC41Dull; }
int fc_person_index(uint64_t m) { const auto& h = cc_people_hashes(); for (size_t i = 0; i < h.size(); ++i) if (h[i] == m) return static_cast<int>(i); return -1; }
std::string g_cc_note;
struct CcSnap { std::string what, walk; };
std::vector<CcSnap> g_cc_undo;
int g_cc_undo_key = 0;
bool cc_mark(int key) { if (key == g_cc_undo_key) return false; CcSnap s; s.walk = g_walk_pick; g_cc_undo.push_back(s); g_cc_undo_key = key; return true; }
bool g_dirty = false;
void cc_touch() { g_dirty = true; }
struct { std::unique_ptr<int> prior; } g_lc;
std::vector<uintptr_t> g_near_skip;
uint64_t g_near_skip_model = 0;
uintptr_t cc_doll_ptr() { return 0; }
uint64_t g_near = 0;
bool nearest_person(vise::NativeHandle, uintptr_t& p, vise::NativeHandle& g, uint64_t& m, float& d) { if (!g_near) return false; p = NPC, g = {21, 0}, m = g_near, d = 2.5f; return true; }
bool story_model(uint32_t who,uintptr_t p){return who==g_who_played&&p==g_player;}
uint32_t heldAction = 0;
bool bs_ctl(uint32_t h){return h==heldAction;}
''' + between(creator,"constexpr uint32_t cc_input_hash(const char* name)\n{","void cc_pad_closing") + r'''
#include "walkstyle.inc"

int pass_n = 0, fail_n = 0;
void expect(bool ok, const char* what) { ok ? ++pass_n : ++fail_n; printf("%s %s\n", ok ? "ok  " : "FAIL", what); }
CcRow row(int act, int arg) { CcRow r; r.act = act, r.arg = arg; return r; }
void ticks(int n) { for (int i = 0; i < n; ++i) { g_now += 0.033; walk_tick(); game_update(MCOMP_P); game_update(MCOMP_P2); } }
void world()
{
    g_mem.clear();
    g_mem[PLAYER + 0x9C] = 0x60001, g_mem[PLAYER2 + 0x9C] = 0x60002, g_mem[NPC + 0x9C] = 0x60003;
    g_mem[COMP_P + 0x1610] = 0, g_mem[COMP_P2 + 0x1610] = 0, g_mem[COMP_N + 0x1610] = 0;
    g_mem[NPC + 0x20] = ARCH_B;
    g_mem[ARCH_A + 0x254] = 0xA11CE5ED, g_mem[ARCH_B + 0x254] = 0xB0B5B0B5, g_mem[ARCH_D + 0x254] = 0;  // Dave: no style of his own
    // the loco parts: Lucia's own set on both bodies, Bob's on him; the sets (+8 name, +0x10 default motion type, +0x50 table)
    for (uintptr_t mc : {MCOMP_P, MCOMP_P2})
        g_mem[mc + 0x1FD0 + 0x150] = H_LUCIA, g_mem[mc + 0x1FD0 + 0x158] = LA_LUCIA, g_mem[mc + 0x1FD0 + 0x43F9] = 0;
    g_mem[MCOMP_N + 0x1FD0 + 0x150] = H_BOB, g_mem[MCOMP_N + 0x1FD0 + 0x158] = LA_BOB;
    g_mem[LA_LUCIA + 8] = H_LUCIA, g_mem[LA_LUCIA + 0x10] = 0x1D0D1D0D, g_mem[LA_LUCIA + 0x50] = TBL_OTHER;
    g_mem[LA_BOB + 8] = H_BOB, g_mem[LA_BOB + 0x10] = 0xD0D0B0B0, g_mem[LA_BOB + 0x50] = TBL_BOB;
    g_mem[LA_ALICE + 8] = H_ALICE, g_mem[LA_ALICE + 0x10] = 0xD0D0A11C, g_mem[LA_ALICE + 0x50] = TBL_OTHER;
    g_mem[LA_MISSION + 8] = H_MISSION, g_mem[LA_MISSION + 0x50] = TBL_OTHER;
    g_mem[ARCH_A + 0x1FC] = 0x6A000001, g_mem[ARCH_B + 0x1FC] = 0x6B000001, g_mem[ARCH_D + 0x1FC] = 0x6D000001;  // their models' loco groups
    g_registry = {{H_LUCIA, LA_LUCIA}, {H_BOB, LA_BOB}, {H_ALICE, LA_ALICE}, {H_MISSION, LA_MISSION}};
    g_groups = {{0x6A000001, GRP_A}, {0x6B000001, GRP_B}, {0x6D000001, GRP_D}};
    g_group_pick = {{GRP_A, H_ALICE}, {GRP_B, H_BOB}, {GRP_D, H_BOB}};  // Dave moves like Bob
    g_knows = {{TBL_BOB, DRUNK}};  // Bob's set has a drunk motion type
    g_mem[g_base + 0x07612C88] = TABLE, g_mem[g_base + 0x07612C90] = 3;
    g_mem[TABLE] = 0xA11CE5ED, g_mem[TABLE + 0x2B8] = 0xB0B5B0B5, g_mem[TABLE + 2 * 0x2B8] = 0x5E7A5E7A;
}
void fresh()
{
    world();
    g_walk_pick = "walkstyle 0", walk::g_pick = {}, walk::g_pick_line.clear(), walk::g_live = {}, walk::g_styles.clear(), walk::g_styles_at = -1e9, walk::g_model_style.clear(), walk::g_model_scan = 0, walk::g_style_who.clear(), walk::g_style_who_at = static_cast<size_t>(-1);
    walk::g_ok_resolve = walk::g_ok_comp = walk::g_ok_motion = walk::g_ok_table = walk::g_ok_arch = -1;
    g_cfg = {}, g_cc.open = false, g_cc.search.clear(), g_pe.on = false, g_who_played = g_cc_who = PERSCHAR_LUCIA, g_load_over_gen = 1;
    g_loading = false, g_player = PLAYER, g_ans.clear(), g_calls.clear(), g_log.clear(), g_cc_undo.clear(), g_cc_undo_key = 0, g_cc_note.clear();
    g_near = 0, g_lc.prior.reset(), g_bad_sites.clear(), g_dirty = false, g_resolve_npc = 0xA1A1A1A1, g_desired_npc = 0;
    walk::g_ok_desired = -1;
    walk::g_model_loco.clear(), walk::g_loco_who.clear(), walk::g_locos.clear();
    walk::g_ok_ped_loco = walk::g_ok_loco_hash = walk::g_ok_group = walk::g_ok_pick = walk::g_ok_map = walk::g_ok_switch = -1;
    g_loco_writes = 0, g_switching = true;
}

int main()
{
    // the file line and the Undo text
    {
        walk::Pick p;
        p.kind = 1, p.style = 0xA11CE5ED, p.model = 0xA11CEull, p.name = "Alicia";
        const std::string l = walk::line_of(p);
        walk::Pick q;
        expect(walk::parse(l.c_str(), q) && q == p, "the walkstyle line reads back as written");
        expect(!walk::parse("copyfrom hair 12 Alicia", q) && !walk::parse("c 0b8484e2 0.5", q), "other lines are not taken");
        expect(walk::parse("walkstyle 1 00000000 00000000 00000000000a11ce Alicia", q) && q.kind == 0, "a pick with nothing to put on is the own walk");
        expect(walk::line_of(walk::Pick{}).rfind("walkstyle 0", 0) == 0 && !walk::parse("walkstyle 0", q), "the own walk's line (creator.inc writes none for it)");
        g_walk_pick = trim(l + "\n");
        expect(walk::pick() == p && logged("walk style: Lucia's pick is Alicia's walk now"), "a pick read from the file is the one written");
        g_walk_pick = "walkstyle 7 zz";
        expect(walk::pick().kind == 0, "a broken line: the own walk");
        walk::Pick p2 = p;
        p2.loco = 0xB0B10C00, p2.motion = 0x5C819700;
        const std::string l2 = walk::line_of(p2);
        expect(l2.find(" @b0b10c00 Alicia") != std::string::npos && walk::parse(l2.c_str(), q) && q == p2, "a pick with a loco set: '@<set>' before the name, reads back");
        expect(walk::parse("walkstyle 1 a11ce5ed 00000000 00000000000a11ce Alicia", q) && q.loco == 0 && q.name == "Alicia" && q.style == 0xA11CE5ED,
               "a round-1 line (no loco set) still reads");
        expect(walk::parse("walkstyle 2 00000000 00000000 0000000000000000 @b0b10c00 walk 2 (b0b10c00)", q) && q.kind == 2 && q.loco == 0xB0B10C00 && q.style == 0
               && q.name == "walk 2 (b0b10c00)", "one of the game's walks with no speed set of its own reads (loco set only)");
    }
    // own walk and nothing of ours on: not one native, not even the state questions
    fresh();
    ticks(200);
    expect(g_calls.empty(), "own walk: no native at all, tick after tick");

    // a person of the list who is in the world (Bob): the game's resolver says how he walks; one Undo step; it goes on once
    fresh();
    walk_press(row(walk::A_PERSON, 1), 0);
    expect(walk::pick().kind == 1 && walk::pick().style == 0xA1A1A1A1 && walk::pick().model == 0xB0Bull && walk::pick().motion == 0,
           "Bob's walk read from him in the world (the game's resolver), no motion type (walk_motion=0)");
    expect(g_cc_undo.size() == 1 && g_cc_undo.back().what == "Bob's walk" && g_cc_undo.back().walk.find("walkstyle 0") == 0 && g_dirty,
           "one Undo step named for it (what was there before), saved with the character");
    expect(logged("walk style: read from Bob (one of them in the world): walks with a1a1a1a1"), "logged: what was read from him");
    ticks(1);
    expect(count("SET") == 1 && g_calls[0].first != "?" && field() == 0xA1A1A1A1, "it goes on: _SET_PED_WALK_STYLE(player, a1a1a1a1)");
    {
        bool args = false;
        for (auto& c : g_calls) if (c.first == "SET") args = c.second.size() == 3 && c.second[0] == 11 && c.second[2] == 0xA1A1A1A1;
        expect(args, "its arguments: the played one's handle (2 cells) and the style (u32)");
    }
    expect(logged("walk style: Lucia -> a1a1a1a1 (from Bob)"), "logged: walk style: Lucia -> a1a1a1a1 (from Bob)");
    const int w0 = writes();
    ticks(300);
    expect(writes() == w0, "never put on again by itself (no polled re-apply)");
    // the game's events put it on again, each once
    g_mem[COMP_P + 0x1610] = 0;  // (say the game dropped it)
    g_cc.open = true; ticks(5); g_cc.open = false; ticks(5);
    expect(writes() == w0 + 1 && field() == 0xA1A1A1A1, "F5 closing: on again (once)");
    ++g_load_over_gen; ticks(5);
    expect(writes() == w0 + 2, "a load or black screen ending: on again (once)");
    g_ans["CUTSCENE"] = true; ticks(5); g_ans["CUTSCENE"] = false; ticks(5);
    expect(writes() == w0 + 3, "a cutscene ending: on again (once)");
    g_ans["DEAD"] = true; ticks(5); g_ans["DEAD"] = false; ticks(5);
    expect(writes() == w0 + 4, "alive again after dying: on again (once)");
    g_player = PLAYER2; ticks(5);
    expect(writes() == w0 + 5 && field() == 0xA1A1A1A1 && logged("a new body"), "a new body (model change, death, a switch): on the new one");
    g_loading = true; ++g_load_over_gen; ticks(30);
    expect(writes() == w0 + 5, "nothing while the game loads");
    g_loading = false; ticks(3);
    expect(writes() == w0 + 6, "... and on again when the load is over");

    // KEEP OUR FIGHTING: aiming / shooting / melee / cover take ours off at the change, the end puts it back - once each
    const int w1 = writes();
    g_ans["AIMING"] = true; ticks(20);
    expect(count("CLEAR") >= 1 && field() == 0 && writes() == w1 + 1 && logged("a fight began"), "aiming: ours off once (the game's own moves while aiming)");
    g_ans["AIMING"] = false; g_ans["MELEE"] = true; ticks(20);
    expect(writes() == w1 + 1, "still fighting (melee): nothing more");
    g_ans["MELEE"] = false; ticks(20);
    expect(writes()==w1+1, "between attacks: wait for a quiet interval");
    ticks(10);
    expect(writes() == w1 + 2 && field() == 0xA1A1A1A1, "the fight over: ours back on once");
    g_ans["COVER"] = true; ticks(3); g_ans["COVER"] = false; g_ans["SHOOTING"] = true; ticks(3); g_ans["SHOOTING"] = false; ticks(30);
    expect(writes() == w1 + 3, "cover then shooting, right after the fight before: off once, and a longer quiet interval (walk_hold)");
    ticks(30);
    expect(writes() == w1 + 4, "cover then shooting: one off, one on");
    g_cfg.walk_style_fight = false;
    const int w2 = writes();
    g_ans["AIMING"] = true; ticks(10); g_ans["AIMING"] = false; ticks(10);
    expect(writes() == w2, "walk_style_fight=0: left on while fighting");
    g_cfg.walk_style_fight = true;

    // a mission's own style after ours: left alone at the game's events; a new pick of the owner's goes on anyway
    g_mem[comp_of_player() + 0x1610] = 0x3155105E;
    const int w3 = writes();
    ++g_load_over_gen; ticks(3);
    expect(writes() == w3 && field() == 0x3155105E && logged("a mission's or a scene's"), "a mission's style (a third value): left alone at a load");
    walk_press(row(walk::A_PERSON, 0), 0);  // Alicia: nobody of her near - her model's own
    ticks(2);
    expect(field() == 0xA11CE5ED && walk::pick().name == "Alicia" && logged("their model's data, nobody of them near"),
           "a pick of the owner's goes on over it (Alicia's model's own style)");
    // Own: ours off, the game's own back
    walk_press(row(walk::A_OWN, 0), 0);
    ticks(2);
    expect(walk::pick().kind == 0 && field() == 0 && logged("walk style: Lucia -> own"), "Own: _CLEAR_PED_WALK_STYLE (nothing of the game's own on that body before)");
    expect(g_cc_undo.back().what == "Lucia's own walk back", "Own: its own Undo step");
    const int w4 = writes();
    ticks(100);
    expect(writes() == w4 && count("AIMING") == count("AIMING"), "own walk again: nothing more");
    // Undo: the step's pick comes back (creator.inc cc_snap_put: g_walk_pick = s.walk) and goes on
    g_walk_pick = g_cc_undo.back().walk;
    ticks(2);
    expect(walk::pick().name == "Alicia" && field() == 0xA11CE5ED && logged("walk style: Lucia's pick is Alicia's walk now"), "Undo: Alicia's walk again");

    // the game's own style on the body before ours is put back by Own
    fresh();
    g_mem[COMP_P + 0x1610] = 0x0B1D0B1D;
    walk_press(row(walk::A_PERSON, 1), 0);
    ticks(2);
    expect(field() == 0xA1A1A1A1, "over the game's own style of the body");
    walk_press(row(walk::A_OWN, 0), 0);
    ticks(2);
    expect(field() == 0x0B1D0B1D, "Own puts the game's own style back (not a clear)");

    // the game's styles from its data, labelled by who of the list walks with them; one of them picked
    fresh();
    CcView v;
    walk_rows(v);
    auto has = [&](const std::string& t, int act) { for (auto& r : v.rows) if (r.text == t && (act < 0 || r.act == act)) return true; return false; };
    expect(has("Walking style", -1) && has("Walk, run and jump like someone else. Fighting, aiming and weapons stay yours.", -1), "the heading and the one help line");
    expect(has("Lucia's own walk", walk::A_OWN) && has("The nearest person's walk", walk::A_NEAREST) && has("", A_SEARCH), "Own, the nearest person, the search box");
    expect(has("Like Alicia", walk::A_DATA) && has("Like Bob (and 1 more)", walk::A_DATA) && has("The game's walks (2)", -1) && !has("Walking style 3", walk::A_DATA),
           "the game's 2 walks (the people's loco sets), named by who moves with them (Bob and Dave share one)");
    expect(has("Their speed only for now: walk_motion=1 in modmee.ini (test) brings their walk animations.", -1), "walk_motion=0: the list says only the speed comes");
    expect(logged("walk style: the people of the list walk with 2 loco sets (walk animations, x how many): a11c10c0x1 b0b10c00x2"), "logged: the loco sets and how many move with each");
    expect(has("Alicia", walk::A_PERSON) && has("Bob", walk::A_PERSON) && has("Dave", walk::A_PERSON) && !has("Kid", walk::A_PERSON), "the people (adults only)");
    walk_press(row(walk::A_DATA, 1), 0);
    ticks(2);
    expect(walk::pick().kind == 2 && walk::pick().loco == H_BOB && walk::pick().style == 0xB0B5B0B5 && field() == 0xB0B5B0B5 && logged("walk style: Lucia -> b0b5b0b5 (named)"),
           "one of the game's walks: its first person's speed set on, its loco set in the pick");
    expect(loco_want(MCOMP_P) == H_LUCIA && g_loco_writes == 0 && g_cc_note.find("walk_motion=1") != std::string::npos, "walk_motion=0: the loco part is never written (and the note says why)");
    g_cc.search = "bob";
    v = {};
    walk_rows(v);
    expect(has("Bob", walk::A_PERSON) && !has("Alicia", walk::A_PERSON) && has("Like Bob (and 1 more)", walk::A_DATA) && !has("Like Alicia", walk::A_DATA), "the search narrows both lists");
    // no loco set readable (the group look-up not 1.0.2.1's): round 1's list of the speed sets
    fresh();
    g_bad_sites = {0x004F8BE0};
    v = {};
    walk_rows(v);
    expect(has("Like Alicia", walk::A_DATA) && has("Like Bob", walk::A_DATA) && has("Walking style 3", walk::A_DATA) && has("The game's walking styles (3)", -1),
           "no loco sets readable: the game's 3 speed sets, named by who walks with them");
    walk_press(row(walk::A_DATA, 2), 0);
    ticks(2);
    expect(walk::pick().kind == 2 && walk::pick().loco == 0 && field() == 0x5E7A5E7A && logged("walk style: Lucia -> 5e7a5e7a (named)"), "a speed set of the game's data: on, logged as named");

    // refusals: nobody near, a child, a person with no style of their own
    fresh();
    walk_press(row(walk::A_NEAREST, 0), 0);
    expect(walk::pick().kind == 0 && g_cc_note.find("within 4 m") != std::string::npos && g_cc_undo.empty(), "nobody near: says so, nothing changes");
    g_near = 0xC41Dull;
    walk_press(row(walk::A_NEAREST, 0), 0);
    expect(walk::pick().kind == 0 && g_cc_note.find("adults only") != std::string::npos, "a child: refused");
    walk_press(row(walk::A_PERSON, 2), 0);
    expect(walk::pick().kind == 0 && g_cc_note.find("adults only") != std::string::npos, "a child of the list: refused");
    walk_press(row(walk::A_PERSON, 3), 0);
    expect(walk::pick().kind == 0 && g_cc_note.find("no walking style of their own") != std::string::npos && logged("walk style: refused"),
           "Dave has no style of his own: refused, logged");
    g_near = 0xB0Bull;
    walk_press(row(walk::A_NEAREST, 0), 0);
    expect(walk::pick().kind == 1 && walk::pick().style == 0xA1A1A1A1 && walk::pick().name == "Bob" && logged("walk style: read from Bob (2.5 m"), "the nearest person: Bob's walk");
    // a person of the world in the editor / someone else: not offered
    fresh();
    g_pe.on = true;
    v = {};
    walk_rows(v);
    walk_press(row(walk::A_PERSON, 1), 0);
    expect(v.rows.empty() && walk::pick().kind == 0 && g_cc_note.find("Lucia and Jason only") != std::string::npos, "a person of the world in the editor: no group, no pick");
    // Jason: his own pick, his name in the lines
    fresh();
    g_who_played = g_cc_who = PERSCHAR_JASON;
    walk_press(row(walk::A_PERSON, 1), 0);
    ticks(2);
    expect(logged("walk style: Jason -> a1a1a1a1 (from Bob)"), "Jason: the same, in his name");
    // the pick of the other character waits (cc_who_sync swaps the file first)
    g_who_played = PERSCHAR_LUCIA;
    const int w5 = writes();
    ticks(20);
    expect(writes() == w5, "the played one is not the edited one: nothing goes on");
    // walk_style=0: ours off, nothing goes on
    fresh();
    walk_press(row(walk::A_PERSON, 1), 0);
    ticks(2);
    g_cfg.walk_style = false;
    ticks(2);
    expect(field() == 0 && logged("walk_style=0"), "walk_style=0: ours comes off");
    const int w6 = writes(), q6 = count("AIMING") + count("CUTSCENE");
    ticks(50);
    expect(writes() == w6 && count("AIMING") + count("CUTSCENE") == q6, "walk_style=0: nothing more, no state questions");

    // the Copy page: the Walk chip (own Undo step) and Everything (inside the look's step when one is coming)
    fresh();
    CcRow pr; pr.act = A_PERSON, pr.arg = 1, pr.text = "Bob";
    walk_copy_person(pr, false);
    expect(walk::pick().name == "Bob" && g_cc_undo.size() == 1 && g_cc_undo.back().what == "Bob's walk", "Walk chip: Bob's walk, one Undo step");
    walk_own_press();
    expect(walk::pick().kind == 0 && g_cc_undo.size() == 2, "Walk chip's own row: the own walk back, one Undo step");
    g_lc.prior = std::make_unique<int>(1);
    const size_t n = g_cc_undo.size();
    pr.arg = 0, pr.text = "Alicia";
    walk_copy_person(pr, true);
    expect(walk::pick().name == "Alicia" && g_cc_undo.size() == n, "Everything: Alicia's walk in the look's own Undo step");
    expect(walk_take_text(0xA11CEull) == "walk on now" && walk_take_text(0xB0Bull) == "walk, run and jump like them", "the Walk chip's row subtitles");
    g_lc.prior.reset();
    pr.arg = 3, pr.text = "Dave";
    walk_copy_person(pr, true);
    expect(walk::pick().name == "Alicia" && logged("walk style: Everything -"), "Everything from someone with no walk of their own: the look still comes, the walk stays");

    // walkmotion (round 2, walk_motion=1): their loco set (walk animations) where the game reads which one the body wants
    fresh();
    g_cfg.walk_motion = true;
    walk_press(row(walk::A_PERSON, 1), 0);  // Bob, in the world
    expect(walk::pick().loco == H_BOB && walk::pick().style == 0xA1A1A1A1 && walk::pick().motion == 0 && logged("loco set b0b10c00 (default motion type d0d0b0b0)"),
           "walk_motion=1: Bob's loco set read from him (+0x4F8B30), his default motion type in the log");
    ticks(1);
    expect(loco_want(MCOMP_P) == H_BOB && g_loco_writes == 1 && field() == 0xA1A1A1A1 && logged("walk style: Lucia's walk animations -> loco set b0b10c00 (from Bob)")
           && logged("was 1ac1a000"), "it goes on: written once where the game reads it (her own was 1ac1a000), the speed set too");
    ticks(2);
    expect(loco_now(MCOMP_P) == H_BOB && logged("the game switched Lucia to loco set b0b10c00 (its default motion type d0d0b0b0)"), "the game's own update switched her: seen, logged");
    ticks(300);
    expect(g_loco_writes == 1, "never written again by itself (no polled re-apply)");
    g_mem[MCOMP_P + 0x1FD0 + 0x43F9] = 1;  // the game picks again from her model (as at a model change): ours is gone
    ticks(3);
    expect(loco_want(MCOMP_P) == H_LUCIA && g_loco_writes == 1, "the game picked again from her model: nothing of ours until one of the game's events");
    g_cc.open = true; ticks(3); g_cc.open = false; ticks(3);
    expect(loco_want(MCOMP_P) == H_BOB && loco_now(MCOMP_P) == H_BOB && g_loco_writes == 2, "F5 closing: on again once");
    // fighting stays hers: a weapon in hand, strafing, aiming take his set off; the end puts it back (once each)
    g_ans["ARMED"] = true; ticks(5);
    expect(loco_want(MCOMP_P) == H_LUCIA && loco_now(MCOMP_P) == H_LUCIA && field() == 0 && g_loco_writes == 3
           && logged("walk animations back to her own (a fight began"), "a weapon in hand: her own loco set and speed set back");
    {
        bool args = false;
        for (auto& c : g_calls) if (c.first == "ARMED") args = c.second.size() == 3 && c.second[0] == 11 && c.second[2] == 7;
        expect(args, "IS_PED_ARMED(the played one, 7)");
    }
    g_ans["ARMED"] = false; g_ans["STRAFING"] = true; ticks(5);
    g_ans["STRAFING"] = false; g_ans["AIMING"] = true; ticks(5);
    expect(g_loco_writes == 3, "strafing then aiming: still hers, nothing more");
    g_ans["AIMING"] = false; ticks(30);
    expect(loco_want(MCOMP_P) == H_BOB && g_loco_writes == 4 && field() == 0xA1A1A1A1, "the fight over: his loco set and speed set back on once");
    // Own: her own set back
    walk_press(row(walk::A_OWN, 0), 0);
    ticks(3);
    expect(loco_want(MCOMP_P) == H_LUCIA && loco_now(MCOMP_P) == H_LUCIA && logged("walk animations back to her own (own walk picked; loco set b0b10c00 -> 1ac1a000)"),
           "Own: her own loco set back (the game switches back)");
    // walk_motion=0 with a weapon in hand is no fight (round 1's states only)
    fresh();
    walk_press(row(walk::A_PERSON, 1), 0);
    ticks(2);
    const int wa = writes();
    g_ans["ARMED"] = true; ticks(5); g_ans["ARMED"] = false; ticks(5);
    expect(writes() == wa && count("ARMED") == 0 && g_loco_writes == 0, "walk_motion=0: a weapon in hand changes nothing, not even asked");

    // a mission's loco set after ours: left alone at the game's events; a pick of the owner's goes on over it
    fresh();
    g_cfg.walk_motion = true;
    walk_press(row(walk::A_PERSON, 1), 0);
    ticks(3);
    g_mem[MCOMP_P + 0x1FD0 + 0x150] = H_MISSION;
    ticks(2);
    const int lw = g_loco_writes;
    ++g_load_over_gen; ticks(3);
    expect(loco_want(MCOMP_P) == H_MISSION && g_loco_writes == lw && logged("wants another loco set now (3155100c"), "a mission's loco set: left alone at a load");
    walk_press(row(walk::A_PERSON, 0), 0);  // Alicia: nobody of her near - her model's group
    ticks(3);
    expect(walk::pick().loco == H_ALICE && loco_want(MCOMP_P) == H_ALICE && loco_now(MCOMP_P) == H_ALICE && logged("their model's data, nobody of them near"),
           "a pick of the owner's goes over it: Alicia's loco set from her model's group (+0x1FC -> the group's pick)");
    walk_press(row(walk::A_OWN, 0), 0);
    ticks(3);
    expect(loco_want(MCOMP_P) == H_LUCIA, "Own: her own set back (the one before ours, not the mission's)");

    // refusals and bounded waits
    fresh();
    g_cfg.walk_motion = true;
    g_registry.erase(H_BOB);  // the game's registry does not know it: its switch would not come
    walk_press(row(walk::A_PERSON, 1), 0);
    ticks(3);
    expect(loco_want(MCOMP_P) == H_LUCIA && g_loco_writes == 0 && logged("is not in the game's loco data") && field() == 0xA1A1A1A1,
           "a loco set the game does not know: nothing written (the speed set still on)");
    fresh();
    g_cfg.walk_motion = true;
    g_switching = false;
    walk_press(row(walk::A_PERSON, 1), 0);
    ticks(3);
    expect(loco_want(MCOMP_P) == H_BOB, "written ...");
    g_now += 2.5;
    ticks(1);
    expect(loco_want(MCOMP_P) == H_LUCIA && logged("did not switch Lucia to loco set b0b10c00 in 2 s") && logged("the switch did not come"),
           "... the game does not switch in 2 s: said, and her own wanted again (nothing half-done)");
    const int lw3 = g_loco_writes;
    ticks(100);
    expect(g_loco_writes == lw3, "and not tried again by itself");
    fresh();
    g_cfg.walk_motion = true;
    g_mem[MCOMP_P + 0x1FD0 + 0x150] = H_BOB, g_mem[MCOMP_P + 0x1FD0 + 0x158] = LA_BOB;  // she moves like Bob already
    walk_press(row(walk::A_PERSON, 1), 0);
    ticks(3);
    expect(g_loco_writes == 0 && logged("moves with loco set b0b10c00 already"), "her body wants that set already: nothing written");
    walk_press(row(walk::A_OWN, 0), 0);
    ticks(3);
    expect(g_loco_writes == 0 && loco_want(MCOMP_P) == H_BOB, "... and Own leaves it (it was never ours)");
    fresh();
    g_cfg.walk_motion = true;
    g_bad_sites = {0x0087B1A0};  // the game's switch is not 1.0.2.1's: the loco part's layout is not known
    walk_press(row(walk::A_PERSON, 1), 0);
    ticks(3);
    expect(g_loco_writes == 0 && field() == 0xA1A1A1A1 && logged("loco part cannot be read"), "the switch's code not 1.0.2.1's: the loco part is never written, the speed set still on");
    fresh();
    g_cfg.walk_motion = true;
    walk_press(row(walk::A_PERSON, 3), 0);  // Dave: no speed set of his own, Bob's loco set by his group
    ticks(3);
    expect(walk::pick().kind == 1 && walk::pick().style == 0 && walk::pick().loco == H_BOB && loco_want(MCOMP_P) == H_BOB && count("SET") == 0,
           "Dave (no speed set of his own): with walk_motion=1 his loco set alone goes on");
    fresh();
    g_cfg.walk_motion = true;
    walk_press(row(walk::A_PERSON, 1), 0);
    ticks(3);
    g_player = PLAYER2;
    ticks(3);
    expect(loco_want(MCOMP_P2) == H_BOB && loco_now(MCOMP_P2) == H_BOB && logged("a new body"), "a new body: his loco set on the new one");

    // a round-1 pick (test22/23 files: no loco set in the line) with walk_motion=1: their model's loco set goes on
    fresh();
    g_cfg.walk_motion = true;
    g_walk_pick = "walkstyle 1 a11ce5ed 00000000 00000000000a11ce Alicia";
    ticks(3);
    expect(walk::pick().loco == 0 && loco_want(MCOMP_P) == H_ALICE && loco_now(MCOMP_P) == H_ALICE && field() == 0xA11CE5ED, "a round-1 pick: her model's loco set goes on (the line stays as it is)");
    ticks(100);
    expect(g_loco_writes == 1, "... once");

    // their scripted motion type (a drunk walk): theirs only inside their set - asked for once the game switched her to it
    fresh();
    g_cfg.walk_motion = true;
    g_desired_npc = DRUNK;
    walk_press(row(walk::A_PERSON, 1), 0);
    expect(walk::pick().motion == DRUNK, "Bob's scripted motion type read too (the setter's own kind of value)");
    ticks(1);
    expect(count("REQ_MOTION") == 0, "not asked for before the game switched her to his set");
    ticks(3);
    expect(count("REQ_MOTION") == 1 && count("SET_MOTION") == 0, "asked for once his set is in use (his set knows it), not on before its asset is in");
    g_ans["HAS_MOTION"] = true;
    ticks(2);
    expect(count("SET_MOTION") == 1 && logged("motion type 5c819700 on Lucia (theirs, in their loco set b0b10c00)"), "on once its asset is in");
    walk_press(row(walk::A_OWN, 0), 0);
    ticks(2);
    expect(count("CLEAR_MOTION") == 1 && loco_want(MCOMP_P) == H_LUCIA, "Own: the motion type off, her loco set back");
    fresh();
    g_cfg.walk_motion = true;
    g_desired_npc = 0x0BADBAD0;
    walk_press(row(walk::A_PERSON, 1), 0);
    ticks(5);
    expect(count("REQ_MOTION") == 0 && logged("is not one of loco set b0b10c00's - left out"), "a motion type his set does not know: left out (the native would do nothing)");
    fresh();
    g_cfg.walk_motion = true;
    g_desired_npc = DRUNK;
    walk_press(row(walk::A_PERSON, 1), 0);
    ticks(4);
    g_now += 6;
    ticks(2);
    expect(count("SET_MOTION") == 0 && logged("did not load in 5 s") && loco_now(MCOMP_P) == H_BOB, "an asset that never comes: refused after 5 s, his loco set stays");
    fresh();
    g_desired_npc = DRUNK;
    walk_press(row(walk::A_PERSON, 1), 0);
    ticks(5);
    expect(count("REQ_MOTION") == 0 && g_loco_writes == 0, "walk_motion=0: neither the loco set nor the motion type");

    // the game's code not 1.0.2.1's: those parts stay off, the native still works
    fresh();
    g_bad_sites = {0x008A17A0, 0x04DD79F0, 0x05407060};
    walk_press(row(walk::A_PERSON, 1), 0);
    ticks(2);
    v = {};
    walk_rows(v);
    expect(walk::pick().style == 0xB0B5B0B5 && field() == 0xB0B5B0B5 && logged("is not 1.0.2.1's"), "resolver off: the model's own style; the native still puts it on");
    expect(!has("The game's walking styles (3)", -1), "table reader off: no list of the game's styles");

    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool custom:{false,true})
    for(bool motion:{false,true})for(bool option:{false,true})
    for(auto action:{"input_attack","input_melee_attack"}){
        fresh();g_cc_who=g_who_played=who;g_cfg.walk_motion=motion;g_cfg.walk_style_fight=option;
        walk_press(row(walk::A_PERSON,1),0);ticks(3);
        auto step=[&](double dt){
            g_now+=dt;
            if(custom)walk_visual_tick(who,PLAYER);else walk_tick();
            game_update(MCOMP_P);
        };
        heldAction=cc_input_hash(action);
        walk_visual_tick(who,NPC);walk_visual_tick(who==PERSCHAR_LUCIA?PERSCHAR_JASON:PERSCHAR_LUCIA,PLAYER);
        expect(field()!=0,"wrong visual source or lead ignored");
        step(.01);heldAction=0;
        expect(!field() && loco_now(MCOMP_P)==H_LUCIA,"first press returns the real player to native movement before combat");
        auto saved=writes();step(.061);g_ans["MELEE"]=true;step(.1);g_ans["MELEE"]=false;step(.7);
        expect(writes()==saved&&!field(),"no flicker while chaining punches");
        step(.2);
        expect(field()!=0 && loco_now(MCOMP_P)==(motion?H_BOB:H_LUCIA),"restore the walk just once after the last hit");
    }
    // ---- a mounted gun (#110): bursts with pauses, no weapon in hand, the game says neither aiming nor shooting
    struct Gun { int off, on; };
    auto bursts=[&](int n,double pause){  // each burst 0.4 s
        const int c0=count("CLEAR"),s0=count("SET");
        for(int i=0;i<n;++i){
            heldAction=cc_input_hash("input_attack");ticks(12);heldAction=0;
            ticks(int(pause/0.033));
        }
        return Gun{count("CLEAR")-c0,count("SET")-s0};
    };
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool motion:{false,true})for(const char* seat:{"VEHICLE","ATTACHED"}){
        fresh();g_cc_who=g_who_played=who;g_cfg.walk_motion=motion;
        walk_press(row(walk::A_PERSON,1),0);ticks(3);
        expect(field()!=0,"at the gun: the picked walk is on before the first burst");
        g_ans[seat]=true;
        const auto g=bursts(20,2.0);
        expect(g.off==1&&g.on==0&&!field(),"at the gun: 20 bursts change the walk once, not 40 times");
        expect(logged("sits at something"),"... and the log says why it stays off");
        int said=0;for(auto&l:g_log)said+=l.find("sits at something")!=std::string::npos;
        expect(said==1,"... once");
        g_ans[seat]=false;const int s1=count("SET");ticks(20);
        expect(count("SET")==s1,"up again: not in the same moment");
        ticks(10);
        expect(count("SET")==s1+1&&field()!=0&&loco_now(MCOMP_P)==(motion?H_BOB:H_LUCIA)&&logged("the fight ended"),"up again: the picked walk is back, once");
        ticks(300);
        expect(count("SET")==s1+1,"... and stays");
    }
    fresh();g_cfg.walk_hold=false;
    walk_press(row(walk::A_PERSON,1),0);ticks(3);
    g_ans["VEHICLE"]=true;
    {
        const auto g=bursts(20,2.0);
        expect(g.off==20&&g.on==20&&!logged("sits at something"),"walk_hold=0: off and on with every burst, as in 0.41.2");
        expect(count("VEHICLE")==0&&count("ATTACHED")==0,"walk_hold=0: the game is not asked about the seat");
    }
    // a gun the game calls neither a vehicle nor something they are attached to: the quiet interval grows
    fresh();
    walk_press(row(walk::A_PERSON,1),0);ticks(3);
    {
        const auto g=bursts(20,2.0);
        expect(g.off==3&&g.on==2,"a seat the game does not name: after two more changes it stays off between the bursts");
        ticks(230);
        expect(field()!=0,"... and comes back 6.8 s after the last burst at the latest");
        ticks(200);
        const auto h=bursts(1,0.7);
        expect(h.off==1&&h.on==0,"after a calm time a single fight takes it off");
        ticks(8);
        expect(field()!=0,"... and it is back after 0.85 s, as before");
    }
    // single fights on foot, well apart, are as they were: no seat, one off and one on each
    fresh();
    walk_press(row(walk::A_PERSON,1),0);ticks(3);
    {
        const auto g=bursts(5,8.0);
        expect(g.off==5&&g.on==5,"fights on foot 8 s apart: one off and one on each");
    }
    // something that keeps them attached for good must not keep the walk off for good
    fresh();
    walk_press(row(walk::A_PERSON,1),0);ticks(3);
    g_ans["ATTACHED"]=true;bursts(1,1.0);
    expect(!field(),"attached: off after the burst");
    ticks(1000);
    expect(field()!=0,"... but on again 30 s after the last one");
    // F5 and another walk picked while sitting: it goes on when they are up, the new one
    fresh();
    walk_press(row(walk::A_PERSON,1),0);ticks(3);
    g_ans["VEHICLE"]=true;bursts(1,1.0);
    walk_press(row(walk::A_OWN,0),0);ticks(40);
    expect(!field(),"own walk picked while sitting: nothing of ours left");
    walk_press(row(walk::A_PERSON,1),0);ticks(5);g_ans["VEHICLE"]=false;ticks(40);
    expect(field()!=0,"a walk picked while sitting is on once they are up");

    fresh();g_cfg.walk_motion=true;
    walk_press(row(walk::A_PERSON,1),0);ticks(3);
    g_mem[PLAYER+0x20]=ARCH_A;
    walk::g_live={};ticks(1);
    expect(logged("recovered matching walk"),"matching pair inherited on core reload");
    heldAction=cc_input_hash("input_melee_attack");ticks(1);heldAction=0;
    expect(!field() && loco_now(MCOMP_P)==H_LUCIA,"release an inherited walk by asking the game for its own variation");
    printf("%s: %d walk style checks passed, %d failed\n", fail_n ? "FAIL" : "PASS", pass_n, fail_n);
    return fail_n ? 1 : 0;
}
'''


def build_and_run():
    if not ws:
        check("walk style build and run offline", False, "walkstyle.inc not found")
        return
    compiler = shutil.which("clang++") or shutil.which("g++")
    if not compiler:
        check("walk style build and run offline", False, "no C++ compiler")
        return
    with tempfile.TemporaryDirectory() as tmp:
        cpp, exe = Path(tmp) / "walkstyle.cpp", Path(tmp) / "walkstyle"
        cpp.write_text(CPP)
        flags = ["-std=c++20", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-Wall", "-Wno-unused-function",
                 "-Wno-unused-variable", "-Wno-unused-but-set-variable", "-Wno-format-security", "-I", str(SRC)]
        b = subprocess.run([compiler, *flags, str(cpp), "-o", str(exe)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if b.returncode:
            print(b.stdout[-8000:])
            check("walk style build and run offline", False, "build failed")
            return
        check("walk style builds offline (clang, ASan + UBSan, -Wall)", True)
        r = subprocess.run([str(exe)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env={"ASAN_OPTIONS": "detect_leaks=1"})
        print(r.stdout.rstrip())
        m = re.search(r"(\d+) walk style checks passed, (\d+) failed", r.stdout)
        check("walk style behaviour checks (" + (m.group(1) + " passed, " + m.group(2) + " failed" if m else "no result") + ")", r.returncode == 0 and m is not None,
              "see the lines above")


build_and_run()
failed = [n for n, ok in results if not ok]
print(f"walkstyle: {len(results) - len(failed)}/{len(results)} checks passed")
sys.exit(1 if failed else 0)
