"""Eye colours find the game's folder with every launcher (#124).

LMB 0.7 and later keeps the folder as [meta] game_dir in lmb.toml beside its launcher, one folder above bin\\, clears all
LARP_* variables and names the game's program on the runner's command line, so 0.41.2 said "Game texture folder not found".
This compiles the real search (iris_live.inc game_roots()/find_pools()) with the studio's list of places
(garment_studio/gs_gamefiles.hpp) and runs it on small folder trees laid out like the launchers' own. The places of 0.41.2
come first and give the same answer; iris_find_folder=0 looks only there.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
live = (root / "source/src/iris_live.inc").read_text()
start = live.index("std::filesystem::path path_utf8(")
code = live[start:live.index("std::string utf8(", start)]
has_toml = "std::string toml_text(" in code

fixture = r"""
#include <algorithm>
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <vector>
#include "garment_studio/gs_gamefiles.hpp"
namespace fs = std::filesystem;
using DWORD = uint32_t;
constexpr unsigned CP_UTF8 = 65001;
int MultiByteToWideChar(unsigned, unsigned, const char* s, int n, wchar_t* out, int) {  // (tests use ASCII paths)
    if (out) for (int i = 0; i < n; ++i) out[i] = static_cast<unsigned char>(s[i]);
    return n;
}
std::map<std::wstring, std::wstring> env;
wchar_t* _wgetenv(const wchar_t* k) { auto it = env.find(k); return it == env.end() ? nullptr : it->second.data(); }
fs::path program;
DWORD GetModuleFileNameW(void*, wchar_t* w, DWORD n) {
    const std::wstring s = program.wstring();
    assert(s.size() < n);
    wcscpy(w, s.c_str());
    return DWORD(s.size());
}
uint64_t GetTickCount64() { return 0; }
std::vector<std::string> lines;
void logf(const char* f, ...) {
    char b[2048]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    lines.push_back(b);
}
struct Cfg { bool iris_own_lookup = true, iris_find_folder = true; } g_cfg;
fs::path g_dir;
mgs::gamefiles::Inputs studio;  // what windows_inputs() reads on Windows
int asked_studio;
namespace mgs::gamefiles { Inputs windows_inputs(const fs::path& ini) { assert(ini == g_dir / "modmee.ini"); ++asked_studio; return studio; } }
#define MODMEE_LOCAL_GARMENTS
""" + code + r"""
fs::path top;
void write(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}
fs::path game(const char* name) {  // a game folder with one ped pool in a pack
    const fs::path d = top / name;
    write(d / "game_scarlett_master.exe", "x");
    write(d / "packs.rpf", "x");
    write(d / "pack" / "base" / "data" / "ttdb" / "peds" / "ttdb_peds_0.ttpf", "x");
    return d;
}
void fresh(const fs::path& exe) {
    program = exe; env.clear(); studio = {}; lines.clear(); g_cfg.iris_find_folder = true; asked_studio = 0;
    studio.exe_dir = exe.parent_path();
    g_dir = exe.parent_path().parent_path() / "plugins";
    write(exe, "x");
}
int bad, checks;
void want(bool ok, const std::string& what) { ++checks; if (!ok) { ++bad; printf("FAIL: %s\n", what.c_str()); if (!lines.empty()) printf("      %s\n", lines.back().c_str()); } }
bool finds(const fs::path& where) {
    refresh_pools();
    find_pools();
    return g_pools.size() == 1 && g_pools[0] == where / "pack" / "base" / "data" / "ttdb" / "peds" / "ttdb_peds_0.ttpf";
}
bool nothing() { refresh_pools(); find_pools(); return g_pools.empty() && !pool_folder; }
bool said(const char* t) { return !lines.empty() && lines.back().find(t) != std::string::npos; }

int main(int, char** v) {
    top = v[1];
    const fs::path a = game("Games/GTA6/Content"), b = game("Other/GTA6");
    const fs::path lmb = top / "LMB-0.8.1", exe = lmb / "bin" / "larp.exe";

    // LMB's layout: <root>/lmb.toml, <root>/bin/larp.exe; the launcher's own writer uses '...' (or "..." with a quote in it)
    fresh(exe);
    write(lmb / "lmb.toml", "[meta]\nschema_version = 9\nprofile = 'auto'\nconsole = 'ps5'\ngame_dir = '" + a.string() + "'\nsetup_done = true\n\n[display]\nmonitor = ''\n");
    want(finds(a), "LMB's lmb.toml beside the launcher names the folder");
    want(said("1 ped texture pools, folder=1") && said("from: lmb.toml"), "the log says where the folder came from");
    g_cfg.iris_find_folder = false;
    want(nothing() && !said("lmb.toml"), "iris_find_folder=0 looks only in the places of 0.41.2");
    fresh(exe);
    write(lmb / "lmb.toml", "[meta]\r\ngame_dir = \"" + (a / "game_scarlett_master.exe").string() + "\"  # chosen\r\n");
    want(finds(a), "it may name the game's program instead of its folder");
    write(lmb / "lmb.toml", "[meta]\ngame_dir = ''\n");
    want(nothing() && said("asked: "), "an empty setting finds nothing, and the log lists the places asked");
    write(lmb / "lmb.toml", "[meta]\ngame_dir = 'relative/folder'\n");
    want(nothing(), "a relative folder is not used");
    write(lmb / "lmb.toml", "[meta]\ngame_dir = '" + (top / "gone").string() + "'\n");
    want(nothing(), "a folder that is not there is not used");

    // the runner's command line, as LMB's launcher and Vodka start it (lmb.toml unreadable or elsewhere)
    fs::remove(lmb / "lmb.toml");
    fresh(exe);
    studio.command_line = "\"" + exe.string() + "\" run \"" + (a / "game_scarlett_master.exe").string() + "\" --execute --console ps5 --config \"" + (lmb / "lmb.toml").string() + "\" --";
    studio.cwd = lmb;
    want(finds(a), "the game's program on the runner's command line names the folder");
    g_cfg.iris_find_folder = false;
    want(nothing() && asked_studio == 1, "and is not read with iris_find_folder=0");

    // the folder the player chose in the studio
    fresh(exe);
    studio.ini_game_dir = a;
    want(finds(a) && said("modmee.ini game_dir"), "the folder chosen in Custom clothing (modmee.ini game_dir=) counts too");

    // a loaded module's folder is not asked: a mod can have ped textures there
    fresh(exe);
    studio.modules = {b};
    want(nothing(), "a loaded module's folder is not taken for the game's");

    // the places of 0.41.2 come first and answer as before
    fresh(exe);
    write(lmb / "game-dir.txt", "\xef\xbb\xbf" + a.string() + "\r\n");
    write(lmb / "lmb.toml", "[meta]\ngame_dir = '" + b.string() + "'\n");
    studio.ini_game_dir = b;
    want(finds(a) && said("from: game-dir.txt"), "game-dir.txt comes before the new places");
    env[L"LARP_GAME_DIR"] = b.wstring();
    want(finds(b) && said("from: LARP_GAME_DIR"), "LARP_GAME_DIR stays the first place");
    env.clear();
    write(lmb / "launcher-config.json", "{\"paths\":{\"gameDir\":\"" + b.string() + "\"}}");
    fs::remove(lmb / "game-dir.txt");
    fs::remove(lmb / "lmb.toml");
    studio = {};
    want(finds(b) && said("from: launcher-config.json"), "launcher-config.json as before");
    fs::remove(lmb / "launcher-config.json");
#ifdef HAS_TOML
    auto toml = [](const char* text) { return toml_text(text, "meta", "game_dir"); };
    want(toml(R"([meta]
game_dir = 'D:\Games\GTA6\Content')") == R"(D:\Games\GTA6\Content)", "a literal string");
    want(toml(R"([meta]
game_dir = "D:\\Games\\new \"big\" one")") == R"(D:\Games\new "big" one)", "a basic string with its escapes");
    want(toml(R"([meta]
game_dir = "D:\Games\new\Users")") == R"(D:\Games\new\Users)", "a basic string written by hand with single backslashes");
    want(toml("\xef\xbb\xbf[ meta ] # one\n  game_dir='D:/a'") == "D:/a", "a byte order mark, spaces and a comment");
    want(toml("[display]\ngame_dir = 'x'\n[meta]\n# game_dir = 'y'\ngame_dir_old = 'z'\n").empty(), "only the key itself, in its own section");
    want(toml("[meta]\ngame_dir = 'open").empty() && toml("[meta]\ngame_dir = 7\n").empty() && toml("[meta]\ngame_dir =").empty() && toml("").empty(),
         "a broken value is no folder");
#endif
    printf("%d checks, %d failed\n", checks, bad);
    return bad != 0;
}
"""
with tempfile.TemporaryDirectory(prefix="modmee-iris-folder-") as tmp:
    cpp = Path(tmp) / "t.cpp"
    exe = Path(tmp) / "t"
    cpp.write_text(fixture)
    subprocess.run(["clang++", "-std=c++20", "-O1", "-Wall", "-Wextra", "-Wno-unused-function", "-Wno-unused-parameter", "-Wno-unused-variable",
                    "-I", str(root / "source/src"), "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                    *(["-DHAS_TOML"] if has_toml else []), str(cpp), "-o", str(exe)], check=True)
    work = Path(tmp).resolve() / "pc"
    work.mkdir()
    subprocess.run([str(exe), str(work)], check=True, timeout=60)
print("iris folder: PASS")
