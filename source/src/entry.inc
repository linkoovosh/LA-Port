// ------------------------------------------------------------------------------------------------
// entry.inc - the first bytes of a game routine Modmee puts a stub in front of, when another mod was there first, comes later,
// or takes its own jump out again while the game runs.
//
// Up to 0.42.2 only VISE's jump at the pose routine was known. Any other mod's jump there kept the face sliders, the body
// height, the bounce and the clothes fit off for the whole session (#127: that mod hooks the same routine; Kerosene hooks it
// and the two routines the hair and the lashes need as well), and a jump at the dress, skin or hair routines kept those off.
// Now the stub goes in front of a jump of a known form (core/steady.hpp jump_at), and what that jump leads to runs as "the
// routine". Only as many bytes are written as the other jump takes: the other mod's code goes on right behind them.
// To go in front instead of refusing is Villain Wear's idea, see NOTICE-villain-wear.md.
// GUESS: read in the other mods' public source and run here as machine code, not tried in the game together with them.
// modmee.ini hook_chain=0: as 0.42.2.
// ------------------------------------------------------------------------------------------------
void* st_page_near(uintptr_t target);  // posehook.inc: a page for code within reach of a five-byte jump
int st_patch_code(uintptr_t target, const uint8_t* bytes, size_t n, size_t guard, const uint8_t* was);  // posehook.inc

enum class Entry {
    Unread,   // the bytes cannot be read
    Own,      // the routine's own
    Ours,     // our jump
    Over,     // our jump is in, and somebody else's in front of it: theirs runs what it found, which is our stub
    Front,    // another mod's jump over the routine's own start
    Strange,  // anything else
};
struct EntrySeen {
    Entry what = Entry::Unread;
    steady::Jump jump;  // Over, Front
    uint8_t now[24] = {};
};
constexpr size_t ENTRY_TRAMP2 = 0x800;  // where in the stub's page the second way into the routine is put (entry_plan "again")

// OUT: the routine's first WHOLE bytes with a jump to STUB in them. FOUND: what is there now; OTHER: how many bytes of that are
// another mod's jump (0: none). Returns how many bytes change hands, 0: the stub is out of a five-byte jump's reach.
size_t entry_with(uint8_t* out, const uint8_t* found, size_t whole, uint32_t other, uintptr_t at, uintptr_t stub)
{
    memcpy(out, found, whole);
    if (other == 5) {
        const int64_t distance = static_cast<int64_t>(stub - (at + 5));
        const auto near_by = static_cast<int32_t>(distance);
        if (near_by != distance)
            return 0;
        out[0] = 0xE9;
        memcpy(out + 1, &near_by, 4);
        return 5;
    }
    const uint8_t far_jump[6] = {0xFF, 0x25, 0, 0, 0, 0};
    const uint64_t to = stub;
    memcpy(out, far_jump, sizeof far_jump);
    memcpy(out + 6, &to, 8);
    if (other)
        return 14;
    memset(out + 14, 0x90, whole - 14);
    return whole;
}
template <class Hook>
EntrySeen entry_look(const Site& s, const Hook* hk)
{
    EntrySeen e;
    const size_t whole = s.bytes.size();
    const auto n = static_cast<uint32_t>(whole);
    const uintptr_t at = g_base + s.rva;
    if (whole < 14 || whole > sizeof e.now || !safe_read(at, e.now, whole))
        return e;
    if (!memcmp(e.now, s.bytes.data(), whole)) {
        e.what = Entry::Own;
        return e;
    }
    const auto leads = [](const steady::Jump& j) { return j && (j.to < g_base || j.to >= g_base + IMAGE_SIZE_1021) && runs_code(j.to, 1); };
    if (hk && hk->installed) {
        const steady::Jump before = steady::jump_at(hk->saved, s.bytes.data(), n, at);
        for (const uint32_t form : {before.len, 5u}) {  // as it was put in; the short form, as it is put in again
            uint8_t ours[24];
            if (!entry_with(ours, hk->saved, whole, form, at, reinterpret_cast<uintptr_t>(hk->stub)))
                continue;
            if (!memcmp(e.now, ours, whole)) {
                e.what = Entry::Ours;
                return e;
            }
            e.jump = steady::jump_at(e.now, ours, n, at);
            if (leads(e.jump)) {
                e.what = Entry::Over;
                return e;
            }
        }
    }
    e.jump = steady::jump_at(e.now, s.bytes.data(), n, at);
    e.what = leads(e.jump) ? Entry::Front : Entry::Strange;
    return e;
}
// Follows a jump over the little pages most hook libraries put in between, to the code it is really about.
uintptr_t entry_follow(uintptr_t to)
{
    for (int i = 0; i < 4; ++i) {
        uint8_t b[14];
        uint64_t next = 0;
        if (!safe_read(to, b, sizeof b))
            break;
        int32_t rel = 0;
        if (b[0] == 0xE9) {
            memcpy(&rel, b + 1, 4);
            next = to + 5 + static_cast<intptr_t>(rel);
        } else if (b[0] == 0xFF && b[1] == 0x25) {
            memcpy(&rel, b + 2, 4);
            if (!safe_read(to + 6 + static_cast<intptr_t>(rel), &next, 8))
                break;
        } else if (b[0] == 0x48 && b[1] == 0xB8 && b[10] == 0xFF && b[11] == 0xE0)
            memcpy(&next, b + 2, 8);
        if (!next || !runs_code(static_cast<uintptr_t>(next), 1))
            break;
        to = static_cast<uintptr_t>(next);
    }
    return to;
}
// Another Modmee in this game (its stub's page begins with the name)? Two in a row would move everything twice.
bool entry_modmee(uintptr_t to)
{
    uint32_t name = 0;
    return safe_read(to & ~uintptr_t{0xFFFF}, &name, 4) && (name == 0x4D444F4D || name == 0x45444F4D || name == 0x45544F4D);
}
// Our stub leads into the other mod from now on: its module stays loaded until the game ends, also when that mod is taken out.
void entry_keep(uintptr_t to)
{
    HMODULE m = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCSTR>(entry_follow(to)), &m);
}
void entry_go(uint8_t* t, uint64_t to)  // jmp [rip+0]; the address
{
    const uint8_t far_jump[6] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(t, far_jump, sizeof far_jump);
    memcpy(t + 6, &to, 8);
}
// Can the way on into the routine of a stub an earlier core left behind (PROBE, a copy of what stands at A) be trusted?
template <class Hook>
bool entry_sound(const Hook& probe, uintptr_t a, const Site& s)
{
    const size_t whole = s.bytes.size();
    uint8_t way[24] = {};
    if ((probe.tramp != a + offsetof(Hook, tramp_code) && probe.tramp != a + ENTRY_TRAMP2) || !safe_read(static_cast<uintptr_t>(probe.tramp), way, whole))
        return false;
    if (!memcmp(probe.saved, s.bytes.data(), whole))
        return !memcmp(way, probe.saved, whole);
    return steady::jump_at(probe.saved, s.bytes.data(), static_cast<uint32_t>(whole), g_base + s.rva) && way[0] == 0xFF && way[1] == 0x25;
}

struct EntryWrite {
    uintptr_t target = 0;
    uint8_t bytes[24] = {}, was[24] = {};  // `was`: only while these are still there
    size_t n = 0;                          // 0: the stub is in place, there is nothing to write
    bool front = false, vise = false;      // in front of another mod's jump; of the form VISE uses
    bool again = false;                    // another mod took our jump out together with its own
    bool lost = false;                     // the stub was in place, and what stands there now is not known
    char beside[120] = "";                 // for the log
};
std::map<uintptr_t, int> g_entry_again;  // how often a jump was put in again
constexpr int ENTRY_VISE = 1, ENTRY_ANY = 2;  // `fronts`: what the stub may go in front of (0: only the routine's own bytes)
// What is written, and over what, so that HK is in front of the routine S. "": see w.n. Else why not. BUILD(h) fills a new page
// with this kind of stub and takes the routine's first bytes as they stand. WHAT: the routine's name for the log.
template <class Hook, class Build>
std::string entry_plan(EntryWrite& w, Hook*& hk, const Site& s, const char* env, const char* what, int fronts, Build build)
{
    w = {};
    w.target = g_base + s.rva;
    const size_t whole = s.bytes.size();
    const EntrySeen e = entry_look(s, hk);
    static std::map<uintptr_t, uint64_t> beside;  // said once per change
    if (hk && hk->installed) {
        w.lost = e.what != Entry::Own && e.what != Entry::Ours && e.what != Entry::Over;
        if (e.what != Entry::Own) {
            if (e.what != Entry::Ours && e.what != Entry::Unread && beside[w.target] != e.jump.to + 1) {
                beside[w.target] = e.jump.to + 1;
                char whose[120] = "?";
                if (e.jump)
                    steady_where(entry_follow(static_cast<uintptr_t>(e.jump.to)), whose, sizeof whose);
                logf("%s: another mod has changed it after Modmee (%s)%s", what, whose,
                     w.lost ? " in a way this version does not know. Modmee's part of it may be out until the game is started again" : "");
            }
            return "";
        }
        // The routine's own bytes are back: whoever wrote them took our jump out as well, so nothing leads to the stub now.
        if (g_entry_again[w.target] >= 3)
            return "another mod keeps taking Modmee's jump out";
        if (memcmp(hk->saved, e.now, whole) != 0) {  // it led on into the mod that is gone: the routine itself comes next now
            uint8_t* const way = reinterpret_cast<uint8_t*>(hk) + ENTRY_TRAMP2;
            memcpy(way, e.now, whole);
            entry_go(way + whole, w.target + whole);
            FlushInstructionCache(GetCurrentProcess(), way, whole + 14);
            memcpy(hk->saved, e.now, whole);
            InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&hk->tramp), static_cast<LONG64>(reinterpret_cast<uintptr_t>(way)));
        }
        w.again = true;
    } else {
        w.front = e.what == Entry::Front;
        w.vise = w.front && e.jump.len == 5 && !memcmp(e.now + 5, s.bytes.data() + 5, whole - 5);
        const bool twin = w.front && entry_modmee(static_cast<uintptr_t>(e.jump.to));
        if (e.what != Entry::Own && (!w.front || twin || !(fronts == ENTRY_ANY || (fronts == ENTRY_VISE && w.vise)))) {
            std::string why = std::string("the ") + what + " is not what this build expects";
            if (!g_cfg.hook_chain)
                return why;
            char at[100], bytes[40];
            if (twin)
                return why + " (a second copy of Modmee, or an older one that did not let go, is in this game: keep one and start the game again)";
            if (e.what == Entry::Unread)
                return why + " (it cannot be read)";
            snprintf(bytes, sizeof bytes, "%02x %02x %02x %02x %02x %02x %02x %02x", e.now[0], e.now[1], e.now[2], e.now[3], e.now[4], e.now[5], e.now[6], e.now[7]);
            why += std::string(" (another mod or the runner has changed it: ") + bytes;
            if (e.jump) {
                steady_where(entry_follow(static_cast<uintptr_t>(e.jump.to)), at, sizeof at);
                why += std::string(", ") + at;
            }
            return why + ")";
        }
        if (hk && memcmp(hk->saved, e.now, whole) != 0)
            hk = nullptr;  // built for other first bytes and never put in place
        if (!hk) {
            auto* h = static_cast<Hook*>(w.front && e.jump.len == 5 ? st_page_near(w.target)
                                                                    : VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
            if (!h)
                return "no memory for the stub";
            build(h);
            if (w.front)
                entry_go(h->tramp_code, e.jump.to);
            FlushInstructionCache(GetCurrentProcess(), h, 0x1000);
            if (!RtlAddFunctionTable(&h->rf, 1, reinterpret_cast<DWORD64>(h)))
                logf("%s: could not register the stub's unwind data (continuing)", what);
            char v[40];
            snprintf(v, sizeof v, "%llx", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(h)));
            SetEnvironmentVariableA(env, v);
            hk = h;
        }
    }
    // Put in again: the short jump where it reaches. Should the mod that went come back, it writes its own five bytes over it, and
    // the rest of the routine is as that mod left it.
    uint8_t with[24];
    const auto stub = reinterpret_cast<uintptr_t>(hk->stub);
    w.n = entry_with(with, e.now, whole, w.front ? e.jump.len : w.again ? 5 : 0, w.target, stub);
    if (!w.n && w.again)
        w.n = entry_with(with, e.now, whole, 0, w.target, stub);
    if (!w.n)
        return "the stub is out of reach";
    memcpy(w.bytes, with, sizeof w.bytes);
    memcpy(w.was, e.now, sizeof w.was);
    if (w.again)
        snprintf(w.beside, sizeof w.beside, ", put in again: another mod had taken it out together with its own");
    else if (w.vise && fronts == ENTRY_VISE)
        snprintf(w.beside, sizeof w.beside, ", in front of VISE's own, which another mod uses");
    else if (w.front) {
        char whose[80];
        steady_where(entry_follow(static_cast<uintptr_t>(e.jump.to)), whose, sizeof whose);
        snprintf(w.beside, sizeof w.beside, ", in front of %s%s", w.vise ? "VISE's own or another mod's: " : "another mod's: ", whose);
        entry_keep(static_cast<uintptr_t>(e.jump.to));
    }
    return "";
}
// Why the write did not go through, from the answer of st_patch_code (below 0). All of them can go better a little later.
const char* entry_why(int r)
{
    return r == -1 ? "could not list the threads" : r == -2 ? "a thread stayed inside the routine's first bytes"
           : r == -4 ? "the routine changed at that moment" : "could not make the code writable";
}
// Writes it, if there is anything to write. "" or why not; HELD: how many threads were held for it.
template <class Hook>
std::string entry_write(const EntryWrite& w, Hook* hk, int& held)
{
    held = 0;
    if (!w.n)
        return "";
    int r = -2;
    for (int tries = 0; tries < 20 && r == -2; ++tries)
        r = st_patch_code(w.target, w.bytes, w.n, w.n, w.was);
    if (r < 0)
        return entry_why(r);
    hk->installed = 1;
    if (w.again)
        ++g_entry_again[w.target];
    held = r;
    return "";
}
// A hook that is asked for only once: when it could not be written at that moment, five more tries, five seconds apart.
struct EntryLater {
    double at = 0;
    int left = 5;
    void failed(const std::string& why)
    {
        bool passing = false;
        for (int r = -1; r >= -4; --r)
            passing = passing || why.find(entry_why(r)) != std::string::npos;
        if (passing && g_cfg.hook_chain && at <= g_now && left > 0) {
            --left;
            at = g_now + 5;
        }
    }
    bool due()
    {
        if (at <= 0 || g_now < at)
            return false;
        at = 0;
        return true;
    }
};
