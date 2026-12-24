"""Another mod's hook in front of the game's texture find (#124), for eye colours, imported characters and garment pictures.

F5 said "Unsupported pool loader" as long as ExtendedShops.asi was installed: that mod hooks the game's texture find
(+4f66ac0) with the hook library most mods use (MinHook), and Modmee compares that function's first bytes. This compiles the
real check, find and mounts (iris_live.inc, characters/pool.inc, the lock check of plugin.cpp and, in a tree that has it, the
check of garment_picture.inc) and runs them on a small game of its own: an empty image of the game's size with a few small
functions in machine code at the places Modmee compares, so a hook is written into code that really runs. No code of the game
or of another mod is in here; the hook is built below from the library's documented form.

- the game's own code, and Larp More Better 0.8.1's (its own lock in the place of the game's, nothing else changed): as before;
- the other mod's hook: all three work, the game's find answers through the block the hook keeps, the other mod's function is
  never called by Modmee and still answers the game; the log names the mod once;
- the hook set or taken away while the game runs;
- everything else at that place is refused, nothing is loaded, and the log and F5 say whose change it is: a jump of another
  form, a half-written patch, a kept block with any byte changed, two hooks in a row, any other byte of the eight places;
- the same mod's second hook, at the game's search for models: an imported character is refused before anything is loaded;
- lookup_front=0: refused, as in 0.42.0. An imported character is a module of its own, with a switch of its own: it reads
  modmee.ini itself, by the editor's rules, and takes a file it cannot read for a no.
"""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "source/src"
plugin = (src / "plugin.cpp").read_text()
live = (src / "iris_live.inc").read_text()
imported = (src / "characters/pool.inc").read_text()
picture = (src / "garment_picture.inc").read_text() if (src / "garment_picture.inc").exists() else ""


def part(text, start, end, inclusive=False):
    a = text.index(start)
    b = text.index(end, a)
    return text[a:b + (len(end) if inclusive else 0)]


# the bytes the checks ask for, by place; the small game gets them there
rvas = {m[1]: int(m[2], 16) for m in re.finditer(r"\b(RVA_\w+) = (0x[0-9a-fA-F]+)", part(live, "namespace cat {", "struct Cat {") +
                                                part(live, "namespace pool {", "int g_mounts"))}
asked = part(live, "namespace pool {", "// 1 mounted and the key resolves")
if picture:
    asked += part(picture, "bool abi(std::string& why)", "\n}\n")
asked += part(imported, "bool mount() {", "\n}\n")
places = {}
for m in re.finditer(r"sig\(((?:cat::)?RVA_\w+|0x[0-9a-f]+), \{([^}]*)\}\)", asked):
    at = rvas[m[1].split("::")[-1]] if "RVA" in m[1] else int(m[1], 16)
    places[at] = [int(b, 16) for b in m[2].replace("\n", " ").split(",")]
for text, name in ((plugin, "S_LOCK_ENTER"), (picture, "S_NAME")):
    if m := re.search(r"const Site " + name + r"\{(0x[0-9a-fA-F]+), \{([^}]*)\}\};", text):
        places[int(m[1], 16)] = [int(b, 16) for b in m[2].split(",")]
eight = {0x3bdd340, 0x3bdd36a, 0x3bdd4a0, 0x4f66ac0, 0x4f66acc, 0x1acd760, 0x4b40, 0x4d9dab0}
assert eight <= set(places), sorted(map(hex, eight - set(places)))
if models := places.get(0x257fe90):  # asked before the import's files are loaded: the same bytes the import asks for later
    later = (src / "characters/single.inc").read_text()
    assert "match(0x257fe90,lookupSig,sizeof lookupSig)" in later
    assert models == [int(b, 16) for b in re.search(r"\blookupSig\[\]=\{([^}]*)\}", later)[1].split(",")]
table = "const std::map<uintptr_t, std::vector<uint8_t>> PLACES = {\n" + "".join(
    "    {0x%x, {%s}},\n" % (at, ", ".join("0x%02x" % b for b in bytes_)) for at, bytes_ in sorted(places.items())) + "};\n"

# a garment's own picture: its real questions where the tree has them (0.42.1's clothes), else the same calls in short
if picture:
    m = re.search(r"\bRVA_NAME = (0x[0-9a-fA-F]+)", picture)
    clothes = "constexpr uintptr_t RVA_NAME = " + m[1] + ";\n" + part(picture, "const Site S_NAME{", "\n", True) + \
        part(picture, "bool abi(std::string& why)", "\n}\n", True) + part(picture, "int resolved(", "\n}\n", True)
else:
    clothes = r"""bool abi(std::string& why)
{
    if (iris_live::pool::abi()) return true;
    why = "the pool loader's code is not the one of 1.0.2.1 (" + iris_live::probe_text() + ")";
    return false;
}
int resolved(const std::array<uint64_t, 5>& keys, bool& fault)
{
    int n = 0;
    for (const uint64_t k : keys) n += iris_live::pool::seh_find(k, fault) != 0;
    return n;
}
"""
characters = imported
for name, on in (("lock", "true"), ("unlock", "false")):  # (the test calls the game's lock in one place, below)
    line = next(l for l in imported.splitlines() if l.startswith("void " + name + "() {"))
    characters = characters.replace(line, "void " + name + "() { game_lock(g_base + RVA_CHANGE_LOCK, " + on + "); }")
new = "std::string probe_advice(" in live
# the editor's way to read that line, to hold the character's own reader against it
reader = "return true;\n"
if new:
    line = next(l for l in plugin.splitlines() if 'k == "lookup_front"' in l).strip().removeprefix("else ")
    reader = part(plugin, "    char line[8192];\n", '        if (k == "enabled")') + "        " + line + "\n    }\n    fclose(f);\n    return c.lookup_front;\n"
pool = part(live, "// ---- engine: one pool file of ours", "}  // namespace pool\n", True)
probe = part(live, "// What stands where a layout check stopped", "// Streaming and full-resolution")

code = r"""
#include <array>
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>
#include <sys/mman.h>
#undef __try
#define __try if (true)
#define __except(x) else if (false)
#define EXCEPTION_EXECUTE_HANDLER 1
using DWORD = uint32_t; using HMODULE = void*; using LPCWSTR = const wchar_t*;
#define WINAPI
constexpr unsigned CP_UTF8 = 65001;  // (what the loader is asked by which name: tests/pool_names.py)
int MultiByteToWideChar(unsigned, DWORD, const char*, int, wchar_t*, int) { return 0; }
DWORD GetLastError() { return 0; }
void SetLastError(DWORD) {}
using BOOL = int; constexpr BOOL FALSE = 0; constexpr DWORD MAX_PATH = 260;
struct FILETIME { DWORD low, high; };
struct WIN32_FILE_ATTRIBUTE_DATA { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow; };
enum { GetFileExInfoStandard };
int WideCharToMultiByte(unsigned, DWORD, const wchar_t*, int, char*, int, const char*, BOOL*) { return 0; }
DWORD GetTempPathW(DWORD, wchar_t*) { return 0; }  // (no temp folder: no copy)
BOOL CreateDirectoryW(const wchar_t*, void*) { return 0; }
BOOL GetFileAttributesExW(const wchar_t*, int, void*) { return 0; }
BOOL CopyFileW(const wchar_t*, const wchar_t*, BOOL) { return 0; }
int checks, bad;
#define WANT(x, ...) do { ++checks; if (!(x)) { ++bad; printf("FAIL line %d [%s]: %s ", __LINE__, form.c_str(), #x); printf("" __VA_ARGS__); puts(""); } } while (0)
std::string form;  // what the small game looks like now
""" + part(plugin, "struct Site {", "const Site S_OUTFIT_REQUEST") + part(plugin, "constexpr uint32_t IMAGE_SIZE_1021", "\n", True) + table + r"""
// ---- the process: the game's image, a block near it that belongs to no file (hooks keep their code there), the runner's
// own code near it, and two files' code far away
uintptr_t g_base;
uint8_t *image, *near_block, *runner;
constexpr size_t NEAR = 0x4000;
constexpr uintptr_t kMod = 0x7ffa10000000, kExe = 0x140000000;
enum {MEM_COMMIT=0x1000,PAGE_GUARD=0x100,PAGE_NOACCESS=1,PAGE_READONLY=2,PAGE_EXECUTE=0x10,PAGE_EXECUTE_READ=0x20,
      PAGE_EXECUTE_READWRITE=0x40,PAGE_EXECUTE_WRITECOPY=0x80};
struct MEMORY_BASIC_INFORMATION { const void* BaseAddress; const void* AllocationBase; size_t RegionSize; DWORD State, Protect; };
bool VirtualQuery(const void* p, MEMORY_BASIC_INFORMATION* out, size_t)
{
    for (auto [at, size] : {std::pair{image, size_t(IMAGE_SIZE_1021)}, std::pair{near_block, NEAR}, std::pair{runner, size_t(0x1000)}})
        if (p >= at && p < at + size) { *out = {at, at, size, MEM_COMMIT, PAGE_EXECUTE_READWRITE}; return true; }
    return false;
}
bool mapped(uintptr_t a, size_t n)
{
    for (auto [at, size] : {std::pair{image, size_t(IMAGE_SIZE_1021)}, std::pair{near_block, NEAR}, std::pair{runner, size_t(0x1000)}})
        if (a >= uintptr_t(at) && a + n <= uintptr_t(at) + size) return true;
    return false;
}
std::map<uintptr_t, std::vector<uint8_t>> heap;  // the game's records and key lists
bool safe_read(uintptr_t a, void* out, size_t n)
{
    if (mapped(a, n)) { memcpy(out, reinterpret_cast<const void*>(a), n); return true; }
    for (auto& [at, b] : heap) if (a >= at && a + n <= at + b.size()) { memcpy(out, b.data() + (a - at), n); return true; }
    return false;
}
template <class T> bool rd(uintptr_t a, T& v) { return a > 0x10000 && safe_read(a, &v, sizeof v); }
template <class T> T val(uintptr_t base, size_t off) { T v{}; if (base) rd(base + off, v); return v; }
uintptr_t ptr(uintptr_t b, size_t off) { return val<uintptr_t>(b, off); }
constexpr DWORD GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS = 4, GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT = 2;
bool GetModuleHandleExW(DWORD, LPCWSTR a, HMODULE* m)
{
    const auto p = reinterpret_cast<uintptr_t>(a);
    *m = p >= kMod && p < kMod + 0x100000 ? reinterpret_cast<void*>(kMod) : p >= kExe && p < kExe + 0x100000 ? reinterpret_cast<void*>(kExe) : nullptr;
    return *m;
}
DWORD GetModuleFileNameW(HMODULE m, wchar_t* w, DWORD n)
{
    const std::wstring s = m == reinterpret_cast<void*>(kMod) ? L"/games/some one/plugins/shops.asi" : L"/games/some one/runner.EXE";
    if (s.size() >= n) return 0;
    wcscpy(w, s.c_str());
    return DWORD(s.size());
}
std::vector<std::string> lines;
__attribute__((format(printf, 1, 2))) void logf(const char* f, ...)
{
    char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    lines.push_back(b);
}
bool said(const std::string& what) { for (auto& l : lines) if (l.find(what) != std::string::npos) return true; return false; }

// ---- the game's functions
constexpr uintptr_t FIND = 0x4f66ac0, LOAD = 0x3bdd340, LOCK = 0x4b40, COUNT = 0x929cf18, RECORDS = 0x929cf20, DEVICE = 0x9c3e068, STORAGE = 0x78f5e80,
                    CHANGE = 0x98cc238;
int finds, loads, holds, hooked;
std::map<uint64_t, uintptr_t> known;                // name -> its place
std::map<std::string, std::vector<uint64_t>> files;  // a pool file and its names
extern "C" uintptr_t game_find(uint64_t k) { ++finds; const auto it = known.find(k); return it == known.end() ? 0 : it->second; }
extern "C" uint8_t game_load(const char* path)
{
    ++loads;
    if (!holds || !files.count(path)) { ++bad; printf("FAIL: the loader ran without the lock or with a wrong file\n"); return 0; }
    const auto& keys = files[path];
    uint32_t n = 0;
    memcpy(&n, image + COUNT, 4);
    const uintptr_t rec = 0x500000000000 + 0x10000 * uintptr_t(n), names = rec + 0x1000, words = rec + 0x2000;
    std::vector<uint8_t> r(0x40), k(keys.size() * 8), w(keys.size() * 8);
    const uint32_t kn = uint32_t(keys.size());
    memcpy(r.data(), &words, 8), memcpy(r.data() + 0x10, &names, 8), memcpy(r.data() + 0x20, &kn, 4), r[0x30] = 1;
    memcpy(k.data(), keys.data(), k.size());
    heap[rec] = r, heap[names] = k, heap[words] = w;
    for (size_t i = 0; i < keys.size(); ++i) known[keys[i]] = words + 8 * i;
    memcpy(image + RECORDS + 8 * n, &rec, 8);
    ++n;
    memcpy(image + COUNT, &n, 4);
    return 1;
}
void game_lock(uintptr_t at, bool on)
{
    if (at != g_base + CHANGE || (!on && !holds)) { ++bad; puts("FAIL: a wrong lock"); }
    holds += on ? 1 : -1;
}
// ---- the other mod: one name of its own, every other name goes to the game's find as the hook kept it
constexpr uint64_t THEIRS = 0x7e57;
uintptr_t kept;
extern "C" uintptr_t mod_find(uint64_t k) { ++hooked; return k == THEIRS ? 0x7e57000 : reinterpret_cast<uintptr_t (*)(uint64_t)>(kept)(k); }
uintptr_t ask(uint64_t k) { return reinterpret_cast<uintptr_t (*)(uint64_t)>(g_base + FIND)(k); }  // as the game does

// ---- what the plugin gives
""" + part(plugin, "enum class PoolResult", "// Capture only the first failure") + r"""
#define IRIS_AT(rva) (g_base + (rva))
namespace iris_live {
namespace cat {
constexpr uintptr_t RVA_LOCK_FN = 0x4b40, RVA_UNLOCK_FN = 0x4d9dab0;
bool seh_lock(uintptr_t a, bool on) { game_lock(a, on); return true; }
""" + part(live, "struct Lock {", "struct Cat {") + "}\n" + pool + probe + r"""
std::string utf8(const std::filesystem::path& p) { return p.string(); }
std::string narrow(const std::filesystem::path& p) { return p.string(); }
}
""" + part(plugin, "std::string trim(std::string s)", "\n}\n", True) + part(plugin, "#define MM_NAME", "\n", True) + part(plugin, "const char* DEFAULT_INI =", ";\n", True) + r"""
bool ini_waits(size_t, char*, size_t) { return false; }  // (0.42.3: settings chosen in the menu that are not in the file yet)
std::filesystem::path INI;  // the editor's settings: in the plugins folder, two above the character's own
void settings(const char* text)  // (none: no such file)
{
    std::filesystem::remove(INI);
    if (text) std::ofstream(INI, std::ios::binary) << text;
}
bool editor_reads()
{
    struct C { bool lookup_front = true; } c;
    struct SteadyKey { const char* key; bool C::*at; };  // the switches of steady.inc, read beside the chain: none of them here
    const SteadyKey STEADY_KEYS[] = {{"-", &C::lookup_front}};
    FILE* f = fopen(INI.c_str(), "rb");
    if (!f) return true;
""" + reader + r"""}
namespace figure {
std::filesystem::path path32; unsigned index32 = 0;
""" + characters + r"""
}
namespace mgs { std::string hex64(uint64_t v) { char b[24]; snprintf(b, sizeof b, "%016llx", (unsigned long long)v); return b; } }
namespace garment {
""" + clothes + r"""}

using Bytes = std::vector<uint8_t>;
void put(uint8_t* at, const Bytes& b) { memcpy(at, b.data(), b.size()); }
void add(Bytes& b, const Bytes& more) { b.insert(b.end(), more.begin(), more.end()); }
Bytes word(uintptr_t v) { Bytes b(8); memcpy(b.data(), &v, 8); return b; }
const Bytes POPS = {0x5b, 0x5d, 0x5f, 0x5e, 0x41, 0x5c, 0x41, 0x5d, 0x41, 0x5e, 0x41, 0x5f, 0xc3}, FAR = {0xff, 0x25, 0, 0, 0, 0};
void jump(uint8_t* at, uintptr_t to)  // e9 and the distance
{
    const int64_t d = int64_t(to) - int64_t(uintptr_t(at) + 5);
    assert(d == int32_t(d));
    const int32_t rel = int32_t(d);
    at[0] = 0xe9;
    memcpy(at + 1, &rel, 4);
}
// The hook library's form: the kept block (the first whole instructions, the way back behind them) and right after it the
// jump into the hook, in one 64-byte place; the function gets a jump there over its first five bytes.
uint8_t* block() { return near_block + 0x1040; }
void hook(uintptr_t detour, uint8_t* at = nullptr)
{
    if (!at) at = block();
    uint8_t* fn = image + FIND;
    Bytes b(fn, fn + 6);
    add(b, FAR), add(b, word(uintptr_t(fn) + 6)), add(b, FAR), add(b, word(detour));
    assert(b.size() == 34);
    put(at, b);
    kept = uintptr_t(at);
    jump(fn, uintptr_t(at) + 20);
}
void unhook() { put(image + FIND, Bytes(PLACES.at(FIND).begin(), PLACES.at(FIND).begin() + 5)); }
// Larp More Better 0.8.1's own lock in the place of the game's: e9 and the distance, seven cc, the rest as it was
void runner_lock() { jump(image + LOCK, uintptr_t(runner) + 0x40); memset(image + LOCK + 5, 0xcc, 7); }
// ... and an ordinary hook on that function (#129, a player's log on Vodka 0.8.1): the jump alone
void lock_hook() { jump(image + LOCK, uintptr_t(runner) + 0x40); }

const std::string IRIS_FILE = "iris.ttpf";
constexpr uint64_t IRIS = 0x1111, GAMES = 0x9999;
std::string FIGURE_FILE;
void fresh(const char* name)
{
    form = name;
    for (const auto& [at, b] : PLACES) put(image + at, b);
    memset(near_block, 0xcc, NEAR);
    memset(runner, 0x90, 0x1000);
    // the find: the compared start (it saves eight registers and compares a byte of the game's), then our answer
    Bytes f = {0x48, 0x83, 0xec, 0x08, 0x48, 0xb8};
    add(f, word(uintptr_t(&game_find))), add(f, {0xff, 0xd0, 0x48, 0x83, 0xc4, 0x08}), add(f, POPS);
    put(image + FIND + 0x13, f);
    // the loader: the same, around its two other compared places
    f = {0x00, 0x00, 0x00, 0x48, 0xb8};
    add(f, word(uintptr_t(&game_load))), add(f, {0xff, 0xd0, 0x48, 0x81, 0xc4, 0x88, 0, 0, 0, 0xeb, 0x08});
    assert(0x10 + f.size() == 0x28);
    put(image + LOAD + 0x10, f), put(image + LOAD + 0x30, POPS);
    const uintptr_t dev = g_base + STORAGE;
    const uint32_t n = 10;
    memcpy(image + DEVICE, &dev, 8), memcpy(image + COUNT, &n, 4);
    known = {{GAMES, 0x99990}}, heap.clear(), lines.clear();
    finds = loads = hooked = 0;
    kept = 0;
    assert(!holds);
    iris_live::pool::g_mounts = 0, iris_live::pool::g_fault = false;
    figure::mage::pool::state = 0;
    settings(DEFAULT_INI);
#ifdef HAS_FRONT
    iris_live::pool::g_front = true;
#endif
}
const std::array<uint64_t, 5> CLOTH = {GAMES, IRIS, 0x3001, 0x3002, 0x3003};

// all three features on this game; `way` = how often the other mod's function may run (never for Modmee)
void works()
{
    std::string why;
    WANT(iris_live::pool::abi());
    WANT(iris_live::pool::mount(IRIS_FILE, IRIS, why) == 1, "%s", why.c_str());
    WANT(iris_live::pool::resolves(IRIS) && iris_live::pool::resolves(GAMES) && !iris_live::pool::resolves(0x4444));
    WANT(!iris_live::pool::g_fault && loads == 1);
    WANT(figure::mage::pool::abi() && figure::mage::pool::mount() && figure::mage::pool::ready());
    bool fault = false;
    WANT(figure::mage::pool::seh_find(figure::mage::pool::keys[1], fault) && !fault && loads == 2);
    WANT(garment::abi(why), "%s", why.c_str());
    WANT(garment::resolved(CLOTH, fault) == 2 && !fault);
    WANT(finds > 12 && !holds);
    WANT(!hooked, "- Modmee ran the other mod's function %d times", hooked);
}
// all three refused: nothing is loaded, no function at the changed place runs, the log names the place
void refused(uintptr_t at, const char* owner = nullptr, const char* advice = nullptr)
{
    char place[24];
    snprintf(place, sizeof place, "+%llx", (unsigned long long)at);
    std::string why;
    finds = hooked = 0;
    figure::mage::pool::state = 0;
    WANT(!iris_live::pool::abi());
    WANT(iris_live::pool::probe_site == at, "at +%llx", (unsigned long long)iris_live::pool::probe_site);
#ifdef HAS_FRONT
    if (owner) WANT(iris_live::probe_line().find(owner) != std::string::npos, "%s", iris_live::probe_line().c_str());
    if (advice) {
        const std::string f5 = iris_live::probe_advice("Eye colours");
        WANT(f5.rfind("Eye colours are off: ", 0) == 0 && f5.find(advice) != std::string::npos, "%s", f5.c_str());
        WANT(f5.find("some one") == std::string::npos && f5.find('/') == std::string::npos);
    }
#endif
    WANT(iris_live::pool::mount(IRIS_FILE, IRIS, why) == 0);
#ifdef HAS_FRONT
    WANT(why.find(place) != std::string::npos, "%s", why.c_str());
#endif
    lines.clear();
    WANT(!figure::mage::pool::abi() && !figure::mage::pool::mount() && !figure::mage::pool::ready());
    WANT(said("POOL: refused"));
#ifdef HAS_FRONT
    WANT(said(place) && (!owner || said(owner)), "%s", lines.empty() ? "" : lines.back().c_str());
    WANT(said("Imported characters are off: ") && (!advice || said(advice)));
#endif
    WANT(!garment::abi(why) && !why.empty());
    WANT(!loads && !finds && !hooked && !holds);
    WANT(iris_live::pool::g_mounts == 0);
}

int main(int argc, char** argv)
{
    assert(argc == 2);
    const int all = PROT_READ | PROT_WRITE | PROT_EXEC, how = MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE;
    constexpr size_t FULL = (size_t(IMAGE_SIZE_1021) + 0xffff) & ~size_t(0xffff);
    auto* m = static_cast<uint8_t*>(mmap(nullptr, FULL + 0x40000, all, how, -1, 0));
    if (m == MAP_FAILED) { puts("SKIP: no memory for code here"); return 1; }
    near_block = m, runner = m + 0x10000, image = m + 0x20000;
    g_base = uintptr_t(image);

    // the files: one name for a colour of the eyes; five, with their receipt, for an imported character
    files[IRIS_FILE] = {IRIS};
    const std::filesystem::path dir = argv[1];
    std::filesystem::create_directories(dir / "pack");
    figure::path32 = dir;
    INI = dir.parent_path().parent_path() / "modmee.ini";
    FIGURE_FILE = (dir / "pack" / "variants.ttpf").string();
    const uint64_t names[5] = {0x2001, 0x2002, 0x2003, 0x2004, 0x2005};
    memcpy(figure::mage::pool::keys, names, sizeof names);
    figure::mage::pool::kPath = FIGURE_FILE.c_str();
    files[FIGURE_FILE] = {names, names + 5};
    std::vector<uint8_t> bank(131072, 7);
    memcpy(bank.data(), "RDS5", 4), memcpy(bank.data() + 256, "ETPF", 4), memcpy(bank.data() + 352, names, sizeof names);
    uint32_t crc = ~0u;
    for (uint8_t c : bank) { crc ^= c; for (int j = 0; j < 8; ++j) crc = (crc >> 1) ^ (crc & 1 ? 0xedb88320u : 0); }
    std::ofstream(FIGURE_FILE, std::ios::binary).write(reinterpret_cast<const char*>(bank.data()), std::streamsize(bank.size()));
    std::ofstream(dir / "pack" / "verified.txt") << bank.size() << " " << ~crc << " CUSTOM MODEL ATLAS\n";
    std::ofstream(dir / "asked.txt") << "CUSTOM MODEL ATLAS\n";

    const uintptr_t theirs = uintptr_t(&mod_find);
    fresh("the game's own code");
    works();
    WANT(ask(GAMES) == 0x99990 && ask(THEIRS) == 0);
    fresh("Larp More Better 0.8.1's lock");
    runner_lock();
    works();
    fresh("an ordinary hook on the lock");
    lock_hook();
    works();
    fresh("... that ends nowhere");
    jump(image + LOCK, uintptr_t(near_block) + NEAR + 0x5000);
    WANT(!iris_live::pool::abi() && !figure::mage::pool::abi() && iris_live::pool::probe_site == LOCK);

#ifdef HAS_FRONT
    // whose hook it is: said once per start. (The address of the mod's function is not part of the check: here it lies in a file.)
    fresh("the note in the log");
    iris_live::note_front();
    WANT(lines.empty());
    hook(kMod + 0x1234);
    WANT(iris_live::pool::abi());
    for (int i = 0; i < 3; ++i) iris_live::note_front();
    WANT(lines.size() == 1 && said("+4f66ac0 (e9 ") && said("a jump into shops.asi") && !said("some one"), "%s", lines.empty() ? "" : lines[0].c_str());
#endif
    // the other mod's hook, alone and next to the runner's lock
    for (const bool with_lock : {false, true}) {
        fresh(with_lock ? "the other mod's hook and the runner's lock" : "the other mod's hook");
        hook(theirs);
        if (with_lock) runner_lock();
        WANT(ask(GAMES) == 0x99990 && ask(THEIRS) == 0x7e57000 && ask(5) == 0 && hooked == 3);  // (the hook works as the mod wants it)
        hooked = 0;
        works();
        WANT(ask(IRIS) && ask(figure::mage::pool::keys[4]) && hooked == 2);  // the game sees Modmee's pictures through the other mod
    }
    // set and taken away while the game runs
    fresh("the hook comes later");
    WANT(iris_live::pool::abi() && iris_live::pool::resolves(GAMES));
    hook(theirs);
    works();
    unhook();
    form = "the hook is gone again";
    bool fault = false;
    WANT(iris_live::pool::abi() && figure::mage::pool::abi() && iris_live::pool::resolves(IRIS) && figure::mage::pool::seh_find(names[0], fault) && !hooked);

    // ---- refused: jumps of any other form
    uint8_t* const fn = image + FIND;
    const char *ASI = "a jump into shops.asi", *TELL = "Start the game without shops.asi to use them.", *UNKNOWN = "the runner or another mod has changed";
    auto far_to = [](uintptr_t to) { Bytes b = FAR; add(b, word(to)); return b; };
    fresh("a jump to a relay that keeps nothing");
    put(block(), far_to(kMod + 0x1234));
    jump(fn, uintptr_t(block()));
    refused(FIND, ASI, TELL);
    fresh("a runner's own jump there");
    put(block(), far_to(kExe + 0x1234));
    jump(fn, uintptr_t(block()));
    refused(FIND, "a jump into runner.EXE", "the runner (runner.EXE) has changed");
    fresh("a jump straight into other code");
    jump(fn, uintptr_t(runner) + 0x80);
    refused(FIND, "a jump to memory of no file", UNKNOWN);
    fresh("a jump to nowhere");
    jump(fn, uintptr_t(near_block) + NEAR + 0x5000);
    refused(FIND, "a jump to memory of no file", UNKNOWN);
    fresh("a far jump");
    put(fn, far_to(kMod + 0x1234));
    refused(FIND, ASI, TELL);
    fresh("a runner's detour form: relay first, the original behind it, one cc");
    {
        Bytes b = far_to(kMod + 0x1234);
        add(b, Bytes(fn, fn + 6)), add(b, far_to(uintptr_t(fn) + 6));
        put(block(), b);
        jump(fn, uintptr_t(block()));
        fn[5] = 0xcc;
        refused(FIND, ASI, TELL);
        fn[5] = 0x55;  // (and with the game's own sixth byte)
        refused(FIND, ASI, TELL);
    }
    fresh("two hooks in a row");
    hook(theirs);
    {
        // the second hook finds a jump: it keeps that jump, not the game's code
        Bytes b = far_to(uintptr_t(block()) + 20);
        add(b, far_to(kMod + 0x1234));
        put(block() + 0x40, b);
        jump(fn, uintptr_t(block()) + 0x40 + 14);
        refused(FIND, ASI, TELL);
    }
    fresh("a hook that goes back elsewhere");
    for (const int off : {0, 5, 7, 8}) {
        hook(theirs);
        const uintptr_t back = uintptr_t(fn) + off;
        memcpy(block() + 12, &back, 8);
        refused(FIND, "a jump to memory of no file", UNKNOWN);
        unhook();
    }
    fresh("a kept block with one byte changed");
    int kept_bytes = 0;
    for (int i = 0; i < 26; ++i)  // (26 to 33 are the address of the other mod's function)
        for (const int bit : {0x01, 0x10, 0x80}) {
            hook(theirs);
            block()[i] ^= uint8_t(bit);
            WANT(!iris_live::pool::abi() && !figure::mage::pool::abi() && iris_live::pool::probe_site == FIND, "byte %d", i);
            ++kept_bytes;
            unhook();
        }
    fresh("a block across two pages");
    hook(theirs, near_block + 0x2000 - 16);
    refused(FIND, nullptr, UNKNOWN);
    fresh("a block at the end of the memory there");
    jump(fn, uintptr_t(near_block) + NEAR - 2);
    refused(FIND, nullptr, UNKNOWN);

    // ---- refused: a patch that is only half there
    for (int n = 1; n < 5; ++n) {
        fresh("a half-written patch");
        hook(theirs);
        put(fn + n, Bytes(PLACES.at(FIND).begin() + n, PLACES.at(FIND).begin() + 5));  // only the first n bytes are written
        WANT(!iris_live::pool::abi() && !figure::mage::pool::abi(), "%d bytes", n);
        refused(FIND);
        fresh("a half-written patch, the other end first");
        hook(theirs);
        put(fn, Bytes(PLACES.at(FIND).begin(), PLACES.at(FIND).begin() + n));
        refused(FIND);
    }
    // ---- refused: another build. Every compared byte of the eight places, without and with the hook
    int other = 0;
    for (const bool with : {false, true})
        for (const uintptr_t at : std::initializer_list<uintptr_t>{0x3bdd340, 0x3bdd36a, 0x3bdd4a0, FIND, 0x4f66acc, 0x1acd760, LOCK, 0x4d9dab0}) {
            const Bytes& own = PLACES.at(at);
            for (size_t i = with && at == FIND ? 5 : 0; i < own.size(); ++i) {
                fresh(with ? "another build with the hook" : "another build");
                if (with) hook(theirs);
                image[at + i] ^= 0x20;
                WANT(!iris_live::pool::abi() && !figure::mage::pool::abi(), "+%llx byte %zu", (unsigned long long)at, i);
                std::string why;
                WANT(iris_live::pool::mount(IRIS_FILE, IRIS, why) == 0 && !figure::mage::pool::mount() && !garment::abi(why) && !loads && !finds && !hooked);
                ++other;
            }
        }
    fresh("another build: other code from the first byte on");
    put(fn, Bytes(19, 0x90));
    refused(FIND, nullptr, UNKNOWN);
#ifdef HAS_FRONT
    WANT(iris_live::probe_line().find("jump") == std::string::npos);
    // ---- the mod's second hook (its versions from 1.2 on), at the game's search for models: that is the import's own business
    for (const bool with : {true, false}) {
        fresh(with ? "the hook and one at the search for models" : "a hook at the search for models alone");
        if (with) hook(theirs);
        put(block() + 0x80, far_to(kMod + 0x1234));
        jump(image + 0x257fe90, uintptr_t(block()) + 0x80);
        std::string why;
        WANT(iris_live::pool::mount(IRIS_FILE, IRIS, why) == 1 && garment::abi(why) && loads == 1, "%s", why.c_str());
        lines.clear();
        WANT(figure::mage::pool::mount() == !with && figure::mage::pool::ready() == !with && loads == (with ? 1 : 2) && !holds);
        WANT(said("POOL: refused - other code in the game's search for models at +257fe90 (e9 ") == with && said(ASI) == with);
        WANT(said("Imported characters are off: shops.asi has changed this part of the game") == with && said(TELL) == with);
    }
    // ---- the switch
    fresh("lookup_front=0");
    iris_live::pool::g_front = false, settings("lookup_front=0\n");
    works();
    fresh("lookup_front=0 with the hook");
    iris_live::pool::g_front = false, settings("lookup_front=0\n");
    hook(kMod + 0x1234);
    refused(FIND, ASI, TELL);
    iris_live::note_front();
    WANT(!said("stands in front"));
    // a character's module starts with its switch on and asks the editor's settings itself, by the editor's rules
    const struct { const char *name, *ini; bool on; } FILES[] = {
        {"a character: the settings as Modmee writes them", DEFAULT_INI, true},
        {"a character: lookup_front=0", "# a line\r\nenabled=1\r\nlookup_front=0\r\nglasses=1\r\n", false},
        {"a character: spaces around it", " \t lookup_front  =  0 \t\r\n", false},
        {"a character: the last line counts, no end of line", "lookup_front=1\nlookup_front=0", false},
        {"a character: another word", "lookup_front=maybe\n", false},
        {"a character: nothing behind it", "lookup_front=\n", false},
        {"a character: on again", "lookup_front=0\nlookup_front=on\n", true},
        {"a character: a comment and a similar name", "#lookup_front=0\r\n;lookup_front=0\r\n[lookup_front=0\r\nmy_lookup_front=0\r\nlookup_front\r\n", true},
        {"a character: settings of an older version", "enabled=1\n", true},
        {"a character: an empty file", "", true},
        {"a character: no file", nullptr, false}};
    for (const auto& t : FILES)
        for (const bool with : {true, false}) {
            fresh(t.name);
            settings(t.ini);
            if (t.ini) WANT(editor_reads() == t.on);
            if (with) hook(theirs);
            const bool ok = t.on || !with;  // (without a hook the switch changes nothing)
            WANT(figure::mage::pool::mount() == ok && figure::mage::pool::ready() == ok && loads == ok && !holds && !hooked);
            WANT(iris_live::pool::g_front == t.on && said("POOL: refused - other code in the game's pool loader at +4f66ac0 (e9 ") == !ok);
        }
#endif
    printf("%d checks, %d failed (%d changed bytes of the kept block, %d of the compared places)\n", checks, bad, kept_bytes, other);
    return bad != 0;
}
"""
flags = ["-DHAS_FRONT"] if new else []
with tempfile.TemporaryDirectory(prefix="modmee-pool-front-") as tmp:
    cpp = Path(tmp) / "t.cpp"
    exe = Path(tmp) / "t"
    cpp.write_text(code)
    subprocess.run(["clang++", "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-function", "-Wno-unused-const-variable", "-Wno-unused-parameter", "-Wno-int-to-pointer-cast",
                    "-Wno-format-zero-length", "-Wno-missing-field-initializers", "-fsanitize=address,undefined", "-fno-sanitize=function",
                    "-fno-sanitize-recover=undefined", *flags, str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe), str(Path(tmp) / "plugins/modmee_characters/0")], check=True, timeout=60)
print("pool front: PASS" + ("" if picture else " (a garment's picture: by the same calls, this tree has no garment_picture.inc)"))
