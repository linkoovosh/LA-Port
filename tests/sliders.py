"""sliders (12-15): the F5 Body > More sliders - real names, no dead or mislabelled sliders.

Part 1 (python): the names table's hashes - a joaat implementation checked against values the game and the community
pin down, then every `// gc... (joaat xxxxxxxx)` of CC_NAMES / CC_MORE_NAMES hashed again; CC_NAMES checked against
SixNG's CONTROLS pairing (data copied below, GPL-3.0, holdmysocks/SixNG crates/sixng-core/src/bodyshape.rs); wiring.
Part 2 (C++, clang): the real naming code and the real measurement of creator.inc on a stub game whose skeleton takes
the written value some ticks later, with an idle hand fidget (XH_/IK_/PH_ hand helpers + a finger) and a swinging look-at
helper. The OLD measurement's timing and naming (ported from the private tree's cc_meas_tick / cc_part, 12-07) runs on the
same stub to show the bug; the new one must name every control right at every delay. Then the shipped lists: hidden /
unknown / never-offered rules and the More page's order (areas head to feet, left/right pairs together)."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "source" / "src"
results = []


def check(name, ok, why=""):
    results.append((name, bool(ok)))
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else " - " + why), flush=True)


def joaat(s, lower=True):
    h = 0
    for c in (s.lower() if lower else s).encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    h = (h + (h << 15)) & 0xFFFFFFFF
    return h


def part(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a + len(start))]


creator = (SRC / "creator.inc").read_text(encoding="utf-8", errors="replace")
plugin = (SRC / "plugin.cpp").read_text(encoding="utf-8", errors="replace")

# ---- Part 1: hashes ------------------------------------------------------------------------------------------------
# joaat itself: the code's own constant (PERSCHAR_JASON = joaat32("player_jason")) and the community's confirmed entries
known = {"player_jason": 0x072B3FF4, "gcplasticbreasts": 0xB0EAE798, "gcweighbelly": 0x5443FACC,
         "IK_L_Hand": 0xB14F571A, "PH_L_Hand": 0x3331F5D7, "SKEL_Head": 0x34C53E77, "OH_FacingDir": 0x0A0C539B}
bad = [n for n, h in known.items() if joaat(n) != h]
check("joaat: matches the game's player_jason, SixNG's confirmed gcplasticbreasts / gcweighbelly and 4 GTA bone names", not bad, str(bad))
m = re.search(r"PERSCHAR_JASON = 0x([0-9A-Fa-f]{8})u", plugin)
check("joaat: plugin.cpp's PERSCHAR_JASON is joaat(player_jason)", m and int(m.group(1), 16) == joaat("player_jason"))

# SixNG's CONTROLS (name, rig input for values above zero, for values below zero) - data, GPL-3.0
SIXNG = {
    "gcweightback": (0x722B3991, 0xE79422CF), "gcweightbelly": (0xEFC858C0, 0x74A5940E), "gcweightbutt": (0xB65F7951, 0x1D70BFC2),
    "gcweightcalf": (0x4C92B04A, 0xB3925C52), "gcweightchest": (0xFBC18785, 0x47164EB7), "gcweightforearm": (0x7E5F130B, 0x49C5AC98),
    "gcweighthip": (0x0978BF99, 0x596B89F1), "gcweightmuffin": (0xB0C81E7F, 0x9FFEC641), "gcweightneck": (0x334633C1, 0xEFC4DBFF),
    "gcweightshoulder": (0x6D8264CA, 0xFB039566), "gcweightthigh": (0x525A6395, 0x7636CA63), "gcweightupperarm": (0xC8A41369, 0x5A7029E5),
    "gcmuscleback": (0x083E8443, None), "gcmusclebelly": (0x860A629A, None), "gcmusclebutt": (0x2267FEEB, None),
    "gcmusclecalf": (0x798AA11F, None), "gcmusclechest": (0xF8CA1901, None), "gcmuscleforearm": (0x33C4E1EA, None),
    "gcmusclehip": (0xFC1AAED3, None), "gcmusclemuffin": (0x3F088CD7, None), "gcmuscleneck": (0x97D111CF, None),
    "gcmuscleshoulder": (0xAB82DA7B, None), "gcmusclethigh": (0x9E37DC2E, None), "gcmuscleupperarm": (0x37657A6B, None),
    "gcbutt": (0x5A502AE2, None), "gcbreasts": (0x377B0101, 0x48F90678), "gcbreastheight": (0xF9BC636E, 0x12B6DD5F),
    "gcbreastspacing": (0xB3E7142F, 0x36C800C8), "gcchestheight": (0xA064C82B, 0x9B89A2B0), "gcplasticbreasts": (0x8A7D0C78, 0xB2EFCB7F),
    "gccleavage": (0xF9DC7B4C, 0xC7717EDF), "gcbellyround": (0xA1AEDE2A, None), "gchipwidth": (0x6C83D62B, None),
    "gchipheight": (0xA64A2B22, 0xEE16A69C), "gcheadscale": (0x9C978205, 0x5EBEBBE7), "gcmusclebiceps": (0xC0FD5915, None),
    "gcmuscletriceps": (0xA981E727, None),
}
table = part(creator, "const CcName CC_NAMES[] = {", "};")
rows = re.findall(r'\{0x([0-9a-f]{8})u, "[^"]+", "([^"]+)"\},\s*// (gc[a-z]+) \(joaat ([0-9a-f]{8})\)(, below zero)?', table)
check("CC_NAMES: every line carries its gc name and joaat", len(rows) == table.count("{0x") and len(rows) >= 55, f"{len(rows)} of {table.count('{0x')}")
wrong_hash = [(n, h) for _, _, n, h, _ in rows if joaat(n) != int(h, 16)]
check("CC_NAMES: every name's joaat on its line is right (hashed again here)", not wrong_hash, str(wrong_hash))
wrong_pair = []
for rid, label, name, _, neg in rows:
    want = SIXNG.get(name)
    got = int(rid, 16)
    if not want or got != (want[1] if neg else want[0]):
        wrong_pair.append((rid, name, bool(neg)))
check("CC_NAMES: every rig input id is SixNG's for that name and side", not wrong_pair, str(wrong_pair))
ids_by_name = {}
for rid, _, name, _, _ in rows:
    ids_by_name.setdefault(name, []).append(int(rid, 16))
not_name = [n for n, ids in ids_by_name.items() if joaat(n) in ids]
check("CC_NAMES: no id is the joaat of its own name (they are rig inputs: a name lookup would have been wrong)", not not_name, str(not_name))
more = part(creator, "const CcMoreName CC_MORE_NAMES[] = {", "};")
check("CC_MORE_NAMES: gcheadscale's joaat as written (e7b0939b) and its two inputs as SixNG has them",
      'joaat("gcheadscale") = e7b0939b' in more and joaat("gcheadscale") == 0xE7B0939B and "0x9c978205u" in more and "0x5ebebbe7u" in more)
check("CC_MORE_NAMES: 0b8484e2 = Head size, verified in game + Jason's list, never offered",
      re.search(r'\{0x0b8484e2u, 0, "Head size"\},\s*// verified in game', more) is not None and "CC_HEAD_SIZE_2 = 0x0b8484e2u" in creator
      and re.search(r"bool cc_never\(uint32_t id\)[^}]*CC_HEAD_SIZE_2", creator, re.S) is not None)

# wiring
check("diagnostics are opt-in and stale events cannot start a scan in release builds",
      re.search(r'option\(MODMEE_SLIDER_DIAGNOSTICS "[^"]+" OFF\)', (SRC.parent / 'CMakeLists.txt').read_text()) is not None
      and '#ifdef MODMEE_SLIDER_DIAGNOSTICS\n    case A_MEASURE:' in creator
      and creator.count('cc_meas_start();') == 1)
check("a scan accepts Stop, Esc/B and editor close",
      "e.type == 4 && row_ok(e.a) && now.rows[e.a].act == A_MEASURE" in creator
      and "front && g_ccm.st && (bk ||" in creator and 'if (g_ccm.st) cc_meas_end("the editor closed")' in creator)
check("wiring: More's top rows (help line, Measure, Show all) and the actions",
      "cc_more_top(v, cross);" in creator and "case A_MORE_ALL:" in creator and '"Measure the body sliders"' in creator
      and "cc_meas_end(\"stopped on the panel\")" in creator and "A_MORE_ALL  //" in creator)
check("wiring: More under area headings for the played character and a person of the world",
      creator.count("cc_row(v, 2, cc_more_heading(section))") == 2 and "cc_more_order(v);" in creator)
check("wiring: no guessed names left (su_more_name / su_more_guess / su_more_clear gone)",
      "su_more_name" not in creator and "su_more_guess" not in creator and "su_more_clear" not in creator)
check("wiring: the measurement is real again (no 'This build cannot measure' stub) and runs each tick",
      "This build cannot measure" not in creator and "cc_meas_tick();" in creator and "bool cc_locals(uintptr_t ped" in creator)
check("wiring: a saved value of 0b8484e2 (the old 'Hand and fingers (left)' = uncapped head size) is not applied: character file, Lucia's copies, people",
      "if (id == 0x0b8484e2u)  // sliders 12-15" in creator and "ctl.size() < 2000 && id != 0x0b8484e2u" in creator
      and '#include "profile_mirror.inc"' in creator and "foreign ? lucia_over()" in plugin
      and re.search(r"values\.size\(\)\s*<\s*2000\s*&&\s*id\s*!=\s*0x0b8484e2u",
                    (SRC/"profile_mirror.inc").read_text()) is not None)

# ---- Part 2: the stub game, the old and the new measurement, the shipped lists --------------------------------------
STUB = r'''
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
std::filesystem::path g_dir;
constexpr uint32_t PERSCHAR_LUCIA = 1, PERSCHAR_JASON = 0x072b3ff4u;
#include <utility>
#include "builtin_lists.inc"
uint32_t g_cc_who = 0;
struct { bool on = false; } g_pe;
struct { bool on = false, cross = false; } g_subj;
bool g_cc_busy = false;
double g_now = 0;
std::string g_cc_note;
std::vector<std::string> g_log;
void logf(const char* f, ...) { char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); g_log.push_back(b);
                                if (getenv("SLIDERS_LOG")) printf("  log: %s\n", b); }
FILE* _wfopen(const char* p, const wchar_t* m) { return fopen(p, m[0] == L'w' ? "wb" : "rb"); }
struct Dof { uint32_t id, ty; float value; bool has; };
'''

GAME = r'''
// ---- the stub game: a skeleton of named bones, controls that move some of them G_LAG ticks after a write (then blended
// over G_BLEND ticks), an idle hand fidget (held 30 of every 70 ticks, from tick 40) and a swinging look-at helper
const char* const BONES[] = {"SKEL_ROOT", "SKEL_Pelvis", "SKEL_Spine3", "BM_Head", "SKEL_Head", "XH_L_Hand", "IK_L_Hand", "PH_L_Hand",
                             "SKEL_L_Finger00", "OH_LookTarget", "FACIAL_C_LookAt_Primary", "MH_L_Calf", "MH_R_Calf", "SEC_L_FullBreast",
                             "SEC_R_FullBreast", "FACIAL_Teeth_Bot", "MH_Mystery01", "XH_R_Hand", "GM_U01_L_Thigh02_I", "MH_L_Thigh"};
constexpr int NB = sizeof BONES / sizeof *BONES;
int bone(const char* n) { for (int i = 0; i < NB; ++i) if (!strcmp(BONES[i], n)) return i; return -1; }
struct Eff { const char* bone; int kind; float k; };  // kind 0: move along x (m per unit), 1: grow (scale per unit)
struct Ctl { uint32_t id; const char* what; std::vector<Eff> eff; };
const std::vector<Ctl> CTLS = {
    {0x0b8484e2u, "head size", {{"BM_Head", 1, 0.5f}}},
    {0x11111111u, "left calf", {{"MH_L_Calf", 0, 0.02f}}},
    {0x22222222u, "right calf", {{"MH_R_Calf", 0, 0.02f}}},
    {0x33333333u, "teeth only", {{"FACIAL_Teeth_Bot", 0, 0.01f}}},
    {0x377b0101u, "breasts (gcbreasts +)", {{"SEC_L_FullBreast", 0, 0.03f}, {"SEC_R_FullBreast", 0, 0.03f}}},
    {0x44444444u, "nothing", {}},
    {0x55555555u, "a body bone of no known part", {{"MH_Mystery01", 0, 0.02f}}},
    {0x66666666u, "helpers only", {{"XH_R_Hand", 0, 0.05f}, {"OH_LookTarget", 0, 0.05f}}},
    {0x77777777u, "left thigh (with its garment helper)", {{"MH_L_Thigh", 0, 0.015f}, {"GM_U01_L_Thigh02_I", 0, 0.02f}}},
};
int G_TICK = 0, G_LAG = 6, G_BLEND = 3;
bool G_FIDGET = true, G_KEEP = true;  // G_KEEP false: the game writes 0x22222222 back to 0 once (an overwrite)
std::map<uint32_t, float> g_store, g_target, g_applied;
struct Pend { int at; uint32_t id; float v; };
std::vector<Pend> g_pend;
void game_reset() { G_TICK = 0; g_store.clear(); g_target.clear(); g_applied.clear(); g_pend.clear(); }
void game_step()
{
    ++G_TICK;
    for (auto it = g_pend.begin(); it != g_pend.end();)
        if (it->at <= G_TICK) g_target[it->id] = it->v, it = g_pend.erase(it); else ++it;
    for (auto& [id, t] : g_target) {
        float& a = g_applied[id];
        const float step = G_BLEND > 0 ? 1.f / G_BLEND : 10.f;
        a += std::clamp(t - a, -step, step);
    }
    static bool overwrote = false;
    if (G_TICK == 1) overwrote = false;
    if (!G_KEEP && !overwrote && g_store[0x22222222u] > 0.5f) { g_store[0x22222222u] = 0; g_pend.push_back({G_TICK + G_LAG, 0x22222222u, 0}); overwrote = true; }
}
bool cc_locals(uintptr_t, std::vector<float>& out, std::vector<std::string>* names)
{
    out.assign(size_t(NB) * 12, 0.f);
    for (int i = 0; i < NB; ++i) {
        float* b = &out[size_t(i) * 12];
        b[3] = 1;  // no turn
        b[4] = 0.1f * (i + 1), b[5] = 0.05f, b[6] = 0.02f;
        b[8] = b[9] = b[10] = 1;
    }
    for (const Ctl& c : CTLS) {
        const float v = g_applied.count(c.id) ? g_applied[c.id] : 0.f;
        for (const Eff& e : c.eff) {
            float* b = &out[size_t(bone(e.bone)) * 12];
            if (e.kind == 0) b[4] += e.k * v; else b[8] += e.k * v, b[9] += e.k * v, b[10] += e.k * v;
        }
    }
    out[size_t(bone("SKEL_Spine3")) * 12 + 6] += 0.0004f * std::sin(G_TICK * 0.5f);  // breathing, inside the noise band
    out[size_t(bone("OH_LookTarget")) * 12 + 5] += 0.3f * std::sin(G_TICK * 0.21f);   // the look-at helper never stops
    if (G_FIDGET && G_TICK >= 40 && G_TICK % 70 >= 40)                               // the idle hand fidget, held
        for (const char* h : {"XH_L_Hand", "IK_L_Hand", "PH_L_Hand", "SKEL_L_Finger00"})
            out[size_t(bone(h)) * 12 + 4] += 0.06f, out[size_t(bone(h)) * 12 + 1] += 0.2f;
    if (names) { names->clear(); for (const char* n : BONES) names->push_back(n); }
    return true;
}
uintptr_t player_ptr() { return 0x1000; }
uintptr_t store_of(uintptr_t) { return 0x2000; }
std::vector<Dof> dofs_of(uintptr_t)
{
    std::vector<Dof> v;
    for (const Ctl& c : CTLS) v.push_back({c.id, 1, g_store.count(c.id) ? g_store[c.id] : 0.f, true});
    std::sort(v.begin(), v.end(), [](const Dof& a, const Dof& b) { return a.id < b.id; });  // the store's order: by id
    return v;
}
void set_param(uintptr_t, uint32_t id, float v) { g_store[id] = v; g_pend.push_back({G_TICK + G_LAG, id, v}); }
'''

OLD = r'''
// ---- the OLD measurement, ported from the private tree (modmee-issues-c/src/creator.inc, cc_part + cc_meas_tick, 12-07):
// noise from 20 frames, base, write, read 3 ticks later, put back, 2 ticks, next; named after the two biggest movers
std::string old_part(const std::string& bone, char& side)
{
    std::string s = bone; side = 0;
    for (const char* p : {"BM_", "MH_", "PH_", "SKEL_", "FACIAL_", "FB_", "RB_", "IK_"})
        if (s.rfind(p, 0) == 0) { s = s.substr(strlen(p)); break; }
    if (s.size() > 2 && s[1] == '_' && (s[0] == 'L' || s[0] == 'R' || s[0] == 'C')) side = s[0], s = s.substr(2);
    while (!s.empty() && (isdigit((unsigned char)s.back()) || s.back() == '_')) s.pop_back();
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '_') { o += ' '; continue; }
        if (i && isupper((unsigned char)s[i]) && islower((unsigned char)s[i - 1])) o += ' ';
        o += i ? (char)tolower((unsigned char)s[i]) : s[i];
    }
    return o.empty() ? bone : o;
}
std::map<uint32_t, std::string> old_measure()
{
    std::map<uint32_t, std::string> res;
    std::vector<float> base, lo, hi, cur; std::vector<std::string> names;
    cc_locals(0, base, &names); lo = hi = base;
    for (int f = 0; f < 20; ++f) { game_step(); cc_locals(0, cur, nullptr); for (size_t i = 0; i < cur.size(); ++i) lo[i] = std::min(lo[i], cur[i]), hi[i] = std::max(hi[i], cur[i]); }
    for (const Dof& d : dofs_of(0)) {
        game_step(); cc_locals(0, cur, nullptr);                 // st 2: base = cur, write
        base = cur; const float old = d.value;
        set_param(0, d.id, old > 0.5f ? old - 0.6f : old + 0.6f);
        for (int w = 0; w < 3; ++w) { game_step(); cc_locals(0, cur, nullptr); }  // st 3: the 3rd tick reads
        std::vector<std::pair<float, int>> hit;
        for (int s = 0; s < NB; ++s) {
            float sum = 0;
            for (int j = 0; j < 12; ++j) { const size_t i = size_t(s) * 12 + j; const float dv = std::fabs(cur[i] - base[i]) - ((hi[i] - lo[i]) * 1.5f + 2e-4f); if (dv > 0) sum += dv; }
            if (sum > 1e-3f) hit.emplace_back(sum, s);
        }
        std::sort(hit.begin(), hit.end(), [](auto& a, auto& b) { return a.first > b.first; });
        std::string label; std::vector<std::string> parts; bool L = false, R = false;
        for (size_t i = 0; i < hit.size() && i < 8; ++i) {
            if (hit[i].first < hit[0].first * 0.25f) break;
            char side = 0; const std::string p = old_part(names[hit[i].second], side);
            L = L || side == 'L'; R = R || side == 'R';
            if (parts.size() < 2 && std::find(parts.begin(), parts.end(), p) == parts.end()) parts.push_back(p);
        }
        for (auto& p : parts) label += (label.empty() ? "" : " + ") + p;
        if (!label.empty() && L != R) label += L ? " (left)" : " (right)";
        res[d.id] = label.empty() ? "(nothing)" : label;
        set_param(0, d.id, old);
        for (int w = 0; w < 2; ++w) game_step();                // st 4: 2 ticks, then the next control
    }
    return res;
}
'''

MAIN = r'''
int checks = 0, fails = 0;
#define CHECK(c, ...) do { ++checks; if (!(c)) { ++fails; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
std::map<uint32_t, std::pair<std::string, std::string>> read_list(const std::filesystem::path& p)  // id -> (group, label)
{
    std::map<uint32_t, std::pair<std::string, std::string>> m;
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return m;
    char line[320];
    while (fgets(line, sizeof line, f)) {
        unsigned id; float e; int at = 0;
        if (line[0] == '#' || sscanf(line, "%x %f %n", &id, &e, &at) < 2) continue;
        std::string rest = trim(line + at); const auto bar = rest.find('|');
        m[id] = {trim(rest.substr(0, bar)), trim(rest.substr(bar + 1))};
    }
    fclose(f);
    return m;
}
const std::map<uint32_t, std::pair<std::string, std::string>> WANT = {
    {0x0b8484e2u, {"Head & neck", "Head"}},          {0x11111111u, {"Legs", "Calf (left)"}},
    {0x22222222u, {"Legs", "Calf (right)"}},         {0x33333333u, {"Hidden", "Moves nothing visible"}},
    {0x377b0101u, {"Chest", "Breast"}},              {0x44444444u, {"Hidden", "Moves nothing visible"}},
    {0x55555555u, {"Unsorted", "Unknown"}},          {0x66666666u, {"Hidden", "Moves nothing visible"}},
    {0x77777777u, {"Legs", "Thigh (left)"}},
};
int new_measure(const std::filesystem::path& dir, int lag, int blend, bool fidget, bool keep, int* ticks)
{
    game_reset(); G_LAG = lag, G_BLEND = blend, G_FIDGET = fidget, G_KEEP = keep;
    g_dir = dir; g_cc_who = 0; g_log.clear();
    std::filesystem::remove(dir / "modmee_controls.txt");
    cc_meas_start();
    CHECK(g_ccm.st == 1 && g_cc_busy, "lag %d: measuring started (%s)", lag, g_cc_note.c_str());
    int t = 0;
    while (g_ccm.st && t < 40000) { game_step(); g_now += 1.0 / 60; cc_meas_tick(); ++t; }
    *ticks = t;
    CHECK(!g_ccm.st && !g_cc_busy, "lag %d: measuring ended", lag);
    CHECK(g_ccm.lag >= lag && g_ccm.lag <= lag + 2, "lag %d: the delay measured %d", lag, g_ccm.lag);
    const auto got = read_list(dir / "modmee_controls.txt");
    int right = 0;
    for (auto& [id, w] : WANT) {
        const auto it = got.find(id);
        const bool ok = it != got.end() && it->second == w;
        right += ok;
        CHECK(ok, "lag %d blend %d fidget %d keep %d: %08x wants '%s | %s', got '%s | %s'", lag, blend, fidget, keep, id, w.first.c_str(), w.second.c_str(),
              it == got.end() ? "-" : it->second.first.c_str(), it == got.end() ? "-" : it->second.second.c_str());
    }
    for (auto& [id, v] : g_store) CHECK(std::fabs(v) < 1e-6f, "lag %d: control %08x put back (%.3f)", lag, id, v);
    return right;
}
int main(int argc, char** argv)
{
    const std::filesystem::path plugins = argv[1], tmp = argv[2];
    {
        CcView normal, diagnostics, cross, npc;
        g_cc_more_all = true;
        cc_more_top(normal, false);
        diagnostics_top(diagnostics, false);
        diagnostics_top(cross, true);
        g_pe.on = true;
        diagnostics_top(npc, false);
        g_pe.on = g_cc_more_all = false;
        CHECK(!normal.measure && normal.showAll, "More retains Show all without the scan");
        CHECK(diagnostics.measure && diagnostics.showAll && !cross.measure && !npc.measure, "developer scan limited to the lead");
    }
    // 1. the old measurement on the stub: the delay longer than its 3 fixed ticks and an idle fidget
    {
        game_reset(); G_LAG = 6; G_BLEND = 3; G_FIDGET = true;
        const auto old = old_measure();
        printf("old measurement (game delay 6 ticks, fidget on):\n");
        for (const Ctl& c : CTLS) printf("  %08x %-36s -> %s\n", c.id, c.what, old.at(c.id).c_str());
        CHECK(old.at(0x11111111u).find("Head") != std::string::npos, "old: the left calf is named after the head (control i gets i-1's bones): %s", old.at(0x11111111u).c_str());
        CHECK(old.at(0x22222222u).find("Calf (left)") != std::string::npos, "old: the right calf is named 'Calf (left)': %s", old.at(0x22222222u).c_str());
        int lost = 0;
        for (const Ctl& c : CTLS) lost += old.at(c.id).find("Hand") != std::string::npos;
        game_reset(); G_LAG = 1;
        const auto old1 = old_measure();
        printf("old measurement (game delay 1 tick, fidget on):\n");
        for (const Ctl& c : CTLS) printf("  %08x %-36s -> %s\n", c.id, c.what, old1.at(c.id).c_str());
        int hands = 0;
        for (const Ctl& c : CTLS) hands += old1.at(c.id).find("Hand") != std::string::npos;
        CHECK(hands > 0, "old: with a short delay the idle hand fidget still names a control 'Hand' (IK_/PH_ cut to Hand)");
        printf("old: %d of %zu named after a hand at delay 6, %d at delay 1\n", lost, CTLS.size(), hands);
    }
    // 2. the new measurement: every control right at every delay, blend, with and without the fidget, a value overwritten
    int all = 0, runs = 0;
    for (int lag : {0, 1, 3, 6, 10})
        for (int blend : {1, 3})
            for (bool fidget : {false, true}) {
                int ticks = 0;
                all += new_measure(tmp, lag, blend, fidget, true, &ticks);
                ++runs;
                if (lag == 6 && blend == 3 && fidget) printf("new measurement (delay 6, blend 3, fidget): %d ticks = %.0f s at 60 fps\n", ticks, ticks / 60.0);
            }
    {
        int ticks = 0;
        all += new_measure(tmp, 6, 3, true, false, &ticks);
        ++runs;
        CHECK(std::any_of(g_log.begin(), g_log.end(), [](const std::string& l) { return l.find("not kept") != std::string::npos || l.find("Game delay") != std::string::npos; }), "overwrite run logged");
    }
    printf("new measurement: %d of %d readings right over %d runs (delays 0 1 3 6 10, blend 1 3, fidget off/on, one overwritten value)\n", all, int(WANT.size()) * runs, runs);
    // its result line and the names it gives (the list it wrote, loaded as the player's own)
    CHECK(g_cc_note.find("Measured 9 body controls") == 0 && g_cc_note.find("hidden") != std::string::npos && g_cc_note.find("unknown") != std::string::npos,
          "result line: %s", g_cc_note.c_str());
    printf("result line: %s\n", g_cc_note.c_str());
    CHECK(g_cc_ctl_v2, "the new list is read as the fixed measurement's");
    for (const CcCtl& c : g_cc_ctls) {
        if (c.id == 0x0b8484e2u) CHECK(cc_hidden(c) && cc_slider_name(c) == "Head size", "0b8484e2: Head size, never offered");
        if (c.id == 0x11111111u) CHECK(!cc_hidden(c) && c.area == 6 && cc_slider_name(c) == "Calf (left)", "left calf named from the measurement");
        if (c.id == 0x55555555u) CHECK(!cc_hidden(c) && c.area == -1 && cc_slider_name(c) == "Unknown (55555555)", "unknown body bone: Unknown (id)");
        if (c.id == 0x33333333u) CHECK(cc_hidden(c) && c.dead, "teeth only: hidden");
        if (c.id == 0x377b0101u) CHECK(c.group == "Chest" && c.label == "Breasts: bigger", "gcbreasts keeps the game's name");
    }
    CHECK(g_cc_names_n.game == 1 && g_cc_names_n.named == 3 && g_cc_names_n.hidden == 3 && g_cc_names_n.unknown == 1 && g_cc_names_n.never == 1,
          "counts game %d named %d hidden %d unknown %d never %d", g_cc_names_n.game, g_cc_names_n.named, g_cc_names_n.hidden, g_cc_names_n.unknown, g_cc_names_n.never);
    // a stop part-way puts back the control under test and leaves the list alone
    {
        game_reset(); G_LAG = 6; g_dir = tmp; std::filesystem::remove(tmp / "modmee_controls.txt");
        cc_meas_start();
        for (int t = 0; t < 160; ++t) { game_step(); cc_meas_tick(); }
        cc_meas_end("stopped on the panel");
        for (int t = 0; t < 20; ++t) game_step();
        CHECK(!std::filesystem::exists(tmp / "modmee_controls.txt"), "a stop writes no list");
        for (auto& [id, v] : g_store) CHECK(std::fabs(v) < 1e-6f, "stop: %08x put back (%.3f)", id, v);
        CHECK(!g_cc_busy && g_cc_note.find("Measuring stopped") == 0, "stop note: %s", g_cc_note.c_str());
    }
    // 3. the shipped lists (the old measurement's): never a guessed body part on More, dead ones hidden, never-offered ones gone
    for (uint32_t who : {PERSCHAR_LUCIA, 0x072b3ff4u}) {
        g_dir = plugins; g_cc_who = who; g_cc_more_all = false;
        cc_ctl_load();
        CHECK(!g_cc_ctl_v2, "%08x: a shipped list is the old measurement's", who);
        int shown = 0, hidden = 0, never = 0, unknown = 0;
        for (const CcCtl& c : g_cc_ctls) {
            if (c.group != CC_UNNAMED) continue;
            const std::string n = cc_slider_name(c);
            if (cc_never(c.id)) { ++never; CHECK(cc_hidden(c), "never offered: %08x", c.id); continue; }
            if (cc_hidden(c)) { ++hidden; continue; }
            ++shown;
            CHECK(n == "Unknown (" + [&] { char b[12]; snprintf(b, sizeof b, "%08x", c.id); return std::string(b); }() + ")" || c.sure,
                  "%08x: a shown More slider of an old list is Unknown (id) or the table's name, got '%s'", c.id, n.c_str());
            unknown += !c.sure;
            const std::string l = cc_lower(n);
            for (const char* guess : {"hand", "finger", "teeth", "look", "ear", "eye"})
                CHECK(l.find(guess) == std::string::npos, "%08x: no guessed part in '%s'", c.id, n.c_str());
        }
        printf("%08x shipped list: %zu controls, More: %d shown (%d unknown), %d hidden, %d never offered\n", who, g_cc_ctls.size(), shown, unknown, hidden, never);
        CHECK(never >= 1 && hidden > 30, "%08x: the dead ones hidden (%d), never-offered ones out (%d)", who, hidden, never);
        int dead_by_top = 0;
        for (const CcCtl& c : g_cc_ctls) {  // what moved most (the old label's first part) is teeth, tongue, ear rig, an eye or a helper: hidden
            const std::string l = cc_lower(c.label), top = l.substr(0, l.find(" + "));
            bool helper = false;
            for (const char* h : {"teeth", "tongue", "ear rig", "oh ", "xh ", "face c look", "retargeting", "eyeball"})
                helper = helper || top.rfind(h, 0) == 0;
            if (c.group == CC_UNNAMED && helper && !cc_never(c.id)) {
                CHECK(c.dead, "%08x '%s': teeth / tongue / ear rig / eye / helper first = hidden", c.id, c.label.c_str());
                ++dead_by_top;
            }
            if (c.group == CC_UNNAMED && !c.dead && !cc_never(c.id))
                printf("  shown on More: %-20s (old label '%s', %.3f)\n", cc_slider_name(c).c_str(), c.label.c_str(), c.effect);
        }
        CHECK(dead_by_top > 20, "%08x: %d hidden for a helper or teeth first", who, dead_by_top);
        const auto head = std::find_if(g_cc_ctls.begin(), g_cc_ctls.end(), [](const CcCtl& c) { return c.id == 0x0b8484e2u; });
        CHECK(head != g_cc_ctls.end() && cc_hidden(*head) && cc_slider_name(*head) == "Head size", "%08x: 'Hand and fingers (left)' (0b8484e2) is Head size, never offered", who);
        g_cc_more_all = true;
        cc_groups();
        int shown_all = 0;
        for (const CcCtl& c : g_cc_ctls)
            if (c.group == CC_UNNAMED && !cc_hidden(c)) ++shown_all;
        CHECK(shown_all == shown + hidden, "%08x: Show all lists the hidden ones too (%d = %d + %d), never the never-offered", who, shown_all, shown, hidden);
        CHECK(std::find(g_cc_groups.begin(), g_cc_groups.end(), std::string(CC_UNNAMED)) != g_cc_groups.end(), "%08x: the More page is there", who);
        g_cc_more_all = false;
        cc_groups();
        CHECK(std::find(g_cc_groups.begin(), g_cc_groups.end(), std::string(CC_UNNAMED)) != g_cc_groups.end(), "%08x: More stays with every slider hidden", who);
        CHECK(g_cc_groups.front() == "Chest", "%08x: the named pages are as before", who);
    }
    // 4. the More page's order: areas head to feet, then Unsorted, then (Show all) Hidden; left/right pairs together
    {
        FILE* f = fopen((tmp / "modmee_controls.txt").c_str(), "wb");
        fprintf(f, "# modmee-measure 2\n");
        const char* L[] = {"a0000001 2.0 Feet | Toes (left)", "a0000002 5.0 Legs | Calf (right)", "a0000003 1.0 Hidden | Moves nothing visible",
                           "a0000004 0.9 Legs | Calf (left)", "a0000005 3.0 Unsorted | Unknown", "a0000006 1.5 Hands | Fingers (right)",
                           "a0000007 4.0 Head & neck | Neck", "a0000008 2.5 Chest | Breast (left)", "a0000009 6.0 Legs | Knee",
                           "a000000a 2.4 Chest | Breast (right)", "a000000b 0.8 Shoulders & arms | Shoulder blade (left)", "a000000c 1.1 Belly & waist | Belly",
                           "a000000d 3.3 Hips & butt | Butt (right)", "a000000e 3.2 Hips & butt | Butt (left)", "a000000f 0.7 Feet | Toes (right)",
                           "a0000010 2.0 Bogus area | Something"};
        for (const char* l : L) fprintf(f, "%s\n", l);
        fclose(f);
        g_dir = tmp; g_cc_who = 0; g_cc_more_all = true;
        cc_ctl_load();
        std::vector<const CcCtl*> v;
        for (const CcCtl& c : g_cc_ctls) if (c.group == CC_UNNAMED && !cc_hidden(c)) v.push_back(&c);
        cc_more_order(v);
        std::string got;
        int sec = -1;
        for (const CcCtl* c : v) {
            if (cc_more_section(*c) != sec) sec = cc_more_section(*c), got += std::string("[") + cc_more_heading(sec) + "] ";
            got += cc_slider_name(*c) + "; ";
        }
        const std::string want = "[Head & neck] Neck; [Shoulders & arms] Shoulder blade (left); [Hands] Fingers (right); [Chest] Breast (left); Breast (right); "
                                 "[Belly & waist] Belly; [Hips & butt] Butt (left); Butt (right); [Legs] Knee; Calf (left); Calf (right); [Feet] Toes (left); Toes (right); "
                                 "[Unsorted: not known what these move] Unknown (a0000005); Unknown (a0000010); [Hidden: these move nothing visible] Unknown (a0000003); ";
        CHECK(got == want, "order:\n  got  %s\n  want %s", got.c_str(), want.c_str());
        printf("More page order: %s\n", got.c_str());
        g_cc_more_all = false;
    }
    printf("%s sliders: %d checks, %d failed\n", fails ? "FAIL" : "PASS", checks, fails);
    return fails ? 1 : 0;
}
'''

top = part(creator, "void cc_more_top(", "void cc_defaults_row(")
menu = r'''
struct CcView {bool measure=false,showAll=false;};
enum { A_MEASURE=1, A_MORE_ALL };
bool jg_any(){ return false; }
void cc_row(CcView& v,int,const std::string&,int act=0,int=0,const std::string& = {},bool=false) {
    v.measure |= act == A_MEASURE;
    v.showAll |= act == A_MORE_ALL;
}
''' + top + '\n#define MODMEE_SLIDER_DIAGNOSTICS\n' + top.replace('cc_more_top(', 'diagnostics_top(')
code = (STUB + part(plugin, "std::string trim(", "uint64_t parse_hex(") + part(creator, "struct CcCtl {", "bool g_cc_dirty")
        + part(creator, "bool cc_other()", "// the size the slider") + part(creator, "std::string cc_lower(", "// ---- the panel:")
        + GAME + part(creator, "constexpr int CC_MEAS_NOISE", "// ---- the pages and the keys") + OLD + menu + MAIN)
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "sliders"
    (Path(tmp) / "sliders.cpp").write_text(code)
    r = subprocess.run(["clang++", "-std=c++20", "-O1", "-g", "-fsanitize=address,undefined", "-Wall", "-Wno-unused-function",
                        "-Wno-unused-variable", "-Wno-unused-but-set-variable", "-I", str(ROOT / "source/src"), str(Path(tmp) / "sliders.cpp"), "-o", str(exe)],
                       capture_output=True, text=True)
    check("the real naming + measurement code builds with clang (stub game)", r.returncode == 0, r.stderr[-3000:])
    if r.returncode == 0:
        work = Path(tmp) / "work"
        work.mkdir()
        r = subprocess.run([str(exe), str(ROOT / "plugins"), str(work)], capture_output=True, text=True, timeout=600)
        print(r.stdout, end="")
        if r.stderr:
            print(r.stderr[-3000:])
        check("stub game: old bug shown, new measurement right at every delay, shipped-list rules, More order", r.returncode == 0 and "PASS sliders" in r.stdout,
              "a check failed")

failed = [n for n, ok in results if not ok]
print(f"sliders: {len(results) - len(failed)}/{len(results)} checks passed")
sys.exit(1 if failed else 0)
