"""#38 phone camera: replay phone_cam.inc's real tick and picture hook on simulated pictures.

The simulation supplies the clock, the player's body (entity matrix, bones, size, hip lift), VISE's phone state,
the natives' answers and the game's final camera frame, handed over by both picture hooks like the game does.
No game, renderer or Windows is involved.
"""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "source/src"
phone = (src / "phone_cam.inc").read_text()
creator = (src / "creator.inc").read_text()
jiggle = (src / "jiggle.inc").read_text()
plugin = (src / "plugin.cpp").read_text()


def between(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]


# ---- wiring (the parts that cannot run here) ----
cb = between(creator, "void cv_frame_cb(uintptr_t F)\n{", "\n}\n")
assert cb.split("\n")[2:6] == ["    if (!g_cv.on.load(std::memory_order_relaxed)) {", "        pc_frame(F);", "        return;", "    }"], \
    "cv_frame_cb must hand the picture to pc_frame first whenever the editor's own view is off"
assert "void pc_frame(uintptr_t F);" in creator[creator.index("void cv_frame_cb(uintptr_t F)") - 200:creator.index("void cv_frame_cb(uintptr_t F)")]
inc = creator.index('#include "phone_cam.inc"')
assert creator.index('#include "companion_fit.inc"') < inc < creator.index("void cc_tick()"), "phone_cam.inc comes in before cc_tick"
assert creator.index("appearance::ImportSwitch importSwitch;") < inc and creator.index("std::string cv_hooks_install()") < inc
tick = between(creator, "void cc_tick()", "\n}\n")
assert 'if (!g_bs_on) hl_tick();\n    tk_lap("hairstyle keep");\n    pc_tick();\n    tk_lap("phone camera");' in tick, \
    "pc_tick runs every tick right after the hip lift (also with a body swap on: it stops there)"
assert "    pc_release();\n    cv_hook_release();" in creator, "the phone's move is off before the hooks go at shutdown"
hl = between(jiggle, "void hl_tick()", "\n}\n")
assert "    want = std::clamp(want, 0.f, HL_MAX);\n    if (want > 0 && g_pc_lift_down.load(std::memory_order_relaxed))\n        want = HL_PHONE_DOWN;\n    if (want == requested" in hl, \
    "variant B asks the lift down before the request is compared"
assert re.search(r"constexpr float HL_PHONE_DOWN = ([0-9.e-]+)f;", jiggle) and 0 < float(re.search(r"constexpr float HL_PHONE_DOWN = ([0-9.e-]+)f;", jiggle).group(1)) < 1e-3, \
    "a lift asked down to a hair above 0 keeps its easing (hl_set(0) would drop it at once)"
assert jiggle.index("std::atomic<bool> g_pc_lift_down{false};") < jiggle.index("void hl_tick()")
default = re.search(r"\n    int phone_cam = ([0-3]);", plugin)
assert default, "Config has phone_cam"
assert 'else if (k == "phone_cam") c.phone_cam = std::clamp(atoi(v.c_str()), 0, 3);' in plugin
assert "hair_hit=%d phone_cam=%d pad=%d" in plugin and "g_cfg.hair_hit, g_cfg.phone_cam," in plugin, "the config line shows the switch"
assert plugin.index("#include <vise/game_ui.hpp>") < plugin.index("namespace {"), "VISE's table header outside the file's namespace"
assert "phone_screen_state" not in phone, "only phone_is_open: the installed core builds against the 0.5.2 SDK table"

# ---- the real code ----
part_a = between(phone, "constexpr float PC_EASE", "// ---- the tick")
ui = between(phone, "struct PcUi {", "// A native's yes or no")
assert "int pc_ui_open()" in ui
part_b = phone[phone.index("// A native's yes or no"):]

harness = r"""
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

[[noreturn]] void fail(int line, const char* what)
{
    fprintf(stderr, "FAIL line %d: %s\n", line, what);
    std::exit(1);
}
#define CHECK(c) ((c) ? (void)0 : fail(__LINE__, #c))
struct LARGE_INTEGER { long long QuadPart; };
long long qpc_now = 1;  // 100 ns ticks
void QueryPerformanceFrequency(LARGE_INTEGER* f) { f->QuadPart = 10000000; }
void QueryPerformanceCounter(LARGE_INTEGER* t) { t->QuadPart = qpc_now; }
double g_now = 100.0;
std::vector<std::string> lines;
void logf(const char* f, ...)
{
    char b[4096];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    lines.push_back(b);
}
namespace vise {
struct NativeHandle {
    uint64_t lo = 0, hi = 0;
    bool valid() const { return lo || hi; }
};
struct NativeCall {
    int ret = 0, args = 0;
    bool push_handle(NativeHandle) { ++args; return true; }
    bool push_i32(int) { ++args; return true; }
    bool return_bool() const { return ret != 0; }
};
}  // namespace vise
struct Sim {
    int vise = 0;  // VISE's phone_is_open: 1, 0, or -1 (no table)
    std::map<uint64_t, int> answers;
    unsigned natives = 0;
    int veh = 0;
    uintptr_t ped = 0x5000;
    vise::NativeHandle h{7, 0};
    bool override_on = false;
    float size = 0.942f;
    float pm[16] = {};
    float bones[6][3] = {};
    bool bone_ok[6] = {true, true, true, false, true, true};  // no ph_r_hand: the hand bone stands in
} sim;
bool call(uint64_t hash, vise::NativeCall& nc)
{
    ++sim.natives;
    const auto it = sim.answers.find(hash);
    if (it == sim.answers.end())
        return false;
    nc.ret = it->second;
    return true;
}
int hl_in_vehicle(vise::NativeHandle) { return sim.veh; }
vise::NativeHandle real_player_ped() { return sim.h; }
uintptr_t real_player_ptr() { return sim.ped; }
struct { bool open = false; } g_cc;
bool g_bs_on = false, g_load_screen = false, g_load_now = false, g_hl_transition = false;
struct { bool on = false; } g_subj;
struct { bool b = false; bool busy() const { return b; } } importSwitch;
uint32_t g_who_played = 0x2a, g_cc_who = 0x2a;
struct { int phone_cam = 0; } g_cfg;
bool player_height_override() { return sim.override_on; }
bool cc_other() { return false; }
float g_other_size = 0;
constexpr float CC_MIN_SIZE = 0.942f;
float cc_size_now() { return sim.size; }
struct HlBody { std::atomic<float> now{0.f}; std::atomic<int> geo[10]{}; };
HlBody g_hlb[1];
bool safe_read(uintptr_t a, void* out, size_t n)
{
    if (a != sim.ped + 0x40 || n != sizeof sim.pm)
        return false;
    memcpy(out, sim.pm, n);
    return true;
}
struct Site {};
const Site S_BONE_ID_TO_IDX{}, S_SKEL_WORLD_POS{};
bool site_ok(const Site&) { return true; }
struct StSkel { uintptr_t obj = 0; };
bool st_open(uintptr_t p, StSkel& s) { s.obj = p + 1; return true; }
const char* bone_names[6] = {"skel_l_foot", "skel_r_foot", "skel_head", "ph_r_hand", "skel_r_hand", "skel_pelvis"};
uint32_t st_bone_id(const char* n)
{
    for (int i = 0; i < 6; ++i)
        if (!strcmp(bone_names[i], n))
            return 100 + i;
    return 999;
}
int un_bone_idx(uintptr_t, uint32_t id) { return id >= 100 && id < 106 ? int(id - 100) : -1; }
struct StV4 { float x, y, z, w; };
bool st_world_pos(uintptr_t, int b, StV4& v)
{
    if (b < 0 || b > 5 || !sim.bone_ok[b])
        return false;
    v = {sim.bones[b][0], sim.bones[b][1], sim.bones[b][2], 0.f};
    return true;
}
std::atomic<bool> g_pc_lift_down{false};
// creator.inc's two picture hooks: each hands every picture to its cb
struct CvHook { void* volatile cb = nullptr; uint32_t installed = 0; };
CvHook* g_cvh = nullptr;
CvHook* g_cvh2 = nullptr;
CvHook hook1, hook2;
unsigned arms = 0;
"""

bridge = r"""
// creator.inc cv_frame_cb in short: the editor's view while it is on, else the phone's (the real dispatch is checked above)
std::atomic<int> g_cv_on{0};
unsigned editor_pictures = 0;
void cv_frame_cb(uintptr_t F)
{
    if (!g_cv_on.load()) {
        pc_frame(F);
        return;
    }
    ++editor_pictures;
}
std::string cv_hook_install() { ++arms; g_cvh = &hook1; hook1.installed = 1; hook1.cb = reinterpret_cast<void*>(&cv_frame_cb); return ""; }
std::string cv_hook2_install() { ++arms; g_cvh2 = &hook2; hook2.installed = 1; hook2.cb = reinterpret_cast<void*>(&cv_frame_cb); return ""; }
std::string cv_hooks_install() { const std::string why = cv_hook_install(); return why.empty() ? cv_hook2_install() : why; }
int pc_ui_open() { return sim.vise; }
"""

scenario = r"""
constexpr int16_t OX = 3, OY = -6;  // the frame's origin, in 32 m steps
constexpr int16_t BX = 3, BY = -7;  // the body's own 32 m sector (ped +0x7C): its matrix keeps the place inside it
const double OXW = 32.0 * OX, OYW = 32.0 * OY;
const double E[3] = {100.5, -200.25, 30.0}, GROUND = 29.0, YAW = 0.5236;
double R[3], Fw[3];
const double U[3] = {0, 0, 1};
double cam[3];
std::array<float, 44> game{}, out{};
unsigned other_calls = 0;
void other_cb(uintptr_t) { ++other_calls; }

void picture()
{
    for (int i = 0; i < 44; ++i)
        game[i] = 0.25f * std::sin(0.37f * float(i) + float(g_now));
    game[12] = float(cam[0] - OXW), game[13] = float(cam[1] - OYW), game[14] = float(cam[2]);
    const uint32_t o = uint32_t(uint16_t(OX)) | (uint32_t(uint16_t(OY)) << 16);
    memcpy(&game[15], &o, 4);
    game[20] = 38.f;
    out = game;
    for (CvHook* k : {g_cvh, g_cvh2})
        if (k && k->installed && k->cb)
            reinterpret_cast<void (*)(uintptr_t)>(k->cb)(uintptr_t(out.data()));
    for (int i = 0; i < 44; ++i)
        if (i < 12 || i > 14)
            CHECK(!memcmp(&out[i], &game[i], 4));  // only the camera's place may change: turn, lens, origin stay the game's
}
bool exact() { return !memcmp(out.data(), game.data(), sizeof game); }
void moved(double d[3])
{
    for (int k = 0; k < 3; ++k)
        d[k] = double(out[12 + k]) - double(game[12 + k]);
}
double norm(const double* v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
void step()
{
    g_now += 1.0 / 60;
    qpc_now += 166667;
    pc_tick();
    picture();
}
void body(float size, uintptr_t ped = 0)  // ped 0: the same body entity
{
    if (ped)
        sim.ped = ped;
    R[0] = std::cos(YAW), R[1] = std::sin(YAW), R[2] = 0;
    Fw[0] = -std::sin(YAW), Fw[1] = std::cos(YAW), Fw[2] = 0;
    const double s = size / 0.942f;
    // the game's layout: [12..14] the place inside the body's sector, [15] the sector (world = place + 32 x sector)
    float pm[16] = {float(R[0]), float(R[1]), 0, 0, float(Fw[0]), float(Fw[1]), 0, size - 1, 0, 0, 1, size - 1,
                    float(E[0] - 32.0 * BX), float(E[1] - 32.0 * BY), float(E[2]), 0};
    const uint32_t sector = uint32_t(uint16_t(BX)) | (uint32_t(uint16_t(BY)) << 16);
    memcpy(&pm[15], &sector, 4);
    memcpy(sim.pm, pm, sizeof pm);
    auto put = [](int b, double x, double y, double z) { sim.bones[b][0] = float(x), sim.bones[b][1] = float(y), sim.bones[b][2] = float(z); };
    put(0, E[0] - 0.1 * R[0], E[1] - 0.1 * R[1], GROUND + 0.09 * s);
    put(1, E[0] + 0.1 * R[0], E[1] + 0.1 * R[1], GROUND + 0.09 * s + 0.03);  // the right foot a little up
    put(2, E[0], E[1], E[2] + 0.62 * s);
    put(4, E[0] + 0.25 * R[0] + 0.3 * Fw[0], E[1] + 0.25 * R[1] + 0.3 * Fw[1], E[2] + 0.25);
    put(5, E[0], E[1], E[2] + 0.02);
}
void shoulder()  // the game's phone view: over the right shoulder, behind and above
{
    for (int k = 0; k < 3; ++k)
        cam[k] = E[k] + 0.45 * R[k] - 0.9 * Fw[k] + 0.55 * U[k];
}
size_t count(const char* needle)
{
    size_t n = 0;
    for (const auto& l : lines)
        n += l.find(needle) != std::string::npos;
    return n;
}
// the move variant A should make at full weight: the body's own camera made s times larger about the ground under it
// (share: how much of its lift the body stands on)
void full(int mode, double s, double share, double d[3])
{
    const double hips = E[2] - GROUND, L = std::max(0.0, share * (s - 1) * hips) * (s > 1);
    for (int k = 0; k < 3; ++k)
        d[k] = (mode == 1 ? (s - 1) * (cam[k] - E[k]) : 0.0) + L * U[k];
}
// eases in from nothing to the whole move within PC_EASE and stays there
void ramp_in(int mode, double s, double share, bool from_zero = true)
{
    double prev = -1;
    for (int i = 0; i < 16; ++i) {
        step();
        double d[3], f[3];
        moved(d), full(mode, s, share, f);
        const double frac = norm(d) / norm(f);
        if (i == 0 && from_zero)
            CHECK(frac < 0.03);  // no jump in the first picture
        if (prev >= 0)
            CHECK(frac >= prev - 1e-6 && frac - prev < 0.14);
        prev = frac;
    }
    double d[3], f[3];
    moved(d), full(mode, s, share, f);
    for (int k = 0; k < 3; ++k)
        CHECK(std::fabs(d[k] - f[k]) < 2e-4);
}
void ramp_out(int mode, double s, double share)
{
    double prev = 1 + 1e-6;  // from the whole move
    for (int i = 0; i < 16; ++i) {
        step();
        double d[3], f[3];
        moved(d), full(mode, s, share, f);
        const double frac = norm(d) / norm(f);
        CHECK(frac <= prev + 1e-6 && prev - frac < 0.14);
        prev = frac;
    }
    CHECK(exact());
}

int main()
{
    using namespace pcn;
    for (uint64_t k : {IS_PED_RUNNING_MOBILE_PHONE_TASK, IS_CELL_CAM_ACTIVE_FOR_PED, IS_IN_FULL_FIRST_PERSON_MODE, IS_GAMEPLAY_CAM_RENDERING,
                       IS_CUTSCENE_PLAYING, IS_PED_DEAD_OR_DYING, IS_PLAYER_SWITCH_IN_PROGRESS})
        sim.answers[k] = 0;
    sim.answers[IS_GAMEPLAY_CAM_RENDERING] = 1;
    const float own = 0.942f;
    const double tall = double(1.25f / own), small = double(0.9f / own);
    // the world place of a matrix: place + 32 x sector, negative sectors too; z has none
    {
        float m[16] = {};
        m[12] = 4.5f, m[13] = 23.75f, m[14] = 30.f;
        uint32_t sec = uint32_t(uint16_t(int16_t(-5))) | (uint32_t(uint16_t(int16_t(7))) << 16);
        memcpy(&m[15], &sec, 4);
        double o[3];
        pc_world(m, o);
        CHECK(o[0] == 4.5 - 160 && o[1] == 23.75 + 224 && o[2] == 30.0);
        sec = uint32_t(uint16_t(int16_t(14))) | (uint32_t(uint16_t(int16_t(21))) << 16);  // a sector about 808 m out (the 05:03 UTC 12-19 gap)
        memcpy(&m[15], &sec, 4);
        pc_world(m, o);
        CHECK(o[0] == 4.5 + 448 && o[1] == 23.75 + 672);
    }
    unsigned pictures = 0, cuts = 0;
    auto tall_body = [&] { sim.override_on = true, sim.size = 1.25f, body(1.25f), g_hlb[0].geo[3] = 330, g_hlb[0].now = 0.330f; };
    auto stock_body = [&] { sim.override_on = false, sim.size = own, body(own), g_hlb[0].geo[3] = 0, g_hlb[0].now = 0.f; };

    // 0. phone_cam=0 (the default before the test): nothing read, nothing asked, nothing hooked, even on a tall body.
    tall_body(), shoulder(), sim.vise = 1;
    for (int i = 0; i < 30; ++i, ++pictures)
        step(), CHECK(exact());
    CHECK(sim.natives == 0 && arms == 0 && lines.empty() && g_pc.calls == 0);

    // 1. phone_cam=1 at the character's own size: no hook, the picture is the game's bit for bit.
    g_cfg.phone_cam = 1, stock_body(), sim.vise = 0;
    step(), ++pictures;
    CHECK(count("phone_cam=1") == 1);
    sim.vise = 1;
    for (int i = 0; i < 60; ++i, ++pictures)
        step(), CHECK(exact());
    CHECK(arms == 0 && count("phone out") == 1 && count("nothing to do") == 1);
    sim.vise = 0, step(), ++pictures;
    CHECK(exact() && count("off after") == 1);

    // 2. tall (1.25 on Lucia's 0.942, full lift): hook once, ease in over 0.2 s, the shoulder view made as large as the body.
    tall_body(), shoulder();
    for (int i = 0; i < 5; ++i, ++pictures)
        step(), CHECK(exact());
    sim.vise = 1;
    ramp_in(1, tall, 1.0), pictures += 16;
    CHECK(arms == 2 && count("picture hook in place") == 1);
    {
        const auto m0 = g_pc.moved.load(), s0 = g_pc.same.load();
        for (int i = 0; i < 40; ++i, ++pictures)
            step();
        CHECK(g_pc.moved - m0 == 40 && g_pc.same - s0 == 40);  // both hooks every picture, moved once
    }
    CHECK(count("settled") == 2);  // the own-size opening said it too
    {
        // the settled line measures the game's camera from the body in the world (main Vodka 05:03 UTC 12-19 said
        // 'right 273.289, forward 759.779' with the camera 0.370 m from the head: the sector's place alone)
        const std::string* st = nullptr;
        for (const auto& l : lines)
            if (l.find("settled") != std::string::npos)
                st = &l;
        float r = 0, f = 0, u = 0;
        CHECK(st && st->find("right ") != std::string::npos);
        CHECK(sscanf(st->c_str() + st->find("right "), "right %f, forward %f, up %f", &r, &f, &u) == 3);
        CHECK(std::fabs(r - 0.45f) < 2e-3f && std::fabs(f + 0.9f) < 2e-3f && std::fabs(u - 0.55f) < 2e-3f);
        CHECK(st->find("another camera 0; the body's 32 m sector 3, -7") != std::string::npos);
    }
    sim.vise = 0;
    ramp_out(1, tall, 1.0), pictures += 16;
    CHECK(count("off after") == 2 && lines.back().find("the phone was put away") != std::string::npos);
    for (int i = 0; i < 10; ++i, ++pictures)
        step(), CHECK(exact());

    // 3. hard interruptions: off in the very next picture, back from nothing once they end.
    struct Stop { const char* why; void (*set)(bool); };
    const Stop stops[] = {
        {"a vehicle", [](bool on) { sim.veh = on; }},
        {"the phone's camera", [](bool on) { sim.answers[pcn::IS_CELL_CAM_ACTIVE_FOR_PED] = on; }},
        {"death", [](bool on) { sim.answers[pcn::IS_PED_DEAD_OR_DYING] = on; }},
        {"a cutscene", [](bool on) { sim.answers[pcn::IS_CUTSCENE_PLAYING] = on; }},
        {"a character switch", [](bool on) { sim.answers[pcn::IS_PLAYER_SWITCH_IN_PROGRESS] = on; }},
        {"the editor opened", [](bool on) { g_cc.open = on, g_cv_on = on; }},
        {"the import switch", [](bool on) { importSwitch.b = on; }},
        {"a load", [](bool on) { g_load_screen = on; }},
        {"a load", [](bool on) { g_load_now = on; }},
        {"a character change", [](bool on) { g_hl_transition = on; }},
        {"a body of another person", [](bool on) { g_bs_on = on; }},
        {"a preview", [](bool on) { g_subj.on = on; }},
        {"the character is not known yet", [](bool on) { g_cc_who = on ? 0x2b : 0x2a; }},
    };
    sim.vise = 1;
    ramp_in(1, tall, 1.0), pictures += 16;
    for (const Stop& st : stops) {
        const size_t n = lines.size();
        st.set(true);
        step(), ++pictures, ++cuts;
        CHECK(exact());
        CHECK(lines.size() > n && lines[n].find("off after") != std::string::npos && lines[n].find(st.why) != std::string::npos);
        for (int i = 0; i < (g_cv_on ? 120 : 6); ++i, ++pictures)  // the editor: 2 s with the hook on the editor's view
            step(), CHECK(exact());
        st.set(false);
        ramp_in(1, tall, 1.0), pictures += 16;
    }
    // another body for the played character (a new entity): off at once, then a new opening on it
    {
        const size_t n = lines.size();
        body(1.25f, 0x6000);
        step(), ++pictures, ++cuts;
        CHECK(exact() && lines.size() > n && lines[n].find("another character") != std::string::npos);
        ramp_in(1, tall, 1.0), pictures += 16;
    }
    // phone_cam changed while out (1 -> 3): off at once, then variant 3: only up by the lift
    {
        g_cfg.phone_cam = 3;
        step(), ++pictures, ++cuts;
        CHECK(exact() && count("phone_cam changed") == 1 && count("phone_cam=3") == 1);
        ramp_in(3, tall, 1.0), pictures += 16;
        double d[3];
        moved(d);
        CHECK(std::fabs(d[0]) < 1e-6 && std::fabs(d[1]) < 1e-6 && std::fabs(d[2] - (tall - 1) * (E[2] - GROUND)) < 2e-4);
        g_cfg.phone_cam = 1;
        step(), ++pictures, ++cuts;
        CHECK(exact());
        ramp_in(1, tall, 1.0), pictures += 16;
    }

    // 4. other cameras: far ones fade out of the move and are left alone, a camera at the head (first person) too.
    {
        for (int k = 0; k < 3; ++k)
            cam[k] = E[k] - 4.0 * Fw[k] + 0.3 * U[k];
        step(), ++pictures;
        double v[3] = {cam[0] - E[0], cam[1] - E[1], cam[2] - E[2]}, d[3], f[3];
        const double reach = (5.0 - norm(v)) / 2.0;
        moved(d), full(1, tall, 1.0, f);
        for (int k = 0; k < 3; ++k)
            CHECK(std::fabs(d[k] - reach * f[k]) < 2e-4);
        const auto far0 = g_pc.farcam.load(), fp0 = g_pc.firstp.load();
        for (int k = 0; k < 3; ++k)
            cam[k] = E[k] - 6.0 * Fw[k];
        step(), ++pictures;
        CHECK(exact() && g_pc.farcam == far0 + 1);
        for (int k = 0; k < 3; ++k)
            cam[k] = sim.bones[2][k] + 0.05 * Fw[k] + 0.05 * U[k];
        step(), ++pictures;
        CHECK(exact() && g_pc.firstp == fp0 + 1);
        shoulder();
        step(), ++pictures;
        moved(d), full(1, tall, 1.0, f);
        for (int k = 0; k < 3; ++k)
            CHECK(std::fabs(d[k] - f[k]) < 2e-4);
    }

    // 5. part of the lift (a stride, sitting down) gives part of the rise; a smaller body comes closer, no lift.
    {
        g_hlb[0].now = 0.165f;
        step(), ++pictures;
        double d[3], f[3];
        moved(d), full(1, tall, 0.5, f);
        for (int k = 0; k < 3; ++k)
            CHECK(std::fabs(d[k] - f[k]) < 2e-4);
        sim.vise = 0;
        ramp_out(1, tall, 0.5), pictures += 16;
        sim.size = 0.9f, body(0.9f), g_hlb[0].geo[3] = 0, g_hlb[0].now = 0.f;
        sim.vise = 1;
        ramp_in(1, small, 0.0), pictures += 16;
        sim.vise = 0;
        ramp_out(1, small, 0.0), pictures += 16;
    }

    // 6. variant B (2): no camera move; the lift is asked down while the phone is out and up again after.
    {
        g_cfg.phone_cam = 2, tall_body(), shoulder();
        step(), ++pictures;
        const unsigned a0 = arms;
        sim.vise = 1;
        for (int i = 0; i < 30; ++i, ++pictures)
            step(), CHECK(exact() && g_pc_lift_down);
        sim.vise = 0, step(), ++pictures;
        CHECK(!g_pc_lift_down && exact());
        sim.vise = 1, step(), ++pictures;
        CHECK(g_pc_lift_down);
        sim.veh = 1, step(), ++pictures;
        CHECK(!g_pc_lift_down && exact());  // a hard stop puts the hips back at once too
        sim.veh = 0, stock_body(), step(), ++pictures;
        CHECK(!g_pc_lift_down);  // the own size: never
        sim.vise = 0, step(), ++pictures;
        CHECK(arms == a0);
    }

    // 7. no VISE phone state (older VISE): the phone task stands in.
    {
        g_cfg.phone_cam = 1, tall_body(), shoulder(), sim.vise = -1;
        step(), ++pictures;
        sim.answers[IS_PED_RUNNING_MOBILE_PHONE_TASK] = 1;
        ramp_in(1, tall, 1.0), pictures += 16;
        CHECK(lines.back().find("settled") != std::string::npos || count("phone from the phone task") >= 1);
        sim.answers[IS_PED_RUNNING_MOBILE_PHONE_TASK] = 0;
        ramp_out(1, tall, 1.0), pictures += 16;
        sim.vise = 0;
    }

    // 8. the hook held by another part of the mod (the import switch's camera): never taken, the phone goes without.
    {
        hook1.cb = reinterpret_cast<void*>(&other_cb);
        hook2.cb = reinterpret_cast<void*>(&other_cb);
        const unsigned a0 = arms, o0 = other_calls;
        sim.vise = 1;
        for (int i = 0; i < 30; ++i, ++pictures)
            step(), CHECK(exact());
        CHECK(arms == a0 && other_calls - o0 == 60 && count("another part of the mod has the camera hook") == 1);
        sim.vise = 0, step(), ++pictures;
        hook1.cb = reinterpret_cast<void*>(&cv_frame_cb);
        hook2.cb = reinterpret_cast<void*>(&cv_frame_cb);
    }

    // 9. hooks in place (the editor put them in) and the own size, or phone_cam=0: bit for bit, nothing asked at 0.
    {
        stock_body(), sim.vise = 1;
        const auto m0 = g_pc.moved.load();
        for (int i = 0; i < 30; ++i, ++pictures)
            step(), CHECK(exact());
        CHECK(g_pc.moved == m0);
        g_cfg.phone_cam = 0, tall_body();
        step(), ++pictures;
        const unsigned n0 = sim.natives;
        for (int i = 0; i < 30; ++i, ++pictures)
            step(), CHECK(exact());
        CHECK(sim.natives == n0 && !g_pc_lift_down);
    }

    // 10. the mod unloads mid-move: nothing of ours stays in the picture.
    {
        g_cfg.phone_cam = 1, tall_body(), shoulder(), sim.vise = 1;
        ramp_in(1, tall, 1.0), pictures += 16;
        pc_release();
        picture(), ++pictures;
        CHECK(exact() && !g_pc_lift_down);
    }

    // one line out and one line away per opening
    CHECK(count("phone out") >= 20 && count("off after") >= count("phone out") - 2);
    printf("PASS phone camera: %u pictures, %u hard stops off in the next picture, eases in and out over 0.2 s, "
           "own size and phone_cam=0 bit for bit, far/first-person cameras left alone, variants A, B and lift-only\n", pictures, cuts);
    return 0;
}
"""

with tempfile.TemporaryDirectory() as temp:
    out = Path(temp) / "phone_cam"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-Wno-format-security", "-x", "c++", "-", "-o", str(out)],
                   input=harness + part_a + bridge + part_b + scenario, text=True, check=True)
    subprocess.run([out], check=True)
