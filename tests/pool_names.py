"""By which name the game finds a picture file of Modmee's (#135, "Engine refused pool file"), offline.

The game opens our files itself and behind its imports stands the runner. There G: and T: are drives of the console,
whatever the PC has under that letter, so Modmee's folder on such a drive is not there for the game; its loader says no and
keeps that answer under the file's name until the game is closed. The game also reads the name as UTF-8. This compiles the
real mounts (iris_live.inc, garment_picture.inc, characters/pool.inc with the line of characters/module.inc that names its
file) and runs them on a small game with a small runner: written after what both do with a name, no code of theirs in here.

- an ordinary drive: one try, the very name 0.42.1 gave;
- T: and G:: refused under the plain name, taken under the second one (\\\\.\\T:\\...), for eye colours, garment pictures and
  imported characters;
- folder names with letters outside English, on an ordinary drive and on T:, on a PC with an ordinary code page and on one
  whose code page is UTF-8;
- a runner that hides the second name too, or a name longer than the game takes: a copy in Windows' temp folder, made once and
  used again by later starts, never written while the game reads it;
- a file that is missing, damaged, or refused under every name: the tries are counted, F5 and the log name the reason;
- model files: the streamer gives no answer, so the game's own question decides;
- hidden_drives=0 as 0.42.1, =2 the second name first; an imported character reads the switch itself.
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "source/src"
plugin = (src / "plugin.cpp").read_text()
live = (src / "iris_live.inc").read_text()
picture = (src / "garment_picture.inc").read_text()
imported = (src / "characters/pool.inc").read_text()
module = (src / "characters/module.inc").read_text()
new = "std::string device_name(" in live


def part(text, start, end, inclusive=False):
    a = text.index(start)
    b = text.index(end, a)
    return text[a:b + (len(end) if inclusive else 0)]


def body(text, start):
    return part(text, start, "\n}\n", True)


# the bytes the checks ask for, by place; the small game gets them there
rvas = {m[1]: int(m[2], 16) for m in re.finditer(r"\b(RVA_\w+) = (0x[0-9a-fA-F]+)", part(live, "namespace cat {", "struct Cat {") +
                                                part(live, "namespace pool {", "int g_mounts"))}
places = {}
for m in re.finditer(r"sig\(((?:cat::)?RVA_\w+|0x[0-9a-f]+), \{([^}]*)\}\)", part(live, "namespace pool {", "// 1 mounted and the key resolves") +
                     body(picture, "bool abi(std::string& why)")):
    places[rvas[m[1].split("::")[-1]] if "RVA" in m[1] else int(m[1], 16)] = [int(b, 16) for b in m[2].replace("\n", " ").split(",")]
m = re.search(r"const Site S_LOCK_ENTER\{(0x[0-9a-fA-F]+), \{([^}]*)\}\};", plugin)
places[int(m[1], 16)] = [int(b, 16) for b in m[2].split(",")]
table = "const std::map<uintptr_t, std::vector<uint8_t>> PLACES = {\n" + "".join(
    "    {0x%x, {%s}},\n" % (at, ", ".join("0x%02x" % b for b in bytes_)) for at, bytes_ in sorted(places.items())) + "};\n"

for name, on in (("lock", "true"), ("unlock", "false")):  # (one place for the game's lock, below)
    line = next(l for l in imported.splitlines() if l.startswith("void " + name + "() {"))
    imported = imported.replace(line, "void " + name + "() { game_lock(" + on + "); }")
# the character's own start: the line that names its file (string() gives Windows' code page there)
named = next(l for l in module.splitlines() if "m32::pool::pathStorage32=" in l).split("//")[0]
named = named.replace('(dir/L"pack"/L"variants.ttpf").string()', 'windows_string(dir/L"pack"/L"variants.ttpf")')
pools = part(live, "std::string probe_line();\nnamespace pool {", "}  // namespace pool\n", True)
pools = pools.replace(body(pools, "uintptr_t kept_find()\n{"), "uintptr_t kept_find() { return 0; }\n")  # (another mod's hook in front of the search: tests/pool_front.py)
models = {f.name: f.read_text() for f in (src / "characters/trial_add.inc", src / "local_garment.inc")}  # they hand the streamer a file's name

code = r"""
#include <array>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <sys/mman.h>
#include <unistd.h>
#include "garment_studio/gs_material.hpp"
#include "garment_studio/gs_picnote.hpp"
#undef __try
#define __try if (true)
#define __except(x) else if (false)
#define EXCEPTION_EXECUTE_HANDLER 1
#define WINAPI
using DWORD = uint32_t; using BOOL = int; using HMODULE = void*;
std::string form;  // the case
int checks, bad;
#define WANT(x) do { ++checks; if (!(x)) { ++bad; printf("FAIL line %d [%s]: %s\n", __LINE__, form.c_str(), #x); } } while (0)

// ---- Windows' two ways to write a name as bytes
constexpr unsigned CP_ACP = 0, CP_UTF8 = 65001;
constexpr DWORD WC_NO_BEST_FIT_CHARS = 0x400;
constexpr BOOL FALSE = 0;
unsigned g_code_page = 1252;  // the PC's own; 65001: Windows' "use UTF-8" setting is on
DWORD g_error;
void SetLastError(DWORD e) { g_error = e; }
DWORD GetLastError() { return g_error; }
std::string utf8_of(const std::wstring& w)
{
    std::string s;
    for (const wchar_t ch : w) {
        const uint32_t c = uint32_t(ch);
        if (c < 0x80) s += char(c);
        else if (c < 0x800) s += char(0xc0 | c >> 6), s += char(0x80 | (c & 63));
        else s += char(0xe0 | c >> 12), s += char(0x80 | (c >> 6 & 63)), s += char(0x80 | (c & 63));
    }
    return s;
}
int WideCharToMultiByte(unsigned cp, DWORD flags, const wchar_t* w, int n, char* out, int room, const char*, BOOL* lossy)
{
    if (cp == CP_ACP) cp = g_code_page;
    if (cp == CP_UTF8 && (flags || lossy)) { g_error = flags ? 1004 : 87; return 0; }  // (as Windows documents it)
    std::string s;
    if (cp == CP_UTF8) s = utf8_of(std::wstring(w, size_t(n)));
    else for (int i = 0; i < n; ++i) {
        const bool fits = uint32_t(w[i]) < 0x80 || (uint32_t(w[i]) >= 0xa0 && uint32_t(w[i]) < 0x100);
        s += fits ? char(w[i]) : '?';
        if (!fits && lossy) *lossy = 1;
    }
    if (out && int(s.size()) <= room) memcpy(out, s.data(), s.size());
    return int(s.size());
}
int MultiByteToWideChar(unsigned cp, DWORD, const char* b, int n, wchar_t* out, int room)
{
    std::wstring w;
    for (int i = 0; i < n;) {
        const auto at = [&](int k) { return i + k < n ? uint8_t(b[i + k]) : 0; };
        if (cp != CP_UTF8 || at(0) < 0x80) w += wchar_t(at(0)), ++i;
        else if (at(0) >> 5 == 6 && at(1) >> 6 == 2) w += wchar_t((at(0) & 31) << 6 | (at(1) & 63)), i += 2;
        else if (at(0) >> 4 == 14 && at(1) >> 6 == 2 && at(2) >> 6 == 2) w += wchar_t((at(0) & 15) << 12 | (at(1) & 63) << 6 | (at(2) & 63)), i += 3;
        else w += L'\xfffd', ++i;  // (no letter: Windows puts this sign)
    }
    if (out && int(w.size()) <= room) memcpy(out, w.data(), w.size() * sizeof(wchar_t));
    return int(w.size());
}
std::string windows_string(const std::filesystem::path& p)  // path::string() there: the PC's code page, or it throws
{
    const std::wstring w = p.wstring();
    BOOL lossy = 0;
    std::string s(w.size() * 3, 0);
    s.resize(size_t(WideCharToMultiByte(g_code_page, 0, w.data(), int(w.size()), s.data(), int(s.size()), nullptr, g_code_page == CP_UTF8 ? nullptr : &lossy)));
    return lossy ? "(it threw)" : s;
}

// ---- the PC's files, by their full names there, and what the runner makes of a name
struct OnDisk { std::vector<uint64_t> keys; bool good = true; int written = 1; };  // (written: when)
std::map<std::string, OnDisk> disk;  // as the PC has them ("T:\..."), in UTF-8
bool g_strict_runner;                // a runner that hides the drive under the second name too
int asks;                            // the game's question, how often
std::string full(const std::wstring& name, bool* device = nullptr)  // as the PC has it
{
    std::string s = utf8_of(name);
    for (char& c : s) if (c == '/') c = '\\';
    if (device) *device = s.rfind("\\\\.\\", 0) == 0;
    if (s.rfind("\\\\.\\", 0) == 0 || s.rfind("\\\\?\\", 0) == 0) s = s.substr(4);
    if (s.size() > 2 && s[1] == ':') s[0] = char(s[0] & ~0x20);
    return s;
}
std::string on_pc(const std::wstring& name, DWORD& error)  // "" = not there
{
    bool device = false;
    const std::string s = full(name, &device);
    if (s.size() > 2 && s[1] == ':' && (s[0] == 'G' || s[0] == 'T') && (!device || g_strict_runner)) return error = 3, "";  // the console's own drive: no such folder
    return disk.count(s) ? s : (error = 2, "");
}
// ---- what Modmee itself asks of Windows for a copy: it sees every drive of the PC
constexpr DWORD MAX_PATH = 260;
struct FILETIME { DWORD low, high; };
struct WIN32_FILE_ATTRIBUTE_DATA { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow; };
enum { GetFileExInfoStandard };
std::wstring g_temp;             // the temp folder, "" = Windows names none
DWORD g_no_copy;                 // the error a copy ends with
int copies;                      // how many were written
std::set<std::string> folders;   // those that are there
std::set<std::string> reading;   // the files the game reads from: not to be written
DWORD GetTempPathW(DWORD room, wchar_t* out)
{
    if (g_temp.empty() || g_temp.size() >= room) return g_error = 3, DWORD(g_temp.size());
    memcpy(out, g_temp.c_str(), (g_temp.size() + 1) * sizeof(wchar_t));
    return DWORD(g_temp.size());
}
std::string above(const std::string& s) { return s.substr(0, s.rfind('\\')); }
BOOL CreateDirectoryW(const wchar_t* name, void*)
{
    const std::string s = full(name);
    if (!folders.count(above(s))) return g_error = 3, 0;
    return folders.insert(s).second ? 1 : (g_error = 183, 0);
}
BOOL GetFileAttributesExW(const wchar_t* name, int, void* out)
{
    const auto it = disk.find(full(name));
    if (it == disk.end()) return g_error = 2, 0;
    auto* d = static_cast<WIN32_FILE_ATTRIBUTE_DATA*>(out);
    d->nFileSizeLow = DWORD(it->second.keys.size()), d->ftLastWriteTime = {DWORD(it->second.written), 0};
    return 1;
}
BOOL CopyFileW(const wchar_t* from, const wchar_t* to, BOOL)
{
    const std::string a = full(from), b = full(to);
    if (!disk.count(a)) return g_error = 2, 0;
    if (!folders.count(above(b))) return g_error = 3, 0;
    if (reading.count(b)) return g_error = 32, 0;
    if (g_no_copy) return g_error = g_no_copy, 0;
    ++copies;
    disk[b] = disk[a];
    return 1;
}
extern "C" DWORD attributes(const wchar_t* name)
{
    ++asks;
    DWORD e = 0;
    if (!on_pc(name, e).empty()) return 0x20;
    g_error = e;
    return 0xffffffff;
}

// ---- the game: an empty image of its size with a few small functions at the places Modmee compares
""" + part(plugin, "struct Site {", "const Site S_OUTFIT_REQUEST") + part(plugin, "constexpr uint32_t IMAGE_SIZE_1021", "\n", True) + table + r"""
uintptr_t g_base;
uint8_t* image;
std::map<uintptr_t, std::vector<uint8_t>> heap;  // the game's records and key lists
bool safe_read(uintptr_t a, void* out, size_t n)
{
    if (a >= g_base && a + n <= g_base + IMAGE_SIZE_1021) return memcpy(out, reinterpret_cast<const void*>(a), n), true;
    for (auto& [at, b] : heap) if (a >= at && a + n <= at + b.size()) return memcpy(out, b.data() + (a - at), n), true;
    return false;
}
template <class T> bool rd(uintptr_t a, T& v) { return a > 0x10000 && safe_read(a, &v, sizeof v); }
template <class T> T val(uintptr_t base, size_t off) { T v{}; if (base) rd(base + off, v); return v; }
uintptr_t ptr(uintptr_t b, size_t off) { return val<uintptr_t>(b, off); }
std::vector<std::string> lines;
__attribute__((format(printf, 1, 2))) void logf(const char* f, ...)
{
    char b[2048]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    lines.push_back(b);
}
bool said(const std::string& what) { for (auto& l : lines) if (l.find(what) != std::string::npos) return true; return false; }
constexpr uintptr_t FIND = 0x4f66ac0, LOAD = 0x3bdd340, COUNT = 0x929cf18, RECORDS = 0x929cf20, DEVICE = 0x9c3e068, STORAGE = 0x78f5e80, SLOT = 0x6793950;
int holds;
std::map<uint64_t, uintptr_t> known;  // name -> its place
std::vector<std::string> tried;       // what the loader was given
std::set<std::string> no;             // the names it said no to: kept until the game is closed
extern "C" uintptr_t game_find(uint64_t k) { const auto it = known.find(k); return it == known.end() ? 0 : it->second; }
extern "C" uint8_t game_load(const char* given)
{
    tried.push_back(given);
    if (!holds) { ++bad; puts("FAIL: the loader ran without the lock"); }
    std::string name = given;
    if (name.size() > 255) name.resize(255);
    if (no.count(name)) return 0;
    wchar_t w[256]{};
    DWORD e = 0;
    const int n = MultiByteToWideChar(CP_UTF8, 0, name.data(), int(name.size()), w, 255);
    const std::string file = on_pc(std::wstring(w, size_t(n)), e);
    if (file.empty()) { no.insert(name); return 0; }
    if (!disk[file].good) return 0;  // (not a picture file: another no, not kept)
    reading.insert(file);
    const auto& keys = disk[file].keys;
    uint32_t at = 0;
    memcpy(&at, image + COUNT, 4);
    const uintptr_t rec = 0x500000000000 + 0x10000 * uintptr_t(at), names = rec + 0x1000, words = rec + 0x2000;
    std::vector<uint8_t> r(0x40), k(keys.size() * 8), v(keys.size() * 8);
    const uint32_t kn = uint32_t(keys.size());
    memcpy(r.data(), &words, 8), memcpy(r.data() + 0x10, &names, 8), memcpy(r.data() + 0x20, &kn, 4), r[0x30] = 1;
    memcpy(k.data(), keys.data(), k.size());
    heap[rec] = r, heap[names] = k, heap[words] = v;
    for (size_t i = 0; i < keys.size(); ++i) known[keys[i]] = words + 8 * i;
    memcpy(image + RECORDS + 8 * at, &rec, 8);
    ++at;
    memcpy(image + COUNT, &at, 4);
    return 1;
}
void game_lock(bool on) { holds += on ? 1 : -1; }

// ---- what the plugin gives
#define IRIS_AT(rva) (g_base + (rva))
bool site_ok(const Site& s) { return !memcmp(image + s.rva, PLACES.at(s.rva).data(), 8); }
std::string trim(std::string s)
{
    while (!s.empty() && strchr(" \t\r\n", s.back())) s.pop_back();
    while (!s.empty() && strchr(" \t", s.front())) s.erase(0, 1);
    return s;
}
namespace iris_live {
std::string probe_line() { return "somewhere"; }
std::string probe_text() { return "somewhere"; }
std::string probe_advice(const char*) { return ""; }
void note_front() {}
namespace cat {
constexpr uintptr_t RVA_LOCK_FN = 0x4b40, RVA_UNLOCK_FN = 0x4d9dab0;
bool seh_lock(uintptr_t, bool on) { game_lock(on); return true; }
""" + part(live, "struct Lock {", "struct Cat {") + "}\nstd::string utf8(const std::filesystem::path& p);\n" + \
    pools + \
    body(live, "std::string utf8(const std::filesystem::path& p)  // for log lines") + body(live, "std::string narrow(const std::filesystem::path& p)") + r"""
}
namespace figure {
std::filesystem::path path32; unsigned index32 = 0;
""" + imported + r"""
void start(const std::filesystem::path& dir)  // the character's own start, as far as its file goes
{
    namespace m32 = mage;
    path32 = dir;
""" + named + r"""
    m32::pool::kPath=m32::pool::pathStorage32.c_str();
""" + ("    iris_live::pool::g_drives=m32::pool::drives_wanted();\n" if new else "") + r"""}
}
namespace garment {
bool g_off; std::string g_off_why; int g_mounts;
constexpr int MOST_MOUNTS = 64; constexpr uint32_t MOST_POOLS = 0xe0;
""" + body(picture, "uintptr_t record_of(") + body(picture, "int resolved(") + body(picture, "bool mount(const std::filesystem::path& file") + r"""}

void put(uintptr_t at, const std::vector<uint8_t>& b) { memcpy(image + at, b.data(), b.size()); }
std::vector<uint8_t> call_to(const void* f)
{
    std::vector<uint8_t> b(8);
    const auto a = uintptr_t(f);
    memcpy(b.data(), &a, 8);
    return b;
}
void add(std::vector<uint8_t>& b, const std::vector<uint8_t>& more) { b.insert(b.end(), more.begin(), more.end()); }
void fresh(const std::string& name, bool same_pc = false)  // the game started again
{
    const auto was = disk;
    form = name;
    for (const auto& [at, b] : PLACES) put(at, b);
    const std::vector<uint8_t> pops = {0x5b, 0x5d, 0x5f, 0x5e, 0x41, 0x5c, 0x41, 0x5d, 0x41, 0x5e, 0x41, 0x5f, 0xc3};
    std::vector<uint8_t> f = {0x48, 0x83, 0xec, 0x08, 0x48, 0xb8};
    add(f, call_to(reinterpret_cast<void*>(&game_find))), add(f, {0xff, 0xd0, 0x48, 0x83, 0xc4, 0x08}), add(f, pops);
    put(FIND + 0x13, f);
    f = {0x00, 0x00, 0x00, 0x48, 0xb8};
    add(f, call_to(reinterpret_cast<void*>(&game_load))), add(f, {0xff, 0xd0, 0x48, 0x81, 0xc4, 0x88, 0, 0, 0, 0xeb, 0x08});
    put(LOAD + 0x10, f), put(LOAD + 0x30, pops);
    put(SLOT, call_to(reinterpret_cast<void*>(&attributes)));
    const uintptr_t dev = g_base + STORAGE;
    const uint32_t n = 57;
    memcpy(image + DEVICE, &dev, 8), memcpy(image + COUNT, &n, 4);
    known.clear(), heap.clear(), lines.clear(), tried.clear(), no.clear(), disk.clear();
    asks = 0, g_code_page = 1252, g_strict_runner = false, reading.clear();
    if (same_pc) disk = was;
    else copies = 0, g_no_copy = 0, g_temp = L"C:\\Users\\J\u00fcrgen\\AppData\\Local\\Temp\\", folders = {"C:\\Users\\J\u00fcrgen\\AppData\\Local\\Temp", "T:\\Temp"};
    iris_live::pool::g_mounts = 0, iris_live::pool::g_fault = false, garment::g_mounts = 0, garment::g_off = false;
    figure::mage::pool::state = 0;
    std::filesystem::remove("modmee.ini");
#ifdef HAS_DRIVES
    iris_live::pool::g_drives = 1;
#endif
}
std::string pc_name(std::string s) { for (char& c : s) if (c == '/') c = '\\'; return s; }
constexpr uint64_t IRIS = 0x1111;
const std::array<uint64_t, 5> CLOTH = {0x3001, 0x3002, 0x3003, 0x3004, 0x3005}, FIGURE = {0x4001, 0x4002, 0x4003, 0x4004, 0x4005};
enum Kind { Iris, Cloth, Figure };
const char* KINDS[] = {"eye colour", "garment picture", "imported character"};
// One press on this small game: Modmee's file is there for the PC under `folder`; does it end up in the game?
bool press(Kind kind, const std::string& folder, std::string& why, bool there = true, bool good = true, const char* ini = "enabled=1\n")
{
    const std::filesystem::path dir = folder;
    if (kind == Figure) {
        // (its own check reads the file from this computer: a folder of that name below the test's own)
        std::filesystem::create_directories(dir / "pack");
        std::vector<char> b(131072);
        memcpy(b.data(), "RDS5", 4), memcpy(b.data() + 256, "ETPF", 4), memcpy(b.data() + 352, FIGURE.data(), 40);
        std::ofstream(dir / "pack/variants.ttpf", std::ios::binary).write(b.data(), std::streamsize(b.size()));
        const auto crc = mgs::crc32(reinterpret_cast<const uint8_t*>(b.data()), b.size());
        std::ofstream(dir / "pack/verified.txt") << b.size() << " " << crc << " CUSTOM MODEL ATLAS";
        std::ofstream(dir / "asked.txt") << "CUSTOM MODEL ATLAS";
        if (ini) std::ofstream("modmee.ini", std::ios::binary) << ini; else std::filesystem::remove("modmee.ini");
        memcpy(figure::mage::pool::keys, FIGURE.data(), 40);
        if (there) disk[pc_name((dir / "pack/variants.ttpf").string())] = {{FIGURE.begin(), FIGURE.end()}, good};
        figure::mage::pool::state = 0;
        figure::start(dir);
        const bool ok = figure::mage::pool::mount();
        why = lines.size() > 1 ? lines[lines.size() - 2] : "";
        return ok && figure::mage::pool::ready();
    }
    const auto file = dir / (kind == Iris ? "00000001.ttpf" : "3001.ttpf");
    if (there) disk[pc_name(file.string())] = {kind == Iris ? std::vector<uint64_t>{IRIS} : std::vector<uint64_t>(CLOTH.begin(), CLOTH.end()), good};
    if (kind == Iris) return iris_live::pool::mount(iris_live::narrow(file), IRIS, why) == 1;
    mgs::picnote::Note note;
    note.keys = CLOTH;
    return garment::mount(file, note, why);
}
int main(int, char** argv)
{
    if (chdir(argv[1])) return 2;
    image = static_cast<uint8_t*>(mmap(nullptr, IMAGE_SIZE_1021, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0));
    if (image == MAP_FAILED) return 2;
    g_base = uintptr_t(image);
    std::string why;
    auto sum = [last = 0](const char* what) mutable { if (bad == last) printf("PASS %s\n", what); last = bad; };
    for (const Kind k : {Iris, Cloth, Figure}) {
        const std::string kind = std::string(KINDS[k]) + ", ";
        for (const char* folder : {"C:\\Users\\Someone\\OneDrive\\Desktop\\vodka\\plugins", "D:\\Modding\\gta6\\vodka\\plugins", "\\\\server\\games\\vodka\\plugins"}) {
            fresh(kind + folder);
            WANT(press(k, folder, why));
            WANT(tried.size() == 1 && tried[0].rfind(folder, 0) == 0);  // the plain name, once
            WANT(asks == 0 && !copies);                                 // and nothing else is asked
            if (k != Figure) WANT(press(k, folder, why) == (k == Cloth) && tried.size() == 1);  // (never loaded a second time)
        }
    }
    sum("an ordinary drive and a network folder: one try under the plain name, nothing else is asked");
    for (const Kind k : {Iris, Cloth, Figure})
        for (const char* folder : {"T:\\vodka\\plugins", "G:\\vodka\\plugins"}) {
            fresh(std::string(KINDS[k]) + ", " + folder);
            WANT(press(k, folder, why));
            WANT(tried.size() == 2 && tried[0].rfind(folder, 0) == 0 && tried[1] == "\\\\.\\" + tried[0]);
            WANT(said(tried.size() > 1 ? tried[1] : "?") && !copies);  // the log names the one that worked
        }
    sum("Modmee's folder on T: or G:, drives the console has itself: taken under the second name");
    for (const Kind k : {Iris, Cloth, Figure})
        for (const unsigned page : {1252u, CP_UTF8})
            for (const char* folder : {"D:\\Spiele\\Übung\\plugins", "D:\\Jeux\\Été\\plugins", "D:\\Игры\\plugins", "D:\\游戏\\plugins", "T:\\Größe\\plugins"}) {
                fresh(std::string(KINDS[k]) + ", code page " + std::to_string(page) + ", " + folder);
                g_code_page = page;
                WANT(press(k, folder, why));
                WANT(tried.size() == (folder[0] == 'T' ? 2u : 1u) && !tried.empty() && tried.back().find(std::string(folder).substr(2)) != std::string::npos);
            }
    sum("letters outside English in the folder's name, with either code page: found, on T: too");
    for (const Kind k : {Iris, Cloth, Figure}) {
        const std::string kind = std::string(KINDS[k]) + ", ";
        fresh(kind + "code page 65001, English letters only");
        g_code_page = CP_UTF8;
        WANT(press(k, "D:\\vodka\\plugins", why) && tried.size() == 1);
        fresh(kind + "no file, T:");
        WANT(!press(k, "T:\\vodka\\plugins", why, false) && tried.size() <= 2 && !why.empty() && !copies);
        fresh(kind + "a file that is none, D:");
        WANT(!press(k, "D:\\vodka\\plugins", why, true, false) && !holds);
        WANT(why.find("refused the") != std::string::npos && why.find("drive") == std::string::npos && !copies);  // no drive is blamed
    }
    sum("no file, a damaged file: refused, no drive is blamed for a damaged one");
#ifdef HAS_DRIVES
    for (const Kind k : {Iris, Cloth, Figure}) {
        const std::string kind = std::string(KINDS[k]) + ", ";
        // the last way: a copy in Windows' temp folder
        const std::string own = k == Iris ? "\\00000001.ttpf" : k == Cloth ? "\\3001.ttpf" : "\\variants.ttpf";
        const std::string temp = "C:\\Users\\J\u00fcrgen\\AppData\\Local\\Temp\\Modmee\\";
        const auto from_temp = [&](const std::string& n) {  // ...\Temp\Modmee\<16 digits>\<the file's own name>
            return n.rfind(temp, 0) == 0 && n.size() == temp.size() + 16 + own.size() && n.substr(temp.size() + 16) == own;
        };
        fresh(kind + "a runner that hides the second name too");
        g_strict_runner = true;
        WANT(press(k, "T:\\vodka\\plugins", why) && !holds);
        WANT(tried.size() == 3 && from_temp(tried.back()) && said(tried.back()) && copies == 1);
        const std::string first = tried.back();
        fresh(kind + "the next start: the copy is still there", true);
        g_strict_runner = true;
        WANT(press(k, "T:\\vodka\\plugins", why) && tried.size() == 3 && tried.back() == first && copies == 1);
        fresh(kind + "another start, the file is a newer one", true);
        g_strict_runner = true;
        for (auto& [n, f] : disk) if (n.rfind("T:", 0) == 0) f.written = 2;
        if (k != Figure) {  // (a press writes the file as it was: only its time counts here)
            const auto file = disk;
            fresh(kind + "another start, the copy is an older one", true);
            g_strict_runner = true;
            for (auto& [n, f] : disk) if (n.rfind("C:", 0) == 0) f.written = 0;
            WANT(press(k, "T:\\vodka\\plugins", why) && tried.back() == first && copies == 2);
        }
        fresh(kind + "another folder of ours");
        g_strict_runner = true;
        WANT(press(k, "T:\\other\\plugins", why) && from_temp(tried.back()) && tried.back() != first);  // never the same place
        fresh(kind + "hidden_drives=2, a runner that hides the second name too");
        iris_live::pool::g_drives = 2;
        g_strict_runner = true;
        WANT(press(k, "T:\\vodka\\plugins", why, true, true, "hidden_drives=2\n") && tried.size() == 3 && tried[1].rfind("T:", 0) == 0 && tried[2] == first);
        const std::string deep = "D:\\" + std::string(250, 'x') + "\\plugins";
        if (k != Figure) {  // (no folder of that name can be made here)
            fresh(kind + "a name longer than the game takes");
            WANT(press(k, deep, why) && tried.size() == 2 && from_temp(tried.back()));
            fresh(kind + "a name longer than the game takes, no copy");
            g_no_copy = 112;
            WANT(!press(k, deep, why) && tried.size() == 1 && why.find("too long for the game") != std::string::npos);
        }
        for (const char* what : {"the temp folder is on T: as well", "no temp folder", "the copy cannot be written"}) {
            const char c = what[4] == 't' ? 'T' : what[0] == 'n' ? 'N' : 'W';
            fresh(kind + "refused every way: " + what);
            g_strict_runner = true;
            if (c == 'T') g_temp = L"T:\\Temp\\";
            if (c == 'N') g_temp.clear();
            if (c == 'W') g_no_copy = 112;
            WANT(!press(k, "T:\\vodka\\plugins", why) && tried.size() == (c == 'T' ? 3u : 2u) && !holds);
            WANT(why.find("the game cannot see drive T:") != std::string::npos && why.find("Move the launcher's folder to another drive") != std::string::npos);
            WANT(said("pool file refused: for the game T:\\vodka\\plugins") && said("is not there (Windows error 3); \\\\.\\T:\\vodka\\plugins"));
            WANT(c == 'T' ? said("; its copy T:\\Temp\\Modmee\\") : said(c == 'N' ? "; no copy in the temp folder (Windows error 3)" : "; no copy in the temp folder (Windows error 112)"));
            const size_t n = tried.size();
            if (k == Iris) WANT(!press(k, "T:\\vodka\\plugins", why) && tried.size() == 2 * n);  // pressed again: the same tries once more, no loop
        }
        // hidden_drives=0: as 0.42.1
        fresh(kind + "hidden_drives=0");
        iris_live::pool::g_drives = 0;
        WANT(!press(k, "T:\\vodka\\plugins", why, true, true, "hidden_drives=0\n") && tried.size() == 1 && tried[0].rfind("T:", 0) == 0);
        WANT(said("was not tried (hidden_drives=0)") && !said("temp folder") && !copies);
        fresh(kind + "hidden_drives=0, D:");
        iris_live::pool::g_drives = 0;
        WANT(press(k, "D:\\vodka\\plugins", why, true, true, "hidden_drives=0\n") && tried.size() == 1 && tried[0].rfind("D:", 0) == 0);
        // hidden_drives=2: the second name first, so a test on any drive shows whether the game takes it
        fresh(kind + "hidden_drives=2, D:");
        iris_live::pool::g_drives = 2;
        WANT(press(k, "D:\\vodka\\plugins", why, true, true, " hidden_drives = 2 \r\n") && tried.size() == 1 && tried[0].rfind("\\\\.\\D:\\vodka", 0) == 0);
    }
    fresh("an imported character without the editor's settings");
    WANT(!press(Figure, "T:\\vodka\\plugins", why, true, true, nullptr) && tried.size() == 1);
    sum("a copy in the temp folder when both names are refused; refused every way: the reason in F5 and in the log; hidden_drives=0 and 2; a character reads the switch itself");

    // the second name itself
    form = "names";
    using iris_live::pool::device_name;
    WANT(device_name("T:\\a\\b.ttpf") == "\\\\.\\T:\\a\\b.ttpf" && device_name("t:/a") == "\\\\.\\t:/a" && device_name("\\\\?\\T:\\a") == "\\\\.\\T:\\a");
    for (const char* none : {"", "T:", "T:\\", "T:a\\b", "a\\b", "\\a\\b", "\\\\server\\share\\a", "\\\\?\\UNC\\server\\a", "\\\\.\\T:\\a", "platform:/a", "1:\\a"})
        WANT(device_name(none).empty());

    // models: no answer from the streamer, so the game's own question decides, and only a clear answer changes the name
    using iris_live::pool::streamer_name;
    const std::string on_t = "T:\\vodka\\plugins\\modmee_garments\\live\\a.zdd", on_d = "D" + on_t.substr(1);
    for (const auto& [name, file, strict, drives, want, asked] : std::vector<std::tuple<const char*, std::string, bool, int, std::string, int>>{
             {"a model on D:", on_d, false, 1, on_d, 1}, {"a model on T:", on_t, false, 1, "\\\\.\\" + on_t, 2}, 
             {"a model on T:, hidden_drives=0", on_t, false, 0, on_t, 0}, {"a model on D:, hidden_drives=2", on_d, false, 2, "\\\\.\\" + on_d, 1}}) {
        fresh(name);
        disk[file] = {}, g_strict_runner = strict, iris_live::pool::g_drives = drives;
        WANT(streamer_name(file) == want && asks == asked && tried.empty());
        WANT(said("model file: handed to the game as") == (want != file));
    }
    fresh("a model on T:, both hidden");
    disk[on_t] = {}, g_strict_runner = true;
    const std::string there = streamer_name(on_t);
    WANT(there.rfind("C:\\", 0) == 0 && there.substr(there.rfind('\\')) == "\\a.zdd" && disk.count(there) && copies == 1 && said("model file: handed to the game as C:\\"));
    reading.insert(there);  // taken out and imported again in the same game: the copy is in use, and it is the same file
    WANT(streamer_name(on_t) == there && copies == 1);
    disk[on_t].written = 2;  // (the file was made again: its copy cannot be, so the plain name and no wrong model)
    WANT(streamer_name(on_t) == on_t && copies == 1);
    fresh("a model on T:, both hidden, the temp folder too");
    disk[on_t] = {}, g_strict_runner = true, g_temp = L"T:\\Temp\\";
    WANT(streamer_name(on_t) == on_t);
    fresh("a model on D:, hidden_drives=2, a runner that refuses the second name");
    disk[on_t] = {}, g_strict_runner = true, iris_live::pool::g_drives = 2;
    WANT(streamer_name(on_t) != on_t && copies == 1);
    fresh("a model that is not there");
    WANT(streamer_name(on_t) == on_t && !copies);
    fresh("a model, the game's question is another function");
    disk[on_t] = {}, image[0x28c8bf5] ^= 1;
    WANT(streamer_name(on_t) == on_t && !asks);
    fresh("a model, no import behind the question");
    disk[on_t] = {}, memset(image + SLOT, 0, 8);
    WANT(streamer_name(on_t) == on_t && !asks);
    fresh("a picture, the game's question is another function");
    image[0x28c8bf5] ^= 1;
    WANT(press(Iris, "T:\\vodka\\plugins", why) && tried.size() == 2 && !asks);  // (the second try needs no answer)
    fresh("a picture, both hidden, the game's question is another function");
    image[0x28c8bf5] ^= 1, g_strict_runner = true;
    WANT(!press(Iris, "T:\\vodka\\plugins", why) && tried.size() == 2 && !asks && !copies);  // (no answer, no copy)
    iris_live::pool::probe_site = 0x1234;
    uint32_t e = 0;
    iris_live::pool::seen(on_t, e);
    WANT(iris_live::pool::probe_site == 0x1234);  // (the place an earlier layout check stopped at stays noted)
    sum("the second name's form; model files by the game's own question, the plain name whenever that gives no clear answer");
#endif
    printf("%d checks, %d failed\n", checks, bad);
    return bad != 0;
}
"""
with tempfile.TemporaryDirectory(prefix="modmee-pool-names-") as tmp:
    cpp, exe, work = Path(tmp) / "t.cpp", Path(tmp) / "t", Path(tmp) / "work"
    cpp.write_text(code)
    work.mkdir()
    subprocess.run(["clang++", "-std=c++20", "-O1", "-g", "-I", str(src), "-Wall", "-Wextra", "-Wno-unused-function", "-Wno-unused-const-variable", "-Wno-unused-parameter",
                    "-Wno-unused-variable", "-Wno-int-to-pointer-cast", "-Wno-missing-field-initializers", "-fsanitize=address,undefined", "-fno-sanitize=function",
                    "-fno-sanitize-recover=undefined", *(["-DHAS_DRIVES"] if new else []), str(cpp), "-o", str(exe)], check=True)
    if subprocess.run([str(exe), str(work)], timeout=60).returncode:
        sys.exit("pool names: FAIL")
if new:  # every model file's name goes through the question before the streamer gets it
    for f, text in models.items():
        given = [m.start() for m in re.finditer(r"imp::seh_bind\(rs, vt, p\.c_str\(\)", text)]
        assert given and all("iris_live::pool::streamer_name(" in text[text.rindex("std::string p =", 0, at):at] for at in given), f
# The folder of an imported character stays a path: path::string() stops with an exception on letters outside Windows' code page
assert ".string()" not in (src / "characters/module.inc").read_text(), "characters/module.inc sends a folder name through Windows' code page"
print("pool names: PASS")
