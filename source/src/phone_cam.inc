// ------------------------------------------------------------------------------------------------
// phone_cam.inc - #38 (the owner 12-19 00:47 UTC: "I cant see my phone in game"): the phone on a body this mod made
// larger than the character's own.
//
// With the phone out the game moves its camera in close over the shoulder, to the phone in the hand.
// GUESS P1: that camera is placed for the character's own size. It follows the body's place and turn, but not this
// mod's size (the w slots of the entity matrix, plugin.cpp frame_set) nor the hip lift (jiggle.inc). A larger body
// stands higher and wider, so its back and shoulder come between that camera and the phone. Evidence: #38 ("opening
// the phone shows his back in close-up covering the phone screen ... at maximum height the phone is completely
// hidden ... at normal height the phone displays correctly"); the 12-14 sight model (verify-34/phone-height-0217):
// a camera that stays where it was is blocked at 1.125 and 1.25 for both leads, never at the own size; the game holds
// the hips at the character's own height whatever the size (jiggle.inc, measured 12-08), so it treats the body as
// its own size.
//
// phone_cam= in modmee.ini:
//   0  nothing (as before)
//   1  A: while the phone is out, the picture's camera moves as the body did: out from the body's place by its size
//      share and up with the hips' lift, i.e. the body's own camera made as large as the body about the ground under
//      it. The camera's turn and lens stay the game's.
//   2  B: while the phone is out the hips' lift eases down to nothing (the body stands at the game's height for the
//      phone); the camera is not touched.
//   3  A without the size share: the camera only goes up by the lift (GUESS P2: if the game's phone camera does
//      follow the size slots, only the lift is missing).
// Each comes in and goes out over 0.2 s. A hard interruption (the phone's camera app, a vehicle, a cutscene, death,
// F5, another character or body, a load, the import switch) takes it off in the same picture.
// Nothing at the character's own size: a size share of 1 and no lift leave the picture bit for bit as the game made
// it, and the camera hook is not even put in. The picture is changed where the game hands it over (creator.inc
// cv_frame_cb, the editor camera's two hooks, while the editor's own view is off); the game's camera state is never
// written, so nothing of ours feeds back into the game's camera.
// ------------------------------------------------------------------------------------------------

constexpr float PC_EASE = 0.2f;         // seconds the move takes to come in or to go out
constexpr float PC_FIRST_NEAR = 0.20f;  // GUESS F1: a camera this close to the head is a first-person view: left as it is
constexpr float PC_FAR_FULL = 3.0f;     // the whole move while the camera is this close to the body ...
constexpr float PC_FAR = 5.0f;          // ... none from this far: another camera (a cutscene's, a mission's) is not ours
constexpr float PC_ANKLE = 0.09f;       // the ankle bone over the ground (jiggle.inc HL_ANKLE), for the ground under the feet
constexpr double PC_SETTLED = 0.6;      // seconds after the phone came out: one line with how the view sits

// Shared with the picture hook (the game's camera thread). The tick writes, the hook reads.
struct PcShared {
    std::atomic<int> mode{0};       // what the hook does: 0 nothing, 1 A (size and lift), 3 A (lift only)
    std::atomic<int> want{0};       // 1: the phone is out and nothing stops the move
    std::atomic<int> cut{0};        // 1: off in this very picture, no easing out
    std::atomic<uint32_t> gen{0};   // bumped with every cut: the easing starts again from nothing
    std::atomic<float> s{1.f};      // the body's size over the character's own
    std::atomic<float> lift{0.f};   // metres the hips stand higher than the game holds them (world)
    std::atomic<double> ex{0}, ey{0}, ez{0};       // the body's place (entity origin, world)
    std::atomic<double> hx{0}, hy{0}, hz{-1e9};    // the head (world); far away while unknown
    // what the hook did, for the tick's log lines
    std::atomic<uint32_t> calls{0}, moved{0}, same{0}, firstp{0}, farcam{0}, bad{0};
    std::atomic<float> w{0.f}, dmax{0.f}, dlast{0.f}, fov{0.f};
    std::atomic<double> gx{0}, gy{0}, gz{0};       // the game's camera in the last picture (world)
} g_pc;

// The move (pure; tests/phone_cam.py). c: the game's camera, e: the body's place (world). s: the body's size over the
// character's own, L: how much higher its hips stand (m), w: 0..1 of the move, mode 1 (size and lift) or 3 (lift
// only). Writes the change to make (d) and says whether there is one: with s 1 and L 0, or w 0, there is none and
// the picture keeps the game's numbers bit for bit.
inline bool pc_delta(const double c[3], const double e[3], float s, float L, float w, int mode, float d[3])
{
    d[0] = d[1] = d[2] = 0.f;
    if (!(w > 0.f) || (mode != 1 && mode != 3) || !std::isfinite(s) || !std::isfinite(L))
        return false;
    const double k = mode == 1 ? double(s - 1.f) * w : 0.0, up = double(L) * w;
    if (k == 0.0 && up == 0.0)
        return false;
    for (int i = 0; i < 3; ++i)
        d[i] = static_cast<float>(k * (c[i] - e[i]));
    d[2] += static_cast<float>(up);
    return d[0] != 0.f || d[1] != 0.f || d[2] != 0.f;
}

// The easing (pure; tests/phone_cam.py): w moves towards the target by dt / PC_EASE, a cut puts it to 0 at once.
// Returns the smoothed weight the picture uses.
inline float pc_ease(float& w, bool want, bool cut, double dt)
{
    if (cut)
        w = 0.f;
    const float target = want && !cut ? 1.f : 0.f;
    const float step = static_cast<float>(std::clamp(dt, 0.0, 0.1) / PC_EASE);
    w = target > w ? std::min(target, w + step) : std::max(target, w - step);
    return w * w * (3.f - 2.f * w);
}

// How much of the move at this distance of the camera from the body (pure): all of it close by, none far away, and
// a smooth hand-over between (a camera that drifts out does not jump).
inline float pc_reach(double dist)
{
    if (!(dist < PC_FAR))
        return 0.f;
    return dist <= PC_FAR_FULL ? 1.f : static_cast<float>((PC_FAR - dist) / (PC_FAR - PC_FAR_FULL));
}

// A place in the world from one of the game's matrices (pure; tests/phone_cam.py). [12..14] is the place inside its
// 32 m map sector and [15] holds the sector (x the low int16, y the high int16): world = place + 32 x sector; z has
// no sector. The camera frame keeps its place this way (its origin at +0x3c) and so does a ped's entity matrix
// (ped +0x70 the place, +0x7C the sector: VISE docs/re-deep/world-time-density-1.0.2.1.md, exact on 12 parked cars).
inline void pc_world(const float* m, double o[3])
{
    uint32_t sector = 0;
    memcpy(&sector, &m[15], 4);
    o[0] = double(m[12]) + 32.0 * static_cast<int16_t>(sector & 0xffff);
    o[1] = double(m[13]) + 32.0 * static_cast<int16_t>(sector >> 16);
    o[2] = double(m[14]);
}

// The picture hook (creator.inc cv_frame_cb while the editor's view is off). F: the game's final camera frame
// (+0x30 position relative to the origin packed at +0x3c, +0x50 the field of view). Called once or twice a picture
// (both hooks hand over the same frame): the second call finds the camera as the first one left it and leaves it -
// moved by us, or left alone a moment ago (a camera that stands still is seen again in the next picture, which
// comes at least some milliseconds later).
void pc_frame(uintptr_t F)
{
    const int mode = g_pc.mode.load(std::memory_order_relaxed);
    if (!mode)
        return;
    float* m = reinterpret_cast<float*>(F);
    static const double qf = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return double(f.QuadPart);
    }();
    static float w = 0.f;
    static long long last = 0;
    static uint32_t gen = 0;
    static float left[3] = {};  // the camera as the last call left it
    static uint32_t left_origin = 0;
    static long long left_t = 0;
    static bool left_moved = false, have_left = false;
    uint32_t origin = 0;
    memcpy(&origin, &m[15], 4);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    if (have_left && origin == left_origin && !memcmp(left, &m[12], sizeof left) &&
        (left_moved || double(t.QuadPart - left_t) < 0.002 * qf)) {
        g_pc.same.fetch_add(1, std::memory_order_relaxed);  // the second hook in the same picture: done already
        return;
    }
    g_pc.calls.fetch_add(1, std::memory_order_relaxed);
    const bool moved = [&] {
        double dt = last ? double(t.QuadPart - last) / qf : 0.0;
        last = t.QuadPart;
        if (dt > 0.25)
            dt = 0;  // a gap: the hook did not run (the editor's view, a load); that time is not easing time
        const uint32_t g = g_pc.gen.load(std::memory_order_relaxed);
        const bool cut = g_pc.cut.load(std::memory_order_relaxed) != 0 || g != gen;
        gen = g;
        const float ws = pc_ease(w, g_pc.want.load(std::memory_order_relaxed) != 0, cut, dt);
        g_pc.w.store(ws, std::memory_order_relaxed);
        double c[3];
        pc_world(m, c);
        g_pc.gx.store(c[0], std::memory_order_relaxed), g_pc.gy.store(c[1], std::memory_order_relaxed), g_pc.gz.store(c[2], std::memory_order_relaxed);
        g_pc.fov.store(m[20], std::memory_order_relaxed);
        if (!(ws > 0.f))
            return false;  // nothing: the picture is the game's, bit for bit
        const double e[3] = {g_pc.ex.load(std::memory_order_relaxed), g_pc.ey.load(std::memory_order_relaxed), g_pc.ez.load(std::memory_order_relaxed)};
        const double h[3] = {g_pc.hx.load(std::memory_order_relaxed), g_pc.hy.load(std::memory_order_relaxed), g_pc.hz.load(std::memory_order_relaxed)};
        const float s = g_pc.s.load(std::memory_order_relaxed), L = g_pc.lift.load(std::memory_order_relaxed);
        if (!std::isfinite(c[0] + c[1] + c[2] + e[0] + e[1] + e[2]) || !std::isfinite(s + L)) {
            g_pc.bad.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        const auto dist = [&](const double* a) { return std::sqrt((c[0] - a[0]) * (c[0] - a[0]) + (c[1] - a[1]) * (c[1] - a[1]) + (c[2] - a[2]) * (c[2] - a[2])); };
        const float reach = pc_reach(dist(e));
        if (!(reach > 0.f)) {
            g_pc.farcam.fetch_add(1, std::memory_order_relaxed);  // another camera (a cutscene's, a mission's): not ours to move
            return false;
        }
        if (dist(h) < PC_FIRST_NEAR) {
            g_pc.firstp.fetch_add(1, std::memory_order_relaxed);  // GUESS F1: the camera rides on the head already
            return false;
        }
        float d[3];
        if (!pc_delta(c, e, s, L, ws * reach, mode, d))
            return false;
        m[12] += d[0], m[13] += d[1], m[14] += d[2];
        const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        g_pc.dlast.store(len, std::memory_order_relaxed);
        if (len > g_pc.dmax.load(std::memory_order_relaxed))
            g_pc.dmax.store(len, std::memory_order_relaxed);
        g_pc.moved.fetch_add(1, std::memory_order_relaxed);
        return true;
    }();
    memcpy(left, &m[12], sizeof left);
    left_origin = origin, left_t = t.QuadPart, left_moved = moved, have_left = true;
}

// ---- the tick (the game's script thread) ----

// VISE's game UI table: phone_is_open() is 1 while the phone's home object is registered (the phone is up, also
// with one of its own apps in front). The table only grows: an older table without it, or one not filled yet
// (the core fills it once the game's UI is up), answers -1.
struct PcUi {
    vise_gameui_api_v1 api{};
    bool ok = false;
    double next_try = 0;
} g_pcui;
int pc_ui_open()
{
    if (!g_pcui.ok) {
        if (g_now < g_pcui.next_try)
            return -1;
        g_pcui.next_try = g_now + 2.0;
        using Get = int(VISE_CALL*)(void*, uint32_t);
        const HMODULE core = GetModuleHandleW(L"vise_core.dll");
        const auto get = core ? reinterpret_cast<Get>(GetProcAddress(core, "vise_core_get_gameui_api")) : nullptr;
        vise_gameui_api_v1 a{};
        if (!get || !get(&a, sizeof a) || !a.ctx ||
            a.size < offsetof(vise_gameui_api_v1, phone_is_open) + sizeof a.phone_is_open || !a.phone_is_open)
            return -1;
        g_pcui.api = a;
        g_pcui.ok = true;
        logf("phone camera (#38): VISE's phone state is there (table %u of %u bytes)", a.size, static_cast<unsigned>(sizeof a));
    }
    int32_t open = 0;
    if (g_pcui.api.phone_is_open(g_pcui.api.ctx, &open) != VISE_OK)
        return -1;
    return open ? 1 : 0;
}
// A native's yes or no: 1, 0, or -1 when the call did not go through.
int pc_ask(uint64_t hash, vise::NativeHandle h, bool with_h, int extra = -1)
{
    vise::NativeCall nc{};
    if (with_h)
        nc.push_handle(h);
    if (extra >= 0)
        nc.push_i32(extra);
    if (!call(hash, nc))
        return -1;
    return nc.return_bool() ? 1 : 0;
}
namespace pcn {
constexpr uint64_t IS_PED_RUNNING_MOBILE_PHONE_TASK = 0x7D0DA88AD501AD08ULL;  // (Ped, b) -> b (research sweep: corroborated)
constexpr uint64_t IS_CELL_CAM_ACTIVE_FOR_PED = 0xE2EB7E2EB1B8BA6CULL;       // GUESS C1: (Ped) -> b, by its name (handler 0x04C14130, shape unverified)
constexpr uint64_t IS_IN_FULL_FIRST_PERSON_MODE = 0x6BA55EF6A2A154F5ULL;     // () -> b (research sweep)
constexpr uint64_t IS_GAMEPLAY_CAM_RENDERING = 0xB7CB1BED799F158EULL;        // () -> b (research sweep: corroborated)
constexpr uint64_t IS_CUTSCENE_PLAYING = 0x5729033625EDA6F2ULL;              // () -> b (dressgate.inc, bodyswap.inc)
constexpr uint64_t IS_PED_DEAD_OR_DYING = 0x7736AFC7CCE82124ULL;             // (Ped, b) -> b (bodyswap.inc)
constexpr uint64_t IS_PLAYER_SWITCH_IN_PROGRESS = 0xAD6886E212DF34E0ULL;     // () -> b (imported.inc)
}  // namespace pcn

struct PcTick {
    int variant = 0;             // phone_cam as last seen
    bool out = false;            // the move is asked for: the phone is out and nothing stops it
    bool phone = false;          // the phone was out at the last tick (whatever else)
    double since = 0;            // when it came out
    bool settled_said = false;
    bool hook_tried = false;     // the picture hook was asked for in this opening
    uintptr_t ped = 0;
    uint32_t who = 0;
    uint32_t calls0 = 0, moved0 = 0, same0 = 0, firstp0 = 0, farcam0 = 0, bad0 = 0;
    bool up_seen = false;        // the game's camera over the body while out (a move of ours that fed back into the
    float up_lo = 0, up_hi = 0;  // game's camera would show here as a climb)
} g_pct;

const char* pc_name(int v)
{
    return v == 1 ? "A (camera with the body's size and lift)" : v == 2 ? "B (hips down while the phone is out)" : v == 3 ? "A (camera with the lift only)" : "off";
}
// Both picture hooks are in and hand the picture to cv_frame_cb.
bool pc_hook_ours()
{
    const void* mine = reinterpret_cast<const void*>(&cv_frame_cb);
    return g_cvh && g_cvh->installed && g_cvh->cb == mine && g_cvh2 && g_cvh2->installed && g_cvh2->cb == mine;
}
// The editor's picture hooks (creator.inc), armed with cv_frame_cb. Never taken from another owner (the import
// switch's slot camera, imported.inc PLAY38): then the phone goes without, and says so.
std::string pc_hook_arm()
{
    const void* mine = reinterpret_cast<const void*>(&cv_frame_cb);
    for (const CvHook* k : {g_cvh, g_cvh2})
        if (k && k->installed && k->cb && k->cb != mine)
            return "another part of the mod has the camera hook";
    return cv_hooks_install();
}
// Everything back as the game has it. cut: in this very picture (else the hook eases out over PC_EASE).
void pc_stop(const char* why, bool cut)
{
    PcTick& T = g_pct;
    if (T.out)
        logf("phone camera (#38): off after %.1f s (%s) - %s; pictures moved %u (largest move %.3f m), second hook %u, "
             "first person %u, another camera %u, unreadable %u; the game's camera %.3f..%.3f m up from the body",
             g_now - T.since, why, pc_name(T.variant), g_pc.moved.load() - T.moved0, g_pc.dmax.load(), g_pc.same.load() - T.same0,
             g_pc.firstp.load() - T.firstp0, g_pc.farcam.load() - T.farcam0, g_pc.bad.load() - T.bad0, T.up_seen ? T.up_lo : -1.f, T.up_seen ? T.up_hi : -1.f);
    g_pc.want.store(0);
    if (cut) {
        g_pc.cut.store(1);
        g_pc.gen.fetch_add(1);
    }
    g_pc_lift_down.store(false);
    T.out = false;
    T.settled_said = false;
}
void pc_release()  // the mod unloads: nothing of ours stays in the picture or on the hips
{
    g_pc.want.store(0);
    g_pc.cut.store(1);
    g_pc.mode.store(0);
    g_pc_lift_down.store(false);
}
// The body's place for the hook (its entity matrix: rows right, forward, up; [12..14] the place inside its sector,
// [15] the sector), out in the world like the camera's (pc_world). The sector's place alone sat 32 m x sector away
// from the camera (main Vodka 12-19 05:03 UTC: 'right 273.289, forward 759.779' with the camera 0.370 m from the
// head), so on a tall body the hook would take the game's own camera for another one and never move it.
bool pc_place(uintptr_t ped, float pm[16], double* place = nullptr)
{
    if (!ped || !safe_read(ped + 0x40, pm, 16 * sizeof(float)) || !std::isfinite(pm[12] + pm[13] + pm[14]))
        return false;
    double w[3];
    pc_world(pm, w);
    g_pc.ex.store(w[0]), g_pc.ey.store(w[1]), g_pc.ez.store(w[2]);
    if (place)
        place[0] = w[0], place[1] = w[1], place[2] = w[2];
    return true;
}

void pc_tick()
{
    PcTick& T = g_pct;
    const int variant = std::clamp(g_cfg.phone_cam, 0, 3);
    if (variant != T.variant) {
        if (T.out)
            pc_stop("phone_cam changed", true);
        T.variant = variant;
        g_pc.mode.store(0);
        g_pc_lift_down.store(false);
        logf("phone camera (#38): phone_cam=%d - %s", variant, pc_name(variant));
    }
    if (!variant)
        return;  // nothing read, nothing asked: as before
    // Hard stops: the editor, another body, a load, the import switch, the character not settled.
    const uintptr_t ped = real_player_ptr();
    const char* stop = g_cc.open ? "the editor opened" : g_bs_on ? "a body of another person" : g_subj.on ? "a preview" :
                       g_load_screen || g_load_now ? "a load" : g_hl_transition ? "a character change" :
                       importSwitch.busy() ? "the import switch" :
                       !ped || !g_who_played || g_cc_who != g_who_played ? "the character is not known yet" : nullptr;
    if (!stop && T.ped && (ped != T.ped || g_who_played != T.who))
        stop = "another character";
    T.ped = ped, T.who = g_who_played;
    float pm[16] = {};
    if (stop) {
        if (T.out)
            pc_stop(stop, true);
        T.phone = false;
        return;
    }
    int phone = pc_ui_open();
    const vise::NativeHandle h = phone != 0 ? real_player_ped() : vise::NativeHandle{};
    const int task = h.valid() ? pc_ask(pcn::IS_PED_RUNNING_MOBILE_PHONE_TASK, h, true, 0) : -1;
    const bool from_task = phone < 0;
    if (from_task)
        phone = task == 1 ? 1 : 0;  // GUESS U1: no VISE phone state - the phone task stands in for it
    if (phone != 1) {
        if (T.out)
            pc_stop("the phone was put away", false);
        T.phone = false;
        if (g_pc.w.load(std::memory_order_relaxed) > 0.f)
            pc_place(ped, pm);  // easing out: the body's place stays current
        return;
    }
    // The phone is out. What else is going on (each one a hard stop).
    const int cell = pc_ask(pcn::IS_CELL_CAM_ACTIVE_FOR_PED, h, true);
    const int veh = hl_in_vehicle(h);
    const int dead = pc_ask(pcn::IS_PED_DEAD_OR_DYING, h, true, 1);
    const int cutscene = pc_ask(pcn::IS_CUTSCENE_PLAYING, h, false);
    const int sw = pc_ask(pcn::IS_PLAYER_SWITCH_IN_PROGRESS, h, false);
    stop = cell == 1 ? "the phone's camera" : veh == 1 ? "a vehicle" : dead == 1 ? "death" : cutscene == 1 ? "a cutscene" : sw == 1 ? "a character switch" : nullptr;
    if (stop) {
        if (T.out)
            pc_stop(stop, true);
        T.phone = true;
        return;
    }
    // The body: its size over the character's own, and how much of its lift it stands on.
    float s = 1.f;
    if (player_height_override()) {
        const float own = cc_other() ? (g_other_size > 0 ? g_other_size : 1.f) : CC_MIN_SIZE;
        s = std::clamp(cc_size_now() / own, 0.8f, 1.5f);
    }
    const HlBody& B = g_hlb[0];
    const float full = B.geo[3].load(std::memory_order_relaxed) / 1000.f, now = B.now.load(std::memory_order_relaxed);
    const float share = full > 0.002f ? std::clamp(now / full, 0.f, 1.f) : 0.f;  // both in the rig's units
    double pw[3] = {0, 0, 0};  // the body's place in the world
    const bool placed = pc_place(ped, pm, pw);
    double head[3] = {0, 0, -1e9}, hand[3] = {0, 0, -1e9}, pelvis[3] = {0, 0, -1e9};
    double ground = placed ? pm[14] - 1.0 : 0.0;
    {
        StSkel sk;
        if (placed && site_ok(S_BONE_ID_TO_IDX) && site_ok(S_SKEL_WORLD_POS) && st_open(ped, sk)) {
            auto bone = [&](const char* n, double* o) {
                const int b = un_bone_idx(sk.obj, st_bone_id(n));
                StV4 v;
                if (b < 0 || !st_world_pos(sk.obj, b, v) || !std::isfinite(v.x + v.y + v.z))
                    return false;
                o[0] = v.x, o[1] = v.y, o[2] = v.z;
                return true;
            };
            double lf[3], rf[3];
            const bool fl = bone("skel_l_foot", lf), fr = bone("skel_r_foot", rf);
            if (fl || fr)
                ground = (fl && fr ? std::min(lf[2], rf[2]) : fl ? lf[2] : rf[2]) - PC_ANKLE * s;
            bone("skel_head", head);
            if (!bone("ph_r_hand", hand))
                bone("skel_r_hand", hand);
            bone("skel_pelvis", pelvis);
        }
    }
    // The lift in the world (GUESS L1): a body standing on its full lift is the own body made s times larger about the
    // ground under it (jiggle.inc lifts by (s - 1) times the hips' height over the ground), so its place goes up by
    // (s - 1) times its height over the ground. Measured on the body, so the rig's units do not matter; a part of
    // the lift (sitting, a stride) gives a part of it. An error in the ground counts only (s - 1) times.
    const float hips = placed ? static_cast<float>(pm[14] - ground) : 0.f;
    const float lift = s > 1.f && placed ? std::clamp(share * (s - 1.f) * std::clamp(hips, 0.f, 2.f), 0.f, 0.6f) : 0.f;
    const bool needed = std::fabs(s - 1.f) > 0.004f || lift > 0.002f;
    if (!T.phone || !T.out) {
        // Out (again): the counts start afresh, the hook is asked for once.
        T.since = g_now;
        T.settled_said = false;
        T.hook_tried = false;
        T.up_seen = false;
        T.calls0 = g_pc.calls.load(), T.moved0 = g_pc.moved.load(), T.same0 = g_pc.same.load(), T.firstp0 = g_pc.firstp.load();
        T.farcam0 = g_pc.farcam.load(), T.bad0 = g_pc.bad.load();
        g_pc.dmax.store(0.f);
        const int fp = pc_ask(pcn::IS_IN_FULL_FIRST_PERSON_MODE, h, false), gcam = pc_ask(pcn::IS_GAMEPLAY_CAM_RENDERING, h, false);
        logf("phone camera (#38): phone out - %s; size %.3f of the character's own, lift %.0f mm in the world (body on %.0f%% of its %.0f mm "
             "lift; its place %.2f m over the ground); phone from %s, phone task %d, phone camera %d, first person %d, gameplay camera %d%s",
             pc_name(variant), s, lift * 1000.f, share * 100.f, full * 1000.f, hips, from_task ? "the phone task" : "VISE", task, cell, fp, gcam,
             needed ? "" : " - the character's own size: nothing to do");
    }
    T.phone = true;
    T.out = true;
    // Publish for the picture hook, the place first (pc_place above), then what to do.
    g_pc.hx.store(head[0]), g_pc.hy.store(head[1]), g_pc.hz.store(head[2]);
    g_pc.s.store(s), g_pc.lift.store(lift);
    if (variant == 2) {
        g_pc.mode.store(0);
        g_pc.want.store(0);
        g_pc_lift_down.store(needed);  // jiggle.inc hl_tick: the lift asked down; the lift's own easing carries the hips
    } else {
        g_pc_lift_down.store(false);
        if (needed && placed && !T.hook_tried && !pc_hook_ours()) {
            T.hook_tried = true;
            const std::string why = pc_hook_arm();
            logf("phone camera (#38): picture hook %s%s", why.empty() ? "in place" : "not there - ", why.c_str());
        }
        g_pc.cut.store(0);
        g_pc.mode.store(variant);
        g_pc.want.store(placed && needed ? 1 : 0);
    }
    if (!T.settled_said && g_now - T.since >= PC_SETTLED) {
        T.settled_said = true;  // one line per opening: how the view sits (for comparing sizes and variants)
        const double c[3] = {g_pc.gx.load(), g_pc.gy.load(), g_pc.gz.load()};
        const double v[3] = {c[0] - pw[0], c[1] - pw[1], c[2] - pw[2]};
        uint32_t sector = 0;
        memcpy(&sector, &pm[15], 4);
        const auto dot = [&](const float* a) { return float(v[0] * a[0] + v[1] * a[1] + v[2] * a[2]); };
        const auto from = [&](const double* a) { return a[2] < -1e8 ? -1.f : float(std::sqrt((c[0] - a[0]) * (c[0] - a[0]) + (c[1] - a[1]) * (c[1] - a[1]) + (c[2] - a[2]) * (c[2] - a[2]))); };
        logf("phone camera (#38): settled - the game's camera from the body: right %.3f, forward %.3f, up %.3f m; from the head %.3f m (head %.3f m over "
             "the ground), from the right hand %.3f m, pelvis %.3f m over the ground; fov %.1f; ours moves it %.3f m (weight %.2f); lift now %.0f of %.0f mm; "
             "pictures %u, moved %u, second hook %u, first person %u, another camera %u; the body's 32 m sector %d, %d",
             dot(&pm[0]), dot(&pm[4]), dot(&pm[8]), from(head), head[2] < -1e8 ? -1.0 : head[2] - ground, from(hand),
             pelvis[2] < -1e8 ? -1.0 : pelvis[2] - ground, g_pc.fov.load(), g_pc.dlast.load(), g_pc.w.load(), 1000.f * B.now.load(), full * 1000.f,
             g_pc.calls.load() - T.calls0, g_pc.moved.load() - T.moved0, g_pc.same.load() - T.same0, g_pc.firstp.load() - T.firstp0,
             g_pc.farcam.load() - T.farcam0, static_cast<int16_t>(sector & 0xffff), static_cast<int16_t>(sector >> 16));
    }
    if (T.settled_said && placed) {
        const float up = static_cast<float>((g_pc.gx.load() - pw[0]) * pm[8] + (g_pc.gy.load() - pw[1]) * pm[9] + (g_pc.gz.load() - pw[2]) * pm[10]);
        if (std::isfinite(up)) {
            T.up_lo = T.up_seen ? std::min(T.up_lo, up) : up;
            T.up_hi = T.up_seen ? std::max(T.up_hi, up) : up;
            T.up_seen = true;
        }
    }
}
