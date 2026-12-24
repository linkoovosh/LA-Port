#pragma once
// A hardware fault (a read or write of memory that is gone, a broken instruction) caught where it happens, so that everything
// else goes on. The idea is Villain Wear's, see NOTICE-villain-wear.md; its handler works another way and none of it is here.
// Errors thrown by C++ code are not handled here: they have their own way out.
#include <cstdint>

namespace fault {

struct Report {
    uint32_t code = 0;   // 0: nothing happened
    uintptr_t at = 0;    // the instruction
    uintptr_t addr = 0;  // the memory it wanted (known for the first two codes below)
    int kind = -1;       // 0 read, 1 write, 8 run
};

// What a part of the mod is stopped for. Everything else goes on to whoever waits for it: the game's and the script host's
// own signals, a debugger's, a full stack (that one needs its guard page back first).
constexpr bool ours(uint32_t code)
{
    return code == 0xC0000005u ||  // access violation
           code == 0xC0000006u ||  // a page of a file that can no longer be read
           code == 0xC000001Du ||  // not an instruction
           code == 0xC0000096u ||  // an instruction only Windows may use
           code == 0xC0000094u ||  // a division by zero
           code == 0xC0000095u;    // a division whose result does not fit
}

#if defined(_WIN32) || defined(MODMEE_FAULT_TEST)
inline int note(const EXCEPTION_POINTERS* p, Report* r)
{
    const EXCEPTION_RECORD* e = p ? p->ExceptionRecord : nullptr;
    if (!e || !ours(static_cast<uint32_t>(e->ExceptionCode)))
        return EXCEPTION_CONTINUE_SEARCH;
    r->code = static_cast<uint32_t>(e->ExceptionCode);
    r->at = reinterpret_cast<uintptr_t>(e->ExceptionAddress);
    if (r->code <= 0xC0000006u && e->NumberParameters >= 2) {
        r->kind = static_cast<int>(e->ExceptionInformation[0]);
        r->addr = static_cast<uintptr_t>(e->ExceptionInformation[1]);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
// The same for a callback inside one of the game's routines: nothing may leave it, so it takes every fault there is.
inline int note_any(const EXCEPTION_POINTERS* p, Report* r)
{
    if (note(p, r) != EXCEPTION_EXECUTE_HANDLER && p && p->ExceptionRecord) {
        r->code = static_cast<uint32_t>(p->ExceptionRecord->ExceptionCode);
        r->at = reinterpret_cast<uintptr_t>(p->ExceptionRecord->ExceptionAddress);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
// Runs fn(with). False: it was stopped by a fault, and what it had built on the stack was taken down (the parts that call
// this are compiled with /EHa). No C++ object may live in this function itself.
inline bool run(void (*fn)(void*), void* with, Report* r)
{
    __try {
        fn(with);
        return true;
    } __except (note(GetExceptionInformation(), r)) {
        return false;
    }
}
#endif

}  // namespace fault
