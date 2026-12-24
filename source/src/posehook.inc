// ------------------------------------------------------------------------------------------------
// posehook.inc - reading the played character's skeleton, and a hook on the routine with which the
// game poses a skeleton, so bone offsets (sculpt.inc, jiggle.inc, fit.inc) can be written on top of the game's own pose.
// The game poses a skeleton from an animation frame in one routine (0x4DA5740). A small permanent
// stub runs the routine and then calls back into this core. The stub lives outside this DLL, so the
// core can be rebuilt while the game runs: unloading only clears the callback and waits until no
// thread is inside it. Bone id look-up: address and bytes from Z-ROX's layout (KLVS and Z-ROX).
// ------------------------------------------------------------------------------------------------

const Site S_SKEL_UPDATE{0x04DA4DB0, {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x8b, 0x81, 0xd4, 0x01, 0x00, 0x00, 0x85, 0xc0, 0x7e, 0x4a}};
const Site S_SKEL_POSE{0x04DA5740,
                       {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xec, 0x28, 0x01, 0x00, 0x00}};
const Site S_SKEL_WORLD_POS{0x04FB4F10, {0x56, 0x57, 0x48, 0x83, 0xec, 0x68, 0xc5, 0xf8, 0x29, 0x74, 0x24, 0x50, 0x41, 0x83, 0xf8, 0xff}};
const Site S_SKEL_WORLD_ROT{0x05129280, {0x56, 0x57, 0x48, 0x81, 0xec, 0x98, 0x00, 0x00, 0x00, 0xc5, 0x78, 0x29, 0x8c, 0x24, 0x80, 0x00}};


struct StSkel {
    uintptr_t obj = 0, buf = 0, emtx = 0;
    int n = 0;  // posed slots
    uint32_t count = 0, n0 = 0, parts = 0;
    uintptr_t local(int slot) const { return buf + size_t(slot) * 48; }
    uintptr_t global(int slot) const { return buf + size_t(n + 1 + slot) * 48; }  // slot -1 = the root
    uintptr_t slot_tab() const { return buf + size_t(2 * n + 1) * 48; }
    uintptr_t anc_tab() const { return slot_tab() + size_t(count) * 2; }
};
bool st_open(uintptr_t ent, StSkel& s)
{
    s = {};
    uintptr_t vt = 0, fn = 0;
    if (!ent || !rd(ent, vt) || !in_image(vt) || !rd(vt + 0xA8, fn) || !in_image(fn))
        return false;
    const uintptr_t obj = call_getter(fn, ent);
    int32_t n = 0;
    if (obj < 0x10000 || !rd(obj, s.buf) || !rd(obj + 8, s.emtx) || !rd(obj + 0x14, s.parts) || !rd(obj + 0x1D0, s.n0) ||
        !rd(obj + 0x1D4, s.count) || !rd(obj + 0x1D8, n))
        return false;
    if (n <= 0 || n > 2048 || s.count == 0 || s.count > 4096 || s.parts == 0 || s.parts > 48 || s.n0 > s.count)
        return false;
    s.n = n;
    if (!readable(s.buf, size_t(2 * n + 1) * 48 + size_t(s.count) * 4))
        return false;
    s.obj = obj;
    return true;
}

struct alignas(16) StV4 {
    float x = 0, y = 0, z = 0, w = 0;
};
bool st_world_pos(uintptr_t obj, int bone, StV4& out)
{
    __try {
        reinterpret_cast<void (*)(uintptr_t, StV4*, int)>(g_base + S_SKEL_WORLD_POS.rva)(obj, &out, bone);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool st_world_rot(uintptr_t obj, int bone, StV4& out)
{
    __try {
        reinterpret_cast<void (*)(uintptr_t, StV4*, int)>(g_base + S_SKEL_WORLD_ROT.rva)(obj, &out, bone);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

const Site S_BONE_ID_TO_IDX{0x000746E0, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x38}};
int un_bone_idx(uintptr_t skel, uint32_t id)
{
    int ix = -1;
    __try {
        if (!reinterpret_cast<bool (*)(uintptr_t, uint32_t, int*)>(g_base + S_BONE_ID_TO_IDX.rva)(skel, id, &ix))
            ix = -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ix = -1;
    }
    return ix;
}

uint32_t st_bone_id(const char* lower) { return vise::game::joaat32(std::string(lower)); }

inline void st_qrot(const float* q, const float* v, float* o)
{
    const float tx = 2 * (q[1] * v[2] - q[2] * v[1]), ty = 2 * (q[2] * v[0] - q[0] * v[2]), tz = 2 * (q[0] * v[1] - q[1] * v[0]);
    const float x = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty);
    const float y = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz);
    const float z = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
    o[0] = x, o[1] = y, o[2] = z;
}

constexpr uint64_t ST_HOOK_MAGIC = 0x314845454D444F4DULL;  // "MODMEEH1"
struct StHook {
    uint64_t magic;
    uint64_t target;
    void* volatile cb;        // void (*)(uintptr_t skeleton), or null
    volatile LONG busy;       // threads inside the callback
    uint32_t installed;
    uint8_t saved[24];        // the routine's first bytes
    uint64_t tramp;           // address of tramp_code (for the stub's indirect call)
    RUNTIME_FUNCTION rf;
    uint8_t unwind[12];
    uint8_t stub[0x60];
    uint8_t tramp_code[0x40];
};
constexpr size_t ST_PATCH_LEN = 19;  // 8 pushes + sub rsp: whole instructions, nothing position-dependent
StHook* g_hook = nullptr;

void st_emit(uint8_t*& p, std::initializer_list<uint8_t> b)
{
    for (uint8_t x : b)
        *p++ = x;
}
void st_rel(uint8_t*& p, const volatile void* target)
{
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<intptr_t>(const_cast<void*>(target)) - reinterpret_cast<intptr_t>(p + 4));
    memcpy(p, &rel, 4);
    p += 4;
}
void st_hook_build(StHook* h, uintptr_t target, size_t patch = ST_PATCH_LEN, uint64_t magic = ST_HOOK_MAGIC)
{
    memset(h, 0, sizeof *h);
    h->magic = magic;
    h->target = target;
    memcpy(h->saved, reinterpret_cast<const void*>(target), patch);
    uint8_t* t = h->tramp_code;  // the routine's own first instructions, then on into the routine
    memcpy(t, h->saved, patch);
    t += patch;
    st_emit(t, {0xFF, 0x25, 0, 0, 0, 0});
    const uint64_t back = target + patch;
    memcpy(t, &back, 8);
    h->tramp = reinterpret_cast<uint64_t>(h->tramp_code);
    uint8_t* p = h->stub;
    st_emit(p, {0x53, 0x56, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCB});      // push rbx; push rsi; sub rsp,28h; mov rbx,rcx
    st_emit(p, {0xFF, 0x15});                                                // call [tramp]
    st_rel(p, &h->tramp);
    st_emit(p, {0x48, 0x89, 0xC6, 0xF0, 0xFF, 0x05});                        // mov rsi,rax; lock inc [busy]
    st_rel(p, &h->busy);
    st_emit(p, {0x48, 0x8B, 0x05});                                          // mov rax,[cb]
    st_rel(p, &h->cb);
    st_emit(p, {0x48, 0x85, 0xC0, 0x74, 0x05, 0x48, 0x89, 0xD9, 0xFF, 0xD0});  // test rax,rax; jz +5; mov rcx,rbx; call rax
    st_emit(p, {0xF0, 0xFF, 0x0D});                                          // lock dec [busy]
    st_rel(p, &h->busy);
    st_emit(p, {0x48, 0x89, 0xF0, 0x48, 0x83, 0xC4, 0x28, 0x5E, 0x5B, 0xC3});  // mov rax,rsi; add rsp,28h; pop rsi; pop rbx; ret
    // unwind data for the stub, so the system can walk through it
    const uint8_t uw[12] = {0x01, 0x06, 0x03, 0x00, 0x06, 0x42, 0x02, 0x60, 0x01, 0x30, 0x00, 0x00};
    memcpy(h->unwind, uw, sizeof uw);
    const auto base = reinterpret_cast<uintptr_t>(h);
    h->rf.BeginAddress = static_cast<DWORD>(reinterpret_cast<uintptr_t>(h->stub) - base);
    h->rf.EndAddress = static_cast<DWORD>(reinterpret_cast<uintptr_t>(p) - base);
    h->rf.UnwindData = static_cast<DWORD>(reinterpret_cast<uintptr_t>(h->unwind) - base);
}
// One place in the game's code to be written: what goes there, and (check) what must still stand there.
// Asked for with a ..._plan function, written by st_patch_all, and booked with the ..._done function beside it.
struct StWrite {
    uintptr_t target = 0;
    uint8_t bytes[24] = {}, was[24] = {};
    size_t n = 0, guard = 0;  // n = 0: nothing to do; no thread may be inside the first `guard` bytes
    bool check = false;       // only while `was` is still there
    int result = -2;          // threads held for the write, or: -1 no thread list, -2 a thread was inside, -3 not writable, -4 changed
    bool again = false;       // entry.inc: a jump of ours that another mod had taken out
    char beside[120] = "";    // for the log: in front of whose jump it goes
};
// The usual write: a jump of 14 bytes to a stub anywhere, the rest of the n bytes filled up with nothing-doing ones.
void st_write_jump(StWrite& w, uintptr_t target, const void* stub, size_t n, size_t guard)
{
    memset(w.bytes, 0x90, sizeof w.bytes);
    const uint8_t jump[6] = {0xFF, 0x25, 0, 0, 0, 0};
    const uint64_t to = reinterpret_cast<uint64_t>(stub);
    memcpy(w.bytes, jump, sizeof jump);
    memcpy(w.bytes + sizeof jump, &to, sizeof to);
    w.target = target, w.n = n, w.guard = guard, w.check = false;
}
const char* st_write_why(int r, const char* inside)  // for the log
{
    return r == -1 ? "could not list the threads" : r == -2 ? inside : r == -4 ? "the routine changed at that moment" : "could not make the code writable";
}
// The place as entry.inc planned it.
void st_write_entry(StWrite& w, const EntryWrite& e)
{
    w = {};
    w.target = e.target, w.n = w.guard = e.n, w.check = true, w.again = e.again;
    memcpy(w.bytes, e.bytes, sizeof w.bytes);
    memcpy(w.was, e.was, sizeof w.was);
    memcpy(w.beside, e.beside, sizeof w.beside);
}
// Books it: the stub HK is in its place from now on. "" or why not.
template <class Hook>
std::string st_write_booked(const StWrite& w, Hook* hk)
{
    if (w.result < 0)
        return st_write_why(w.result, "a thread stayed inside the routine's first bytes");
    hk->installed = 1;
    if (w.again)
        ++g_entry_again[w.target];
    return "";
}
// Writes n bytes over code while every other thread is held, and only if none of them is inside
// the first `guard` bytes. Nothing in the held part allocates or takes a lock.
// `was`: only while these n bytes are still there.
//
// 0.42.3: several places go in with one hold. Holding the game costs 35 to 65 ms (195 to 210 threads, five runs of
// 23 December), and opening F5 held it twice in one picture, the first standing lift three times.
// The threads are asked for one by one from our own process: the older way (hooks_together=0) takes a picture of every thread of
// every program on the PC and walks through all of it.
double st_ms()
{
    LARGE_INTEGER c, f;
    QueryPerformanceCounter(&c), QueryPerformanceFrequency(&f);
    return c.QuadPart * 1000.0 / f.QuadPart;
}
constexpr size_t ST_THREADS_MAX = 1024;
bool st_threads_own(std::vector<HANDLE>& th)
{
    using Next = LONG(NTAPI*)(HANDLE, HANDLE, ACCESS_MASK, ULONG, ULONG, HANDLE*);
    static const auto next = reinterpret_cast<Next>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtGetNextThread")));
    if (!next)
        return false;
    constexpr LONG NO_MORE = static_cast<LONG>(0x8000001A);
    const DWORD me = GetCurrentThreadId();
    HANDLE last = nullptr, mine = nullptr;
    LONG r = 0;
    while (th.size() < ST_THREADS_MAX) {
        HANDLE h = nullptr;
        r = next(GetCurrentProcess(), last, THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_LIMITED_INFORMATION, 0, 0, &h);
        if (r < 0 || !h)
            break;
        last = h;
        const DWORD id = GetThreadId(h);
        if (id && id != me)
            th.push_back(h);
        else if (id == me && !mine)
            mine = h;  // never held; the handle is only needed to ask for the next one
        else {
            r = -1;  // a thread without a number, or ours twice: not to be trusted
            th.push_back(h);
            break;
        }
    }
    if (mine)
        CloseHandle(mine);
    if (r == NO_MORE && mine && !th.empty())
        return true;
    for (HANDLE h : th)
        CloseHandle(h);
    th.clear();
    return false;
}
bool st_threads_all(std::vector<HANDLE>& th)  // as up to 0.42.2
{
    const DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return false;
    THREADENTRY32 te{};
    te.dwSize = sizeof te;
    if (Thread32First(snap, &te))
        do {
            if (te.th32OwnerProcessID == pid && te.th32ThreadID != me && th.size() < ST_THREADS_MAX)
                if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID))
                    th.push_back(h);
        } while (Thread32Next(snap, &te));
    CloseHandle(snap);
    return true;
}
// One hold for every place that still waits (result -2).
void st_patch_hold(StWrite* w, size_t count)
{
    const double t0 = st_ms();
    std::vector<HANDLE> th;
    th.reserve(ST_THREADS_MAX);
    const bool own = g_cfg.hooks_together && st_threads_own(th);
    if (!own && !st_threads_all(th)) {
        for (size_t k = 0; k < count; ++k)
            if (w[k].result == -2)
                w[k].result = -1;
        return;
    }
    std::vector<char> held(th.size(), 0);
    struct LetGo {  // on every way out, an error's too: a thread that stays held is a game that stands still for good
        std::vector<HANDLE>& th;
        std::vector<char>& held;
        void resume()
        {
            for (size_t i = 0; i < th.size(); ++i)
                if (held[i])
                    held[i] = 0, ResumeThread(th[i]);
        }
        ~LetGo()
        {
            resume();
            for (HANDLE h : th)
                CloseHandle(h);
        }
    } let_go{th, held};
    size_t written = 0;
    const double t1 = st_ms();
    for (size_t i = 0; i < th.size(); ++i)
        held[i] = SuspendThread(th[i]) != static_cast<DWORD>(-1);
    for (size_t k = 0; k < count; ++k)
        if (w[k].result == -2)
            w[k].result = 0;
    for (size_t i = 0; i < th.size(); ++i) {
        if (!held[i])
            continue;
        CONTEXT c;
        c.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(th[i], &c))
            continue;
        for (size_t k = 0; k < count; ++k)
            if (w[k].result == 0 && w[k].n && c.Rip >= w[k].target && c.Rip < w[k].target + w[k].guard)
                w[k].result = -2;  // a thread is inside those bytes right now: try again later
    }
    for (size_t k = 0; k < count; ++k) {
        StWrite& p = w[k];
        if (p.result != 0 || !p.n)
            continue;
        if (p.check && memcmp(reinterpret_cast<const void*>(p.target), p.was, p.n) != 0) {
            p.result = -4;
            continue;
        }
        DWORD old = 0;
        if (VirtualProtect(reinterpret_cast<void*>(p.target), p.n, PAGE_EXECUTE_READWRITE, &old)) {
            memcpy(reinterpret_cast<void*>(p.target), p.bytes, p.n);
            VirtualProtect(reinterpret_cast<void*>(p.target), p.n, old, &old);
            FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(p.target), p.n);
            p.result = std::max(1, static_cast<int>(th.size()));
            ++written;
        } else
            p.result = -3;
    }
    let_go.resume();  // before the log: a held thread may own its lock
    const double t2 = st_ms();
    logf("hooks: %zu of %zu places written with one hold of %zu threads: %.1f ms held, %.1f ms to list them (%s)", written, count, th.size(), t2 - t1, t1 - t0,
         own ? "our own" : "the PC's");
}
// Writes them all; a place a thread stands in is tried again, up to `tries` holds.
void st_patch_all(StWrite* w, size_t count, int tries = 20)
{
    const auto open = [&] {
        for (size_t k = 0; k < count; ++k)
            if (w[k].n && w[k].result == -2)
                return true;
        return false;
    };
    for (size_t k = 0; k < count; ++k)
        w[k].result = w[k].n ? -2 : 0;
    if (g_cfg.hooks_together) {
        for (int i = 0; i < tries && open(); ++i)
            st_patch_hold(w, count);
        return;
    }
    for (size_t k = 0; k < count; ++k)  // as up to 0.42.2: each place by itself
        for (int i = 0; i < tries && w[k].n && w[k].result == -2; ++i)
            st_patch_hold(w + k, 1);
}
int st_patch_code(uintptr_t target, const uint8_t* bytes, size_t n, size_t guard, const uint8_t* was = nullptr)
{
    StWrite w;
    if (!n || n > sizeof w.bytes)
        return -3;
    w.target = target, w.n = n, w.guard = guard, w.check = was != nullptr;
    memcpy(w.bytes, bytes, n);
    if (was)
        memcpy(w.was, was, n);
    st_patch_hold(&w, 1);
    return w.result;
}
// Earlier cores registered the same pose interface under a different name.
// Only reconnect to our own installation after the previous core has detached.
StHook* st_hook_registered(const char* key, uint64_t magic)
{
    char v[40] = {};
    const auto n = GetEnvironmentVariableA(key, v, sizeof v);
    if (!n || n >= sizeof v)
        return nullptr;
    char* end = nullptr;
    const auto a = static_cast<uintptr_t>(_strtoui64(v, &end, 16));
    StHook probe{};
    if (end != v + n || a < 0x10000 || !readable(a, sizeof probe) || !safe_read(a, &probe, sizeof probe) ||
        probe.magic != magic || probe.target != g_base + S_SKEL_POSE.rva || probe.cb ||
        S_SKEL_POSE.bytes.size() != ST_PATCH_LEN || !site_ok(S_SKEL_UPDATE))
        return nullptr;
    if (g_cfg.hook_chain)
        return entry_sound(probe, a, S_SKEL_POSE) ? reinterpret_cast<StHook*>(a) : nullptr;
    const size_t same = probe.saved[0] == 0xE9 ? 5 : 0;  // built over VISE's jump
    if (probe.tramp != a + offsetof(StHook, tramp_code) || memcmp(probe.saved + same, S_SKEL_POSE.bytes.data() + same, ST_PATCH_LEN - same) != 0)
        return nullptr;
    return reinterpret_cast<StHook*>(a);
}
StHook* st_hook_find()
{
    if (StHook* h = st_hook_registered("MODMEE_POSE_HOOK", ST_HOOK_MAGIC))
        return h;
    return st_hook_registered("MOTES_STUDIO_HOOK", 0x314B485345544F4DULL);
}
// A page for code within reach of a five-byte jump at `target`, or null.
void* st_page_near(uintptr_t target)
{
    constexpr uintptr_t reach = 0x7FF00000, grain = 0x10000;
    const uintptr_t ends[2][2] = {{target, target + reach}, {target > reach + grain ? target - reach : grain, target}};
    for (const auto& [from, to] : ends) {
        MEMORY_BASIC_INFORMATION m{};
        for (uintptr_t a = from; a < to && VirtualQuery(reinterpret_cast<const void*>(a), &m, sizeof m);) {
            const uintptr_t end = reinterpret_cast<uintptr_t>(m.BaseAddress) + m.RegionSize;
            const uintptr_t at = (a + grain - 1) & ~(grain - 1);
            if (m.State == MEM_FREE && at + 0x1000 <= std::min(end, to))
                if (void* p = VirtualAlloc(reinterpret_cast<void*>(at), 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE))
                    return p;
            if (end <= a)
                break;
            a = end;
        }
    }
    return nullptr;
}
// Puts the stub in place (once per game run). Returns "" or the reason it did not. In two steps, so that other places can go in with
// the same hold: st_hook_plan says what to write (w.n = 0: it is in place), st_hook_done books the result.
//
// VISE (since 0.8.0) puts a jump of its own in front of the same routine as soon as another mod poses somebody through it.
// Up to 0.41.2 the face sliders, the body height, the bounce and the clothes fit were then off for the whole session (three logs of two
// players show it). Now ours takes the place of that jump, and what it led to runs as "the routine". VISE's code
// goes on inside the routine, at its seventh byte: only the five of the jump may be written.
// VISE takes its jump out only while its own bytes are there, and its code stays loaded until the game ends (core 0.9.5).
// GUESS, not tried in the game: pose_front=0 gives 0.41.2.
// 0.42.3: any mod's jump of a known form is taken that way (entry.inc), and a jump that was taken out is put in again.
std::string g_pose_why;  // why it is not in place ("": it is, or nobody needed it yet); creator.inc says so in F5
std::string st_hook_plan(StWrite& w)
{
    g_pose_why.clear();
    if (g_hook && g_hook->installed && !g_cfg.hook_chain)
        return "";
    if (!g_hook) {
        g_hook = st_hook_find();
        if (g_hook && g_hook->installed)
            logf("pose hook: from an earlier core build found at %p - using it", static_cast<void*>(g_hook));
    }
    if (g_hook && g_hook->installed && !g_cfg.hook_chain)
        return "";
    if (!(g_hook && g_hook->installed) && !site_ok(S_SKEL_UPDATE))
        return g_pose_why = "the pose routine is not what this build expects";
    EntryWrite e;
    g_pose_why = entry_plan(e, g_hook, S_SKEL_POSE, "MODMEE_POSE_HOOK", "pose routine", !g_cfg.pose_front ? 0 : g_cfg.hook_chain ? ENTRY_ANY : ENTRY_VISE,
                            [](StHook* h) { st_hook_build(h, g_base + S_SKEL_POSE.rva); });
    if (g_pose_why.empty())
        st_write_entry(w, e);
    return g_pose_why;
}
std::string st_hook_done(const StWrite& w)
{
    g_pose_why = st_write_booked(w, g_hook);
    if (g_pose_why.empty())
        logf("pose hook: in place at %p (stub %p, %d threads held for the write)%s", reinterpret_cast<void*>(w.target), static_cast<void*>(g_hook->stub), w.result, w.beside);
    return g_pose_why;
}
std::string st_hook_install()
{
    StWrite w;
    const std::string why = st_hook_plan(w);
    if (!why.empty() || !w.n)
        return why;
    for (int tries = 0; tries < 20 && w.result == -2; ++tries)
        w.result = st_patch_code(w.target, w.bytes, w.n, w.guard, w.was);
    return st_hook_done(w);
}

void st_hook_attach();
#include "editor_pose.inc"
#ifndef MODMEE_CHARACTER
namespace model_pose {void afterFit(uintptr_t);}
#endif
void fs_pose(uintptr_t skel);
void fs_fault();
extern bool g_fs_dirty;
void jg_pose(uintptr_t skel);
extern std::atomic<uint32_t> g_jg_faults;
void jg_fault();
void cf_pose(uintptr_t skel);
void cf_fault();
void hl_pose(uintptr_t skel);
void hl_fault();
namespace rig { void pose(uintptr_t); void stop(); }
void st_pose_together(uintptr_t skel)
{
    __try {
        editor_pose::pose(skel);
        hl_pose(skel);
        fs_pose(skel);
        jg_pose(skel);
        cf_pose(skel);
#ifndef MODMEE_CHARACTER
        model_pose::afterFit(skel);
#endif
        rig::pose(skel);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        editor_pose::stop();
        rig::stop();
        hl_fault();
        fs_fault();
        jg_fault();
        cf_fault();
    }
}
// Everything Modmee does to a body's bones runs inside the game's own pose routine, on the game's threads, hundreds of times a
// frame. Up to 0.42.2 one fault in any part of it switched all of them off (st_pose_together): the height, the bounce and the
// clothes fit bind again within a second, the face sliders only with the next change or the next body, so the face went back to
// the game's own. With fault_guard=1 only the part it happened in is out, until the tick has looked at it (pose_parts_tick); it
// comes back at once, after a rest, or, when it keeps failing, not before the game is started again (core/steady.hpp Part).
enum PosePart { PP_HOLD, PP_LIFT, PP_FACE, PP_BOUNCE, PP_FIT, PP_MODEL, PP_RIG, PP_PASS_N, PP_COPY = PP_PASS_N, PP_COPY_CLOTH, PP_JOB, PP_JOB_CLOTH, PP_N };
struct PoseStop {
    steady::Part part;          // the tick's
    std::atomic<bool> off{false}, told{false};
    std::atomic<uint32_t> faults{0};
    fault::Report report;       // written by the thread that set `off`, read by the tick once `told` is set
    bool seen = false;          // the tick's: it has read the report, and decides when the part goes on
};
PoseStop g_pose_stops[PP_N] = {{{"held pose"}}, {{"standing height"}}, {{"face sliders"}}, {{"bounce"}}, {{"clothes fit"}}, {{"imported model"}}, {{"body points"}},
                               {{"hair and lashes (copy)"}}, {{"imported model's cloth (copy)"}}, {{"hair and lashes (pose)"}}, {{"imported model's cloth (pose)"}}};
std::atomic<bool> g_pose_apart{true};  // modmee.ini fault_guard, for the game's threads
void pose_stop(int p)                  // what it holds of the skeleton may be gone: it binds again
{
    switch (p) {
    case PP_HOLD: editor_pose::stop(); break;
    case PP_LIFT:
    case PP_COPY:
    case PP_JOB: hl_fault(); break;
    case PP_FACE: fs_fault(); break;
    case PP_BOUNCE: jg_fault(); break;
    case PP_FIT: cf_fault(); break;
    case PP_RIG: rig::stop(); break;
    default: break;  // an imported model looks everything up anew at each pose
    }
}
// On one of the game's threads: nothing here allocates, logs or waits.
void pose_fault(int p, const fault::Report& r)
{
    PoseStop& s = g_pose_stops[p];
    s.faults.fetch_add(1, std::memory_order_relaxed);
    if (!s.off.exchange(true)) {
        s.report = r;
        s.told.store(true, std::memory_order_release);
    }
    pose_stop(p);
}
// The pass from PART on; PART always says which one is at work.
void pose_pass(uintptr_t skel, volatile int& part)
{
    const auto on = [&part](int p) {
        part = p;
        return !g_pose_stops[p].off.load(std::memory_order_relaxed);
    };
    switch (part) {
    case PP_HOLD:
        if (on(PP_HOLD))
            editor_pose::pose(skel);
        [[fallthrough]];
    case PP_LIFT:
        if (on(PP_LIFT))
            hl_pose(skel);
        [[fallthrough]];
    case PP_FACE:
        if (on(PP_FACE))
            fs_pose(skel);
        [[fallthrough]];
    case PP_BOUNCE:
        if (on(PP_BOUNCE))
            jg_pose(skel);
        [[fallthrough]];
    case PP_FIT:
        if (on(PP_FIT))
            cf_pose(skel);
        [[fallthrough]];
    case PP_MODEL:
#ifndef MODMEE_CHARACTER
        if (on(PP_MODEL))
            model_pose::afterFit(skel);
#endif
        [[fallthrough]];
    case PP_RIG:
        if (on(PP_RIG))
            rig::pose(skel);
        break;
    default: break;
    }
}
void st_pose_cb(uintptr_t skel)
{
    if (!g_pose_apart.load(std::memory_order_relaxed)) {
        st_pose_together(skel);
        return;
    }
    for (volatile int part = PP_HOLD; part < PP_PASS_N; part = part + 1) {
        fault::Report r;
        __try {
            pose_pass(skel, part);
            return;
        } __except (fault::note_any(GetExceptionInformation(), &r)) {
            pose_fault(part, r);
        }
    }
}
// One part that has a routine of the game to itself (jiggle.inc: the two jobs).
void pose_one(int p, void (*f)(uintptr_t), uintptr_t with)
{
    if (g_pose_stops[p].off.load(std::memory_order_relaxed))
        return;
    fault::Report r;
    __try {
        f(with);
    } __except (fault::note_any(GetExceptionInformation(), &r)) {
        pose_fault(p, r);
    }
}
// The tick's side: the words for the log, and when a part goes on.
void pose_parts_tick()
{
    g_pose_apart.store(g_cfg.fault_guard);
    const uint64_t now = GetTickCount64();
    for (int p = 0; p < PP_N; ++p) {
        PoseStop& s = g_pose_stops[p];
        if (s.told.exchange(false, std::memory_order_acquire)) {
            SteadyNote note;
            steady_words(s.report, note);
            const auto next = s.part.fault(now);
            steady_say(s.part, next, note);
            if (next == steady::Part::Stops)
                g_cc_later_note = std::string("A part of Modmee (") + s.part.name + ") kept failing and is off until the game is started again. modmee.log says more.";
            s.seen = true;
        }
        if (s.seen && s.part.ready(now)) {
            s.seen = false;
            if (p == PP_FACE)
                g_fs_dirty = true;  // the others bind again by themselves within a second
            s.off.store(false);
        }
    }
}
void st_hook_attach()
{
    if (g_hook && g_hook->installed)
        InterlockedExchangePointer(&g_hook->cb, reinterpret_cast<void*>(&st_pose_cb));
}
// Clears the callback and waits until no thread is inside it (needed before this DLL is replaced).
void st_hook_detach()
{
    if (!g_hook)
        g_hook = st_hook_find();
    if (!g_hook)
        return;
    InterlockedExchangePointer(&g_hook->cb, nullptr);
    for (int i = 0; i < 2000 && g_hook->busy > 0; ++i)
        Sleep(1);
}
