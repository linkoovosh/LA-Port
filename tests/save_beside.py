"""Your character's file and the list of seen pieces are written beside the game, not inside a picture.

A save a second after an edit wrote a stage, read it back and renamed it with the disk's own confirmation, all on the
game's script thread: 6 to 7 ms of a picture, up to 30 ms in the runs of 23 December ("input and profile"); the piece list
is the only file "people of the world" writes. The production save, load, retry and character switch run here over a disk
that takes its time. Counted: how long the script thread waits for that disk in one tick, and that no edit is lost."""
from pathlib import Path
from tempfile import TemporaryDirectory
import re
import subprocess

root = Path(__file__).resolve().parents[1]
src = root / "source" / "src"
creator, plugin = (src / "creator.inc").read_text(), (src / "plugin.cpp").read_text()
new = '#include "save_beside.inc"' in creator


def cut(a, b, text=creator, end=False):
    i = text.index(a)
    j = text.index(b, i)
    return text[i:j + (len(b) if end else 0)]


loop = cut('    tk_lap("body and fit");\n', "    static CcKey kup")
pieces = cut("bool g_pg_dirty = false;", "void pg_load()") + cut("struct PgWrite {" if new else "void pg_save()", "g_pg_dirty = false;\n}\n", end=True)
code = r"""
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "core/body_finish.hpp"
#include "core/document.hpp"
""" + ('#include "core/file_lane.hpp"\n' if new else "") + r"""
namespace finish = modmee::finish;
namespace fs = std::filesystem;
using DWORD = unsigned long;
constexpr DWORD ERROR_FILE_NOT_FOUND = 2, ERROR_ACCESS_DENIED = 5, ERROR_FILE_EXISTS = 80, ERROR_ALREADY_EXISTS = 183;
constexpr int MOVEFILE_REPLACE_EXISTING = 1, MOVEFILE_WRITE_THROUGH = 8, WD_N = 39;
constexpr uint32_t PERSCHAR_LUCIA = 0xd058819f, PERSCHAR_JASON = 0x072b3ff4;
// the disk: every file it opens takes 1.5 ms, a rename 3 ms, one it has to confirm 20 ms (the run's 6 to 30 ms)
std::thread::id script = std::this_thread::get_id();
std::atomic<int> waited_us{0};     // what the script thread waited for it
std::atomic<bool> stopped{false};  // the disk does not answer (only asked of another thread)
std::atomic<bool> refused{false}, full{false};
std::atomic<int> writes{0};
void disk(int us) {
    if (std::this_thread::get_id() == script) { waited_us += us; return; }
    while (stopped) std::this_thread::sleep_for(std::chrono::milliseconds(1));
}
thread_local DWORD last = 0;
DWORD GetLastError() { return last; }
FILE* _wfopen(const char* p, const wchar_t* m) {
    if (!std::strcmp(p, "NUL")) return std::fopen("/dev/null", "wb");
    disk(1500);
    if (*m != 'r' && full) { last = 112; return nullptr; }
    writes += *m != 'r';
    FILE* f = std::fopen(p, *m == 'r' ? "rb" : "wb");
    if (!f) last = ERROR_FILE_NOT_FOUND;
    return f;
}
bool MoveFileExW(const char* a, const char* b, int flags) {
    disk(flags & MOVEFILE_WRITE_THROUGH ? 20000 : 3000);
    if (refused) { last = ERROR_ACCESS_DENIED; return false; }
    return !std::rename(a, b);
}
FILE* open_held(const fs::path& p) { return _wfopen(p.c_str(), L"rb"); }
template <class... T> void logf(const char*, T...) {}
void tk_lap(const char*) {}
struct { bool save_worker = true; } g_cfg;
""" + ("modmee::FileLane g_disk;\n" if new else "") + r"""
fs::path g_dir;
double g_now = 100;
uint32_t g_cc_who = PERSCHAR_LUCIA, g_who_played = PERSCHAR_LUCIA;
fs::path cc_char_file_of(uint32_t w) { return g_dir / (w == PERSCHAR_JASON ? "jason.txt" : "lucia.txt"); }
fs::path cc_char_file() { return cc_char_file_of(g_cc_who); }
fs::path cc_slot_file(int n) { return g_dir / "modmee_saved" / (std::to_string(n) + ".txt"); }
bool lc_unconfirmed() { return false; }
bool fc_pending() { return false; }
void fc_cancel(const char*) {}
bool cc_ui3_on() { return true; }
std::string cc_look_name() { return "cs_mandy"; }
std::string cc_head_name() { return ""; }
namespace body_preset { void write(FILE*) {} }
uint64_t g_full_model = 0;
void cpy_write(FILE*) {}
std::string g_walk_pick = "walkstyle 0", g_cc_note;
float g_cc_size = 1.0f;
int g_cc_warmth = 0, g_cc_skin = 12, g_cc_zone[3] = {}, g_cc_wet = 0, g_cc_marks = 0;
finish::Settings g_finish;
void hc_write(FILE*) {}
uint32_t g_cc_head = 0;
std::map<uint32_t, float> g_cc_over;
constexpr int FS_N = 1, JG_N = 1, CF_N = 1;
float g_fs_v[FS_N] = {0.25f}, g_jg_v[JG_N] = {0.f}, g_cf_v[CF_N] = {0.f};
struct { const char* key; } FS_CTLS[FS_N] = {{"jaw_width"}}, CF_CTLS[CF_N] = {{"tops"}};
struct { const char* key; float def; } JG_CTLS[JG_N] = {{"chest", 0.f}};
void cm_write(FILE*) {}
int su_wear_for_file() { return 0; }
void wd_write_both(FILE* f, int) { std::fprintf(f, "wear 4 0000abcd:00000000\n"); }
void wd_sex_sync() {}
std::map<fs::path, modmee::Document> cc_pending_files;
bool cc_file_blocked = false, g_cc_dirty = false, g_cc_retry_all = false;
double cc_file_again = 0, g_cc_save_at = 0, g_shape_hold = 0, g_cc_slots_at = 0;
struct { bool loaded = true, cmp = false; } g_cc;
struct { void clear() {} } g_cc_undo, g_cc_redo;
std::vector<std::pair<uint32_t, float>> dofs;
const std::vector<std::pair<uint32_t, float>>* g_shape_base = &dofs;
uint32_t g_shape_starts = 0;
void lc_cancel() {}
void su_prev_back(const char*) {}
void cc_ctl_load() {}
void cc_cmp(bool) {}
void cc_apply_profile(const modmee::Document& d, std::string*) {
    g_cc_skin = 0;
    for (auto& l : d.lines) std::sscanf(l.c_str(), "skin %d", &g_cc_skin);
}
std::unordered_map<uint32_t, uint8_t> g_pg_place{{0x11, 1}, {0x12, 2}}, g_pg_cls{{0x21, 2}};
""" + cut("enum class CcPlaced" if new else "bool cc_save_to(const std::filesystem::path& file", "namespace saved_part") + \
    cut("bool cc_load_from(", '#include "profile_mirror.inc"') + cut("void cc_who_sync()\n{", "// ----") + pieces + \
    ("" if new else "void cc_save_take() {}\nvoid cc_save_settle() {}\n") + r"""
int worst = 0;
void tick(double dt = 0.02) {
    g_now += dt;
    waited_us = 0;
""" + loop + r"""
    worst = std::max(worst, waited_us.load());
}
template <class F> int cost(F f) { waited_us = 0; f(); return waited_us; }
void edit(int skin) { g_cc_skin = skin; g_cc_dirty = true; g_cc_save_at = g_now + 1; }
std::string text(const fs::path& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
bool has(const fs::path& p, const char* what) { return text(p).find(what) != std::string::npos; }
void settled(double seconds = 0) {  // ticks go on until nothing is on its way
    for (double t = 0; t <= seconds; t += 0.02) tick();
    for (int i = 0; i < 400; ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); tick(0); }
}
int failed = 0;
void check(bool ok, const char* what) { std::printf("  %s: %s\n", ok ? "ok" : "FAILED", what); failed += !ok; }
int main(int, char** v) {
    g_dir = v[1];
    const auto lucia = g_dir / "lucia.txt", jason = g_dir / "jason.txt";
    // the same lines, written the old way: what the new way has to leave on the disk, byte for byte
    g_cfg.save_worker = false;
    edit(33);
    settled(1.2);
    const std::string plain = text(lucia);
    assert(plain.find("skin 33") != std::string::npos);
    fs::remove(lucia);
    g_cfg.save_worker = true;

    worst = 0;
    const uint32_t before = g_character_revision[0];
    edit(33);
    settled(1.2);
    std::printf("  a save after an edit: the script thread waits %.1f ms for the disk in its longest tick\n", worst / 1000.);
    check(worst < 1000, "a save costs no picture (0.42.2: stage, read back, rename = 23 ms on this disk)");
    check(text(lucia) == plain && g_character_revision[0] == before + 1 && !g_cc_dirty, "the same file as before, and the revision went up once");
    check(!fs::exists(fs::path(lucia) += ".pending"), "no stage left");

    g_pg_dirty = true;
    const int list = cost([] { pg_save(); });
    settled();
    std::printf("  the list of seen pieces: %.1f ms\n", list / 1000.);
    check(list < 1000, "the list of seen pieces costs no picture either (0.42.2: 4.5 ms on this disk)");
    check(has(g_dir / "modmee_pieces.txt", "place 00000011 1\n") && has(g_dir / "modmee_pieces.txt", "piece 00000021 2\n") && !g_pg_dirty, "and it is whole");
""" + (r"""
    refused = true;
    g_pg_dirty = true;
    pg_save();
    settled();
    pg_save();  // (asked again 20 s later)
    settled();
    refused = false;
    pg_save();
    settled();
    pg_save();
    check(!g_pg_dirty && !g_pg_write, "a refused list is written again");

    // the disk does not answer for a while: the game goes on, and what was changed meanwhile follows
    stopped = true;
    worst = 0;
    edit(34);
    for (int i = 0; i < 60; ++i) tick();
    check(!!g_cc_saving && !g_cc_dirty, "the save is on its way");
    edit(35);
    for (int i = 0; i < 100; ++i) tick();
    check(g_cc_dirty && worst < 1000, "an edit during that save waits, the script thread does not");
    stopped = false;
    settled(0.1);
    check(has(lucia, "skin 35") && !g_cc_dirty && !g_cc_saving, "both are saved, the newer one last");

    // another character while hers is still written; back again before it is done
    std::ofstream(jason) << modmee::Document::header << "\nsize 1.0000\nskin 7\n" << modmee::Document::trailer << "\n";
    stopped = true;
    edit(36);
    for (int i = 0; i < 60; ++i) tick();
    g_who_played = PERSCHAR_JASON;
    cc_who_sync();
    check(g_cc_skin == 7 && g_cc_who == PERSCHAR_JASON && !!g_cc_saving, "the switch to Jason does not wait for her file");
    std::thread later([] { std::this_thread::sleep_for(std::chrono::milliseconds(60)); stopped = false; });
    g_who_played = PERSCHAR_LUCIA;
    cc_who_sync();
    later.join();
    check(g_cc_skin == 36 && !g_cc_saving && has(lucia, "skin 36") && has(jason, "skin 7"), "back to her: her file is waited for, never read half way");

    // refused by the disk: kept in memory for her, tried again, never on Jason
    refused = true;
    edit(37);
    settled(1.1);
    check(g_cc_dirty && cc_pending_files.count(lucia) && has(lucia, "skin 36") && !g_cc_note.empty(), "a refused save is said and stays to be done");
    g_who_played = PERSCHAR_JASON;
    cc_who_sync();
    settled();
    g_who_played = PERSCHAR_LUCIA;
    cc_who_sync();
    check(g_cc_skin == 37 && g_cc_dirty, "away and back: her edit is still there");
    refused = false;
    settled(6);
    check(has(lucia, "skin 37") && !g_cc_dirty && cc_pending_files.empty() && has(jason, "skin 7"), "and it is saved once the disk takes it");
    full = true;
    edit(38);
    settled(1.1);
    const bool kept = g_cc_dirty && has(lucia, "skin 37");
    full = false;
    settled(6);
    check(kept && has(lucia, "skin 38"), "the same with a full disk");

    // the last save of a session is waited for
    edit(39);
    cc_save();
    cc_save_settle();
    check(has(lucia, "skin 39") && !g_cc_saving, "at the end of the game the last save is complete");

    // more lines than the memory holds: the old way
    for (uint32_t i = 1; i < 30000; ++i) g_cc_over[i] = 0.5f;
    edit(40);
    settled(1.1);
    check(has(lucia, "skin 40") && text(lucia).ends_with(std::string(modmee::Document::trailer) + "\n") && !g_cc_dirty, "a very long character is saved too");
    g_disk.stop();
""" if new else "") + r"""
    std::printf("%d failed\n", failed);
    return failed != 0;
}
"""
with TemporaryDirectory() as tmp:
    t = Path(tmp)
    (t / "saved").mkdir()
    (t / "beside.cpp").write_text(code)
    subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wno-format-security", "-pthread",
                    "-I", str(src), str(t / "beside.cpp"), "-o", str(t / "beside")], check=True)
    subprocess.run([str(t / "beside"), str(t / "saved")], check=True, timeout=100)
assert re.search(r'if \(g_cc_dirty\)\s*cc_save\(\);\s*cc_save_settle\(\);', cut("void cc_shutdown()", "cc_ui_stop();")), "the last save is not waited for at the end"
assert "g_disk.stop();" in cut("void core_shutdown()", 'logf("core unloaded");', plugin), "the file lane outlives the DLL"
print("PASS the character's file and the piece list are written beside the game, and no edit is lost")
