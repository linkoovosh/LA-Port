// The face editor updates a position stream. Prefer the renderer's range refresh API.
// Other renderers have the same operation behind the game's active vertex-copy callback.
// Validate the call there, without identifying the runner or scanning it: the builds below
// are known byte for byte, any other is followed step by step (core/renderer_call.hpp).
#include "core/renderer_call.hpp"
constexpr uintptr_t ML_RVA_FILL0 = 0x9B1CC0;
constexpr uintptr_t ML_RVA_WIN_A = 0x9E1DAC0, ML_RVA_WIN_SIZE = 0x9E1DAC8, ML_RVA_WIN_B = 0x9E1DAD0;
namespace face_display {
using Refresh = uint32_t(__stdcall*)(size_t, size_t);
using Contract = uint32_t(__stdcall*)();
static Refresh api = nullptr;
static bool checked = false;
static bool fault = false;
static int contract(Contract query)
{
    __try { return query() == 1 ? 1 : 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
static int refresh(Refresh fn, uintptr_t ptr, size_t n)
{
    __try { return fn(ptr, n) ? 1 : 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// Only instruction displacements can vary. The argument registers, field offsets,
// memory loads, validation, call and return sequence must still match.
constexpr uint16_t any = 256;
static constexpr uint16_t vertexCopy[] = {
    0x55, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8D, 0x6C, 0x24, 0x40, 0x48, 0xC7, 0x45, 0xF8,
    0xFE, 0xFF, 0xFF, 0xFF, 0x48, 0x89, 0xCF, 0x48, 0x8B, 0x05, any, any, any, any, 0xFF, 0xD0,
    0x48, 0x89, 0xC6, 0x48, 0x8B, 0x47, 0x20, 0x48, 0x85, 0xC0, 0x74, 0x22, 0x48, 0x8B, 0x40, 0x20,
    0x48, 0x85, 0xC0, 0x74, 0x19, 0x8B, 0x48, 0x08, 0x44, 0x0F, 0xB7, 0x40, 0x0C, 0x41, 0x81, 0xE0,
    0xFF, 0x0F, 0x00, 0x00, 0x4C, 0x0F, 0xAF, 0xC1, 0x48, 0x8B, 0x50, 0x18, 0xEB, 0x05, 0x45, 0x31,
    0xC0, 0x31, 0xD2, 0x48, 0x8B, 0x05, any, any, any, any, 0x48, 0x8B, 0x00, 0x48, 0x8B, 0x0D,
    any, any, any, any, 0x48, 0x8B, 0x09, 0x4C, 0x8B, 0x0D, any, any, any, any, 0x4D, 0x8B,
    0x09, 0x48, 0x89, 0x45, 0xE0, 0x48, 0x89, 0x4D, 0xE8, 0x4C, 0x89, 0x4D, 0xF0, 0x48, 0x8D, 0x4D,
    0xE0, 0xE8, any, any, any, any, 0x90, 0x48, 0x89, 0xF0, 0x48, 0x83, 0xC4, 0x40, 0x5F, 0x5E,
    0x5D, 0xC3
};
static constexpr uint16_t update[] = {
    0x55, 0x56, 0x57, 0x48, 0x81, 0xEC, 0xC0, 0x00, 0x00, 0x00, 0x48, 0x8D, 0xAC, 0x24, 0x80, 0x00,
    0x00, 0x00, 0x48, 0xC7, 0x45, 0x38, 0xFE, 0xFF, 0xFF, 0xFF, 0x48, 0x85, 0xD2, 0x0F, 0x84, 0xB9,
    0x01, 0x00, 0x00, 0x4C, 0x89, 0xC6, 0x4D, 0x85, 0xC0, 0x0F, 0x84, 0xAD, 0x01, 0x00, 0x00, 0x48,
    0x89, 0xD7, 0xE8, any, any, any, any, 0x48, 0x8B, 0x05, any, any, any, any, 0x48, 0x85,
    0xC0, 0x0F, 0x84, 0x95, 0x01, 0x00, 0x00, 0xB1, 0x01, 0x31, 0xC0, 0xF0, 0x0F, 0xB0, 0x0D, any,
    any, any, any, 0x0F, 0x85, 0x29, 0x01, 0x00, 0x00
};
static constexpr uint16_t updateWithRbx[] = {
    0x55, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xB8, 0x00, 0x00, 0x00, 0x48, 0x8D, 0xAC, 0x24, 0x80,
    0x00, 0x00, 0x00, 0x48, 0xC7, 0x45, 0x30, 0xFE, 0xFF, 0xFF, 0xFF, 0x48, 0x85, 0xD2, 0x0F, 0x84,
    0xD9, 0x01, 0x00, 0x00, 0x4C, 0x89, 0xC6, 0x4D, 0x85, 0xC0, 0x0F, 0x84, 0xCD, 0x01, 0x00, 0x00,
    0x48, 0x89, 0xD7, 0xE8, any, any, any, any, 0x48, 0x8B, 0x05, any, any, any, any, 0x48,
    0x85, 0xC0, 0x0F, 0x84, 0xB5, 0x01, 0x00, 0x00, 0xB1, 0x01, 0x31, 0xC0, 0xF0, 0x0F, 0xB0, 0x0D,
    any, any, any, any, 0x0F, 0x85, 0x49, 0x01, 0x00, 0x00
};

// Vodka 0.6.3 uses the same vertex-copy caller and window triplet, but
// its longer update saves r12-r15 and keeps the stream pointer in r15.
// Match through the lock branch, as for both Larp layouts above.
static constexpr uint16_t updateWithR15[] = {
    0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x98,
    0x00, 0x00, 0x00, 0x48, 0x8D, 0xAC, 0x24, 0x80, 0x00, 0x00, 0x00, 0x48, 0xC7, 0x45, 0x10, 0xFE,
    0xFF, 0xFF, 0xFF, 0x48, 0x85, 0xD2, 0x0F, 0x84, 0x7F, 0x04, 0x00, 0x00, 0x4C, 0x89, 0xC6, 0x4D,
    0x85, 0xC0, 0x0F, 0x84, 0x73, 0x04, 0x00, 0x00, 0x49, 0x89, 0xD7, 0xE8, any, any, any, any,
    0x48, 0x8B, 0x05, any, any, any, any, 0x48, 0x85, 0xC0, 0x0F, 0x84, 0x5B, 0x04, 0x00, 0x00,
    0xB1, 0x01, 0x31, 0xC0, 0xF0, 0x0F, 0xB0, 0x0D, any, any, any, any, 0x0F, 0x85, 0xEC, 0x03,
    0x00, 0x00
};

// Vodka 0.7.7 still submits (windows, memory, len) through the same caller.
// The new range layout spills memory to the stack and later reloads it
// to compute the end. Require both null checks and the complete range setup.
static constexpr uint16_t update077[] = {
    0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xB8,
    0x00, 0x00, 0x00, 0x48, 0x8D, 0xAC, 0x24, 0x80, 0x00, 0x00, 0x00, 0x48, 0xC7, 0x45, 0x30, 0xFE,
    0xFF, 0xFF, 0xFF, 0x48, 0x89, 0x55, 0x20, 0x48, 0x85, 0xD2, 0x0F, 0x84, 0x5D, 0x01, 0x00, 0x00,
    0x4C, 0x89, 0xC6, 0x4D, 0x85, 0xC0, 0x0F, 0x84, 0x51, 0x01, 0x00, 0x00, 0xE8, any, any, any,
    any, 0x48, 0x8B, 0x05, any, any, any, any, 0x48, 0x85, 0xC0, 0x0F, 0x84, 0x3C, 0x01, 0x00,
    0x00, 0xE8, any, any, any, any, 0x24, 0x01, 0x48, 0x83, 0x3D, any, any, any, any, 0xFF,
    0x0F, 0x84, 0x3B, 0x01, 0x00, 0x00, 0x88, 0x45, 0x2F, 0x48, 0x8B, 0x55, 0x20, 0x48, 0x01, 0xD6,
    0x48, 0x8D, 0x4D, 0xB0, 0x48, 0x89, 0x75, 0xD0, 0x49, 0x89, 0xF0, 0xE8, any, any, any, any
};

// Vodka 0.8.1 (vodka.exe PE 6B261629): the same (windows, memory, len)
// entry and the same streamed::filled source. Memory stays in RDI instead of
// a stack spill, and the state lock, panic and poison checks are inlined.
// Require both null checks, note_windows(&windows), the lock and state checks
// and the complete range setup (RDX = memory, R8 = memory + len).
static constexpr uint16_t update081[] = {
    0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xB8,
    0x00, 0x00, 0x00, 0x48, 0x8D, 0xAC, 0x24, 0x80, 0x00, 0x00, 0x00, 0x48, 0xC7, 0x45, 0x30, 0xFE,
    0xFF, 0xFF, 0xFF, 0x48, 0x85, 0xD2, 0x0F, 0x84, 0x02, 0x05, 0x00, 0x00, 0x4C, 0x89, 0xC6, 0x4D,
    0x85, 0xC0, 0x0F, 0x84, 0xF6, 0x04, 0x00, 0x00, 0x48, 0x89, 0xD7, 0xE8, any, any, any, any,
    0x48, 0x8B, 0x05, any, any, any, any, 0x48, 0x85, 0xC0, 0x0F, 0x84, 0xDE, 0x04, 0x00, 0x00,
    0xB1, 0x01, 0x31, 0xC0, 0xF0, 0x0F, 0xB0, 0x0D, any, any, any, any, 0x0F, 0x85, 0x5C, 0x04,
    0x00, 0x00, 0x48, 0x8B, 0x05, any, any, any, any, 0x48, 0xD1, 0xE0, 0x48, 0x85, 0xC0, 0x0F,
    0x85, 0x68, 0x04, 0x00, 0x00, 0x0F, 0xB6, 0x05, any, any, any, any, 0x48, 0x83, 0x3D, any,
    any, any, any, 0xFF, 0x0F, 0x84, 0x89, 0x04, 0x00, 0x00, 0xC7, 0x45, 0x24, 0x00, 0x00, 0x00,
    0x00, 0x48, 0x01, 0xFE, 0x48, 0x8D, 0x4D, 0xB0, 0x48, 0x89, 0xFA, 0x49, 0x89, 0xF0, 0xE8, any,
    any, any, any
};

// Some builds inline streamed::filled in the vertex-copy callback. After
// both null checks they call note_windows(&windows), then pieces::filled
// (memory in RCX, length in RDX). Never call the latter with the combined ABI.
static constexpr uint16_t splitCopy[] = {
    0x55, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x48, 0x48, 0x8D, 0x6C, 0x24, 0x40, 0x48, 0xC7, 0x45,
    0x00, 0xFE, 0xFF, 0xFF, 0xFF, 0x48, 0x89, 0xCF, 0x48, 0x8B, 0x05, any, any, any, any, 0xFF,
    0xD0, 0x48, 0x89, 0xC6, 0x48, 0x8B, 0x47, 0x20, 0x48, 0x85, 0xC0, 0x74, 0x20, 0x48, 0x8B, 0x40,
    0x20, 0x48, 0x85, 0xC0, 0x74, 0x17, 0x8B, 0x48, 0x08, 0x0F, 0xB7, 0x78, 0x0C, 0x81, 0xE7, 0xFF,
    0x0F, 0x00, 0x00, 0x48, 0x0F, 0xAF, 0xF9, 0x48, 0x8B, 0x58, 0x18, 0xEB, 0x04, 0x31, 0xFF, 0x31,
    0xDB, 0x48, 0x8B, 0x05, any, any, any, any, 0x48, 0x8B, 0x00, 0x48, 0x8B, 0x0D, any, any,
    any, any, 0x48, 0x8B, 0x09, 0x48, 0x8B, 0x15, any, any, any, any, 0x48, 0x8B, 0x12, 0x48,
    0x89, 0x45, 0xE8, 0x48, 0x89, 0x4D, 0xF0, 0x48, 0x89, 0x55, 0xF8, 0x48, 0x85, 0xFF, 0x74, 0x1B,
    0x48, 0x85, 0xDB, 0x74, 0x16, 0x48, 0x8D, 0x4D, 0xE8, 0xE8, any, any, any, any, 0x90, 0x48,
    0x89, 0xD9, 0x48, 0x89, 0xFA, 0xE8, any, any, any, any, 0x90, 0x48, 0x89, 0xF0, 0x48, 0x83,
    0xC4, 0x48, 0x5B, 0x5F, 0x5E, 0x5D, 0xC3
};
static constexpr uint16_t noteWindows[] = {
    0x56, 0x48, 0x81, 0xEC, 0x10, 0x01, 0x00, 0x00, 0x4C, 0x8B, 0x05, any, any, any, any, 0x48,
    0x8B, 0x11, 0x48, 0x8B, 0x41, 0x08, 0x49, 0x39, 0xC0, 0x75, 0x1D, 0x4C, 0x8B, 0x05, any, any,
    any, any, 0x49, 0x39, 0xD0, 0x75, 0x11, 0x4C, 0x8B, 0x05, any, any, any, any, 0x4C, 0x3B,
    0x41, 0x10, 0x0F, 0x84, 0xB3, 0x01, 0x00, 0x00
};
static constexpr uint16_t updatePieces[] = {
    0x55, 0x56, 0x57, 0x48, 0x81, 0xEC, 0xC0, 0x00, 0x00, 0x00, 0x48, 0x8D, 0xAC, 0x24, 0x80, 0x00,
    0x00, 0x00, 0x48, 0xC7, 0x45, 0x38, 0xFE, 0xFF, 0xFF, 0xFF, 0x48, 0x8B, 0x05, any, any, any,
    any, 0x48, 0x85, 0xD2, 0x0F, 0x84, 0xC2, 0x01, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x0F, 0x84, 0xB9,
    0x01, 0x00, 0x00, 0x41, 0xB0, 0x01, 0x31, 0xC0, 0xF0, 0x44, 0x0F, 0xB0, 0x05, any, any, any,
    any, 0x0F, 0x85, 0x2F, 0x01, 0x00, 0x00, 0x48, 0x8B, 0x05, any, any, any, any, 0x48, 0xD1,
    0xE0, 0x48, 0x85, 0xC0, 0x0F, 0x85, 0x4A, 0x01, 0x00, 0x00, 0x31, 0xC0, 0x44, 0x0F, 0xB6, 0x05,
    any, any, any, any, 0x48, 0x83, 0x3D, any, any, any, any, 0xFF, 0x0F, 0x84, 0x5B, 0x01,
    0x00, 0x00, 0x89, 0x45, 0x30, 0x48, 0x01, 0xCA, 0x48, 0x89, 0x4D, 0x20, 0x48, 0x89, 0x55, 0x18
};

template<size_t N>
bool matches(const uint8_t* code, const uint16_t (&layout)[N])
{
    for (size_t i = 0; i < N; ++i)
        if (layout[i] != any && layout[i] != code[i]) return false;
    return true;
}
static uintptr_t target(uintptr_t src, const uint8_t* bytes, size_t offset)
{
    int32_t rel;
    memcpy(&rel, bytes + offset, sizeof rel);
    return src + offset + 4 + static_cast<int64_t>(rel);
}
static bool local(uintptr_t a, size_t n, bool code)
{
    MEMORY_BASIC_INFORMATION m{};
    if (!VirtualQuery(reinterpret_cast<void*>(a), &m, sizeof m) || m.AllocationBase != GetModuleHandleW(nullptr) ||
        m.State != MEM_COMMIT || m.Type != MEM_IMAGE || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    const DWORD access = m.Protect & 0xff;
    const bool executable = access == PAGE_EXECUTE_READ || access == PAGE_EXECUTE || access == PAGE_EXECUTE_WRITECOPY || access == PAGE_EXECUTE_READWRITE;
    return executable == code && n <= m.RegionSize && a - reinterpret_cast<uintptr_t>(m.BaseAddress) <= m.RegionSize - n;
}
template<size_t N>
static bool matchesUpdate(uintptr_t addr, const uint16_t (&layout)[N])
{
    uint8_t code[N]{};
    return local(addr, N, true) && safe_read(addr, code, N) && matches(code, layout);
}
// A build not listed above: what its callback does tells which function takes the range, and that function
// must leave for an empty range before it does anything else. All of it lies in the runner's own code.
static bool follow(uintptr_t hook, renderer_call::Found& f)
{
    using namespace renderer_call;
    uint8_t code[0x100]{}, start[0x80]{};
    if (!local(hook, sizeof code, true) || !safe_read(hook, code, sizeof code)) return false;
    const auto slot = [](uintptr_t at) {
        uint64_t to = 0;
        if (!local(at, 8, false) || !safe_read(at, &to, 8)) return Name::Unknown;
        return to == g_base + ML_RVA_WIN_A ? Name::SlotA : to == g_base + ML_RVA_WIN_SIZE ? Name::SlotSize :
               to == g_base + ML_RVA_WIN_B ? Name::SlotB : Name::Unknown;
    };
    if (!Walk::callback(code, sizeof code, hook, slot, f) || (f.note && !local(f.note, 16, true))) return false;
    return local(f.filled, sizeof start, true) && safe_read(f.filled, start, sizeof start) &&
           Walk::filled(start, sizeof start, !f.note);
}
} // namespace face_display
struct MlWindows {
    uint64_t cpu, size, gpu;
};
int g_ml_direct = 0;  // 0 not checked (or looked at again later), 1 usable, -1 not this Larp, -2 it faulted once: never again
std::string g_ml_direct_why;
uintptr_t g_ml_direct_fn = 0;
uintptr_t g_ml_note_fn = 0;  // nonzero only for the split ABI
bool g_ml_followed = false;  // found by what the callback does, not by a layout known byte for byte
double g_ml_direct_again = 0;  // a check that failed for a reason that may pass later (the detour / window globals not in place yet)
bool ml_direct_ok()
{
    if (g_ml_direct)
        return g_ml_direct > 0;
    if (g_now < g_ml_direct_again)
        return false;
    g_ml_direct = -1;
    const auto no = [](const char* why) {
        g_ml_direct_why = why;
        return false;
    };
    const auto later = [](const char* why) {  // (review 12-11: not cached for good - Larp may not have put these in yet)
        g_ml_direct = 0;
        g_ml_direct_again = g_now + 2.0;
        g_ml_direct_why = std::string(why) + " (looked at again in 2 s)";
        return false;
    };

    if (!g_base) return later("waiting for game memory");
    uint8_t j[5] = {}, r[14] = {};
    if (!safe_read(g_base + ML_RVA_FILL0, j, sizeof j) || j[0] != 0xE9)
        return later("the game's fill 0 is not detoured (no E9)");
    int32_t rel = 0;
    memcpy(&rel, j + 1, 4);
    // larp-loader detour.rs: the five-byte jump goes to the hook itself where it is in reach, else to a relay
    // "jmp [rip+0]; <hook>" in a page near the target
    const uintptr_t to = g_base + ML_RVA_FILL0 + 5 + static_cast<int64_t>(rel);
    uint64_t hook = to;

    using namespace face_display;
    if (!local(hook, sizeof(vertexCopy) / sizeof(uint16_t), true)) {
        if (!safe_read(to, r, sizeof r) || r[0] != 0xFF || r[1] != 0x25 || r[2] || r[3] || r[4] || r[5])
            return later("waiting for the renderer callback");
        memcpy(&hook, r + 6, 8);
    }
    uint8_t v[std::size(splitCopy)]{};
    const auto other = [&](const char* why) {  // no layout known byte for byte
        renderer_call::Found f;
        if (!g_cfg.face_any_runner || !follow(hook, f)) return no(why);
        g_ml_note_fn = f.note;
        g_ml_direct_fn = f.filled;
        g_ml_followed = true;
        g_ml_direct = 1;
        g_ml_direct_why.clear();
        return true;
    };
    const bool combined = local(hook, std::size(vertexCopy), true) &&
                          safe_read(hook, v, std::size(vertexCopy)) && matches(v, vertexCopy);
    if (!combined && (!local(hook, sizeof v, true) || !safe_read(hook, v, sizeof v) || !matches(v, splitCopy)))
        return other("renderer has no compatible vertex-copy callback or refresh API");
    const size_t first = combined ? 0x56 : 0x54;
    const uintptr_t globals = target(hook, v, first);
    if (!local(globals, 24, false) || target(hook, v, first + 10) != globals + 8 || target(hook, v, first + 20) != globals + 16)
        return other("renderer window layout differs");
    const uintptr_t filled = target(hook, v, combined ? 0x82 : 0x96);
    uintptr_t note = 0;
    if (combined) {
        if (!matchesUpdate(filled, update) && !matchesUpdate(filled, updateWithRbx) &&
            !matchesUpdate(filled, updateWithR15) && !matchesUpdate(filled, update077) &&
            !matchesUpdate(filled, update081))
            return other("renderer range update has a different calling sequence");
    } else {
        note = target(hook, v, 0x8a);
        if (!matchesUpdate(note, noteWindows) || !matchesUpdate(filled, updatePieces))
            return other("renderer split window/range update has a different calling sequence");
    }
    uint64_t wg[3] = {};
    if (!safe_read(globals, wg, sizeof wg) || wg[0] != g_base + ML_RVA_WIN_A || wg[1] != g_base + ML_RVA_WIN_SIZE || wg[2] != g_base + ML_RVA_WIN_B)
        return later("Larp's window globals do not name the title's window globals");
    g_ml_note_fn = note;
    g_ml_direct_fn = filled;
    g_ml_direct = 1;
    g_ml_direct_why.clear();
    return true;
}
int ml_call_filled(uintptr_t note, uintptr_t fn, const MlWindows* w, uintptr_t mem, size_t len)
{
    using Filled = void(__fastcall*)(const void*, uint64_t, uint64_t);
    using Note = void(__fastcall*)(const MlWindows*);
    using Pieces = void(__fastcall*)(uintptr_t, size_t);
    __try {
        if (note) {
            reinterpret_cast<Note>(note)(w);
            reinterpret_cast<Pieces>(fn)(mem, len);
        } else {
            reinterpret_cast<Filled>(fn)(w, mem, len);
        }
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// Resolve capability separately from submitting a face. A supported layout
// alone cannot establish that an edit was sent or displayed.
static int ml_refresh_ready()
{
    using namespace face_display;
    if (fault) return 0;
    if (!checked) {
        checked = true;
        const auto host = GetModuleHandleW(nullptr);
        auto fn = reinterpret_cast<Refresh>(GetProcAddress(host, "larp_refresh"));
        auto query = reinterpret_cast<Contract>(GetProcAddress(host, "larp_refresh_version"));
        if (fn && query) {
            const int ok = contract(query);
            if (ok < 0) {
                fault = true;
                g_ml_direct = -2;
                g_ml_direct_why = "renderer API query failed";
                return -1;
            }
            if (ok > 0) api = fn;
        }
    }
    return api || ml_direct_ok() ? 1 : 0;
}
// 1 submitted, 0 unavailable, -1 fault. Never retry a fault.
int ml_direct_refresh(uintptr_t mem, size_t len)
{
    using namespace face_display;
    if (!mem || !len || len > (256u << 20) || mem + len < mem) return 0;
    const int ready = ml_refresh_ready();
    if (ready != 1) return ready;
    if (api) {
        const int result = refresh(api, mem, len);
        if (result < 0) {
            fault = true;
            g_ml_direct = -2;
            g_ml_direct_why = "renderer API failed";
        }
        if (!result) g_ml_direct_why = "renderer API declined the range, retry pending";
        return result;
    }
    MlWindows w{};
    if (!safe_read(g_base + ML_RVA_WIN_A, &w.cpu, 8) || !safe_read(g_base + ML_RVA_WIN_SIZE, &w.size, 8) || !safe_read(g_base + ML_RVA_WIN_B, &w.gpu, 8) || !w.size) {
        g_ml_direct_why = "waiting for the renderer memory window";
        return 0;
    }
    const int r = ml_call_filled(g_ml_note_fn, g_ml_direct_fn, &w, mem, len);
    if (r < 0) {  // (review 12-11) a fault inside Larp may leave its table lock held or its panic count up: never called
        fault = true;
        g_ml_direct = -2;  // again this session - not by a switch, not by the give-back, not by a command
        g_ml_direct_why = "renderer callback faulted, disabled until restart";
    }
    return r;
}

namespace face_display {
// Identify the executable in support logs without logging a player's directory.
// This identity never selects or enables an ABI.
static std::string hostName()
{
    char path[MAX_PATH]{};
    const DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    const char* name = n && n < MAX_PATH ? path : "unknown";
    if (const char* slash = strrchr(name, '\\')) name = slash + 1;
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    uint32_t offset = 0, stamp = 0;
    if (safe_read(base + 0x3c, &offset, sizeof offset) && offset <= 0x10000)
        safe_read(base + offset + 8, &stamp, sizeof stamp);
    char id[32]{};
    snprintf(id, sizeof id, " PE=%08X", stamp);
    return std::string(name) + id;
}
static void report(const std::string& detail, bool mesh = true)
{
    static const std::string host = hostName();
    const std::string line = "face display: " + detail + " | host=" + host +
        (mesh ? " | 17 mesh sliders (jaw/chin/cheeks/nose/lips)" : " | 19 pose sliders (head/eyes/ears/teeth/neck)");
    logf("%s", line.c_str());
    g_host.log(VISE_LOG_INFO, "[modmee] " + line);
}
// Probe once the first compatible head is present. No mesh writes or
// renderer submissions are needed to diagnose a new host build.
static void check_layout()
{
    if (checked) return;
    if (ml_refresh_ready() == 1)
        report(std::string(api ? "layout ready (renderer API)" : g_ml_note_fn ? "layout ready (split)" : "layout ready (combined)") +
               (g_ml_followed ? ", found by following the callback" : ""));
    else
        report(std::string(g_ml_direct < 0 ? "refresh disabled: " : "refresh pending: ") + g_ml_direct_why);
}
} // namespace face_display

// Forward only the position stream just written by the face editor. The
// renderer may hold a separate copy. Never replay bytes from an old actor.
bool fm_present(const FmHead& h, const std::vector<uint64_t>& words)
{
    if (!fm_holds(h, words)) return false;
    const int r = ml_direct_refresh(h.at, 0x80 + sizeof(uint64_t) * h.n);
    // A temporary wait and permanent rejection can both return zero.
    // Include the reason in the transition key. A void callback only
    // confirms submission, not that the renderer drew a matching piece.
    static std::string reported;
    const std::string status = r == 1 ?
        (face_display::api ? "refresh 1 (renderer API)" : g_ml_note_fn ? "refresh 1 (split renderer callback)" : "refresh 1 (renderer callback)") :
        std::string(g_ml_direct < 0 ? "refresh disabled: " : "refresh pending: ") +
        (g_ml_direct_why.empty() ? "waiting for renderer" : g_ml_direct_why);
    if (status != reported) {
        face_display::report(status);
        reported = status;
    }
    return r == 1;
}
