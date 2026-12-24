"""An eye colour's picture is made beside the game (0.42.3, modmee.ini: eye_worker).

Two of the five game runs behind this had one picture of 39.7 and 40.3 ms in "editor: the rest": a colour of the eyes was chosen, and
own_pool() found the game's texture pool, recoloured about 2400 blocks, compressed them and wrote our file inside that tick.

The real prepare(), editor() and tick() of iris_surface.inc and the real pool search of iris_live.inc run here against a small
stand-in of the game. Counted: the blocks recoloured on the game's thread. Then: the colour that is on stays on until the new one can be
loaded, the last colour of a quick row wins, a look that changed meanwhile takes nothing, and eye_worker=0 is 0.42.2.
An error thrown while a picture is made (no memory, a file system error, memory that is gone) is said on the page, and the next try works.
"""
from pathlib import Path
import subprocess
import tempfile
from _steady_fixture import faults

root = Path(__file__).resolve().parents[1]
src = root / "source/src"
live = (src / "iris_live.inc").read_text()
surface = (src / "iris_surface.inc").read_text()
steady = (src / "steady.inc").read_text() if (src / "steady.inc").exists() else ""
new = "EyeMade eye_beside(" in live
again = '#include "core/eye_again.hpp"\n' if (src / "core/eye_again.hpp").exists() else ""  # 0.42.4, its own test: eye_again.py


def cut(text, a, b):
    i = text.index(a)
    return text[i:text.index(b, i)]


pools = cut(live, "std::vector<std::filesystem::path> g_pools;", "std::string utf8(")
search = cut(live, "// All of the pool search above" if new else "bool stock_map(", "std::string narrow(")
beside = cut(live, "// 0.42.3 (modmee.ini: eye_worker).", "// Read the albedo of the exact variant") if new else ""
asks = cut(live, "struct Ask {", '#include "iris_surface.inc"')
lease = cut(surface, "struct Lease {", "void shutdown() {") + cut(surface, "void shutdown() {", "// Resolve the actual worn state")
prepare = cut(surface, "bool prepare(", "void step_lease(")
events = cut(surface, "// Only lifecycle events and deliberate", "} // namespace surface")
press = cut(live, "void let_go()", "}  // namespace iris_live")
catching = '#include "core/fault.hpp"\n' + cut(steady, "struct SteadyNote {", "void steady_say(") if steady else ""

fixture = r"""
#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>
#include "core/file_lane.hpp"
""" + again + faults + r"""
namespace fs = std::filesystem;
std::vector<std::string> lines; std::mutex lines_mx;
void logf(const char* f, ...) {
    char b[2048]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    std::lock_guard lk(lines_mx); lines.push_back(b);
}
std::atomic<uint64_t> ms{1000};
uint64_t GetTickCount64() { return ms; }
double g_now = 1;
unsigned long GetLastError() { return 5; }
using HMODULE = void*; using LPCSTR = const char*;
constexpr unsigned GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS = 4, GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT = 2, MAX_PATH = 260;
bool GetModuleHandleExA(unsigned, LPCSTR, HMODULE* m) { *m = reinterpret_cast<void*>(0x10000); return true; }
unsigned GetModuleFileNameA(HMODULE, char* p, unsigned n) { return unsigned(snprintf(p, n, "C:\\GTA\\plugins\\modmee_core.dll")); }
uintptr_t g_base = 0; constexpr uintptr_t IMAGE_SIZE_1021 = 0x1000;
""" + catching + r"""
int said(const char* what) { std::lock_guard lk(lines_mx); int n = 0; for (const auto& l : lines) n += l.find(what) != l.npos; return n; }
struct Cfg { bool eye_worker = true, iris_find_folder = true, eye_again = true; } g_cfg;
modmee::FileLane g_prep;
const std::thread::id game_thread = std::this_thread::get_id();
int here, elsewhere;                    // blocks recoloured on the game's thread / beside it
bool on_game() { return std::this_thread::get_id() == game_thread; }

// ---- the game, as far as this code sees it
constexpr uint32_t PERSCHAR_LUCIA = 1, PERSCHAR_JASON = 2;
constexpr int P_FACE = 3;
uint32_t g_who_played = 2, g_cc_who = 2, g_load_over_gen = 1, g_wd_gen = 1;
bool g_load_now, g_load_screen, g_npc_browse, coll_pending;
struct { bool open = false, cmp = false; int page = P_FACE; } g_cc;
struct { bool on = false; } g_pe, g_subj;
int g_pending;
bool coll_valid(int) { return coll_pending; }
namespace vise { struct NativeHandle { uint64_t lo = 0, hi = 0; }; }
bool same_h(vise::NativeHandle a, vise::NativeHandle b) { return a.lo == b.lo && a.hi == b.hi; }
struct { uint32_t who = 2; vise::NativeHandle h{7, 7}; double mir_at = 0; } g_doll;
uintptr_t doll = 0x2000, me = 0x1000;
uintptr_t cc_doll_ptr() { return doll; }
uintptr_t real_player_ptr() { return me; }
bool posed = true;                      // the preview stands and can be seen
uintptr_t cc_pose_target() { return posed ? doll : 0; }
bool who_fresh() { return true; }
bool cloth_busy, held;                  // a try-on is running / the game holds the played one
namespace clothing_rgb { bool busy() { return cloth_busy; } bool eligibleWorld() { return !held; } }
namespace material_rgb { bool irisOpen = true; struct { int rgb = 0; void reset() { rgb = 0; } } irisColour; }
fs::path g_dir;

namespace iris_any {
using Bytes = std::vector<uint8_t>;
using ReadAt = std::function<bool(uint64_t, void*, size_t)>;
int asked_pools;
bool eye_there = true;
bool pool_has(const ReadAt&, uint64_t) { ++asked_pools; return eye_there; }
bool load_eye(const ReadAt&, uint64_t, Bytes& d, std::string&) { d.assign(8, 1); return true; }
}
namespace iris_live {
constexpr int A_APPLY = 7621, A_RESET = 7622, A_PREVIEW_RGB = 7623, A_RESET_PREVIEW = 7624;
struct GameRoot { fs::path dir; std::string from; };
fs::path game_dir;
std::vector<GameRoot> game_roots() { return {{game_dir, "test"}}; }
std::map<uint32_t, int> saved;
int saved_rgb(uint32_t who) { auto i = saved.find(who); return i == saved.end() ? -1 : i->second; }
void saved_set(uint32_t who, int rgb) { if (rgb < 0) saved.erase(who); else saved[who] = rgb; }
int stores;
bool saved_store() { ++stores; return true; }
void saved_load() {}
std::vector<int> g_saved;
std::atomic<uint32_t> g_seen{0};
namespace pool {
bool g_fault; int g_mounts; std::map<uint64_t, std::string> in; std::vector<std::pair<uint64_t, uint64_t>> when;
bool resolves(uint64_t k) { assert(on_game()); return in.count(k); }
int mount(const std::string& f, uint64_t k, std::string&) { assert(on_game()); assert(fs::exists(f)); in[k] = f; ++g_mounts; when.push_back({k, ms}); return 1; }
}
""" + pools + r"""
std::string utf8(const fs::path& p) { return p.string(); }
std::string narrow(const fs::path& p) { return p.string(); }
struct File { explicit File(const fs::path& p) : there(fs::exists(p)) {} bool there; bool ok() const { return there; } iris_any::ReadAt reader() { return {}; } };
""" + search + r"""
int work_ms = 30, made, broken;
std::atomic<int> goes_wrong{0};         // the next picture ends in an error: 1 no memory, 2 the file system, 3 memory that is gone, 4 an error without a name
bool own_pool(uint64_t stock, uint32_t rgb, uint64_t key, fs::path& out, std::string& why, bool mounted = false) {
    iris_any::Bytes data;
    out = g_dir / (std::to_string(key) + ".ttpf");
    if (!stock_map(stock, data, why)) return false;
    switch (goes_wrong.exchange(0)) {
    case 1: throw std::bad_alloc();
    case 2: throw fs::filesystem_error("the disk is gone", out, std::make_error_code(std::errc::io_error));
    case 3: bad_read(0x40); break;
    case 4: throw 7;
    }
    (on_game() ? here : elsewhere) += 2390;
    ++made;
    if (on_game()) ms += work_ms; else std::this_thread::sleep_for(std::chrono::milliseconds(work_ms));
    if (broken) { why = "the map's blocks do not take the colour"; return false; }
    if (mounted) return fs::exists(out);
    FILE* f = fopen(out.string().c_str(), "wb"); fwrite(&rgb, 4, 1, f); fclose(f);
    return true;
}
""" + beside + r"""
""" + asks + r"""
namespace surface {
constexpr uint32_t JASON_EYE = 0xaa, BASE_EYE = 0xbb;
const char* renderer_why = ""; uint8_t renderer_seen[4]{};
struct Source { uint32_t who = 0, item = 0, variant = 0; uint64_t map = 0; bool operator==(const Source&) const = default; };
struct Material { uintptr_t entry = 0; uint32_t id = 0; };
struct Eye { uintptr_t ped = 0, dh = 1; uint32_t item = 0, tag = 1; Material m[3]{}; };
std::map<uintptr_t, uintptr_t> on;      // actor -> the texture on its eyes
constexpr uintptr_t STOCK = 0x500;
bool eye_ready = true;                  // the drawing of the eye is complete
bool supported(uint32_t w) { return w == 1 || w == 2; }
bool scan(uintptr_t p, uint32_t item, Eye& e) {
    e = {}; e.ped = p; e.item = item;
    if (!p || !eye_ready) return false;
    if (!on.count(p)) on[p] = STOCK;
    for (auto& m : e.m) m.entry = on[p], m.id = uint32_t(on[p]);
    return true;
}
bool independent(const Eye&) { return true; }
bool same_owner(const Eye& a, const Eye& b) { return a.ped == b.ped && a.item == b.item; }
bool same(const Eye& a, const Eye& b) { return same_owner(a, b); }
bool new_drawing(const Eye&) { return false; }
struct Drawn { uintptr_t ped = 0; bool operator==(const Drawn&) const = default; };
Drawn drawing(uintptr_t p) { return {p}; }
bool all(const Eye& e, uintptr_t t) { return t && e.m[0].entry == t; }
bool abi_ok() { return true; }
const char* incompatible() { return nullptr; }
std::string probe_line() { return ""; }
std::string probe_advice(const char*) { return ""; }
void note_front() {}
uint32_t item_on = JASON_EYE;
Source source_for(uint32_t who, bool, bool = false) { return {who, item_on, BASE_EYE, 0x77}; }
uint64_t key_for(const Source& s, uint32_t rgb) { return (uint64_t(s.item) << 32) | rgb; }
namespace tex {
struct T { uintptr_t entry = 0; bool known = true; int mip_c = 4, mip_e = 4; bool moves_a = false, moves_b = false; unsigned refs = 1; bool ready() const { return entry != 0; } };
T read(uint64_t k) { assert(on_game()); T t; t.entry = k == 0x77 ? STOCK : pool::in.count(k) ? uintptr_t(0x9000 + (k & 0xffffff)) : 0; return t; }
std::string text(const T&) { return ""; }
int warm(uint64_t k, uintptr_t& e) { e = read(k).entry; return e ? 1 : 0; }
int bind(uint64_t, uintptr_t& b) { b = 1; return 1; }
void unbind(uintptr_t) {} void unwarm(uintptr_t) {}
}
uintptr_t blank;                        // set while no colour of ours is on after one was
bool assign(const Material& m, uintptr_t from, uintptr_t to) {
    for (auto& [p, t] : on) if (t == from && m.entry == from) t = to;
    return true;
}
""" + lease + r"""
""" + prepare + r"""
void step_lease(Lease& s, uintptr_t p) {     // (the engine's own part: the loaded texture goes on in the next check)
    if (!s.entry || s.set) return;
    Eye e{}; scan(p, s.src.item, e);
    for (auto& [who, t] : on) if (who == p) t = s.entry;
    s.set = true;
}
bool dressed = true;                    // the preview has all its clothes
bool editor_ready() { return dressed; }
std::string editor_state() { return "load step 2"; }
std::string world_state() { return "activity 1"; }
""" + events + r"""
}
void tick() { surface::tick(); }
bool editing() { return g_cc.open && material_rgb::irisOpen; }
""" + press + r"""
}
using namespace iris_live;
int bad;
void want(bool ok, const char* what) { printf("  %s: %s\n", ok ? "ok" : "FAILED", what); if (!ok) ++bad; }
int worst;                              // the most blocks recoloured on the game's thread in one tick
void one() {                            // one picture of the game
    const int before = here;
    ms += 17; g_now = double(ms) * 0.001;
    iris_live::tick();
    worst = std::max(worst, here - before);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
}
void pictures(int n) { while (n--) one(); }
template<class F> int until(F f, int most = 400) { int n = 0; while (!f() && n < most) one(), ++n; return n; }
uintptr_t entry_of(int rgb) { return uintptr_t(0x9000 + rgb); }
bool shows(uintptr_t actor, int rgb) { const auto i = surface::on.find(actor); return i != surface::on.end() && i->second == entry_of(rgb); }
void choose(int rgb, int act) { g_drag_made = 0; material_rgb::irisColour.rgb = rgb; press(act); }  // (six live previews are allowed; not looked at here)

int main(int, char** v) {
    seh_on();
    g_dir = fs::path(v[1]) / "plugins"; game_dir = fs::path(v[1]) / "game";
    fs::create_directories(g_dir); fs::create_directories(game_dir / "data/ttdb/peds");
    { FILE* f = fopen((game_dir / "data/ttdb/peds/ttdb_peds_0.ttpf").string().c_str(), "wb"); fputs("x", f); fclose(f); }

    // F5 is open on Face; a colour is applied
    pictures(5);
    g_cc.open = true;
    pictures(40);
    choose(0x112233, A_APPLY);
    int n = until([] { return saved_rgb(2) == 0x112233; });
    printf("a colour applied: %d blocks recoloured on the game's thread in one tick, %d beside it, on the eyes after %d pictures\n", worst, elsewhere, n);
    want(worst == 0, "an eye colour is made without a block recoloured on the game's thread");
    want(shows(doll, 0x112233) && stores == 1, "it is on the preview and saved once");
    want(n < 100, "within two seconds of pictures");

    // the next colour: the one that is on stays until the new one can be loaded
    choose(0x445566, A_PREVIEW_RGB);
    int stock_seen = 0, waited = 0;
    n = until([&] { ++waited; if (const auto i = surface::on.find(doll); i != surface::on.end() && i->second == surface::STOCK) ++stock_seen; return shows(doll, 0x445566); });
    printf("the next colour: after %d pictures, %d of them with the game's own eyes\n", n, stock_seen);
    want(shows(doll, 0x445566), "the next colour comes on");
    want(stock_seen <= 1, "the eyes do not show the game's own colour while the new picture is made");
    want(saved_rgb(2) == 0x112233, "a preview is not saved");

    // a quick row of colours: the last one wins and no more pictures are made than needed
    const int before = made;
    for (int c : {0x010101, 0x020202, 0x030303, 0x040404}) { choose(c, A_PREVIEW_RGB); one(); }
    until([] { return shows(doll, 0x040404); });
    pictures(20);
    printf("four colours in four pictures: %d made\n", made - before);
    want(shows(doll, 0x040404), "the last colour of a quick row is on");
#ifdef NEW
    want(made - before <= 2, "colours that were passed over are not made");
#endif

    // the look changes while a picture is being made: nothing is put on what was not asked for
    choose(0x0a0b0c, A_PREVIEW_RGB); one();
    surface::item_on = 0xcc; ++g_wd_gen;
    pictures(60);
    want(surface::copy.src.item != surface::JASON_EYE, "a look that changed meanwhile keeps nothing of the old item");
    surface::item_on = surface::JASON_EYE; ++g_wd_gen; pictures(60);

    // a picture that cannot be made: said, tried again at the next press
    broken = 1; choose(0x0f0e0d, A_PREVIEW_RGB);
    until([] { return g_note.find("Could not load") != std::string::npos; });
    want(g_note.find("do not take the colour") != std::string::npos, "why a picture could not be made is said");
    broken = 0; press(A_PREVIEW_RGB);
    until([] { return shows(doll, 0x0f0e0d); });
    want(shows(doll, 0x0f0e0d), "and the next press makes it");

#ifdef NEW
    // an error ends the work on a picture: the page says so instead of waiting for good, and the next try works
    const char* const kinds[] = {"", "bad_alloc", "the disk is gone", "memory at", "an error without a name"};
    const int mounts = pool::g_mounts;  // (twelve live previews are allowed; not looked at here)
    for (int kind = 1; kind <= 4; ++kind) {
        const int colour = 0x600000 + kind, eyes = said("was stopped by an error");
        goes_wrong = kind; choose(colour, A_PREVIEW_RGB);
        n = until([] { return !goes_wrong && g_note.find("Loading") == std::string::npos && g_note.find("Previewing") == std::string::npos; });
        printf("an error (%s) while a picture is made: after %d pictures the page says \"%s\"\n", kinds[kind], n, g_note.c_str());
        want(g_note == "Could not load the iris texture. An error stopped it. Choose the colour again.", "an error is said, nothing goes on waiting");
        want(said("was stopped by an error") == eyes + 1 && said(kinds[kind]) >= 1, "and stands once in the log, with what it was");
        want(!shows(doll, colour) && saved_rgb(2) == 0x112233, "the eyes and the saved colour stay as they were");
        choose(colour, A_PREVIEW_RGB);
        until([&] { return shows(doll, colour); });
        want(shows(doll, colour), "the next try works");
        if (bad) break;                 // (it waits for good: the rest would only say the same)
    }
    pool::g_mounts = mounts;
#endif

    // the folder search failed: the same colour asks again at once after a press, and only then before five seconds are over
    iris_any::eye_there = false; refresh_pools(); g_pool_of.clear();
    choose(0x0c0c0c, A_PREVIEW_RGB);
    until([] { return g_note.find("Eye map missing") != std::string::npos; });
    want(g_note.find("Eye map missing") != std::string::npos, "a map that is in no pool is said");
    iris_any::eye_there = true; press(A_PREVIEW_RGB);
    until([] { return shows(doll, 0x0c0c0c); });
    want(shows(doll, 0x0c0c0c), "a press after a failed search looks again at once");

    // the drawing of the eye is not complete yet: waited for, the picture is made once
    const int once = made;
    surface::eye_ready = false; surface::on.erase(doll);  // (its drawing is being replaced)
    choose(0x212121, A_PREVIEW_RGB);
    pictures(20); surface::eye_ready = true;
    until([] { return shows(doll, 0x212121); });
    want(shows(doll, 0x212121) && made - once == 1, "a drawing that is not complete is waited for with one picture made");

    // F5 closes: the player gets the saved colour; no picture of the game pays for it
    worst = 0; me = 0x1000; pool::in.clear();
    g_cc.open = false;
    n = until([] { return shows(me, 0x112233); });
    printf("after F5 closed: the player has the saved colour after %d pictures, %d blocks on the game's thread\n", n, worst);
    want(shows(me, 0x112233), "the player gets the saved colour after F5 closes");
    want(worst == 0, "also without a block on the game's thread");

    // a saved colour and F5 opens again: the preview gets it although nobody pressed anything
    doll = 0x3000; g_doll.h = {8, 8}; pool::in.clear(); surface::on.erase(doll);
    g_cc.open = true;
    until([] { return shows(doll, 0x112233); });
    want(shows(doll, 0x112233), "a new preview gets the saved colour by itself");

    // a game is loaded while a picture is being made: nothing is left waiting
    choose(0x313131, A_PREVIEW_RGB); one();
    g_load_now = true; pictures(3); g_cc.open = false; g_load_now = false; ++g_load_over_gen; surface::on.clear();
    pictures(200);
    want(!pool::in.count(surface::key_for({2, surface::JASON_EYE, 0, 0}, 0x313131)), "a loaded game gets no colour that was asked for before it");
    want(shows(me, 0x112233), "and the saved one comes back");

#ifdef NEW
    // eye_worker=0: as 0.42.2, all in the tick of the press
    g_cfg.eye_worker = false; g_cc.open = true; pictures(60);
    here = elsewhere = worst = 0; choose(0x414141, A_PREVIEW_RGB);
    one();
    want(here == 2390 && elsewhere == 0, "eye_worker=0 makes it in the tick, as 0.42.2");
    g_cfg.eye_worker = true;
    // no thread to be had (or the plugin is closing): the same
    g_prep.stop(); here = elsewhere = 0; choose(0x515151, A_PREVIEW_RGB); pictures(30);
    want(shows(doll, 0x515151) && here == 2390, "without a thread it is made in the tick");
#endif
    g_prep.stop();
    printf("%d failed\n", bad);
    return bad != 0;
}
"""
with tempfile.TemporaryDirectory(prefix="modmee-eye-beside-") as tmp:
    t = Path(tmp)
    (t / "t.cpp").write_text(fixture.replace('#include "core/file_lane.hpp"', '#include "core/file_lane.hpp"' if new else "namespace modmee { struct FileLane { void stop() {} }; }\n#include <mutex>"))
    subprocess.run(["clang++", "-std=c++20", "-O1", "-Wall", "-Wextra", "-Wno-unused-function", "-Wno-unused-parameter", "-Wno-unused-variable",
                    "-Wno-unused-but-set-variable", "-Wno-missing-field-initializers", "-Wno-ignored-attributes", "-Wno-return-type", "-Wno-dangling-else", "-I", str(src),
                    "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", *(["-DNEW"] if new else []),
                    str(t / "t.cpp"), "-o", str(t / "eye"), "-lpthread"], check=True)
    work = t / "pc"
    work.mkdir()
    subprocess.run([str(t / "eye"), str(work)], check=True, timeout=100)
print("eye beside: PASS")
