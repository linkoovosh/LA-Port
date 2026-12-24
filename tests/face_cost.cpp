// The face sliders' step with F5 closed, over a simulated game memory: which reads fault, how much is read, when the whole
// memory is searched, and whether the face stays on. The real search, body walk, routing and slider code run.
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using DWORD = uint32_t;
using SIZE_T = size_t;
using HANDLE = void*;
#define WINAPI
#define __stdcall
#define __fastcall
union LARGE_INTEGER { long long QuadPart; };
struct MEMORY_BASIC_INFORMATION { void *BaseAddress, *AllocationBase; SIZE_T RegionSize; DWORD State, Type, Protect; };
constexpr DWORD MEM_COMMIT = 0x1000, MEM_RESERVE = 0x2000, MEM_FREE = 0x10000, MEM_PRIVATE = 0x20000, MEM_IMAGE = 0x1000000, PAGE_NOACCESS = 1, PAGE_READWRITE = 4,
                PAGE_EXECUTE = 16, PAGE_EXECUTE_READ = 32, PAGE_EXECUTE_READWRITE = 64, PAGE_EXECUTE_WRITECOPY = 128, PAGE_GUARD = 256, INFINITE = ~0u;
constexpr int THREAD_PRIORITY_BELOW_NORMAL = -1, MAX_PATH = 260, VISE_LOG_INFO = 1;

// ---- the simulated memory
struct Fault {};
struct Region { uintptr_t hi, alloc; bool commit; };
std::map<uintptr_t, Region> regions;
std::unordered_map<uintptr_t, std::unique_ptr<std::array<uint8_t, 4096>>> ram;
constexpr uintptr_t SIM_LO = 0x100000000, SIM_HI = 0x5000000000;
struct Count { long reads = 0, faults = 0, queries = 0; } game, worker;
bool in_worker = false;
Count& now() { return in_worker ? worker : game; }
double g_now = 1;
uintptr_t next_region(uintptr_t a) { auto it = regions.upper_bound(a); return it == regions.end() ? 0 : it->first; }
const Region* region_of(uintptr_t a, uintptr_t& lo)
{
    auto it = regions.upper_bound(a);
    if (it == regions.begin()) return nullptr;
    --it;
    lo = it->first;
    return a < it->second.hi ? &it->second : nullptr;
}
bool there(uintptr_t a, size_t n)
{
    for (uintptr_t p = a, lo; p < a + n; p = region_of(p, lo)->hi) {
        const Region* r = region_of(p, lo);
        if (!r || !r->commit) return false;
    }
    return true;
}
void copy_out(void* dst, uintptr_t src, size_t n)
{
    auto* d = static_cast<uint8_t*>(dst);
    while (n) {
        const size_t off = src & 4095, k = std::min(n, 4096 - off);
        const auto it = ram.find(src >> 12);
        if (it == ram.end()) std::memset(d, 0, k);
        else std::memcpy(d, it->second->data() + off, k);
        d += k, src += k, n -= k;
    }
}
void copy_in(uintptr_t dst, const void* src, size_t n)
{
    auto* s = static_cast<const uint8_t*>(src);
    while (n) {
        const size_t off = dst & 4095, k = std::min(n, 4096 - off);
        auto& page = ram[dst >> 12];
        if (!page) page = std::make_unique<std::array<uint8_t, 4096>>(), page->fill(0);
        std::memcpy(page->data() + off, s, k);
        s += k, dst += k, n -= k;
    }
}
bool sim(uintptr_t a) { return a >= SIM_LO && a < SIM_HI; }
void* sim_memcpy(void* dst, const void* src, size_t n)
{
    const auto d = reinterpret_cast<uintptr_t>(dst), s = reinterpret_cast<uintptr_t>(src);
    if (sim(s) || (sim(d) && !there(d, n))) {
        ++now().reads;
        if (!there(sim(s) ? s : d, n)) {
            ++now().faults;  // an access violation: the runner's handler sees it before our __except does
            throw Fault{};
        }
    }
    if (sim(s)) copy_out(dst, s, n);
    else if (sim(d)) copy_in(d, src, n);
    else std::memcpy(dst, src, n);
    return dst;
}
int ReadProcessMemory(HANDLE, const void* at, void* dst, SIZE_T n, SIZE_T* got)
{
    ++now().reads;
    const auto a = reinterpret_cast<uintptr_t>(at);
    *got = 0;
    if (!sim(a) || !there(a, n)) return 0;
    copy_out(dst, a, n);
    *got = n;
    return 1;
}
SIZE_T VirtualQuery(const void* at, MEMORY_BASIC_INFORMATION* m, SIZE_T)
{
    ++now().queries;
    const auto a = reinterpret_cast<uintptr_t>(at) & ~uintptr_t(4095);
    uintptr_t lo = 0;
    if (const Region* r = region_of(a, lo)) {
        *m = {reinterpret_cast<void*>(a), reinterpret_cast<void*>(r->alloc), r->hi - a, r->commit ? MEM_COMMIT : MEM_RESERVE, MEM_PRIVATE, r->commit ? PAGE_READWRITE : 0};
        return sizeof *m;
    }
    const uintptr_t next = next_region(a);
    if (!next) return 0;
    *m = {reinterpret_cast<void*>(a), nullptr, next - a, MEM_FREE, 0, PAGE_NOACCESS};
    return sizeof *m;
}
template <class T> void poke(uintptr_t a, const T& v) { copy_in(a, &v, sizeof v); }

// ---- Windows, the runner and the host
DWORD (*search)(void*) = nullptr;  // the search that was started: runs when finish() is called
int searches = 0;
HANDLE CreateThread(void*, SIZE_T, DWORD (*fn)(void*), void*, DWORD, void*) { ++searches, search = fn; return &searches; }
void finish() { if (search) { in_worker = true; auto fn = std::exchange(search, nullptr); fn(nullptr); in_worker = false; } }
void SetThreadPriority(HANDLE, int) {}
void WaitForSingleObject(HANDLE, DWORD) {}
void CloseHandle(HANDLE) {}
HANDLE GetCurrentProcess() { return nullptr; }
void QueryPerformanceFrequency(LARGE_INTEGER* v) { v->QuadPart = 1000; }
void QueryPerformanceCounter(LARGE_INTEGER* v) { v->QuadPart = 1; }
void* GetModuleHandleW(void*) { return nullptr; }
DWORD GetModuleFileNameA(void*, char* buf, int n) { return DWORD(snprintf(buf, size_t(n), "folder\\sample.exe")); }
std::vector<uint64_t> shown;  // the renderer's copy of the head submitted last
long sent = 0;
uint32_t refresh(size_t at, size_t n) { shown.resize((n - 0x80) / 8); copy_out(shown.data(), at + 0x80, shown.size() * 8); ++sent; return 1; }
uint32_t refresh_version() { return 1; }
void* GetProcAddress(void*, const char* name) { return !strcmp(name, "larp_refresh") ? reinterpret_cast<void*>(refresh) : reinterpret_cast<void*>(refresh_version); }
struct Host { void log(int, const std::string&) {} } g_host;
bool verbose = false;
void logf(const char* f, ...)
{
    if (!verbose) return;
    va_list a;
    va_start(a, f);
    printf("  %8.2f ", g_now), vprintf(f, a), puts("");
    va_end(a);
}
bool safe_read(uintptr_t, void*, size_t) { return false; }
constexpr uintptr_t g_base = 0x140000000;
constexpr uint32_t PERSCHAR_LUCIA = 0xd058819f, PERSCHAR_JASON = 0x072b3ff4;
uint32_t g_who_played = PERSCHAR_LUCIA, g_load_over_gen = 1;
bool g_load_now = false, switching = false, editor = false;
struct { bool on = false, cross = false; uintptr_t ptr = 0; uint32_t who = 0, real_who = 0; double since = 0; } g_subj;
struct { bool f5_face_hold = true, face_any_runner = false; int f5_slider_ms = 0; } g_cfg;
uintptr_t body = 0;
uintptr_t player_ptr() { return g_subj.on ? g_subj.ptr : body; }
bool bs_game_switching() { return switching; }

#define memcpy sim_memcpy
#define __try try
#define EXCEPTION_EXECUTE_HANDLER Fault
#define __except(x) catch (const x&)
template <class F> bool steady_thread(const char*, F&& f) { f(); return true; }  // steady.inc: a search's own guard
#include "facemesh.inc"
#include "slider.inc"  // sculpt.inc: the sliders, their step
#undef memcpy
int fs_mesh_who() { return g_who_played == PERSCHAR_LUCIA ? 0 : 1; }
bool mf_editor_open() { return editor; }

// ---- what the editor knows about who is there (creator.inc)
namespace facecopy { struct Face { uint64_t model = 0; bool on() const { return model != 0; } }; }
struct { facecopy::Face face; } g_wear;
struct { bool on = false; } g_pe;
bool wd_face_ready(const facecopy::Face&) { return true; }
constexpr uint64_t LUCIA = 0x6B13B6B43F959856ull, CC_DOLL_JASON = 0xFBF1DAE41545B75Dull, WOMAN = 0x77;
uint64_t g_full_model = 0, g_lucia_model = 0x9;
int look = -1;
int cc_head_now() { return -1; }
int cc_look_now() { return look; }
const std::vector<uint64_t>& cc_people_hashes() { static const std::vector<uint64_t> v{WOMAN}; return v; }
std::vector<std::pair<uintptr_t, uint64_t>> peds;  // body, model
uint64_t sk_model_of(uintptr_t p) { for (auto& x : peds) if (x.first == p) return x.second; return 0; }
int real_player_ped() { return 0; }
uintptr_t cc_doll_ptr() { return 0; }
uintptr_t real_player_ptr() { return body; }
std::vector<std::pair<uintptr_t, int>> peds_of_model(uint64_t model, int) { std::vector<std::pair<uintptr_t, int>> v; for (auto& x : peds) if (x.second == model) v.push_back({x.first, 0}); return v; }
#include "shared.inc"  // creator.inc: is the head somebody else's too

// ---- the simulated world: 4 GB of resource memory, every other MB of it only reserved, and bodies in ordinary memory
constexpr uintptr_t MB = 0x100000, RES = 0x2F00000000, RES2 = 0x3F00000000, HEAP = 0x200000000;
void reservation(uintptr_t at, int mbs) { for (int i = 0; i < mbs; ++i) regions[at + uintptr_t(i) * MB] = {at + uintptr_t(i + 1) * MB, at, i % 2 == 0}; }
uintptr_t heap_next = HEAP, res_next = RES;
uintptr_t heap(size_t n) { const auto a = heap_next; heap_next += (n + 15) & ~size_t(15); assert(heap_next < HEAP + 64 * MB); return a; }
uintptr_t res(size_t n, size_t align = 16)  // committed resource memory
{
    uintptr_t a = (res_next + align - 1) & ~uintptr_t(align - 1);
    if ((a & ~(MB - 1)) != ((a + n - 1) & ~(MB - 1)) || ((a / MB) & 1)) a = (a + 2 * MB) & ~(2 * MB - 1);
    res_next = a + n;
    return a;
}
uint32_t seed = 7;
uint32_t rnd(uint32_t n) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % n; }
uintptr_t dead() { return RES + (uintptr_t(rnd(2000)) * 2 + 1) * MB + rnd(0xFFF0) * 16; }  // reserved, no memory behind it
uintptr_t blob_head(uint64_t sig = FM_SIG_L0)
{
    FmHead h;
    for (int i = 0; i < 3; ++i) h.base[i] = -.20f, h.step[i] = .00001f;
    std::vector<uint64_t> w{fm_encode(h, 0, -.001, 0)};
    for (int z = -80; z <= 40; z += 2)
        for (int x = -70; x <= 70; x += 2) w.push_back(fm_encode(h, x * .001, .00001 * (x * x + z * z * .2), z * .001));
    const uintptr_t at = res(0x80 + w.size() * 8 + 64, 0x10000);
    uint32_t slots[23] = {};
    std::memcpy(slots, &sig, 8);
    slots[2] = uint32_t(64 + 4 * w.size()) << 8 | 0x21;
    copy_in(at, slots, sizeof slots);
    copy_in(at + 0x60, h.base, 12), copy_in(at + 0x70, h.step, 12);
    copy_in(at + 0x80, w.data(), w.size() * 8);
    return at;
}
std::vector<uint64_t> words(uintptr_t at) { std::vector<uint64_t> w(8 + 61 * 71 - 7); copy_out(w.data(), at + 0x80, w.size() * 8); return w; }
uintptr_t object(int alive, int gone, int blobs)  // one resource object: 0x400 bytes, pointers in between other data
{
    static const uintptr_t plain_blob = [] { const auto a = res(0x100, 0x10000); poke(a, uint64_t(0x4042)); return a; }();
    const uintptr_t at = res(0x400);
    for (int i = 0; i < 128; ++i) poke(at + size_t(i) * 8, uint64_t(rnd(1000)) << 40);
    for (int i = 0; i < alive; ++i) poke(at + size_t(8 + rnd(100)) * 8, uint64_t(RES + uintptr_t(rnd(4)) * 2 * MB + rnd(0xFFF) * 16));
    for (int i = 0; i < gone; ++i) poke(at + size_t(8 + rnd(100)) * 8, uint64_t(dead()));
    for (int i = 0; i < blobs; ++i) poke(at + size_t(8 + rnd(100)) * 8, uint64_t(plain_blob));
    return at;
}
struct Model { uintptr_t at = 0, inner = 0; };
Model model(uintptr_t head = 0)  // a piece's model: thirty objects of its own, some of what they name is gone
{
    Model m;
    m.at = object(0, 3, 0);
    for (int i = 0; i < 30; ++i) poke(m.at + size_t(30 + i * 3) * 8, uint64_t(object(4, 3, 3)));
    m.inner = object(4, 2, 2);
    poke(m.at + 0xb0, uint64_t(m.inner)), poke(m.inner + 0x368, uint64_t(head));
    return m;
}
struct Body { uintptr_t ped = 0, app = 0, list = 0; uint32_t n = 0; };
Body person(const std::vector<Model>& pieces, uint64_t who)
{
    Body b;
    b.ped = heap(0x100), b.app = heap(0x100), b.list = heap(pieces.size() * 0x50), b.n = uint32_t(pieces.size());
    const uintptr_t handler = heap(0x200);
    poke(b.ped + 0x28, uint64_t(handler)), poke(handler + 0x150, uint64_t(b.app)), poke(b.app + 0x28, b.n), poke(b.app + 0x30, uint64_t(b.list));
    for (size_t i = 0; i < pieces.size(); ++i)
        for (int l = 0; l < 3; ++l) poke(b.list + i * 0x50 + size_t(l) * 0x18, uint64_t(pieces[i].at));
    peds.push_back({b.ped, who});
    return b;
}
std::vector<Model> clothes() { std::vector<Model> v; for (int i = 0; i < 13; ++i) v.push_back(model()); return v; }
double search_done = 0;
void run(double seconds)  // 60 steps a second; a search takes three seconds on its own thread
{
    for (const double end = g_now + seconds; g_now < end;) {
        g_now += 1 / 60.;
        if (search && !search_done) search_done = g_now + 3;
        if (search && g_now >= search_done) finish(), search_done = 0;
        fs_mesh_tick(shared);
    }
}
int failed = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { ++failed; printf("  not so (line %d): %s\n", __LINE__, #__VA_ARGS__); } } while (0)
struct World { Body me; Model head_model; uintptr_t head = 0; std::vector<uint64_t> orig; };
World world(uint64_t me = LUCIA, uint64_t sig = FM_SIG_L0)
{
    regions[HEAP] = {HEAP + 64 * MB, HEAP, true};
    reservation(RES, 4096);
    World w;
    for (int i = 0; i < 5; ++i) res(2 * MB - 0x1000);  // other things in memory first
    w.head = blob_head(sig), w.orig = words(w.head), w.head_model = model(w.head);
    auto pieces = clothes();
    pieces.insert(pieces.begin() + 4, w.head_model);
    w.me = person(pieces, me);
    body = w.me.ped;
    for (int c = 0; c < FS_N; ++c)
        if (FS_CTLS[c].mesh >= 0) g_fs_v[c] = FS_CTLS[c].hi * .5f;
    return w;
}
void start(World& w)
{
    run(30);
    CHECK(words(w.head) != w.orig && shown == words(w.head));  // the face is on, in the memory and on the screen
}
int main(int argc, char** argv)
{
    assert(argc >= 2);
    const std::string what = argv[1];
    verbose = argc > 2;
    if (what == "steady") {
        auto w = world();
        start(w);
        printf("  the first 30 s: %ld faults, %ld memory questions on the game's thread, %d search(es)\n", game.faults, game.queries, searches);
        CHECK(game.faults == 0 && game.queries == 0 && searches == 1);
        game = {}, searches = 0;
        const auto t0 = std::chrono::steady_clock::now();
        run(60);
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 60;
        printf("  a minute later: %.1f faults and %.0f reads a second (%.0f us of this machine's time), %d searches\n", double(game.faults) / 60, double(game.reads) / 60, us, searches);
        CHECK(game.faults == 0 && game.queries == 0 && searches == 0 && game.reads < 60 * 150);
        CHECK(words(w.head) != w.orig);
    } else if (what == "crowd") {  // a look, and twelve others of that model with a head of their own each
        auto w = world(WOMAN);
        look = 0;
        for (int i = 0; i < 12; ++i) { auto c = clothes(); c.push_back(model(blob_head())); person(c, WOMAN); }
        start(w);
        game = {};
        run(60);
        printf("  %.1f faults and %.0f reads a second\n", double(game.faults) / 60, double(game.reads) / 60);
        CHECK(game.faults == 0 && game.reads < 60 * 600 && words(w.head) != w.orig);
    } else if (what == "pause") {  // the pause menu, then a load that moves the head: the body names it, nothing is searched
        auto w = world();
        start(w);
        const auto on = words(w.head);
        searches = 0, game = {};
        g_now += 20;
        run(12);
        printf("  after a pause: %d search(es), %ld memory questions on the game's thread, %ld faults\n", searches, game.queries, game.faults);
        CHECK(words(w.head) == on && searches == 0 && game.queries == 0);
        g_load_now = true;
        run(1);
        const auto old = w.head;
        const std::vector<uint64_t> other(300, 0x1234567812345678ull);
        copy_in(old, other.data(), other.size() * 8);  // something else lies where the head was
        const auto left = words(old);
        const auto head = blob_head(), fresh_orig = head;
        const auto orig = words(fresh_orig);
        auto pieces = clothes();
        pieces.push_back(model(head));
        peds.clear();
        body = person(pieces, LUCIA).ped;
        run(1);
        g_load_now = false, ++g_load_over_gen;
        run(7);
        CHECK(words(head) == orig);  // left alone for 8 s
        run(3);
        printf("  after a load: %d search(es), the face is %s\n", searches, words(head) != orig ? "on" : "off");
        CHECK(words(head) != orig && shown == words(head) && words(old) == left && searches == 0);
        // the next one lies in memory no head was seen in yet: that is searched for, as at the start
        reservation(RES2, 8);
        res_next = RES2;
        const auto far = blob_head();
        const auto far_orig = words(far);
        auto more = clothes();
        more.push_back(model(far));
        peds.clear();
        body = person(more, LUCIA).ped;
        ++g_load_over_gen;
        run(30);
        CHECK(words(far) != far_orig && searches >= 1 && searches <= 3);
        uintptr_t lo = 0, hi = 0;
        CHECK(fm_res_range(far, lo, hi) && lo == RES2 && hi == RES2 + 8 * MB && fm_res_range(head, lo, hi) && lo == RES && hi == RES + 4096 * MB);
        CHECK(!fm_res_range(RES2 - 8, lo, hi) && !fm_res_range(HEAP + 64, lo, hi));
    } else if (what == "other head") {  // a look whose head is of another kind: there is nothing to find
        auto w = world(WOMAN, 0x03d6c42700004042ull);
        look = 0;
        blob_head();  // a story head is in memory all the same
        run(60);
        searches = 0, game = {};
        run(1800);
        printf("  half an hour: %d searches of the whole memory, %.1f faults and %.0f reads a second\n", searches, double(game.faults) / 1800, double(game.reads) / 1800);
        CHECK(searches <= 6 && game.faults == 0 && game.queries == 0 && game.reads < 1800 * 2500l);
        CHECK(words(w.head) == w.orig);
        const auto head = blob_head();  // back in their own body: a few seconds
        const auto orig = words(head);
        auto pieces = clothes();
        pieces.push_back(model(head));
        body = person(pieces, LUCIA).ped, look = -1;
        run(3);
        CHECK(words(head) != orig);
    } else if (what == "look off") {  // half an hour in a look with another kind of head, no story head in memory at all
        auto w = world(WOMAN, 0x03d6c42700004042ull);
        look = 0;
        run(1800);
        searches = 0;
        run(1200);
        printf("  the last twenty minutes of the look: %d searches\n", searches);
        CHECK(searches <= 3 && g_fm_ranges.empty());
        const auto a_minute_after_one = [&] { for (searches = 0; !searches;) run(1); run(61); };
        a_minute_after_one();
        searches = 0;
        for (int i = 0; i < 600; ++i) {  // its pieces come and go all the time: still no search every few seconds
            auto some = clothes();
            some.resize(9), peds.clear(), body = person(some, WOMAN).ped;
            run(1);
        }
        printf("  ten minutes of changing pieces: %d searches\n", searches);
        CHECK(searches <= 11);
        peds.clear(), body = w.me.ped, peds.push_back({body, WOMAN});
        run(1800);
        a_minute_after_one();
        const auto head = blob_head();  // the look is taken off: no load, no pause
        const auto orig = words(head);
        auto pieces = clothes();
        pieces.push_back(model(head));
        body = person(pieces, LUCIA).ped, look = -1;
        double took = 0;
        for (; took < 700 && words(head) == orig; ++took) run(1);
        printf("  the own face is on after %.0f s\n", took);
        CHECK(took <= 12);
        // the same after a load instead, with the own head in memory no head was seen in yet
        pieces = clothes();
        const auto other = blob_head(0x03d6c42700004042ull);
        pieces.push_back(model(other));
        peds.clear();
        body = person(pieces, WOMAN).ped, look = 0;
        run(1800);
        a_minute_after_one();
        reservation(RES2, 8);
        res_next = RES2;
        const auto far = blob_head();
        const auto far_orig = words(far);
        pieces = clothes();
        pieces.push_back(model(far));
        peds.clear();
        g_load_now = true;
        run(1);
        body = person(pieces, LUCIA).ped, look = -1;
        g_load_now = false, ++g_load_over_gen;
        for (took = 0; took < 700 && words(far) == far_orig; ++took) run(1);
        printf("  after a load: on after %.0f s\n", took);
        CHECK(took <= 25);
    } else if (what == "exchange") {  // the head's model names its head late, then another one, at the same address
        auto w = world();
        const auto names = [&](uintptr_t head) { poke(w.head_model.inner + 0x368, uint64_t(head)); };
        names(0);
        run(14);  // eight seconds of quiet at the start, then a search of three
        names(w.head);
        run(2);
        CHECK(words(w.head) != w.orig);
        names(0);
        run(60);
        CHECK(words(w.head) == w.orig);
        names(w.head);  // after a minute without one: it had one before, so it is still looked at every second
        run(2);
        CHECK(words(w.head) != w.orig);
        run(60);
        const auto second = blob_head();
        const auto orig = words(second);
        names(second);
        run(2);
        CHECK(words(second) != orig && words(w.head) == w.orig);  // the first is as the game made it again
        const auto inner = object(4, 2, 2);
        const auto third = blob_head();
        poke(inner + 0x100, uint64_t(third)), poke(w.head_model.at + 0xb0, uint64_t(inner));
        run(2);
        CHECK(words(third) != orig && words(second) == orig);
        poke(third, uint64_t(0x1111));  // and what it names is no head any more: nothing is written there
        const auto left = words(third);
        run(5);
        CHECK(words(third) == left);
    } else if (what == "dressing") {  // the game takes the list of pieces down for a moment while it dresses them
        auto w = world();
        start(w);
        const auto on = words(w.head);
        const long before = sent;
        const auto list = [&](uint32_t n) { poke(w.me.app + 0x28, n); };
        for (int i = 0; i < 5; ++i) {
            list(0), run(1.2);
            CHECK(words(w.head) == on);
            list(w.me.n), run(4);
            CHECK(words(w.head) == on);
        }
        printf("  five changes of clothes: the face was handed to the renderer %ld times\n", sent - before);
        CHECK(sent == before);
        list(0), run(6);  // none for long: given back
        CHECK(words(w.head) == w.orig);
        list(w.me.n), run(2);
        CHECK(words(w.head) == on);
        g_cfg.f5_face_hold = false;  // modmee.ini f5_face_hold=0: at once
        list(0), run(1.5);
        CHECK(words(w.head) == w.orig);
        list(w.me.n), run(2), g_cfg.f5_face_hold = true;
        body = person(clothes(), LUCIA).ped;  // another body, without that head: at once too
        run(1.5);
        CHECK(words(w.head) == w.orig);
    } else if (what == "wheel") {  // the item wheel shows a copy of the played one: the same model, the same head
        auto w = world();
        start(w);
        const auto on = words(w.head);
        const long before = sent;
        auto pieces = clothes();
        pieces.push_back(w.head_model);
        for (int i = 0; i < 4; ++i) {
            person(pieces, LUCIA);
            run(3);
            CHECK(words(w.head) == on);
            peds.pop_back();
            run(3);
            CHECK(words(w.head) == on);
        }
        printf("  four looks at the wheel: the face was handed to the renderer %ld times\n", sent - before);
        CHECK(sent == before);
        // a look's head that a person in the world wears too is still theirs, and so is one of a body nobody knows
        look = 0, peds[0].second = WOMAN;
        person(pieces, WOMAN), run(2);
        CHECK(words(w.head) == w.orig);
        peds.pop_back(), run(2);
        CHECK(words(w.head) == on);
        look = -1, peds[0].second = 0;
        run(2);
        CHECK(words(w.head) == w.orig);
    } else if (what == "many heads") {  // the search stops at 64 heads, but the memory they lie in is known whole
        auto w = world();
        for (int i = 0; i < 80; ++i) blob_head();
        run(15);
        uintptr_t lo = 0, hi = 0;
        CHECK(fm_res_range(w.head, lo, hi) && lo == RES && hi == RES + 4096 * MB && game.queries == 0);
        CHECK(words(w.head) != w.orig);
    } else
        assert(!"unknown case");
    printf("%s %s\n", failed ? "FAIL" : "PASS", what.c_str());
    return failed != 0;
}
