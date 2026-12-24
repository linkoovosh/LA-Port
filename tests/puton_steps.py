"""An imported garment goes on in short steps (0.42.3, import_steps=1), offline. No game data: list, files and hosts are made here.

Until 0.42.2 the tick that put a garment on read and checked its files, wrote or checked the copy of its picture, walked every
piece of the game's list and copied three model files: 49 to 80 ms in which the game stood still (measured 23 Dec 2026, run
062744). This runs the real add() with the real file and list code (local_garment.inc, garment_picture.inc, garment_ahead.inc)
on a list as long as the game's and counts, tick by tick, what the script thread does itself:
  - bytes of files it reads and writes (the system's own count for that thread),
  - pieces of the list it walks, and how long it holds the game's lock for it (24 ns a read, a cache miss each on average:
    the 12 to 15 ms of the log for 25,750 pieces).
The outcome has to be the same as before in every case: the same host, the same bytes in the live folder.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
src = root / 'source/src'


def cut(text, start, end, inclusive=True):
    i = text.index(start)
    j = text.index(end, i)
    return text[i:j + (len(end) if inclusive else 0)]


local = (src / 'local_garment.inc').read_text()
picture = (src / 'garment_picture.inc').read_text()
stream = (src / 'characters/trial_stream.inc').read_text()
wear = (src / 'wear.inc').read_text()
new = '#include "garment_ahead.inc"' in local
END = '\n}\n'

ai = cut(local, 'uint32_t joaat(const char* s)\n', END)
ai += cut(local, "// --- the kit's plan (additem.txt) ---", 'std::vector<Added> g_items;\n')
ai += 'std::string g_add_why;\n' + ('std::atomic<int> g_gen{0};\n' if new else 'int g_gen = 0;\n') + 'struct { int st = 0; } g_rm;\n'
ai += cut(local, 'Added* added(uint32_t kit)\n', END) + cut(local, 'std::filesystem::path plan_dir(', END) + cut(local, 'bool plan_read(', END)
ai += cut(local, 'struct Host {\n', 'const char* const LOD3[3] = {"", "+hi", "+lo"};\n')
ai += cut(local, 'std::vector<Host> hosts_in(' if new else 'void hosts_read(', END)
ai += (cut(local, 'void refs_item(', END) if new else '') + cut(local, 'bool refs_read(', END)
ai += 'bool slot_get(uint32_t str, uint32_t* handle, uint8_t* rsc) { *handle = 90000 + str, *rsc = 1; return true; }\n'
ai += cut(local, 'long long manifest_num(', END) + cut(local, 'bool joaat_set(', END) + cut(local, 'void host_back(', END)
if new:
    ai += cut(local, "// a kit's name: its folder's", '#include "garment_ahead.inc"', False) + (src / 'garment_ahead.inc').read_text()
ai += cut(local, '// one kit base (its file + +hi + +lo) onto one host', 'bool cat_in(', False)
ai += '''
bool cat_in(const PItem&, Added& a, std::string&) { a.in_cat = true, a.states = a.patched = 1; ++g_puts; return true; }
void list_in(Added&) {}
void known_add(const Added&) {}
uint64_t picture_of(uint32_t h) { return h; }
'''
ai += cut(local, '// f5_ok (INGAME-IMPORT', END + '\n// out of the sets of Lucia', False) + '\n}\n'

code = r'''
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "garment_studio/gs_picnote.hpp"
#if NEW
#include "core/file_lane.hpp"
#endif
namespace fs = std::filesystem;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++failed; } } while (0)
int failed = 0;
// ---- Windows, as far as the file code asks for it
FILE* _wfopen(const char* p, const wchar_t* mode) { return fopen(p, std::string(mode, mode + wcslen(mode)).c_str()); }
int _fseeki64(FILE* f, long long at, int from) { return fseeko(f, at, from); }
constexpr int TRUE = 1;
bool CopyFileW(const char* from, const char* to, int fail_if_there)
{
    if (fail_if_there && fs::exists(to)) return false;
    FILE* a = fopen(from, "rb");
    FILE* b = a ? fopen(to, "wb") : nullptr;
    char buf[65536];
    for (size_t n; b && (n = fread(buf, 1, sizeof buf, a)) > 0;) fwrite(buf, 1, n, b);
    if (a) fclose(a);
    if (b) fclose(b);
    return b != nullptr;
}
// what this thread read and wrote of files so far, as the system counts it
struct Bytes { long long read = 0, wrote = 0; };
Bytes bytes()
{
    char t[512] = {};
    FILE* f = fopen("/proc/thread-self/io", "r");
    if (!f) { printf("FAIL: no /proc/thread-self/io here\n"); exit(1); }
    const size_t n = fread(t, 1, sizeof t - 1, f);
    fclose(f);
    Bytes b;
    sscanf(t, "rchar: %lld\nwchar: %lld", &b.read, &b.wrote);
    b.read += 0 * n;
    return b;
}
// ---- the game's memory: every read counts
uintptr_t g_base = 0x7F0000000000ull;
long long g_reads = 0;
template <class T> bool rd(uintptr_t a, T& v)
{
    if (a < 0x10000) return false;
    ++g_reads;
    memcpy(&v, reinterpret_cast<const void*>(a), sizeof v);
    return true;
}
double g_now = 10;
double sim_ms() { return double(g_reads) * 24e-6; }
double wd_ms() { return sim_ms(); }
std::vector<std::string> g_log;
void logf(const char* f, ...)
{
    std::string s = f;
    for (size_t i; (i = s.find("%ls")) != std::string::npos;) s.replace(i, 3, "%s");  // (a path is a char string here)
    char b[900];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, s.c_str(), a);
    va_end(a);
    g_log.push_back(b);
}
bool logged(const char* s) { return std::any_of(g_log.begin(), g_log.end(), [&](const std::string& l) { return l.find(s) != std::string::npos; }); }
fs::path g_dir;
struct { bool additem = true, additem_host = true, additem_host_joaat = true, garment_picture = true, import_steps = true, one_budget = true; } g_cfg;
double tick_spent() { return 0; }  // (tests/long_ticks.py has the shared budget)
double tick_room(double want, double, bool) { return want; }
struct { bool open = false; } g_cc;
#if NEW
std::unique_ptr<modmee::FileLane> g_lane = std::make_unique<modmee::FileLane>();
#define g_prep (*g_lane)
#endif
std::string trim(std::string s)
{
    const auto a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
std::wstring ix_w(const std::string& s) { return std::wstring(s.begin(), s.end()); }
/*SLICE*/
// ---- the wardrobe, ready
constexpr uint32_t WD_BASE = 1;
constexpr int WD_N = 40;
const char* const WD_SHORT[WD_N] = {"tops"};
bool g_wd_slots_done = true, g_wd_extra_done = true;
std::vector<std::vector<uint32_t>> g_wd_kind_slots(40);
void wd_places_build(const WdSlice&) {}
void wd_extra_build(const WdSlice&) {}
int wd_kind_of(uint32_t) { return 5; }
bool wd_additive(int) { return true; }
const void* wd_find(uint32_t) { return nullptr; }
const void* wd_extra(uint32_t) { return nullptr; }
// ---- the file code both use
/*STREAM*/
namespace garment_name { struct Look { uint64_t picture = 0, normal = 0, material = 0, palette = 0; explicit operator bool() const { return picture != 0; } }; constexpr uint64_t PAINTED = 7; }
namespace iris_live {
std::string narrow(const fs::path& p) { return p.string(); }
namespace pool { bool g_fault = false; std::string streamer_name(const std::string& s) { return s; } }
}
namespace garment_picture {
using garment_name::Look;
constexpr uint64_t BLACK = 1, FLAT = 2, CLOTH = 3;
bool g_off = false;
std::string g_off_why;
int g_mounts = 0, g_tries = 0, g_seen = 0;
fs::path g_mounted;
std::string g_refuse;
bool latched(std::string&) { return false; }
bool abi(std::string&) { return true; }
void trying(const std::string&) { ++g_tries; }
void seen_on() { ++g_seen; }
bool known(uint32_t, uint64_t) { return true; }
/*FILE_IN*/
bool mount(const fs::path& f, const mgs::picnote::Note&, std::string& why)
{
    if (!g_refuse.empty()) return why = g_refuse, false;
    g_mounted = f, ++g_mounts;
    return true;
}
bool name_in(uint64_t, uint64_t, std::string&) { return true; }
/*READY*/
}
// ---- the streamer: a file is known by its name, the host list says how
namespace imp {
constexpr uint32_t BAD_STR = 0xFFFFFFFFu, BAD_TYPE = 1000, BAD_LOCAL = 0xFFFFFFFFu;
constexpr uint16_t BAD_RAW = 0xFFFF;
struct Meta { uint16_t raw = BAD_RAW; uint32_t type = BAD_TYPE, h32 = 0; uint64_t h64 = 0, size = 0; uint8_t rsc = 0; };
std::map<std::string, uint64_t> g_names;      // file stem -> the name the game knows it by
std::map<uint32_t, uint32_t> g_handles;       // slot -> handle
std::vector<std::string> g_binds;             // the files it was given, in order
std::string g_worn;                           // a host someone wears now
fs::path kit_dir() { return g_dir / "modmee_conv" / "kit"; }
bool build_ok(std::string&) { return true; }
uintptr_t raw_streamer(uintptr_t& vt) { vt = 1; return 1; }
bool seh_bind(uintptr_t, uintptr_t, const char* path, Meta* m)
{
    g_binds.push_back(path);
    const std::string stem = fs::path(path).stem().string();
    if (!fs::exists(path)) return true;
    m->raw = uint16_t(g_binds.size()), m->type = 5, m->h64 = g_names[stem], m->rsc = 1;
    return true;
}
bool seh_slot(uint32_t, uint32_t, uint64_t h64, uint32_t* local, uint32_t* str) { *local = 1, *str = uint32_t(h64 & 0xFFFFFF); return true; }
int seh_loaded(uint32_t str) { return !g_worn.empty() && (g_names[g_worn] & 0xFFFFFF) == str; }
bool seh_swap(uint32_t str, uint32_t raw, uint8_t) { g_handles[str] = raw; return true; }
/*IMP*/
}
namespace ai {
constexpr size_t ITEM = 0x58u, STATE = 0xB8u;
constexpr uintptr_t RVA_OBJ_A = 0x0655B740u, RVA_OBJ_C = 0x0655B780u;
int g_puts = 0;
// ---- the game's list
struct Cat { uintptr_t dense = 0; uint32_t cnt = 0; };
std::vector<uint8_t> g_dense;
bool cat_read(Cat& c) { c.dense = uintptr_t(g_dense.data()), c.cnt = uint32_t(g_dense.size() / ITEM); return true; }
int g_locked = 0;
long long g_lock_from = 0, g_lock_most = 0;  // reads while the game's lock was held, the longest hold
struct Lock {
    bool held = true;
    Lock() { if (!g_locked++) g_lock_from = g_reads; }
    ~Lock() { if (!--g_locked) g_lock_most = std::max(g_lock_most, g_reads - g_lock_from); }
};
/*AI*/
}
#if !NEW
namespace ai::ahead { bool want(const fs::path&, uint32_t) { return true; } void tick() {} void stop() {} }
#endif
// ------------------------------------------------------------------------------------------------ the small world
constexpr int PIECES = 25750, HOSTS = 74;
std::vector<std::unique_ptr<uint8_t[]>> g_mem;
uint8_t* mem(size_t n) { g_mem.push_back(std::make_unique<uint8_t[]>(n)); memset(g_mem.back().get(), 0, n); return g_mem.back().get(); }
template <class T> void put(uint8_t* at, T v) { memcpy(at, &v, sizeof v); }
uint64_t name_of(uint32_t i) { return 0xABC0000000ull + i; }
// one piece: two states with two drawable names each, one of them behind an object
void piece(uint8_t* at, uint32_t i, uint64_t drawable)
{
    uint8_t* states = mem(2 * ai::STATE);
    for (int k = 0; k < 2; ++k) {
        uint8_t* s = states + k * ai::STATE;
        uint8_t* map = mem(2 * 16);
        for (int e = 0; e < 2; ++e) {
            uint8_t* obj = mem(16);
            put(obj, g_base + (e ? ai::RVA_OBJ_A : ai::RVA_OBJ_C)), put(obj + 8, name_of(i % 3000 + 5000 * e));
            put(map + e * 16 + 8, uintptr_t(obj));
        }
        put(s + 0x08, drawable + k * 1000000), put(s + 0x30, uintptr_t(map)), put(s + 0x38, uint16_t(2));
    }
    put(at + 0x08, uint32_t(2)), put(at + 0x10, uintptr_t(states));
}
void write(const fs::path& p, const std::string& s) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << s; }
std::string slurp(const fs::path& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
std::string host_stem(int i) { char b[32]; snprintf(b, sizeof b, "cs_host_%03d", i); return b; }
uint64_t host_name(int i, int lod) { return 0x5500000000ull + i * 16 + lod; }
constexpr size_t MODEL[3] = {1500000, 2600000, 400000}, PICTURE = 1048576 + 512;
constexpr long long JOAAT_AT = 4096;
// a kit as Garment Studio makes it: the two texts, three model files, the picture with its note
struct Kit { fs::path dir; uint32_t item = 0; };
Kit kit(const std::string& name, char fill, bool with_picture = true)
{
    const uint32_t item = ai::joaat(("modmee_imp_" + name).c_str());
    const fs::path d = g_dir / "modmee_garments" / "saved" / name / ("additem-" + name);
    const std::string base = "modmee_imp_" + name;
    std::string plan = "item g1\nlabel " + name + "\n", man = "{";
    char b[400];
    snprintf(b, sizeof b, "kit %08x %s\ndonor 11223344\nsex 1\n", item, base.c_str());
    plan += b;
    for (int i = 0; i < 3; ++i) {
        const std::string stem = base + ai::LOD3[i];
        std::string f(MODEL[i] + fill, fill);
        memcpy(f.data(), "RSC8\x01\x1F", 6);
        const uint32_t j = ai::joaat(base.c_str());
        memcpy(f.data() + JOAAT_AT, &j, 4);
        write(d / (stem + ".zdd"), f);
        snprintf(b, sizeof b, "file %s.zdd %zu\n", stem.c_str(), f.size());
        plan += b;
        snprintf(b, sizeof b, "%s\"%s\": {\"bytes\": %zu, \"joaat_at\": %lld}", i ? ", " : "", stem.c_str(), f.size(), JOAAT_AT);
        man += b;
    }
    plan += "map 0000000000000001 " + base + " 0000000000000002\nend\n";
    write(d / "additem.txt", plan), write(d / "manifest.txt", man + "}");
    if (with_picture) {
        std::vector<uint8_t> p(PICTURE, uint8_t(fill));
        memcpy(p.data(), "RDS5", 4), memcpy(p.data() + 256, "ETPF", 4);
        std::array<uint64_t, 5> keys{};
        for (size_t i = 0; i < 5; ++i) keys[i] = (uint64_t(item) << 16) + uint64_t(fill) * 8 + i;  // (a new picture has new names)
        memcpy(p.data() + 352, keys.data(), sizeof keys);
        write(d / "picture.ttpf", std::string(p.begin(), p.end()));
        write(d / "picture.txt", mgs::picnote::text(mgs::picnote::of(p, keys, 4)));
    }
    return {d, item};
}
void world(const fs::path& at)
{
    g_dir = at;
    fs::remove_all(at);
    std::string hosts;
    imp::g_names.clear();
    for (int i = 0; i < HOSTS; ++i) {
        char b[200];
        // the first 40 are for the other body
        snprintf(b, sizeof b, "host %d %s %016llx %016llx %016llx\n", i < 40 ? 2 : 1, host_stem(i).c_str(), (unsigned long long)host_name(i, 0),
                 (unsigned long long)host_name(i, 1), (unsigned long long)host_name(i, 2));
        hosts += b;
        for (int l = 0; l < 3; ++l) imp::g_names[host_stem(i) + ai::LOD3[l]] = host_name(i, l);
    }
    write(at / "modmee_core" / "additem-hosts.txt", hosts);
    static bool list_made = false;
    if (!list_made) {
        ai::g_dense.assign(size_t(PIECES) * ai::ITEM, 0);
        for (int i = 0; i < PIECES; ++i) piece(ai::g_dense.data() + size_t(i) * ai::ITEM, i, name_of(i % 1700 + 20000));
        list_made = true;
    } else
        ai::g_dense.resize(size_t(PIECES) * ai::ITEM);
    piece(ai::g_dense.data() + 100 * ai::ITEM, 100, host_name(40, 0));  // a piece of the game's points at the first host that would do
    piece(ai::g_dense.data() + 200 * ai::ITEM, 200, name_of(1));
    ai::g_items.clear(), ai::g_host_used.clear(), ai::g_host_wait.clear(), ai::g_gen = 0, ai::g_add_why.clear(), ai::g_puts = 0;
    imp::g_handles.clear(), imp::g_binds.clear(), imp::g_worn.clear(), g_log.clear();
    garment_picture::g_mounts = 0, garment_picture::g_refuse.clear();
    g_cfg = {};
    ai::ahead::stop();
}
// ---- one tick of the script thread, counted
struct Tick { long long read = 0, wrote = 0; double ms = 0, lock_ms = 0; };
struct Run { Tick most, last; int ticks = 0; bool on = false; };
template <class F> Tick tick(Run& r, F&& f)
{
    g_now += 0.02;
    const Bytes own = bytes(), a = bytes();  // (what asking costs)
    const long long reads = g_reads;
    ai::g_lock_most = 0;
    ai::ahead::tick();
    f();
    const Bytes b = bytes();
    Tick t{b.read - a.read - (a.read - own.read), b.wrote - a.wrote, double(g_reads - reads) * 24e-6, double(ai::g_lock_most) * 24e-6};
    r.most.read = std::max(r.most.read, t.read), r.most.wrote = std::max(r.most.wrote, t.wrote);
    r.most.ms = std::max(r.most.ms, t.ms), r.most.lock_ms = std::max(r.most.lock_ms, t.lock_ms);
    r.last = t, ++r.ticks;
    return t;
}
// from the press of Wear to the garment in the list: asked every tick, F5 closes after a second at the earliest
Run wear(const Kit& k, const std::function<void()>& before_use = {})
{
    Run r;
    bool ready = false;
    for (int i = 0; i < 1000 && !(ready && i >= 50); ++i) {
        tick(r, [&] { ready = ai::ahead::want(k.dir, k.item); });
        std::this_thread::sleep_for(std::chrono::milliseconds(ready ? 0 : 2));
    }
    if (before_use) before_use();
    tick(r, [&] {
        if (ai::ahead::want(k.dir, k.item)) ai::add(k.dir.string(), 0, false);
    });
    const ai::Added* a = ai::added(k.item);
    r.on = a && a->in_cat;
    return r;
}
// the live folder of a piece holds the kit's files under the host's names, their base name the host's
bool live_right(const Kit& k, const std::string& host)
{
    const ai::Added* a = ai::added(k.item);
    if (!a || a->host_of.size() != 1 || a->held.size() != 3 || a->host_of[0].find("-> " + host) == std::string::npos) return false;
    const std::string base = a->host_of[0].substr(0, a->host_of[0].find(" ->"));
    for (const char* lod : ai::LOD3) {
        std::string want = slurp(k.dir / (base + lod + ".zdd"));
        const uint32_t j = ai::joaat(host.c_str());
        memcpy(want.data() + JOAAT_AT, &j, 4);
        if (want.empty() || slurp(a->live / (host + lod + ".zdd")) != want) return false;
    }
    return true;
}
int live_folders()
{
    int n = 0;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(g_dir / "modmee_garments" / "live", ec)) n += e.is_directory() && e.path().filename() != "pictures";
    return n;
}
#if NEW
void lane_done() { g_lane->wait(); }
#else
void lane_done() {}
#endif
int main(int, char** v)
{
    const fs::path at = v[1];
    const long long all = MODEL[0] + MODEL[1] + MODEL[2] + 3 * 'a';
    {   // 1. the plain case
        world(at);
        const auto k = kit("shirt", 'a');
        const Run r = wear(k);
        printf("one garment: the most of one tick: %.2f MB read, %.2f MB written, %.2f ms of reading the list, the game's lock held %.2f ms; %d ticks from the press\n",
               r.most.read / 1e6, r.most.wrote / 1e6, r.most.ms, r.most.lock_ms, r.ticks);
        CHECK(r.on);
        CHECK(live_right(k, host_stem(41)));  // (40 is in use by a piece of the game's, 0 to 39 are the other body's)
        CHECK(garment_picture::g_mounts == 1 && slurp(garment_picture::g_mounted) == slurp(k.dir / "picture.ttpf"));
        CHECK(live_folders() == 1);
        // the claim: no file work on the script thread beyond a look into a folder, the list in slices of a millisecond
        CHECK(r.most.read < 4096 && r.most.wrote < 4096);
        CHECK(r.most.ms < 2.5 && r.most.lock_ms < 1.3);
        CHECK(all > 4000000);
    }
#if NEW
    {   // 2. someone wears the host by the time: the next one serves, its files are copied then
        world(at);
        const auto k = kit("coat", 'b');
        const Run r = wear(k, [] { imp::g_worn = host_stem(41); });
        CHECK(r.on && live_right(k, host_stem(42)));
        CHECK(logged("made ready beside the game") && logged("not taken for"));
    }
    {   // 3. the list changed since: a piece names the host now (a new one, and one with other states)
        for (int how = 0; how < 2; ++how) {
            world(at);
            const auto k = kit("vest", 'c');
            const Run r = wear(k, [&] {
                if (how) ai::g_dense.resize(ai::g_dense.size() + ai::ITEM);
                piece(ai::g_dense.data() + (how ? size_t(PIECES) : 777) * ai::ITEM, 777, host_name(41, 0));
            });
            CHECK(r.on && live_right(k, host_stem(42)));
            CHECK(logged("(1 read again)"));
            piece(ai::g_dense.data() + 777 * ai::ITEM, 777, name_of(20777));
        }
    }
    {   // 4. saved again in between: the new files are the ones that count, the first copies go
        world(at);
        const auto k = kit("hat", 'd');
        const Run r = wear(k, [&] { kit("hat", 'e'); });
        CHECK(r.on && live_right(k, host_stem(41)));
        lane_done();
        CHECK(live_folders() == 1);
    }
    {   // 5. two in one visit: each its own host, both made ready
        world(at);
        const auto k1 = kit("one", 'f'), k2 = kit("two", 'g');
        Run r;
        bool a = false, b = false;
        for (int i = 0; i < 1000 && !(a && b); ++i) {
            tick(r, [&] { a = ai::ahead::want(k1.dir, k1.item), b = ai::ahead::want(k2.dir, k2.item); });
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        CHECK(r.most.ms < 1.3);  // (one slice a tick for both)
        tick(r, [&] { ai::add(k2.dir.string(), 0, false); });  // (the second one first)
        tick(r, [&] { ai::add(k1.dir.string(), 0, false); });
        CHECK(live_right(k1, host_stem(41)) && live_right(k2, host_stem(42)));
        CHECK(r.most.read < 4096 && r.most.wrote < 4096 && live_folders() == 2);
    }
    {   // 6. nobody wears it after all: a minute later its folder is gone; the same at the end
        world(at);
        const auto k = kit("scarf", 'h');
        Run r;
        for (int i = 0; i < 1000 && !ai::ahead::want(k.dir, k.item); ++i) {
            tick(r, [] {});
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        CHECK(live_folders() == 1 && !ai::ahead::g_names.seen.empty());
        g_now += 61;
        tick(r, [] {});
        tick(r, [] {});
        lane_done();
        CHECK(live_folders() == 0 && ai::ahead::g_kits.empty() && ai::ahead::g_names.seen.empty());
        for (int i = 0; i < 1000 && !ai::ahead::want(k.dir, k.item); ++i) {
            tick(r, [] {});
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        CHECK(live_folders() == 1);
        lane_done();
        ai::ahead::stop();
        CHECK(live_folders() == 0);
    }
    {   // 7. a kit with a damaged picture: said as before, nothing of the list touched; and it goes on without a picture
        world(at);
        const auto k = kit("sock", 'i');
        write(k.dir / "picture.ttpf", std::string(PICTURE, 'x'));
        const Run r = wear(k);
        CHECK(!r.on && ai::g_puts == 0 && ai::g_add_why.find("picture.ttpf: it is not a picture file") == 0);
        const auto plain = kit("sock1", 'i', false);
        CHECK(wear(plain).on && live_right(plain, host_stem(41)));
        const auto cut_off = kit("sock2", 'j', false);
        write(cut_off.dir / "modmee_imp_sock2+lo.zdd", "RSC8");
        CHECK(!wear(cut_off).on && ai::g_add_why == "modmee_imp_sock2+lo.zdd: cannot be read");
        lane_done();
        CHECK(live_folders() == 1);
    }
    {   // 8. it is in the list already (Wear again): only its picture is looked at beforehand
        world(at);
        const auto k = kit("belt", 'k');
        CHECK(wear(k).on);
        Run r;
        for (int i = 0; i < 1000 && !ai::ahead::want(k.dir, k.item); ++i) {
            tick(r, [] {});
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        const auto* p = ai::ahead::picture(k.dir);
        CHECK(p && p->ok && p->file.filename() == mgs::hex64((uint64_t(k.item) << 16) + 'k' * 8 + 4) + ".ttpf");
        CHECK(live_folders() == 1 && r.most.ms == 0);
    }
    {   // 9. switched off, and without a thread: at once, as in 0.42.2
        world(at);
        g_cfg.import_steps = false;
        const auto k = kit("cap", 'l');
        CHECK(ai::ahead::want(k.dir, k.item) && ai::ahead::g_kits.empty());
        Run r;
        tick(r, [&] { ai::add(k.dir.string(), 0, false); });
        CHECK(live_right(k, host_stem(41)) && r.most.read > 4000000);
        world(at);
        g_lane->stop();
        const auto k2 = kit("cap2", 'm');
        CHECK(ai::ahead::want(k2.dir, k2.item) && ai::ahead::g_kits.empty());
        tick(r, [&] { ai::add(k2.dir.string(), 0, false); });
        CHECK(live_right(k2, host_stem(41)));
    }
#endif
    printf(failed ? "%d failed\n" : "all as expected\n", failed);
    return failed != 0;
}
'''
code = code.replace('/*SLICE*/', cut(wear, 'struct WdSlice {', '};\n'))
code = code.replace('/*STREAM*/', cut(stream, 'std::vector<std::string> sc_split(', END) + cut(stream, 'std::string sc_read_file(', END))
code = code.replace('/*IMP*/', cut(stream, 'long long manifest_bytes(', END) + cut(stream, 'std::string lower(std::string s)', END))
code = code.replace('/*FILE_IN*/', cut(picture, 'std::filesystem::path folder()', '// ---- the pool\n', False))
code = code.replace('/*READY*/', cut(picture, "// ---- all of it. donors: the picture the donor's item names.", '}  // namespace garment_picture', False))
code = code.replace('/*AI*/', ai)

with TemporaryDirectory() as t:
    t = Path(t)
    (t / 'main.cpp').write_text(code)
    flags = ['clang++', '-std=c++20', '-O1', '-g', '-I', str(src), '-DNEW=%d' % new, '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
             '-Wall', '-Wextra', '-Wno-unused-function', '-pthread']
    subprocess.run(flags + [str(t / 'main.cpp'), '-o', str(t / 'puton')], check=True)
    r = subprocess.run([str(t / 'puton'), str(t / 'world')], capture_output=True, text=True, timeout=300)
    print(r.stdout + r.stderr[-3000:], end='')
    if r.returncode:
        sys.exit(1)
print('puton_steps: ok')
