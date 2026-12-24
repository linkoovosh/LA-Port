// The vertex-copy callback of official runner builds (tests/renderer_builds.txt) through source/src/core/
// renderer_call.hpp and the live resolver (source/src/face_display.inc). The bytes are data: nothing calls into them.
#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using DWORD = uint32_t;
constexpr int MAX_PATH = 260, VISE_LOG_INFO = 1;
constexpr DWORD MEM_COMMIT = 0x1000, MEM_IMAGE = 0x1000000, PAGE_NOACCESS = 0x01, PAGE_READWRITE = 0x04,
    PAGE_EXECUTE = 0x10, PAGE_EXECUTE_READ = 0x20, PAGE_EXECUTE_READWRITE = 0x40, PAGE_EXECUTE_WRITECOPY = 0x80,
    PAGE_GUARD = 0x100;
#define __try try
#define __except(x) catch (...)
#define __fastcall
#define __stdcall
struct MEMORY_BASIC_INFORMATION {
    void *BaseAddress, *AllocationBase;
    size_t RegionSize;
    DWORD State, Protect, Type;
};
constexpr uintptr_t kHost = 0x140000000, kEnd = kHost + 0x8000000, kRelay = 0x15FFF0000;
uintptr_t g_base = 0x160000000, g_data = kEnd;  // the runner's code ends and its data begins at g_data
double g_now = 1;
struct { bool face_any_runner = true; } g_cfg;
std::map<uintptr_t, std::vector<uint8_t>> memory;
std::vector<std::string> lines;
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
DWORD GetModuleFileNameA(void*, char* path, DWORD n) { return DWORD(snprintf(path, n, "C:\\Games\\larp.exe")); }
void* GetProcAddress(void*, const char*) { return nullptr; }
bool VirtualQuery(const void* a, MEMORY_BASIC_INFORMATION* m, size_t)
{
    const auto p = reinterpret_cast<uintptr_t>(a) & ~uintptr_t(0xFFF);
    if (p < kHost || p >= kEnd) return false;
    const bool code = p < g_data;
    *m = {reinterpret_cast<void*>(p), reinterpret_cast<void*>(kHost), (code ? g_data : kEnd) - p, MEM_COMMIT,
          code ? PAGE_EXECUTE_READ : PAGE_READWRITE, MEM_IMAGE};
    return true;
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
struct Host { void log(int, const std::string&) {} } g_host;
struct FmHead { uintptr_t at = 0; uint32_t n = 0; };
bool fm_holds(const FmHead&, const std::vector<uint64_t>&) { return false; }
#include "face_display.inc"
using renderer_call::Found;
using renderer_call::Name;
using renderer_call::Walk;
using Bytes = std::vector<uint8_t>;

struct Call { size_t offset; uintptr_t to; Bytes code; };
struct Build {
    std::string name;
    uintptr_t at = 0, slots = 0;
    Bytes code;
    std::vector<Call> calls;
};
Bytes hex(const std::string& s)
{
    Bytes out;
    for (size_t i = 0; i + 1 < s.size(); i += 2) out.push_back(uint8_t(std::stoul(s.substr(i, 2), nullptr, 16)));
    return out;
}
int failed = 0, checks = 0;
void need(bool ok, const std::string& what)
{
    ++checks;
    if (!ok) ++failed, fprintf(stderr, "FAILED %s\n", what.c_str());
}
bool walk(const Build& b, const Bytes& code, Found& f)
{
    const auto slot = [&](uintptr_t at) {
        return at == b.slots ? Name::SlotA : at == b.slots + 8 ? Name::SlotSize : at == b.slots + 16 ? Name::SlotB : Name::Unknown;
    };
    return Walk::callback(code.data(), code.size(), b.at, slot, f);
}
// Replace the one place `from` occurs at with `to` (same length, nop filled).
bool swap(Bytes& code, const std::string& from, const std::string& to)
{
    const Bytes a = hex(from);
    Bytes z = hex(to);
    z.resize(a.size(), 0x90);
    auto it = std::search(code.begin(), code.end(), a.begin(), a.end());
    if (it == code.end()) return false;
    std::copy(z.begin(), z.end(), it);
    return true;
}
void aim(uintptr_t from, uintptr_t to, uint8_t op)
{
    Bytes j(5);
    j[0] = op;
    const int32_t rel = int32_t(int64_t(to) - int64_t(from + 5));
    memcpy(j.data() + 1, &rel, 4);
    memory[from] = j;
}
// The build as the game process holds it: its callback, what this calls, its window pointers, the jump at the fill.
void place(const Build& b, bool relay)
{
    memory.clear();
    lines.clear();
    g_data = (kHost + b.slots) & ~uintptr_t(0xFFF);
    Bytes code = b.code;
    code.resize(0x100, 0xCC);
    memory[kHost + b.at] = code;
    for (auto& c : b.calls) memory[kHost + c.to] = c.code;
    // The callback reads its pointers relative to itself: they stay where the build has them.
    const uint64_t three[] = {g_base + ML_RVA_WIN_A, g_base + ML_RVA_WIN_SIZE, g_base + ML_RVA_WIN_B};
    Bytes& data = memory[kHost + b.slots];
    data.resize(sizeof three);
    memcpy(data.data(), three, sizeof three);
    if (relay) {
        Bytes r{0xFF, 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        const uint64_t to = kHost + b.at;
        memcpy(&r[6], &to, 8);
        memory[kRelay] = r;
    }
    aim(g_base + ML_RVA_FILL0, relay ? kRelay : kHost + b.at, 0xE9);
    using namespace face_display;
    api = nullptr, checked = fault = false;
    g_ml_direct = 0, g_ml_direct_fn = g_ml_note_fn = 0, g_ml_direct_again = 0, g_ml_followed = false;
    g_ml_direct_why.clear();
}

int main(int, char** argv)
{
    std::ifstream file(argv[1]);
    std::vector<Build> builds;
    for (std::string line; std::getline(file, line);) {
        std::istringstream in(line);
        std::string key, a, b, c;
        in >> key >> a >> b >> c;
        if (key == "build") builds.push_back({a});
        if (key == "callback") builds.back().at = std::stoul(a, nullptr, 16), builds.back().slots = std::stoul(b, nullptr, 16), builds.back().code = hex(c);
        if (key == "calls") builds.back().calls.push_back({std::stoul(a, nullptr, 16), std::stoul(b, nullptr, 16), hex(c)});
    }
    need(builds.size() >= 17, "fixture");
    int known = 0;
    for (const auto& b : builds) {
        const uintptr_t filled = b.calls.back().to, note = b.calls.size() == 2 ? b.calls[0].to : 0;
        Found f;
        need(walk(b, b.code, f) && f.filled == filled && f.note == note, b.name + ": the right function is found");
        need(Walk::filled(b.calls.back().code.data(), b.calls.back().code.size(), !note), b.name + ": it leaves first for an empty range");
        // A function that takes only a range is not taken for one that takes the windows too, nor is note_windows.
        if (note) need(!Walk::filled(b.calls[1].code.data(), b.calls[1].code.size(), true), b.name + ": the other call shape is refused");
        if (note) need(!Walk::filled(b.calls[0].code.data(), b.calls[0].code.size(), true), b.name + ": note_windows is no range update");

        // Changes that hand something else over, in any of the spellings the builds have. Each present one must be refused.
        const struct { const char *from, *to, *what; } wrong[] = {
            {"ffd0", "9090", "the game's own fill is left out"},
            {"4889cf", "4889d7", "the owner is another argument"},
            {"488b4720", "488b4728", "the copy is read from another field"},
            {"488b4020", "488b4010", "the buffer is read from another field"},
            {"4885c0", "4885c9", "a check looks at something else"},
            {"ff0f0000", "ffff0000", "the stride has more bits"},
            {"8b4808", "8b4810", "the count is another field"},
            {"400c", "400a", "the stride is another field"}, {"780c", "780a", "the stride is another field"},
            {"4c0fafc1", "4c0fafc0", "the length is not count times stride"}, {"480faff9", "480faff8", "the length is not count times stride"},
            {"488b5018", "488b5010", "the memory is another field"}, {"488b5818", "488b5810", "the memory is another field"},
            {"488b5018", "4c8b4018", "memory and length change places"},
            {"488945e048894de8", "48894de0488945e8", "window and size change places"},
            {"488901", "488911", "the window is something else"}, {"4c894908", "4c895108", "the size is something else"},
            {"4c895110", "4c895118", "the second window is elsewhere"}, {"48894df0", "48894d00", "the size is elsewhere"},
            {"488d4de0", "488d55e0", "the windows are handed over elsewhere"}, {"4c894df0488d4de0", "4c894df0488d4dd8", "the windows are another place"},
            {"488d4de8", "488d4de0", "the windows are another place"},
            {"4889d94889fa", "4889fa4889d9", "same call, other order (allowed)"},
            {"4889d94889fa", "4889f94889da", "memory and length change places"},
            {"4885ff741b", "9090909090", "an empty length is not left out"}, {"4885db7416", "9090909090", "no memory is not left out"},
        };
        int refused = 0;
        for (const auto& w : wrong) {
            Bytes code = b.code;
            if (!swap(code, w.from, w.to)) continue;
            Found g;
            const bool got = walk(b, code, g);
            if (strstr(w.what, "(allowed)")) need(got && g.filled == filled && g.note == note, b.name + ": " + w.what);
            else need(!got, b.name + ": refused when " + w.what), ++refused;
        }
        need(refused >= 12, b.name + ": enough wrong callbacks tried: " + std::to_string(refused));
        // The same for the function: a check that is gone or looks elsewhere.
        const struct { const char *from, *to, *what; } bad[] = {
            {"4885d20f84", "4885d20f85", "the first check is turned round"}, {"4d85c00f84", "4d85c00f85", "the second check is turned round"},
            {"4885d2", "4885c9", "the first check looks at the windows"}, {"4d85c0", "4d85c9", "the second check looks at something else"},
        };
        for (const auto& w : bad) {
            Bytes code = b.calls.back().code;
            if (note && strstr(w.what, "second")) continue;
            need(swap(code, w.from, w.to) && !Walk::filled(code.data(), code.size(), !note), b.name + ": the function is refused when " + w.what);
        }
        // Any one byte changed: found is only ever the same function, unless the byte is in the address of the call itself.
        for (size_t i = 0; i < b.code.size(); ++i)
            for (int v = 0; v < 256; ++v) {
                Bytes code = b.code;
                if (code[i] == v) continue;
                code[i] = uint8_t(v);
                Found g;
                if (!walk(b, code, g)) continue;
                bool inCall = false;
                for (auto& c : b.calls) inCall |= i > c.offset && i < c.offset + 5;
                if (!inCall && (g.filled != filled || g.note != note)) need(false, b.name + ": byte " + std::to_string(i) + " gives another function");
            }
        for (size_t n = 0; n < b.code.size(); ++n) {
            Found g;
            const Bytes code(b.code.begin(), b.code.begin() + long(n));
            if (walk(b, code, g)) need(false, b.name + ": cut off at " + std::to_string(n));
        }

        // The live resolver, with the jump that reaches the callback and the one that needs a relay.
        for (const bool relay : {false, true}) {
            place(b, relay);
            face_display::check_layout();
            need(g_ml_direct == 1 && g_ml_direct_fn == kHost + filled && g_ml_note_fn == (note ? kHost + note : 0),
                 b.name + ": resolved live: " + g_ml_direct_why);
            need(lines.size() == 1 && lines[0].find("layout ready") != std::string::npos, b.name + ": the log says so");
        }
        if (!g_ml_followed) ++known;
        const bool followed = g_ml_followed;
        printf("%s %s: %s\n", followed ? "followed" : "known   ", b.name.c_str(), lines[0].substr(0, lines[0].find(" |")).c_str());
        // Off: only the builds known byte for byte, as before.
        g_cfg.face_any_runner = false;
        place(b, false);
        need(ml_direct_ok() != followed && (g_ml_direct == -1) == followed, b.name + ": the switch");
        g_cfg.face_any_runner = true;
        // The function lies outside the runner's code, or the window pointers are not the game's.
        place(b, false);
        memory.erase(kHost + filled);
        need(!ml_direct_ok(), b.name + ": a function that cannot be read is refused");
        place(b, false);
        memory[kHost + b.slots][0] ^= 8;
        need(!ml_direct_ok(), b.name + ": other window pointers are refused");
    }
    need(known >= 9 && known < int(builds.size()), "some builds are known, some are followed");
    // Noise never passes and never reads outside what it was given.
    std::mt19937 dice(413);
    Build b = builds[0];
    for (int i = 0; i < 200000; ++i) {
        Bytes code(dice() % 0x100);
        for (auto& x : code) x = uint8_t(dice());
        Found g;
        if (walk(b, code, g) || Walk::filled(code.data(), code.size(), i & 1)) need(false, "noise passes");
        const Build& real = builds[size_t(i) % builds.size()];
        Bytes mixed = i & 1 ? real.code : real.calls.back().code;
        for (int k = 0; k < 4; ++k) mixed[dice() % mixed.size()] = uint8_t(dice());
        mixed.resize(dice() % mixed.size());
        walk(real, mixed, g), Walk::filled(mixed.data(), mixed.size(), !(i & 2));
    }
    printf("%d builds, %d checks, %d failed\n", int(builds.size()), checks, failed);
    return failed != 0;
}
