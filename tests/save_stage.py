"""A save that fails leaves nothing behind, and saving works again once the cause is gone.

A saved character is written to a stage next to it (character_..._N.txt.K.pending, made exclusively, K 0 to 15), read
back and renamed over its place. 0.42.0 left the stage behind whenever the write, the read-back or the rename failed (a
full disk, a scanner holding the new file, the saved file held by another program). After 16 of them that place could
never be saved again: "Save as new character" (always the first free place) said "Save failed" for good, also once the
disk had room again, and the leftover files are not shown anywhere. A place 0.42.0 had filled up stayed blocked after
the update (a save the game stops in still leaves its stage): once all 16 names are taken, the stages nobody wrote for
two minutes go, and a stage that is being written stays.

The production cc_save_to runs here over small stand-ins; a full disk is the process file-size limit."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

root = Path(__file__).resolve().parents[1]
src = root / "source" / "src"
creator = (src / "creator.inc").read_text()
start = creator.index("enum class CcPlaced")
save = creator[start:creator.index("uint32_t g_character_revision[2]{};", start)]

code = r"""
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <sys/resource.h>
#include <thread>
#include "core/body_finish.hpp"
#include "core/document.hpp"
namespace finish = modmee::finish;
namespace fs = std::filesystem;
constexpr int MOVEFILE_REPLACE_EXISTING = 1, MOVEFILE_WRITE_THROUGH = 8, WD_N = 39;
bool held = false;  // the saved file is held by another program: the rename is refused
FILE* _wfopen(const char* p, const wchar_t* m) {
    const std::wstring w(m);
    return std::fopen(p, w == L"wbx" ? "wbx" : w == L"wb" ? "wb" : "rb");
}
int MoveFileExW(const char* a, const char* b, int flags) {
    if (held || (!(flags & MOVEFILE_REPLACE_EXISTING) && fs::exists(b))) return 0;
    return std::rename(a, b) == 0;
}
bool lc_unconfirmed() { return false; }
void fc_cancel(const char*) {}
std::string cc_look_name() { return "cs_mandy"; }
std::string cc_head_name() { return ""; }
namespace body_preset { void write(FILE*) {} }
uint64_t g_full_model = 0;
void cpy_write(FILE*) {}
std::string g_walk_pick = "walkstyle 0";
float g_cc_size = 1.0f;
int g_cc_warmth = 0, g_cc_skin = 12, g_cc_zone[3] = {}, g_cc_wet = 0, g_cc_marks = 0;
finish::Settings g_finish;
void hc_write(FILE*) {}
uint32_t g_cc_head = 0;
std::map<uint32_t, float> g_cc_over = {{0x00001234u, 0.5f}};
constexpr int FS_N = 1, JG_N = 1, CF_N = 1;
float g_fs_v[FS_N] = {0.25f}, g_jg_v[JG_N] = {0.f}, g_cf_v[CF_N] = {0.f};
struct { const char* key; } FS_CTLS[FS_N] = {{"jaw_width"}}, CF_CTLS[CF_N] = {{"tops"}};
struct { const char* key; float def; } JG_CTLS[JG_N] = {{"chest", 0.f}};
void cm_write(FILE*) {}
int su_wear_for_file() { return 0; }
void wd_write_both(FILE* f, int) { std::fprintf(f, "wear 4 0000abcd:00000000\n"); }
std::map<fs::path, modmee::Document> cc_pending_files;
""" + save + r"""
fs::path dir;
void full(bool on) {
    rlimit r{};
    getrlimit(RLIMIT_FSIZE, &r);
    r.rlim_cur = on ? 64 : r.rlim_max;
    setrlimit(RLIMIT_FSIZE, &r);
}
fs::path place(int n) { return dir / ("character_d058819f_" + std::to_string(n) + ".txt"); }
int stages() {
    int n = 0;
    for (auto& e : fs::directory_iterator(dir)) n += e.path().extension() == ".pending";
    return n;
}
std::string text(const fs::path& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
bool whole(const fs::path& p) { modmee::Document d; return d.read(std::fopen(p.c_str(), "rb"), WD_N); }
void fresh() {
    for (auto& e : std::vector<fs::directory_entry>(fs::directory_iterator(dir), {})) fs::remove_all(e.path());
    held = false;
    full(false);
    cc_pending_files.clear();
    g_cc_skin = 12;
}
int failed = 0;
void check(bool ok, const char* what) { std::printf("  %s: %s\n", ok ? "ok" : "FAILED", what); failed += !ok; }
int main(int, char** v) {
    std::signal(SIGXFSZ, SIG_IGN);
    dir = v[1];
    fresh();
    full(true);
    const bool once = cc_save_to(place(1), true, false);
    full(false);
    check(!once && !fs::exists(place(1)) && !stages(), "a save on a full disk fails and leaves no file behind");

    fresh();
    full(true);
    int refused = 0;
    for (int i = 0; i < 20; ++i) refused += !cc_save_to(place(1), true, false);
    full(false);
    check(refused == 20 && !stages(), "20 tries on a full disk: nothing left behind");
    check(cc_save_to(place(1), true, false) && whole(place(1)) && !stages(), "room again: the place saves at once");

    fresh();
    cc_save_to(place(2), true, false);
    const std::string before = text(place(2));
    g_cc_skin = 40;
    held = true;
    int intact = 0;
    for (int i = 0; i < 20; ++i) intact += !cc_save_to(place(2), true, true) && text(place(2)) == before;
    held = false;
    check(intact == 20 && !stages(), "Replace while the saved file is held: refused, the saved character untouched, nothing left");
    check(cc_save_to(place(2), true, true) && text(place(2)).find("skin 40") != std::string::npos && !stages(), "free again: Replace works");

    fresh();
    const auto other = fs::path(place(3)) += ".0.pending";
    std::ofstream(other) << "another instance";
    full(true);
    const bool beside = cc_save_to(place(3), true, false);
    full(false);
    check(!beside && text(other) == "another instance" && stages() == 1, "only its own stage goes, never another instance's");
    check(cc_save_to(place(3), true, false) && whole(place(3)) && text(other) == "another instance", "and the next save works beside it");

    fresh();
    const auto busy = fs::path(place(4)) += ".0.pending";
    for (int k = 0; k < 16; ++k) {
        const auto left = fs::path(place(4)) += "." + std::to_string(k) + ".pending";
        std::ofstream(left) << "# Modmee profile 2\n";
        if (k) fs::last_write_time(left, fs::file_time_type::clock::now() - std::chrono::hours(1));
    }
    check(cc_save_to(place(4), true, false) && whole(place(4)) && stages() == 1 && text(busy) == "# Modmee profile 2\n",
          "a place 0.42.0 filled with 16 stages saves again, and the stage a save is writing now stays");
    fresh();
    for (int k = 0; k < 16; ++k) std::ofstream(fs::path(place(5)) += "." + std::to_string(k) + ".pending") << "now";
    check(!cc_save_to(place(5), true, false) && stages() == 16, "16 stages written just now: refused, none removed");

    fresh();
    const auto profile = dir / "lucia.txt";
    cc_save_to(profile, false);
    const std::string kept = text(profile);
    g_cc_skin = 41;
    held = true;
    const bool profileSaved = cc_save_to(profile, false);
    held = false;
    check(!profileSaved && text(profile) == kept && cc_pending_files.count(profile) && !stages(),
          "the profile held: its file kept, the edit waits for the retry, no stage left");
    check(cc_save_to(profile, false) && text(profile).find("skin 41") != std::string::npos && !cc_pending_files.count(profile), "the retry saves it");
    std::printf("%d failed\n", failed);
    return failed != 0;
}
"""
with TemporaryDirectory() as tmp:
    t = Path(tmp)
    (t / "saved").mkdir()
    (t / "save.cpp").write_text(code)
    subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wno-format-security",
                    "-I", str(src), str(t / "save.cpp"), "-o", str(t / "save")], check=True)
    subprocess.run([str(t / "save"), str(t / "saved")], check=True, timeout=60)
print("PASS a failed save leaves no stage behind, and the place saves again once the cause is gone")
