"""Eye colours when other code stands in front of the game's locked texture lookup (#104).

One player's log has "IRIS: layout check failed at texture lookup +4f66960" from the start on in which he had changed a
setting of his runner; two starts earlier that day passed. Modmee needs that function only to find one texture's entry
while the pools stay as they are. This compiles the real checks and warm()/unwarm() from iris_live.inc against a small
fake of the game: the code bytes the checks read, the find, the lock and the reference counter.

- the game's own form and the runner's thread-storage form: the game's function is called, as before;
- anything else there: that code is never called, the game's find runs inside the pool-change lock, the lock is given
  back, the entry gets its reference and gives it back;
- lock not to be had, or any other changed place: no entry, nothing called;
- iris_own_lookup=0: refused, as in 0.41.2.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
live = (root / "source/src/iris_live.inc").read_text()


def part(start, end):
    a = live.index(start)
    return live[a:live.index(end, a)]


lock = part("struct Lock {", "struct Cat {")
pool = part("uintptr_t probe_site=", "int seh_load(")
probe = part("// What stands where a layout check stopped", "// Streaming and full-resolution") if "std::string probe_text()" in live else ""
tex = part("namespace tex {", "// R7: the streamer asks")

fixture = r"""
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>
#undef __try
#define __try if (true)
#define __except(x) else if (false)
#define EXCEPTION_EXECUTE_HANDLER 1
using DWORD = uint32_t; using HMODULE = void*; using LPCWSTR = const wchar_t*;
constexpr DWORD GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS = 4, GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT = 2;
constexpr uintptr_t kGame = 0x7FF640000000, kMod = 0x7FFA10000000, kRelay = kGame - 0x20000;
bool GetModuleHandleExW(DWORD, LPCWSTR a, HMODULE* m) {
    const auto p = reinterpret_cast<uintptr_t>(a);
    *m = p >= kMod && p < kMod + 0x100000 ? reinterpret_cast<void*>(kMod) : nullptr;
    return *m;
}
DWORD GetModuleFileNameW(HMODULE, wchar_t* w, DWORD n) {
    const std::wstring s = L"/games/some one/textures.dll";
    if (s.size() >= n) return 0;
    wcscpy(w, s.c_str());
    return DWORD(s.size());
}
std::vector<std::string> lines;
void logf(const char* f, ...) {
    char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    lines.push_back(b);
}
struct Cfg { bool iris_own_lookup = true, iris_find_folder = true; } g_cfg;

// ---- the game: code bytes per address, and what its functions do
std::map<uintptr_t, std::vector<uint8_t>> code;
int locked_calls, find_calls, adds, releases, holds, takes, find_outside;
bool lock_free = true, lock_ok = true;
constexpr uintptr_t ENTRY = 0x1234560;
constexpr uint64_t KEY = 0xf1;
extern "C" uintptr_t game_find_locked(uint64_t k) { ++locked_calls; return k == KEY ? ENTRY : 0; }
extern "C" uintptr_t game_find(uint64_t k) { ++find_calls; if (!holds) ++find_outside; return k == KEY ? ENTRY : 0; }
extern "C" void game_addref(uintptr_t e, uint32_t n) { assert(e == ENTRY && n == 1); ++adds; }
extern "C" void game_release(uintptr_t e, uint32_t n) { assert(e == ENTRY && n == 1); ++releases; }
constexpr uintptr_t FIND = 0x4f66ac0, LOCKED = 0x4f66960, ADDREF = 0xe9be0, RELEASE = 0x108700;
uintptr_t game_at(uintptr_t rva) {
    switch (rva) {
    case FIND: return reinterpret_cast<uintptr_t>(&game_find);
    case LOCKED: return reinterpret_cast<uintptr_t>(&game_find_locked);
    case ADDREF: return reinterpret_cast<uintptr_t>(&game_addref);
    case RELEASE: return reinterpret_cast<uintptr_t>(&game_release);
    }
    return kGame + rva;
}
#define IRIS_AT(x) game_at(x)
bool safe_read(uintptr_t p, void* out, size_t n) {
    for (uintptr_t f : {FIND, LOCKED, ADDREF, RELEASE})
        if (p == game_at(f)) p = kGame + f;
    auto it = code.upper_bound(p);
    if (it == code.begin()) return false;
    --it;
    const size_t off = p - it->first;
    if (off > it->second.size() || n > it->second.size() - off) return false;
    memcpy(out, it->second.data() + off, n);
    return true;
}
template <class T> bool rd(uintptr_t p, T& v) { return safe_read(p, &v, sizeof v); }
constexpr int S_LOCK_ENTER = 0;
bool site_ok(int) { return lock_ok; }
bool seh_lock(uintptr_t a, bool take) {
    assert(a == kGame + 0x98cc238);
    if (!take) { assert(holds > 0); --holds; return true; }
    if (!lock_free) return false;
    ++holds, ++takes;
    return true;
}
namespace cat {
constexpr uintptr_t RVA_LOCK_FN = 0x100, RVA_UNLOCK_FN = 0x200;
""" + lock + r"""}
std::string utf8(const std::filesystem::path& p) { return p.string(); }
namespace pool {
constexpr uintptr_t RVA_LOAD = 0x3bdd340, RVA_FIND = 0x4f66ac0, RVA_CHANGE_LOCK = 0x98cc238;
bool g_fault = false;
""" + pool + "}\n" + probe + tex + r"""}

using Bytes = std::vector<uint8_t>;
const Bytes stock = {0x56, 0x48, 0x83, 0xec, 0x20, 0x65, 0x48, 0x8b, 0x04, 0x25, 0x58, 0, 0, 0, 0x48, 0x89, 0xce};
const Bytes helper = {0x56, 0x48, 0x83, 0xec, 0x20, 0xe8, 0x11, 0x22, 0x33, 0x44, 0x0f, 0x1f, 0x40, 0x00, 0x48, 0x89, 0xce};
Bytes jump5(uintptr_t to) {  // a hook's jump over the two first instructions (exactly five bytes)
    Bytes b = stock;
    const int32_t rel = int32_t(int64_t(to) - int64_t(game_at(LOCKED) + 5));
    b[0] = 0xe9;
    memcpy(b.data() + 1, &rel, 4);
    return b;
}
Bytes jump14(uintptr_t to) {
    Bytes b = {0xff, 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x48, 0x89, 0xce};
    memcpy(b.data() + 6, &to, 8);
    return b;
}
void game(const Bytes& locked) {
    code.clear(); lines.clear();
    pool::g_fault = false;
#ifdef HAS_OWN
    tex::g_own_lookup = false;
#endif
    lock_free = lock_ok = true;
    auto put = [](uintptr_t rva, Bytes b) { b.resize(b.size() + 32); code[kGame + rva] = b; };
    put(0x3bdd340, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xec, 0x88});
    put(FIND, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x80, 0x3d, 0x45, 0x74, 0x33, 0x04, 0x00});
    put(0x1acd760, {0x56, 0x53, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89, 0xce, 0x48, 0x8d, 0x0d, 0xc8, 0xea, 0xdf, 0x07});
    put(cat::RVA_UNLOCK_FN, {0x48, 0x8b, 0x01, 0xff, 0x49, 0x10, 0x75, 0x2a});
    put(0x3bdd4a0, {0x48, 0x8b, 0x1d, 0xc1, 0x0b, 0x06, 0x06});
    put(0x3bdd36a, {0x8b, 0x05, 0x90, 0xfb, 0x6b, 0x05});
    put(ADDREF, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89, 0xcb});
    put(RELEASE, {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xcf, 0x48, 0x8d, 0x0d});
    put(0x4dab9b0, {0x31, 0xc0, 0x81, 0xf9, 0x00, 0x00, 0x00, 0x20, 0x72, 0x57});
    put(0x4dab9ef, {0x48, 0x8b, 0x15, 0x12, 0x27, 0xe9, 0x04, 0x0f, 0xb7, 0x44, 0xc8, 0x06, 0xc1, 0xe0, 0x04, 0x8b, 0x4c, 0x02, 0x0c, 0x0f, 0xb6, 0x44, 0x02, 0x0e});
    put(0x513fe6c, {0xe8, 0x6f, 0x9d, 0xfa, 0xfa});
    if (!locked.empty()) code[kGame + LOCKED] = locked;
}
void zero() { locked_calls = find_calls = adds = releases = takes = find_outside = 0; assert(!holds); }
int bad, checks;
void want(bool ok, const char* what) { ++checks; if (!ok) { ++bad; printf("FAIL: %s\n", what); } }
// one eye texture referenced and given back
int round(uintptr_t& entry) { const int r = tex::warm(KEY, entry); if (r == 1) tex::unwarm(entry); return r; }

int main() {
    uintptr_t e = 0;
    for (const Bytes& form : {stock, helper}) {
        game(form); zero();
        want(pool::abi() && tex::abi(), "the game's own form and the runner's thread-storage form pass");
        want(round(e) == 1 && e == ENTRY && locked_calls == 1 && find_calls == 0 && takes == 0 && adds == 1 && releases == 1,
             "with them the game's own locked lookup is used, as before");
        want(lines.empty(), "and nothing is said");
    }
    const uintptr_t hook = kMod + 0x4321;
    code[kRelay] = {};
    struct Case { const char* name; Bytes bytes; } cases[] = {
        {"a five-byte jump", jump5(kRelay)}, {"a far jump", jump14(hook)}, {"other bytes", Bytes(17, 0x90)},
        {"a break point", Bytes(17, 0xcc)}};
    for (const Case& c : cases) {
        game(c.bytes); zero();
        Bytes relay = jump14(hook);
        code[game_at(LOCKED) + 5 + int64_t(int32_t(int64_t(kRelay) - int64_t(game_at(LOCKED) + 5)))] = relay;  // (where jump5 ends)
        std::string name = c.name;
        want(tex::abi(), (name + " there no longer refuses the eye colours").c_str());
        want(round(e) == 1 && e == ENTRY && adds == 1 && releases == 1, (name + ": the texture gets its reference and gives it back").c_str());
        want(locked_calls == 0, (name + ": what stands there is never called").c_str());
        want(find_calls == 1 && find_outside == 0 && takes == 1 && holds == 0, (name + ": the game's find runs inside the lock, once").c_str());
        for (int i = 0; i < 50; ++i) tex::abi();
        want(lines.size() == 1 && lines[0].find("+4f66960") != std::string::npos, (name + ": said once, with the place").c_str());
        want(tex::warm(KEY + 1, e) == 0 && !e && holds == 0 && adds == 1, (name + ": an unknown texture gives no entry").c_str());
        lock_free = false; zero();
        want(tex::warm(KEY, e) == 0 && !e && !find_calls && !adds, (name + ": without the lock nothing is looked up").c_str());
        lock_free = true; lock_ok = false; zero();
        want(tex::warm(KEY, e) == 0 && !e && !takes && !find_calls && !adds, (name + ": with a foreign lock function nothing is called").c_str());
        lock_ok = true;
        g_cfg.iris_own_lookup = false; zero();
        want(!tex::abi() && pool::probe_site == LOCKED && tex::warm(KEY, e) == 0 && !locked_calls && !find_calls && !adds,
             (name + ": iris_own_lookup=0 refuses it, as 0.41.2").c_str());
        g_cfg.iris_own_lookup = true;
        for (uintptr_t other : {ADDREF, RELEASE, uintptr_t(0x4dab9b0), uintptr_t(0x4dab9ef), uintptr_t(0x513fe6c)}) {
            game(c.bytes); zero();
            code[kGame + other][0] ^= 1;
            want(!tex::abi() && tex::warm(KEY, e) == 0 && !find_calls && !adds, (name + ": every other changed place still refuses").c_str());
        }
        for (uintptr_t other : {FIND, uintptr_t(0x3bdd340), uintptr_t(0x1acd760), cat::RVA_UNLOCK_FN}) {
            game(c.bytes); zero();
            code[kGame + other][0] ^= 1;
            want(!pool::abi() && tex::warm(KEY, e) == 0 && !takes && !find_calls && !adds, (name + ": a changed find, loader or lock is never used").c_str());
        }
    }
#ifdef HAS_PROBE
    game(jump14(hook));
    tex::abi();
    want(lines.size() == 1 && lines[0].find("ff 25 00 00 00 00") != std::string::npos && lines[0].find("a jump into textures.dll") != std::string::npos &&
             lines[0].find("some one") == std::string::npos,
         "the log names the bytes and the file the jump ends in, without its folder");
    game(jump14(kGame - 0x500000));
    tex::abi();
    want(lines.size() == 1 && lines[0].find("a jump to memory of no file") != std::string::npos, "or that no file owns the place");
    pool::probe_site = 0x7777;
    want(probe_text() == "not readable", "a place that cannot be read is named so");
#endif
    game({}); zero();
    want(!tex::abi() && tex::warm(KEY, e) == 0 && !locked_calls && !find_calls && !adds, "a place that cannot be read refuses");
    printf("%d checks, %d failed\n", checks, bad);
    return bad != 0;
}
"""
flags = (["-DHAS_PROBE"] if probe else []) + (["-DHAS_OWN"] if "bool g_own_lookup" in tex else [])
with tempfile.TemporaryDirectory(prefix="modmee-iris-lookup-") as tmp:
    cpp = Path(tmp) / "t.cpp"
    exe = Path(tmp) / "t"
    cpp.write_text(fixture)
    subprocess.run(["clang++", "-std=c++20", "-O1", "-Wall", "-Wextra", "-Wno-unused-function", "-Wno-unused-variable", "-Wno-unused-parameter",
                    "-fsanitize=address,undefined", "-fno-sanitize=function", "-fno-sanitize-recover=undefined", *flags, str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True, timeout=60)
print("iris lookup: PASS")
