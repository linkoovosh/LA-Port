// ------------------------------------------------------------------------------------------------
// hairhit.inc - hair collides with the played character's own body size (12-10, owner: "hair collison on custom
// body/clothes is not right can we fix that to").
//
// The game's hair simulation pushes hair out of capsules hung on the body bones. Their sizes are constants in the
// shared body bound (defaultmale_mr1_000_bounds / defaultfemale_fr1_000_bounds, and each garment's
// char_bipedbounds_* file): one copy for every person in the world. The mod's Height (size) makes the body bigger, but
// the capsules stay stock, so long hair sinks into the shoulders and back of a tall character.
//
// Read in the live 1.0.2.1 game (docs/HAIR-COLLISION-RESEARCH.md 6b/6c): every capsule test goes through one routine,
// game+0x4EE4640 (rdx = the capsule object, radii at +0x70/+0x74, length +0x78), called from the hair loop at
// game+0x4EE3A00. There rbx is a per-person object whose +0x48 is the person (ped). A small permanent stub at the
// routine's start calls this core: for the played character (and the editor's copy) the shared capsule is swapped for
// a copy of ours with the radii (and the bounding box) times the character's size. Nobody else changes, and the shared
// data is never written.
// Each hair worker uses its own temporary input. Headwear changes the axial length of
// the two known head capsules only. No re-dress or per-frame writes to the shared bounds.
// ------------------------------------------------------------------------------------------------
const Site S_HAIR_CAP{0x04EE4640, {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x68, 0xc5, 0xf8, 0x29, 0x7c, 0x24, 0x50}};
constexpr size_t HH_PATCH_LEN = 14;  // 4 pushes, sub rsp,68h, vmovaps [rsp+50h],xmm7: whole instructions, nothing position-dependent
constexpr uint32_t HH_RET = 0x04EE3A05;  // the hair loop's call: only there is rbx the object with the person at +0x48
// the round pieces (kind 1: radius = the margin at +0x2C, the spine and pelvis pieces long hair rests on) have their own
// test, called from the same loop (same rbx)
const Site S_HAIR_SPH{0x04EE49C0, {0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xec, 0x88, 0x00, 0x00, 0x00, 0xc5, 0xf8, 0x29, 0x7c, 0x24, 0x70}};
constexpr size_t HH_PATCH_LEN2 = 17;  // 4 pushes, sub rsp,88h, vmovaps [rsp+70h],xmm7
constexpr uint32_t HH_RET2 = 0x04EE3A96;
constexpr uint64_t HH_HOOK_MAGIC = 0x314848454D444F4DULL;  // "MODMEHH1"

// what the stub keeps: the argument registers, rbx and the return address (the caller's)
struct HhRegs {
    uint64_t r9, r8, rdx, rcx, rbx, ret;
};
struct HhHook {
    uint64_t magic;
    uint64_t target;
    void* volatile cb;   // void (*)(HhRegs*), or null
    volatile LONG busy;  // threads inside the callback
    uint32_t installed;
    uint8_t saved[24];
    uint64_t tramp;
    RUNTIME_FUNCTION rf;
    uint8_t unwind[16];
    uint8_t stub[0x70];
    uint8_t tramp_code[0x40];
};
HhHook* g_hh_hook = nullptr;   // the capsule test's
HhHook* g_hh_hook2 = nullptr;  // the round pieces' test's
void hh_hook_build(HhHook* h, uintptr_t target, size_t len)
{
    memset(h, 0, sizeof *h);
    h->magic = HH_HOOK_MAGIC;
    h->target = target;
    memcpy(h->saved, reinterpret_cast<const void*>(target), len);
    uint8_t* t = h->tramp_code;
    memcpy(t, h->saved, len);
    t += len;
    st_emit(t, {0xFF, 0x25, 0, 0, 0, 0});
    const uint64_t back = target + len;
    memcpy(t, &back, 8);
    h->tramp = reinterpret_cast<uint64_t>(h->tramp_code);
    uint8_t* p = h->stub;
    st_emit(p, {0x53, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x48, 0x83, 0xEC, 0x20});  // push rbx; push rcx; push rdx; push r8; push r9; sub rsp,20h
    st_emit(p, {0xF0, 0xFF, 0x05});                                                // lock inc [busy]
    st_rel(p, &h->busy);
    st_emit(p, {0x48, 0x8B, 0x05});  // mov rax,[cb]
    st_rel(p, &h->cb);
    st_emit(p, {0x48, 0x85, 0xC0, 0x74, 0x07, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xFF, 0xD0});  // test rax,rax; jz +7; lea rcx,[rsp+20h]; call rax
    st_emit(p, {0xF0, 0xFF, 0x0D});                                                      // lock dec [busy]
    st_rel(p, &h->busy);
    st_emit(p, {0x48, 0x83, 0xC4, 0x20, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59, 0x5B});  // add rsp,20h; pop r9; pop r8; pop rdx; pop rcx; pop rbx
    st_emit(p, {0xFF, 0x25});                                                        // jmp [tramp]
    st_rel(p, &h->tramp);
    // unwind data: push rbx, rcx, rdx, r8, r9, then 20h (codes newest first: offset, op)
    const uint8_t uw[16] = {0x01, 11, 6, 0x00, 11, 0x32, 7, 0x90, 5, 0x80, 3, 0x20, 2, 0x10, 1, 0x30};
    memcpy(h->unwind, uw, sizeof uw);
    const auto base = reinterpret_cast<uintptr_t>(h);
    h->rf.BeginAddress = static_cast<DWORD>(reinterpret_cast<uintptr_t>(h->stub) - base);
    h->rf.EndAddress = static_cast<DWORD>(reinterpret_cast<uintptr_t>(p) - base);
    h->rf.UnwindData = static_cast<DWORD>(reinterpret_cast<uintptr_t>(h->unwind) - base);
}
HhHook* hh_hook_find(const char* env, const Site& site)
{
    char v[40] = {};
    if (!GetEnvironmentVariableA(env, v, sizeof v))
        return nullptr;
    const auto a = static_cast<uintptr_t>(_strtoui64(v, nullptr, 16));
    HhHook probe{};
    if (a < 0x10000 || !readable(a, sizeof(HhHook)) || !safe_read(a, &probe, sizeof probe) || probe.magic != HH_HOOK_MAGIC ||
        probe.target != g_base + site.rva)
        return nullptr;
    return reinterpret_cast<HhHook*>(a);
}
// Plan and done as in dressgate.inc: several places can go in with one hold of the game's threads.
std::string hh_hook_plan(HhHook*& hk, const Site& site, size_t len, const char* env, StWrite& w)
{
    if (!hk)
        hk = hh_hook_find(env, site);
    if (hk && hk->installed && !g_cfg.hook_chain) {
        uint8_t now[2] = {};
        if (!safe_read(g_base + site.rva, now, 2) || now[0] != 0xFF || now[1] != 0x25)
            return "the routine's jump to the stub is gone";
        return "";
    }
    EntryWrite e;
    std::string why = entry_plan(e, hk, site, env, "hair collision routine", g_cfg.hook_chain ? ENTRY_ANY : 0,
                                 [&](HhHook* h) { hh_hook_build(h, g_base + site.rva, len); });
    if (why.empty() && e.lost)
        why = "the routine's jump to the stub is gone";
    if (why.empty())
        st_write_entry(w, e);
    return why;
}
std::string hh_hook_done(HhHook* hk, const StWrite& w)
{
    const std::string why = st_write_booked(w, hk);
    if (why.empty())
        logf("hair hit: hook in place at %p (stub %p, %d threads held for the write)%s", reinterpret_cast<void*>(w.target), static_cast<void*>(hk->stub), w.result, w.beside);
    return why;
}
std::string hh_hook_install(HhHook*& hk, const Site& site, size_t len, const char* env)
{
    StWrite w;
    const std::string why = hh_hook_plan(hk, site, len, env, w);
    if (!why.empty() || !w.n)
        return why;
    st_patch_all(&w, 1);
    return hh_hook_done(hk, w);
}

#include "hairbound.inc"
hairbound::Target g_hh_player, g_hh_copy;
std::atomic<uint32_t> g_hh_calls{0}, g_hh_mine{0}, g_hh_swaps{0}, g_hh_hats{0}, g_hh_helmets{0};
bool g_hh_walk = false;

// The game reads rdx synchronously (0x4EE4640 / 0x4EE49C0) after our stub
// releases busy. Keep scratch in process memory like the old clone pool, so
// a core reload cannot free a worker's input between those two instructions.
// One aligned slot per worker, allocated once outside the callback. Neither
// routine retains the input or re-enters this hook before its last read.
constexpr unsigned HH_WORKERS = 400;
uint8_t* g_hh_pool = nullptr;
std::atomic<unsigned> g_hh_workers{0};
void hh_cb(HhRegs* r)
{
    g_hh_calls.fetch_add(1, std::memory_order_relaxed);
    const int kind = r->ret == g_base + HH_RET ? 2 : r->ret == g_base + HH_RET2 ? 1 : 0;
    if (!kind || r->rbx < 0x10000 || !g_hh_pool) return;
    uintptr_t ped = 0, h = 0;
    if (!rd(r->rbx + 0x48, ped) || !ped) return;
    const bool player = ped == g_hh_player.ped.load();
    if ((!player && ped != g_hh_copy.ped.load()) || !rd(ped + 0x28, h)) return;
    if (player && ped != real_player_ptr()) return;
    const float size = (player ? g_hh_player : g_hh_copy).get(ped, h);
    if (!size) return;
    g_hh_mine.fetch_add(1, std::memory_order_relaxed);
    thread_local const unsigned worker = g_hh_workers.fetch_add(1, std::memory_order_relaxed);
    if (worker >= HH_WORKERS) return;
    uint8_t* out = g_hh_pool + worker * hairbound::bytes;
    uint32_t worn = 0;
    if (!hairbound::make(out, r->rdx, kind, size, g_hh_walk ? h : 0, worn)) return;
    r->rdx = reinterpret_cast<uintptr_t>(out);
    g_hh_swaps.fetch_add(1, std::memory_order_relaxed);
    if (worn == hairbound::hats) g_hh_hats.fetch_add(1, std::memory_order_relaxed);
    if (worn == hairbound::helmets) g_hh_helmets.fetch_add(1, std::memory_order_relaxed);
}
void hh_hook_attach()
{
    for (HhHook* h : {g_hh_hook, g_hh_hook2})
        if (h && h->installed)
            InterlockedExchangePointer(&h->cb, reinterpret_cast<void*>(&hh_cb));
}
void hh_hook_detach()
{
    if (!g_hh_hook && g_base)
        g_hh_hook = hh_hook_find("MODMEE_HAIR_HOOK", S_HAIR_CAP);
    if (!g_hh_hook2 && g_base)
        g_hh_hook2 = hh_hook_find("MODMEE_HAIR_HOOK2", S_HAIR_SPH);
    for (HhHook* h : {g_hh_hook, g_hh_hook2})
        if (h)
            InterlockedExchangePointer(&h->cb, nullptr);
    for (HhHook* h : {g_hh_hook, g_hh_hook2})
        for (int i = 0; h && i < 2000 && h->busy > 0; ++i)
            Sleep(1);
}
bool g_hh_tried = false;
double g_hh_said = -1e9;
EntryLater g_hh_later;  // a hook could not be written at that moment
void hh_tick()
{
    if (g_hh_pool && g_hh_later.due()) {
        const auto once_more = [](HhHook*& hk, const Site& site, size_t len, const char* env) {
            if (const std::string why = hh_hook_install(hk, site, len, env); !why.empty())
                g_hh_later.failed(why);
        };
        once_more(g_hh_hook, S_HAIR_CAP, HH_PATCH_LEN, "MODMEE_HAIR_HOOK");
        once_more(g_hh_hook2, S_HAIR_SPH, HH_PATCH_LEN2, "MODMEE_HAIR_HOOK2");
        hh_hook_attach();
    }
    if (!g_hh_tried && g_base) {
        g_hh_tried = true;
        // both routines' first bytes are checked against this game version's (site_ok) before anything is written;
        // another version (or another mod's hook there) leaves hair collision as the game has it, said in one line
        if (!site_ok(S_HAIR_CAP) && !(g_hh_hook = hh_hook_find("MODMEE_HAIR_HOOK", S_HAIR_CAP)) &&
            !(g_cfg.hook_chain && entry_look<HhHook>(S_HAIR_CAP, nullptr).what == Entry::Front)) {
            logf("hair hit: off - the game's hair collision code is not what this version of the mod knows (another game "
                 "version, or another mod changed it); hair collides as the game has it");
            return;
        }
        hooks_at_start();  // done already when the dress gate is on
        if (const std::string why = hh_hook_install(g_hh_hook, S_HAIR_CAP, HH_PATCH_LEN, "MODMEE_HAIR_HOOK"); !why.empty()) {
            logf("hair hit: capsules not in place - %s", why.c_str());
            g_hh_later.failed(why);
        }
        if (const std::string why = hh_hook_install(g_hh_hook2, S_HAIR_SPH, HH_PATCH_LEN2, "MODMEE_HAIR_HOOK2"); !why.empty()) {
            logf("hair hit: round pieces not in place - %s", why.c_str());
            g_hh_later.failed(why);
        }
        g_hh_pool = static_cast<uint8_t*>(VirtualAlloc(nullptr, HH_WORKERS * hairbound::bytes,
                                                        MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!g_hh_pool) {
            logf("hair hit: off - could not allocate collision scratch");
            return;
        }
        g_hh_walk = site_ok(S_HC_LOOK_GET) && site_ok(S_HC_WALK_A) && site_ok(S_HC_WALK_B);
        if (!g_hh_walk) logf("hair hit: unknown appearance layout - headwear correction disabled");
        hh_hook_attach();
        logf("hair hit: on - hair collides with the played character's own size (capsules %s, round pieces %s)",
             g_hh_hook && g_hh_hook->installed ? "yes" : "no", g_hh_hook2 && g_hh_hook2->installed ? "yes" : "no");
    }
    if (!g_hh_pool) return;
    // Publish only the editor's intended scale. Live W lanes briefly contain
    // the game's stock value during movement. The player and the person
    // editor can have unrelated sizes even when they share a model.
    uintptr_t player = 0, copy = 0;
    float ps = 0, cs = 0;
    if (g_cfg.hair_hit && g_cc.loaded && !g_load_now) {
        const uintptr_t doll = cc_doll_ptr();
        if (g_cc_who && player_height_override()) {
            if (!g_subj.on && !g_bs_on && !g_hl_transition && g_cc_who == g_who_played && who_fresh()) {
                player = real_player_ptr();
                ps = cc_size_now();
            } else if (g_subj.on && !g_pe.on && g_cc.open && doll && doll == g_subj.ptr && g_subj.who == g_cc_who) {
                copy = doll;
                cs = cc_size_now();
            }
        }
        if (g_pe.on && g_cc.open && doll && doll != real_player_ptr() && g_pe.base_ok &&
            g_pe.own > 0.5f && g_pe.own <= CC_MAX_SIZE && g_pe.size > g_pe.own + 0.002f) {
            copy = doll;
            cs = std::clamp(g_pe.size, std::max(g_pe.own, CC_MIN_SIZE), CC_MAX_SIZE);
        }
    }
    g_hh_player.set(player, ps);
    g_hh_copy.set(copy, cs);
    if ((player || copy) && g_now - g_hh_said > 30) {
        g_hh_said = g_now;
        logf("hair hit: player %.3f copy %.3f - tests %u targeted %u swapped %u head hats %u helmets %u workers %u",
             ps, cs, g_hh_calls.load(), g_hh_mine.load(), g_hh_swaps.load(), g_hh_hats.load(), g_hh_helmets.load(), g_hh_workers.load());
    }
}
void hh_clear_targets()
{
    g_hh_player.set(0, 0);
    g_hh_copy.set(0, 0);
}
void hh_shutdown()
{
    hh_clear_targets();
    hh_hook_detach();  // no game thread may be in our callback when this DLL goes; our copies stay in memory
}
#ifndef MODMEE_CHARACTER
// entry.inc: a mod that is taken out while the game runs can take Modmee's jump out together with its own. Looked at every two
// seconds; something is written only when the routine's own bytes are back.
void hooks_watch()
{
    pose_parts_tick();
    static double next = 0;
    if (!g_cfg.hook_chain || g_now < next)
        return;
    next = g_now + 2;
    std::string bad;
    const auto look = [&bad](const auto* hook, auto install) {
        if (hook && hook->installed && hook->cb)
            if (const std::string why = install(); !why.empty() && why != bad)
                bad += (bad.empty() ? "" : "; ") + why;
    };
    look(g_hook, [] { return st_hook_install(); });
    look(g_hl_jh[0].h, [] { return hl_jh_install(); });
    look(g_gt_hook, [] { return gt_hook_install(); });
    look(g_skh, [] { return sk_hook_install(); });
    look(g_hh_hook, [] { return hh_hook_install(g_hh_hook, S_HAIR_CAP, HH_PATCH_LEN, "MODMEE_HAIR_HOOK"); });
    look(g_hh_hook2, [] { return hh_hook_install(g_hh_hook2, S_HAIR_SPH, HH_PATCH_LEN2, "MODMEE_HAIR_HOOK2"); });
    static std::string said;
    if (bad != said && !bad.empty())
        logf("hooks: a part of Modmee does nothing any more: %s", bad.c_str());
    said = bad;
}
#endif
