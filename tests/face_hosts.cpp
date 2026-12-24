// Real Vodka builds (tests/face_hosts.txt: bytes from the official release zips) through the live face display
// resolver (source/src/face_display.inc). The bytes are data. The resolver reads them through the safe_read and
// VirtualQuery doubles below; nothing here calls into them (ml_direct_refresh is never used).
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using DWORD = uint32_t;
constexpr int MAX_PATH = 260, VISE_LOG_INFO = 1;
constexpr DWORD MEM_COMMIT = 0x1000, MEM_IMAGE = 0x1000000, MEM_PRIVATE = 0x20000;
constexpr DWORD PAGE_NOACCESS = 0x01, PAGE_READONLY = 0x02, PAGE_READWRITE = 0x04, PAGE_EXECUTE = 0x10,
    PAGE_EXECUTE_READ = 0x20, PAGE_EXECUTE_READWRITE = 0x40, PAGE_EXECUTE_WRITECOPY = 0x80, PAGE_GUARD = 0x100;
#define __try try
#define __except(x) catch (...)
#define __fastcall
#define __stdcall
struct MEMORY_BASIC_INFORMATION {
    void *BaseAddress, *AllocationBase;
    size_t RegionSize;
    DWORD State, Protect, Type;
};

// vodka.exe at its preferred base; the title image and Larp's relay page (detour.rs: a page near the
// target holding "jmp [rip+0]; <hook>") where the loader could place them.
constexpr uintptr_t kHost = 0x140000000, kRelay = 0x14FFF0000, kForeign = 0x160000000;
uintptr_t g_base = 0x150000000;
double g_now = 1;
struct Region {
    uintptr_t base;
    size_t size;
    DWORD protect, type;
    uintptr_t alloc;
};
std::vector<Region> regions;
std::map<uintptr_t, std::vector<uint8_t>> memory;
std::vector<std::string> lines, hostLines;

bool safe_read(uintptr_t p, void* out, size_t n)
{
    auto it = memory.upper_bound(p);
    if (it == memory.begin()) return false;
    --it;
    const size_t at = p - it->first;
    if (at > it->second.size() || n > it->second.size() - at) return false;
    memcpy(out, it->second.data() + at, n);
    return true;
}
void* GetModuleHandleW(const void*) { return reinterpret_cast<void*>(kHost); }
DWORD GetModuleFileNameA(void*, char* path, DWORD n) { return DWORD(snprintf(path, n, "C:\\Games\\Vodka\\vodka.exe")); }
void* GetProcAddress(void*, const char*) { return nullptr; }  // Vodka exports no larp_refresh API
bool VirtualQuery(const void* a, MEMORY_BASIC_INFORMATION* m, size_t)
{
    const auto p = reinterpret_cast<uintptr_t>(a);
    for (const auto& r : regions)
        if (p >= r.base && p - r.base < r.size) {
            const uintptr_t page = p & ~uintptr_t(0xFFF);
            *m = {reinterpret_cast<void*>(page), reinterpret_cast<void*>(r.alloc), r.base + r.size - page, MEM_COMMIT,
                  r.protect, r.type};
            return true;
        }
    return false;
}
void logf(const char* format, ...)
{
    char text[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    lines.push_back(text);
}
struct Host {
    void log(int, const std::string& s) { hostLines.push_back(s); }
} g_host;
struct FmHead {
    uintptr_t at = 0;
    uint32_t n = 0;
};
bool fm_holds(const FmHead&, const std::vector<uint64_t>&) { return false; }
struct { bool face_any_runner = false; } g_cfg;  // only the builds known byte for byte; the others: renderer_call
#include "face_display.inc"

using Bytes = std::vector<uint8_t>;
struct Mutation {
    std::string where;
    size_t offset;
    Bytes data;
    std::string what;
};
struct Fixture {
    std::string label, layout, pe;
    std::vector<Region> sections;
    std::vector<uint32_t> callbacks, wild;
    uint32_t update = 0, slots = 0;
    std::map<uint32_t, Bytes> bytes;
    std::vector<Mutation> mutations;
} fx;

[[noreturn]] void fail(const std::string& what)
{
    fprintf(stderr, "FAILED %s %s: direct=%d why='%s' fn=%#llx note=%#llx\n", fx.label.c_str(), what.c_str(), g_ml_direct,
            g_ml_direct_why.c_str(), (unsigned long long)g_ml_direct_fn, (unsigned long long)g_ml_note_fn);
    for (auto& l : lines) fprintf(stderr, "  log: %s\n", l.c_str());
    exit(1);
}
void need(bool ok, const std::string& what)
{
    if (!ok) fail(what);
}
Bytes hex(const std::string& s)
{
    Bytes out;
    for (size_t i = 0; i + 1 < s.size(); i += 2) out.push_back(uint8_t(std::stoul(s.substr(i, 2), nullptr, 16)));
    return out;
}
void load(const char* path, const std::string& label)
{
    std::ifstream file(path);
    bool on = false, seen = false;
    for (std::string line; std::getline(file, line);) {
        std::istringstream in(line);
        std::string key;
        in >> key;
        if (key == "host") {
            std::string name;
            in >> name;
            on = name == label;
            seen |= on;
            if (on) fx.label = name;
            continue;
        }
        if (!on) continue;
        if (key == "end") break;
        if (key == "pe") in >> fx.pe;
        if (key == "layout") in >> fx.layout;
        if (key == "section") {
            std::string va, size, kind;
            in >> va >> size >> kind;
            const DWORD protect = kind == "x" ? PAGE_EXECUTE_READ : kind == "w" ? PAGE_READWRITE : PAGE_READONLY;
            fx.sections.push_back({std::stoul(va, nullptr, 16), std::stoul(size, nullptr, 16), protect, MEM_IMAGE, kHost});
        }
        if (key == "callbacks")
            for (std::string v; in >> v;) fx.callbacks.push_back(uint32_t(std::stoul(v, nullptr, 16)));
        if (key == "wild")
            for (std::string v; in >> v;) fx.wild.push_back(uint32_t(std::stoul(v, nullptr, 16)));
        if (key == "update" || key == "slots") {
            std::string v;
            in >> v;
            (key == "update" ? fx.update : fx.slots) = uint32_t(std::stoul(v, nullptr, 16));
        }
        if (key == "bytes") {
            std::string at, data;
            in >> at >> data;
            fx.bytes[uint32_t(std::stoul(at, nullptr, 16))] = hex(data);
        }
        if (key == "mutate") {
            Mutation m;
            std::string at, data;
            in >> m.where >> at >> data;
            std::getline(in >> std::ws, m.what);
            m.offset = std::stoul(at, nullptr, 16);
            m.data = hex(data);
            fx.mutations.push_back(m);
        }
    }
    need(seen && fx.callbacks.size() == 3 && fx.update && fx.slots && !fx.wild.empty() && fx.bytes.count(0) &&
             fx.bytes.count(fx.callbacks[0]) && fx.bytes.count(fx.update),
         "fixture incomplete");
}

template<class T>
void put(uintptr_t p, const T& t)
{
    auto& b = memory[p];
    b.resize(sizeof t);
    memcpy(b.data(), &t, sizeof t);
}
Bytes& at(uintptr_t p) { return memory.at(p); }
uintptr_t callback(int i) { return kHost + fx.callbacks[size_t(i)]; }
Bytes& callbacks() { return at(callback(0)); }
size_t inCallbacks(int i) { return fx.callbacks[size_t(i)] - fx.callbacks[0]; }
void relink(Bytes& code, uintptr_t codeAt, size_t offset, uintptr_t to)
{
    const int64_t delta = int64_t(to) - int64_t(codeAt + offset + 4);
    need(delta == int32_t(delta), "relink reach");
    const int32_t d = int32_t(delta);
    memcpy(code.data() + offset, &d, 4);
}
void reset()
{
    using namespace face_display;
    api = nullptr;
    checked = fault = false;
    g_ml_direct = 0;
    g_ml_direct_again = 0;
    g_ml_direct_fn = g_ml_note_fn = 0;
    g_ml_direct_why.clear();
    lines.clear();
    hostLines.clear();
}
// Map the fixture as Vodka runs it: vodka.exe's sections, Larp's window slots holding the title's three
// window globals, the title's fill 0 detoured to callback `cb` (directly or through a relay page).
void build(int cb, bool relay)
{
    reset();
    memory.clear();
    regions.clear();
    regions.push_back({kHost, 0x1000, PAGE_READONLY, MEM_IMAGE, kHost});
    for (auto s : fx.sections) {
        s.base += kHost;
        s.size = (s.size + 0xFFF) & ~size_t(0xFFF);
        regions.push_back(s);
    }
    for (auto& [rva, data] : fx.bytes) memory[kHost + rva] = data;
    const uint64_t slots[3] = {g_base + ML_RVA_WIN_A, g_base + ML_RVA_WIN_SIZE, g_base + ML_RVA_WIN_B};
    put(kHost + fx.slots, slots);
    regions.push_back({g_base, 0xA000000, PAGE_EXECUTE_READ, MEM_PRIVATE, g_base});
    const uintptr_t fill = g_base + ML_RVA_FILL0, hook = callback(cb);
    memory[fill] = {0xE9, 0, 0, 0, 0, 0x55, 0x41, 0x54};
    relink(memory[fill], fill, 1, relay ? kRelay : hook);
    if (relay) {
        regions.push_back({kRelay, 0x1000, PAGE_EXECUTE_READ, MEM_PRIVATE, kRelay});
        Bytes page{0xFF, 0x25, 0, 0, 0, 0};
        const uint64_t back = fill + 8;
        page.insert(page.end(), reinterpret_cast<const uint8_t*>(&hook), reinterpret_cast<const uint8_t*>(&hook) + 8);
        page.insert(page.end(), {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0xFF, 0x25, 0, 0, 0, 0});
        page.insert(page.end(), reinterpret_cast<const uint8_t*>(&back), reinterpret_cast<const uint8_t*>(&back) + 8);
        memory[kRelay] = page;
    }
}
std::string readyLine()
{
    return "face display: layout ready (combined) | host=vodka.exe PE=" + fx.pe +
           " | 17 mesh sliders (jaw/chin/cheeks/nose/lips)";
}
bool combinedHere() { return g_ml_direct == 1 && !g_ml_note_fn && g_ml_direct_fn == kHost + fx.update && g_ml_direct_why.empty(); }
constexpr const char* kUpdate = "renderer range update has a different calling sequence";
constexpr const char* kCallback = "renderer has no compatible vertex-copy callback or refresh API";
constexpr const char* kWindows = "renderer window layout differs";
void refused(const char* reason, const std::string& what)
{
    reset();
    need(!ml_direct_ok() && g_ml_direct == -1 && g_ml_direct_why == reason, "not refused: " + what);
    need(!ml_direct_ok() && g_ml_direct == -1, "refusal not kept: " + what);
}
void pending(const std::string& reason, const std::string& what)
{
    reset();
    need(!ml_direct_ok() && g_ml_direct == 0 && g_ml_direct_why == reason + " (looked at again in 2 s)", "not pending: " + what);
}
size_t layoutSize(const std::string& name)
{
    using namespace face_display;
    if (name == "update077") return std::size(update077);
    if (name == "update081") return std::size(update081);
    fail("unknown layout " + name);
}

int main(int argc, char** argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: face_hosts <face_hosts.txt> <label>\n");
        return 2;
    }
    load(argv[1], argv[2]);
    using namespace face_display;

    // 1. Every fill callback, reached directly or through Larp's relay page, resolves to the combined ABI with
    //    this build's range update, and the support log names the host build.
    for (int cb = 0; cb < 3; ++cb)
        for (bool relay : {true, false}) {
            build(cb, relay);
            check_layout();
            need(combinedHere(), "callback " + std::to_string(cb) + (relay ? " relay" : " direct"));
            need(lines.size() == 1 && lines[0] == readyLine() && hostLines.size() == 1 && hostLines[0] == "[modmee] " + readyLine(),
                 "log line");
        }
    printf("PASS %s: 3 fill callbacks x direct/relay -> %s\n", fx.label.c_str(), readyLine().c_str());

    // 2. Exactly one renderer layout matches this build's bytes, and every callback is the combined shape.
    const Bytes& upd = fx.bytes.at(fx.update);
    std::map<std::string, bool> hit = {
        {"update", upd.size() >= std::size(update) && matches(upd.data(), update)},
        {"updateWithRbx", upd.size() >= std::size(updateWithRbx) && matches(upd.data(), updateWithRbx)},
        {"updateWithR15", upd.size() >= std::size(updateWithR15) && matches(upd.data(), updateWithR15)},
        {"update077", upd.size() >= std::size(update077) && matches(upd.data(), update077)},
        {"update081", upd.size() >= std::size(update081) && matches(upd.data(), update081)},
        {"updatePieces", upd.size() >= std::size(updatePieces) && matches(upd.data(), updatePieces)},
    };
    for (auto& [name, matched] : hit) need(matched == (name == fx.layout), "layout " + name + (matched ? " matched" : " missed"));
    for (int cb = 0; cb < 3; ++cb) {
        const uint8_t* code = callbacks().data() + inCallbacks(cb);
        need(matches(code, vertexCopy) && !matches(code, splitCopy), "callback shape");
    }
    printf("PASS %s: range update matches %s only; callbacks are vertexCopy, not splitCopy\n", fx.label.c_str(), fx.layout.c_str());

    // 3. Only the layout's displacements may vary: a change of any other byte of the range update is refused.
    std::set<size_t> wild, accepted;
    for (auto w : fx.wild)
        for (size_t k = 0; k < 4; ++k) wild.insert(w + k);
    const size_t n = layoutSize(fx.layout);
    for (size_t k = 0; k < n; ++k)
        for (uint8_t mask : {0x01, 0x80}) {
            build(0, true);
            at(kHost + fx.update)[k] ^= mask;
            reset();
            if (ml_direct_ok()) {
                need(combinedHere(), "changed byte accepted elsewhere");
                accepted.insert(k);
            } else {
                need(g_ml_direct == -1 && g_ml_direct_why == kUpdate, "changed update byte " + std::to_string(k));
            }
        }
    need(accepted == wild, "accepted changes are not exactly the displacements");
    printf("PASS %s: %zu of %zu range update bytes fixed; only the %zu displacement bytes may change\n", fx.label.c_str(),
           n - wild.size(), n, wild.size());

    //    The same for the fill callback: only the original fill's import slot may point elsewhere; a change in
    //    a window slot or range update displacement fails the later checks.
    const std::set<size_t> slotsDisp = {0x56, 0x60, 0x6A}, importDisp = {0x1A}, callDisp = {0x82};
    auto inDisp = [](const std::set<size_t>& set, size_t k) {
        for (auto d : set)
            if (k >= d && k < d + 4) return true;
        return false;
    };
    size_t fixedBytes = 0;
    for (size_t k = 0; k < std::size(vertexCopy); ++k)
        for (uint8_t mask : {0x01, 0x80}) {
            build(0, true);
            callbacks()[k] ^= mask;
            reset();
            const bool ok = ml_direct_ok();
            if (inDisp(importDisp, k)) need(ok && combinedHere(), "import slot change refused");
            else if (inDisp(slotsDisp, k)) need(!ok && g_ml_direct == -1 && g_ml_direct_why == kWindows, "window slot change");
            else if (inDisp(callDisp, k)) need(!ok && g_ml_direct == -1 && g_ml_direct_why == kUpdate, "range update call change");
            else {
                need(!ok && g_ml_direct == -1 && g_ml_direct_why == kCallback, "callback byte " + std::to_string(k));
                fixedBytes += mask == 0x01;
            }
        }
    printf("PASS %s: %zu fixed callback bytes refused when changed; window slot and range update displacements checked\n",
           fx.label.c_str(), fixedBytes);

    // 4. Named changes of argument registers, null checks and the call sequence are refused.
    size_t named = 0;
    for (auto& m : fx.mutations) {
        build(0, true);
        Bytes& code = m.where == "update" ? at(kHost + fx.update) : callbacks();
        need(m.offset + m.data.size() <= code.size(), "mutation range " + m.what);
        need(memcmp(code.data() + m.offset, m.data.data(), m.data.size()) != 0, "mutation changes nothing: " + m.what);
        memcpy(code.data() + m.offset, m.data.data(), m.data.size());
        refused(m.where == "update" ? kUpdate : kCallback, m.where + ": " + m.what);
        printf("PASS %s refused: %s: %s\n", fx.label.c_str(), m.where.c_str(), m.what.c_str());
        ++named;
    }
    need(named >= 20, "too few named changes");

    // 5. Window slots, detour, relay and module checks.
    const uintptr_t cb0 = callback(0);
    build(0, true);
    relink(callbacks(), cb0, 0x56, kHost + fx.slots + 8);
    relink(callbacks(), cb0, 0x60, kHost + fx.slots);
    refused(kWindows, "window slots out of order");
    build(0, true);
    for (int i = 0; i < 3; ++i) relink(callbacks(), cb0, 0x56 + 10 * size_t(i), kHost + fx.update + 8 * size_t(i));
    refused(kWindows, "window slots in code");
    build(0, true);
    regions.push_back({kForeign, 0x1000, PAGE_READWRITE, MEM_PRIVATE, kForeign});
    for (int i = 0; i < 3; ++i) relink(callbacks(), cb0, 0x56 + 10 * size_t(i), kForeign + 0x800 + 8 * size_t(i));
    refused(kWindows, "window slots outside vodka.exe");
    build(0, true);
    for (int i = 0; i < 3; ++i) relink(callbacks(), cb0, 0x56 + 10 * size_t(i), kHost + 0x800 + 8 * size_t(i));
    pending("Larp's window globals do not name the title's window globals", "window slots unreadable");
    build(0, true);
    {
        uint64_t wrong[3] = {g_base + ML_RVA_WIN_A, g_base + ML_RVA_WIN_B, g_base + ML_RVA_WIN_B};
        put(kHost + fx.slots, wrong);
        pending("Larp's window globals do not name the title's window globals", "slots name other globals");
        g_now += 1;
        need(!ml_direct_ok() && g_ml_direct == 0, "looked at again too early");
        uint64_t right[3] = {g_base + ML_RVA_WIN_A, g_base + ML_RVA_WIN_SIZE, g_base + ML_RVA_WIN_B};
        put(kHost + fx.slots, right);
        g_now += 1.5;
        need(ml_direct_ok() && combinedHere(), "not ready once the slots name the title's globals");
    }
    build(0, true);
    memory[g_base + ML_RVA_FILL0] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54};
    pending("the game's fill 0 is not detoured (no E9)", "fill 0 not detoured");
    build(0, true);
    at(kRelay)[1] = 0x15;
    pending("waiting for the renderer callback", "relay page is not jmp [rip+0]");
    build(0, true);
    memory.erase(kRelay);
    pending("waiting for the renderer callback", "relay page unreadable");
    build(0, true);
    {
        // The callback and the range update must be vodka.exe's own code.
        regions.push_back({kForeign, 0x1000, PAGE_EXECUTE_READ, MEM_PRIVATE, kForeign});
        memory[kForeign] = Bytes(callbacks().begin(), callbacks().begin() + 0x92);
        relink(memory[kForeign], kForeign, 0x82, kHost + fx.update);
        for (int i = 0; i < 3; ++i) relink(memory[kForeign], kForeign, 0x56 + 10 * size_t(i), kHost + fx.slots + 8 * size_t(i));
        uint64_t hook = kForeign;
        memcpy(at(kRelay).data() + 6, &hook, 8);
        refused(kCallback, "callback outside vodka.exe");
    }
    build(0, true);
    {
        regions.push_back({kForeign, 0x1000, PAGE_EXECUTE_READ, MEM_PRIVATE, kForeign});
        memory[kForeign] = at(kHost + fx.update);
        relink(callbacks(), cb0, 0x82, kForeign);
        refused(kUpdate, "range update outside vodka.exe");
    }
    build(0, true);
    {
        Bytes& code = at(kHost + fx.update);
        code.resize(n - 1);
        refused(kUpdate, "range update read cut short");
    }
    build(0, true);
    {
        // Larp's API is preferred when present; Vodka exports none, so the callback path stays.
        check_layout();
        need(!api && combinedHere() && lines.size() == 1, "API absent");
    }
    printf("PASS %s: window slots (order, code, unreadable, wrong globals + 2 s retry), fill 0 / relay pending, foreign modules, short read\n",
           fx.label.c_str());
    printf("PASS %s: expected modmee.log line: %s\n", fx.label.c_str(), readyLine().c_str());
    return 0;
}
