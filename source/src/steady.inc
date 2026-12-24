// One part of the mod on its own: what goes wrong in it stays in it (core/steady.hpp decides, core/fault.hpp catches).
//
// Why: both script hosts run the mod's tick behind a guard of their own and drop the whole mod for the session after the first
// memory fault that reaches it (VISE offline_core.cpp "quarantine", ViceHook shvihost.cpp "a tick faulted: it is dropped"). One
// bad read in the hair or the eye colours was the end of F5 until the game was started again. No player's log showed one so
// far, so this closes a hole in the code, not a crash that was seen. modmee.ini fault_guard=0: as before.

// When the tick ran last and when F5's input was read last (GetTickCount64). The F5 window's thread looks at them.
std::atomic<uint64_t> g_tick_beat{0}, g_editor_beat{0};
std::atomic<bool> g_panel_loading{false};  // the tick saw a loading or black screen and left the game alone
// When the F5 window itself heard the editor's key; the same, or Esc, or its X.
std::atomic<uint64_t> g_panel_key{0}, g_panel_asked{0};
// What the player reads at the next opening of F5 (a note of the last visit is thrown away there).
std::string g_cc_later_note;

struct SteadyNote {
    char text[220];
    SteadyNote() { text[0] = 0; }
};
// "game+0x1234" or "somemod.dll+0x1234": whose code it was
void steady_where(uintptr_t at, char* out, size_t n)
{
    if (g_base && at >= g_base && at < g_base + IMAGE_SIZE_1021) {
        snprintf(out, n, "game+0x%llx", static_cast<unsigned long long>(at - g_base));
        return;
    }
    HMODULE m = nullptr;
    char path[MAX_PATH] = "";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(at), &m) && m &&
        GetModuleFileNameA(m, path, sizeof path - 1)) {
        const char* name = strrchr(path, '\\');
        snprintf(out, n, "%s+0x%llx", name ? name + 1 : path, static_cast<unsigned long long>(at - reinterpret_cast<uintptr_t>(m)));
    } else
        snprintf(out, n, "%p, outside every module", reinterpret_cast<void*>(at));
}
void steady_words(const fault::Report& r, SteadyNote& note)
{
    char where[120];
    steady_where(r.at, where, sizeof where);
    if (r.kind >= 0)
        snprintf(note.text, sizeof note.text, "memory at %p cannot be %s (code %08x at %s)", reinterpret_cast<void*>(r.addr),
                 r.kind == 1 ? "written" : r.kind == 8 ? "run" : "read", r.code, where);
    else
        snprintf(note.text, sizeof note.text, "fault %08x at %s", r.code, where);
}
void steady_plain(const char* what, SteadyNote& note)  // an error's own text may hold a name in any alphabet
{
    size_t k = 0;
    for (; what && what[k] && k + 1 < sizeof note.text; ++k)
        note.text[k] = what[k] >= 32 && what[k] < 127 ? what[k] : '?';
    note.text[k] = 0;
}
// Runs f. False: it was stopped, `note` says by what. (The try for C++ errors and the __try for faults live in two functions:
// the Windows compiler takes only one kind in each.)
template <class F>
bool steady_try(F& f, SteadyNote& note)
{
    struct Call {
        F* f;
        SteadyNote* note;
        bool ok;
        static void run(void* p)
        {
            Call& c = *static_cast<Call*>(p);
            try {
                (*c.f)();
                c.ok = true;
            } catch (const std::exception& e) {
                steady_plain(e.what(), *c.note);
            }
        }
    } c{&f, &note, false};
    fault::Report r;
    if (fault::run(&Call::run, &c, &r))
        return c.ok;
    steady_words(r, note);
    return false;
}
void steady_say(const steady::Part& p, steady::Part::Next next, const SteadyNote& note)
{
    using Part = steady::Part;
    if (next == Part::Goes && p.faults > Part::row_most)
        return;  // the first ones and every rest are enough for a log
    char then[120];
    if (next == Part::Goes)
        snprintf(then, sizeof then, "the rest of it was skipped this time, everything else goes on");
    else if (next == Part::Rests)
        snprintf(then, sizeof then, "it rests for %llu s now, everything else goes on", static_cast<unsigned long long>(p.rest() / 1000));
    else
        snprintf(then, sizeof then, "it stays off until the game is started again, everything else goes on");
    logf("error in \"%s\" (%u so far, last finished step \"%s\"): %s - %s", p.name, p.faults, g_tkp.last, note.text, then);
}
// One part of the tick. False: it did not run to its end, or it is resting.
template <class F>
bool steady_part(steady::Part& p, F&& f)
{
    if (!g_cfg.fault_guard) {
        f();
        return true;
    }
    if (!p.ready(GetTickCount64()))
        return false;
    SteadyNote note;
    if (steady_try(f, note))
        return true;
    const auto next = p.fault(GetTickCount64());
    steady_say(p, next, note);
    if (next == steady::Part::Stops)
        g_cc_later_note = std::string("A part of Modmee (") + p.name + ") kept failing and is off until the game is started again. modmee.log says more.";
    return false;
}
// STEADY("eye colours", iris_live::tick(););  a part that stays off when it keeps failing
// STEADY_VITAL("hotkeys", choice_tick(););    one that only ever rests
#define STEADY_PART(what, vital, ...)             \
    do {                                          \
        static steady::Part part_{what, vital};   \
        steady_part(part_, [&] { __VA_ARGS__ });  \
    } while (0)
#define STEADY(what, ...) STEADY_PART(what, false, __VA_ARGS__)
#define STEADY_VITAL(what, ...) STEADY_PART(what, true, __VA_ARGS__)
// A thread of the mod's own, or a window procedure. An error nobody catches there ends the whole game: no script host stands
// around it. Here it is written to the log and only this piece of work ends. False: it was stopped.
template <class F>
bool steady_thread(const char* what, F&& f)
{
    if (!g_cfg.fault_guard) {
        f();
        return true;
    }
    SteadyNote note;
    try {
        if (steady_try(f, note))
            return true;
    } catch (...) {
        steady_plain("an error without a name", note);
    }
    logf("error in %s: %s - this piece of work ends here, the game goes on", what, note.text);
    return false;
}
