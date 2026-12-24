// ------------------------------------------------------------------------------------------------
// Modmee jiggle: the played character's breast and butt bones follow the body on a damped spring.
// Each time the game poses the skeleton (the pose hook), the bone's place given by the animation is
// the spring's target; the bone lags behind it and swings back. The offset is written on top of the
// game's own value, so animation, body sliders and looks keep working. 0 = the game's own motion.
// Only the character the player plays is touched (always an adult: see the checks in plugin.cpp).
// ------------------------------------------------------------------------------------------------
struct JgCtl {
    const char *key, *label;
    float lo, hi, def;
};
const JgCtl JG_CTLS[] = {
    {"breast", "Breast bounce", 0.f, 2.f, 0.f},
    {"butt", "Butt bounce", 0.f, 2.f, 0.f},
    {"soft", "Bounce softness", 0.f, 1.f, 0.5f},
    {"settle", "Bounce settling", 0.f, 1.f, 0.5f},
    {"rear_height", "Butt height", -25.f, 25.f, 0.f},
};
constexpr int JG_HEIGHT = 4;
constexpr int JG_N = static_cast<int>(std::size(JG_CTLS));
float g_jg_v[JG_N] = {0.f, 0.f, 0.5f, 0.5f};
bool g_jg_dirty = true;
constexpr float JG_MAX_OFF = 0.05f;  // metres a bone may leave its place
std::string g_jg_bone[2][2] = {{"sec_l_full_breast", "sec_r_full_breast"}, {"bm_l_butt", "bm_r_butt"}};

struct JgEnt {
    int slot = -1, pslot = -1, grp = 0, side = 0;
    float bt[3] = {}, lt[3] = {}, x[3] = {}, v[3] = {};
    bool seen = false, init = false;
};
struct JgSet {
    uintptr_t skel = 0;
    int n = 0, slots = 0;
    float rear_m = 0;
    float amt[2] = {}, k = 0, c = 0;
    int64_t last = 0;
    JgEnt e[4];
};
JgSet g_jg_sets[2];
std::atomic<JgSet*> g_jg_live{nullptr};
std::atomic<uint32_t> g_jg_hits{0}, g_jg_faults{0};
// The swing of this pose pass in object space, per spring (left breast, right breast, left butt, right butt): the
// clothes over them get the same push (fit.inc). Written and read on the posing thread, one pass after the other.
float g_jg_out[4][3] = {};
std::atomic<int> g_jg_peak{0}, g_jg_kick{0};  // peak: largest offset written, in 1/100 mm
void jg_fault()
{
    g_jg_live.store(nullptr, std::memory_order_release);
    g_jg_faults.fetch_add(1, std::memory_order_relaxed);
}
// Called by the pose hook on whatever thread posed this skeleton.
void jg_pose(uintptr_t skel)
{
    JgSet* S = g_jg_live.load(std::memory_order_acquire);
    if (!S || S->skel != skel)
        return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots)
        return;
    static double qpf = 0;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (qpf == 0) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        qpf = static_cast<double>(f.QuadPart);
    }
    double dt = S->last ? static_cast<double>(now.QuadPart - S->last) / qpf : 0;
    const bool fresh = dt <= 0 || dt > 0.25;  // first pass, or the game stood still (pause, loading): start from rest
    const bool again = !fresh && dt < 0.002;  // a second pass in the same frame: the same offset goes on again, no time passes
    if (!again)
        S->last = now.QuadPart;
    dt = again ? 0 : std::min(dt, 1.0 / 30);
    const auto upd = reinterpret_cast<void (*)(uintptr_t)>(g_base + S_SKEL_UPDATE.rva);
    upd(skel);  // the object-space transforms of this pose (the parents' places are read from them)
    const int kick = g_jg_kick.exchange(0);
    bool wrote = false;
    memset(g_jg_out, 0, sizeof g_jg_out);
    for (int i = 0; i < S->n; ++i) {
        JgEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n || e.pslot < 0 || e.pslot >= n)
            continue;
        float* d = reinterpret_cast<float*>(buf + static_cast<size_t>(e.slot) * 48);
        const float* P = reinterpret_cast<const float*>(buf + static_cast<size_t>(n + 1 + e.pslot) * 48);
        if (!pose_base(e.seen, d + 4, e.lt, e.bt, 3))
            continue;
        const float sv[3] = {e.bt[0] * P[8], e.bt[1] * P[9], e.bt[2] * P[10]};
        float r[3];
        st_qrot(P, sv, r);
        const float pt[3] = {P[4] + r[0], P[5] + r[1], P[6] + r[2]};
        if (!std::isfinite(pt[0] + pt[1] + pt[2]))
            continue;
        const float dx = e.x[0] - pt[0], dy = e.x[1] - pt[1], dz = e.x[2] - pt[2];
        if (fresh || !e.init || dx * dx + dy * dy + dz * dz > 0.3f * 0.3f) {
            memcpy(e.x, pt, 12);
            e.v[0] = e.v[1] = e.v[2] = 0;
            e.init = true;
        }
        if (kick)
            e.v[2] += 1.2f;
        const int steps = again ? 0 : std::max(1, static_cast<int>(std::ceil(dt * 240.0)));
        const float h = steps ? static_cast<float>(dt / steps) : 0.f;
        for (int s = 0; s < steps; ++s)
            for (int a = 0; a < 3; ++a) {
                e.v[a] += (-S->k * (e.x[a] - pt[a]) - S->c * e.v[a]) * h;
                e.x[a] += e.v[a] * h;
            }
        float off[3] = {(e.x[0] - pt[0]) * S->amt[e.grp], (e.x[1] - pt[1]) * S->amt[e.grp], (e.x[2] - pt[2]) * S->amt[e.grp]};
        // Apply after solving the spring. The resting offset never adds momentum.
        if (e.grp == 1) off[2] += S->rear_m;
        float len = std::sqrt(off[0] * off[0] + off[1] * off[1] + off[2] * off[2]);
        if (!std::isfinite(len)) {
            e.init = false;
            continue;
        }
        if (len > JG_MAX_OFF) {
            for (float& o : off)
                o *= JG_MAX_OFF / len;
            len = JG_MAX_OFF;
        }
        memcpy(g_jg_out[(e.grp * 2 + e.side) & 3], off, 12);
        const float qc[4] = {-P[0], -P[1], -P[2], P[3]};
        float lo[3];
        st_qrot(qc, off, lo);
        for (int a = 0; a < 3; ++a)
            lo[a] = std::fabs(P[8 + a]) > 1e-3f ? lo[a] / P[8 + a] : 0.f;
        const float nt[3] = {e.bt[0] + lo[0], e.bt[1] + lo[1], e.bt[2] + lo[2]};
        if (!std::isfinite(nt[0] + nt[1] + nt[2]))
            continue;
        d[4] = nt[0], d[5] = nt[1], d[6] = nt[2];
        memcpy(e.lt, nt, 12);
        e.seen = true;
        wrote = true;
        const int um = static_cast<int>(len * 100000.f);
        if (um > g_jg_peak.load(std::memory_order_relaxed))
            g_jg_peak.store(um, std::memory_order_relaxed);
    }
    if (wrote)
        upd(skel);
    g_jg_hits.fetch_add(1, std::memory_order_relaxed);
}
// Hip height. The game holds her hips at her own height whatever size the body has (measured 12-08: hips 1.05 m
// at sizes 0.942, 1.000 and 1.110, feet planted), so a bigger body stands and walks on bent knees. The root bone
// is lifted by what the longer legs need. Written after the game's own pose, like the springs above.
// One set per body that is raised: 0 the played body, 1 the main character you are not playing, standing in the world.
struct HlBody {
    std::atomic<uintptr_t> skel{0};
    std::atomic<int> slot{-1};
    std::atomic<float> off{0};  // share of the hip-to-foot height the hips are raised by
    int leg[2][3] = {{-1, -1, -1}, {-1, -1, -1}};  // thigh, calf, foot slots; written before skel
    float base[3] = {}, last[3] = {};
    bool seen = false;
    std::atomic<uintptr_t> owner{0}, map{0};
    std::atomic<float> now{0};  // the lift of the last pass, metres; 0 = none
    std::atomic<uintptr_t> work[32] = {};
    std::atomic<int> work_n{0};
    std::atomic<uintptr_t> state{0};
    std::atomic<uintptr_t> input{0};
    std::atomic<size_t> state_bytes{0};
    std::atomic<uint32_t> switched{0}, lost{0}, mismatch{0}, raised{0};
    std::atomic<uint32_t> recovered{0};
    std::atomic<bool> deferred{false};
    // Plain copies immediately precede the pose job. Only this job can
    // consume the observed source and byte count for its own frame.
    uintptr_t copy_source = 0, copy_owner = 0, copy_map = 0;
    size_t copy_size = 0;
    struct Fr {
        uintptr_t f;
        float z, lift;
    } fr[16] = {};
    int fr_next = 0;
    uintptr_t ped = 0;  // bodies 1..: whose it is (game thread)
    float own = 0;
    double want_at = 0;
    vise::NativeHandle h{};     // bodies 1..: its handle, when the caller had one (game thread)
    std::atomic<int> seat{0};  // 1: in or on a vehicle - its seat carries the body, the hips are where they belong
    // the last pass, millimetres in the skeleton's own space: hips over the lower ankle, lift the legs' reach allows,
    // legs' reach, lift wanted, root z, lower ankle z, lower thigh joint z (before the lift), how straight the straighter
    // leg ends (thousandths of its full length), standing (thousandths), lift given; and passes begun / ended with a lift
    std::atomic<int> geo[10] = {};
    std::atomic<uint32_t> passes{0}, lifted{0};
    std::atomic<float> filtered{0};  // keep sub-threshold motion separate from the applied lift
    std::atomic<long long> last_qpc{0};  // when this body's lift was last worked out (the rate limit is per time)
    // Bone numbers in the animation map, and originals to restore on input. Frame notes under HlLock.
    int legb[2][3] = {{-1, -1, -1}, {-1, -1, -1}};
    struct LegFr {
        uintptr_t f;
        uint8_t mask;  // bit i: bone i holds our turn
        float put[6][4], game[6][4];
    } lf[8] = {};
    int lf_next = 0;
    // GUESS: AL1. Both copies precede the pose. Carry the rig geometry and lift together,
    // never a mixture of one pass's lift and another pass's knee turn.
    struct Rig {
        uintptr_t skel = 0, map = 0, frame = 0;
        uint32_t gen = 0;
        float lift = 0;
        int bone[2][3] = {};
        int pelvis = -1;
        float parent[2][4] = {}, segment[2][2][3] = {};
        unsigned mask = 0;
    } rig, staged;
    int pelvis = -1;
    uint32_t generation = 0;
    uintptr_t rig_owner = 0;
};
constexpr int HL_N = 25;  // 0 the played body, then up to 24 other people standing taller than their own size
HlBody g_hlb[HL_N];
std::atomic<long long> g_hl_qpc{0};  // time spent in the lift of the other bodies
std::atomic<uint32_t> g_hl_qn{0};
inline HlBody* hl_by_skel(uintptr_t skel)
{
    for (HlBody& b : g_hlb)
        if (b.off.load(std::memory_order_relaxed) != 0 && skel == b.skel.load(std::memory_order_acquire))
            return &b;
    return nullptr;
}
inline HlBody* hl_by_owner(uintptr_t owner)
{
    for (HlBody& b : g_hlb)
        if (b.off.load(std::memory_order_relaxed) != 0 && owner == b.owner.load(std::memory_order_relaxed))
            return &b;
    return nullptr;
}
#define g_hl_skel B.skel
#define g_hl_slot B.slot
#define g_hl_off B.off
#define g_hl_leg B.leg
#define g_hl_base B.base
#define g_hl_last B.last
#define g_hl_seen B.seen
#define g_hl_owner B.owner
#define g_hl_map B.map
#define g_hl_now B.now
#define g_hl_work B.work
#define g_hl_work_n B.work_n
#define g_hl_state B.state
std::atomic<uint32_t> g_hl_hits{0};
std::atomic<int> g_hl_up{-1};  // thousandths: how much "standing" the last pass saw (0 seated, 1000 standing)
std::atomic<int> g_hl_dbg[4] = {};  // millimetres: lift asked, lift got, foot error left, foot error right
inline float hl_len(const float* v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
inline void hl_qmul(const float* a, const float* b, float* o)
{
    const float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    const float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    const float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    const float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    o[0] = x, o[1] = y, o[2] = z, o[3] = w;
}
inline void hl_arc(const float* a, const float* b, float* q)  // shortest turn taking direction a to direction b
{
    const float la = hl_len(a), lb = hl_len(b);
    q[0] = q[1] = q[2] = 0, q[3] = 1;
    if (la < 1e-5f || lb < 1e-5f)
        return;
    const float ua[3] = {a[0] / la, a[1] / la, a[2] / la}, ub[3] = {b[0] / lb, b[1] / lb, b[2] / lb};
    const float d = ua[0] * ub[0] + ua[1] * ub[1] + ua[2] * ub[2];
    if (d < -0.999f)
        return;
    float c[4] = {ua[1] * ub[2] - ua[2] * ub[1], ua[2] * ub[0] - ua[0] * ub[2], ua[0] * ub[1] - ua[1] * ub[0], 1 + d};
    const float n = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2] + c[3] * c[3]);
    if (n < 1e-6f)
        return;
    for (int i = 0; i < 4; ++i)
        q[i] = c[i] / n;
}
// The frame the skeleton was just posed from. The game builds parts of the face (lashes, brows, eye edges) from that frame
// after the pose, so a lift that only sat in the skeleton left those parts hanging below the face (owner, 2026-12-08).
// The job that calls the pose routine holds the frame in rsi and the bone -> frame map in rdi across the call; they are
// read back by unwinding out of the hook's stub. Nothing is returned unless the caller is that exact call.
constexpr uint32_t HL_JOB_RET = 0x048AB43B;
std::atomic<int> g_hl_frame{1};
std::atomic<uint32_t> g_hl_fr_put{0}, g_hl_fr_miss{0}, g_hl_fr_diff{0};
bool hl_job_frame(uintptr_t skel, uintptr_t& frame, uintptr_t& map)
{
    if (!g_hook)
        return false;
    const uintptr_t ret = g_base + HL_JOB_RET;
    int32_t rel = 0;
    memcpy(&rel, reinterpret_cast<const void*>(ret - 4), 4);
    if (*reinterpret_cast<const uint8_t*>(ret - 5) != 0xE8 || ret + rel != g_base + S_SKEL_POSE.rva)
        return false;
    const uintptr_t s0 = reinterpret_cast<uintptr_t>(g_hook->stub), s1 = s0 + sizeof g_hook->stub;
    CONTEXT c;
    RtlCaptureContext(&c);
    for (int i = 0; i < 10; ++i) {
        const bool in_stub = c.Rip >= s0 && c.Rip < s1;
        DWORD64 base = 0;
        PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
        if (!rf)
            return false;
        void* hd = nullptr;
        DWORD64 ef = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, rf, &c, &hd, &ef, nullptr);
        if (in_stub) {
            if (c.Rip != ret || c.Rbx != skel)
                return false;
            frame = static_cast<uintptr_t>(c.Rsi);
            map = static_cast<uintptr_t>(c.Rdi);
            return frame > 0x10000 && map > 0x10000 && (frame & 15) == 0;
        }
    }
    return false;
}
// The copies. Before the pose job runs, the game copies the character's animation frame into further frames (the copy
// job, 0x48ADB00), and hair, facial hair, lashes and cloth are worked out from those copies, not from the skeleton. So the
// lift also goes into every copy of the played character's frame (owner, 2026-12-08: lashes, beards and hair under a cap
// stayed at the old height on anyone taller than the character's own size). The copies are made before the pass that
// works out the lift, so they get the lift of the pass before (it changes by a fraction of a millimetre per pass).
// A small table remembers which frames hold a lift, so a copy of a raised frame is not raised twice, and the pose
// routine knows when the frame it posed from was raised already.
std::atomic<int> g_hl_copy{2};
// Which copy is which. Each pass the game copies its stored state into a working frame (the input of the character's
// movement: raising that one made the body sink into the ground, 2026-12-08), works on it, copies it back to the stored
// state and out to a further frame, and poses the skeleton from the working frame. Working frames are known from the
// pose routine; the stored state is what a working frame was filled from.
inline bool hl_is_work(HlBody& B, uintptr_t f)
{
    const int n = std::min(g_hl_work_n.load(std::memory_order_acquire), 32);
    for (int i = 0; i < n; ++i)
        if (g_hl_work[i].load(std::memory_order_relaxed) == f)
            return true;
    return false;
}
inline void hl_note_work(HlBody& B, uintptr_t f)  // pose routine only (one thread at a time per character)
{
    if (hl_is_work(B, f))
        return;
    const int n = g_hl_work_n.load(std::memory_order_relaxed);
    // Scratch buffers rotate. Keep learning after the first 32 addresses.
    g_hl_work[n % 32].store(f, std::memory_order_relaxed);
    g_hl_work_n.store(n == 63 ? 32 : n + 1, std::memory_order_release);
}
std::atomic<uint32_t> g_hl_cp_put{0}, g_hl_cp_inh{0}, g_hl_cp_seen{0}, g_hl_pre{0}, g_hl_cp_leak{0};
std::atomic<float> g_hl_rate{0.003f};
std::atomic<int> g_hl_step{0};
struct HlFr {
    uintptr_t f;
    float z, lift;
};
std::atomic_flag g_hl_lk = ATOMIC_FLAG_INIT;
struct HlLock {
    HlLock()
    {
        while (g_hl_lk.test_and_set(std::memory_order_acquire))
            _mm_pause();
    }
    ~HlLock() { g_hl_lk.clear(std::memory_order_release); }
};
struct HlEv {
    uint8_t kind, act, flag, pad;  // kind 0 pose routine, 1 pose job, 2 copy, 3 tree result
    uint32_t tid, lim;
    uintptr_t a, b;
    float za, zb;
};
constexpr int HL_EV_MAX = 96;
HlEv g_hl_ev[HL_EV_MAX];
std::atomic<int> g_hl_ev_n{HL_EV_MAX};
double g_hl_ev_dump = 0;
inline void hl_ev(uint8_t kind, uint8_t act, uint8_t flag, uint32_t lim, uintptr_t a, uintptr_t b, float za, float zb)
{
    if (g_hl_ev_n.load(std::memory_order_relaxed) >= HL_EV_MAX)
        return;
    const int i = g_hl_ev_n.fetch_add(1, std::memory_order_relaxed);
    if (i < HL_EV_MAX)
        g_hl_ev[i] = {kind, act, flag, 0, GetCurrentThreadId(), lim, a, b, za, zb};
}
// lock held. The lift a frame holds, 0 when it holds none (its height is no longer the one we wrote).
inline float hl_fr_get(HlBody& B, uintptr_t f, float z)
{
    for (const auto& e : B.fr)
        if (e.f == f)
            return memcmp(&e.z, &z, 4) == 0 ? e.lift : 0.f;
    return 0;
}
inline void hl_fr_set(HlBody& B, uintptr_t f, float z, float lift)
{
    for (auto& e : B.fr)
        if (e.f == f) {
            e.z = z, e.lift = lift;
            return;
        }
    // The stored frame is the source of the next motion input. Do not evict
    // its lift while the game cycles through temporary preview buffers.
    if (B.fr[B.fr_next].f && B.fr[B.fr_next].f == B.state.load(std::memory_order_relaxed))
        B.fr_next = (B.fr_next + 1) % 16;
    B.fr[B.fr_next] = {f, z, lift};
    B.fr_next = (B.fr_next + 1) % 16;
}
// The root's height in a frame, or null. lim: the frame's size in bytes when known (0 = not known, trusted).
inline float* hl_frame_z(uintptr_t frame, uintptr_t map, size_t lim)
{
    if (frame < 0x10000 || map < 0x10000 || (frame & 3))
        return nullptr;
    const uint16_t ix = *reinterpret_cast<const uint16_t*>(map);  // bone 0 (the root): translation index
    if (ix == 0xFFFF || (lim && static_cast<size_t>(ix & 0x7FFF) * 4 + 12 > lim))
        return nullptr;
    return reinterpret_cast<float*>(frame + static_cast<size_t>(ix & 0x7FFF) * 4) + 2;
}
std::atomic<uint32_t> g_al_out{0}, g_al_state{0}, g_al_skip{0}, g_al_empty{0}, g_al_range{0}, g_al_invalid{0}, g_al_alias{0}, g_al_parent{0};
std::atomic<uint32_t> g_al_empty0[3] = {};  // body 0 only, first empty track per leg (thigh, calf, foot)
std::atomic<uint32_t> g_hl_kn_put{0}, g_hl_kn_part{0}, g_hl_kn_back{0}, g_hl_kn_had{0}, g_hl_kn_unw{0};
// A bone's rotation in a frame (x, y, z, w: the skeleton's local rotation), or null when the
// frame holds none for it. lim: the frame's size in bytes; 0 = not known = null (a frame can be smaller than its map
// says: writing past one broke the game's job records, 2026-12-07).
inline float* hl_frame_q(uintptr_t frame, uintptr_t map, int bone, size_t lim, int* why = nullptr)
{
    if (why)
        *why = 1;  // no place for it
    if (frame < 0x10000 || map < 0x10000 || (frame & 3) || bone < 0 || bone >= 4096 || lim < 16)
        return nullptr;
    const uint16_t ix = reinterpret_cast<const uint16_t*>(map + static_cast<size_t>(bone) * 12)[1];
    if (ix == 0xFFFF || static_cast<size_t>(ix & 0x7FFF) * 4 + 16 > lim)
        return nullptr;
    uint32_t* d = reinterpret_cast<uint32_t*>(frame + static_cast<size_t>(ix & 0x7FFF) * 4);
    if (d[0] == 0xFFFFFFFFu && d[3] == 0xFFFFFFFFu) {
        if (why)
            *why = 2;  // marked empty
        return nullptr;
    }
    if (why)
        *why = 0;
    return reinterpret_cast<float*>(d);
}
// lock held. What we know of frame f (a copy, or null).
inline const HlBody::LegFr* hl_lf_get(const HlBody& B, uintptr_t f)
{
    for (const auto& x : B.lf)
        if (x.f && x.f == f)
            return &x;
    return nullptr;
}
// lock held. Remembers which leg bones of frame e.f hold our turns (mask 0: none, the frame is forgotten).
inline void hl_lf_set(HlBody& B, const HlBody::LegFr& e)
{
    for (auto& x : B.lf)
        if (x.f == e.f) {
            x = e;
            if (!e.mask)
                x.f = 0;
            return;
        }
    if (!e.mask)
        return;
    for (auto& x : B.lf)  // a free place first
        if (!x.f) {
            x = e;
            return;
        }
    // all taken: the oldest goes, never the stored state's (its turns must come out of the next input copy)
    const uintptr_t keep = B.state.load(std::memory_order_relaxed);
    if (B.lf[B.lf_next].f == keep)
        B.lf_next = (B.lf_next + 1) % 8;
    B.lf[B.lf_next] = e;
    B.lf_next = (B.lf_next + 1) % 8;
}
inline bool hl_q_unit(const float* q)
{
    const float n2 = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
    return std::isfinite(n2) && std::fabs(n2 - 1.f) <= 0.01f;
}
// AL1. The copies come BEFORE hl_pose. Applying yesterday's turn to today's knee gives
// a false kick even when every job succeeds. Solve the actual copy, without touching
// the input, the skeleton, a saved pointer to another job, or the game's empty markers.
inline void al_inverse(const float* q, float* inv)
{
    inv[0] = -q[0], inv[1] = -q[1], inv[2] = -q[2], inv[3] = q[3];
}
inline bool al_unit(float* q)
{
    if (!hl_q_unit(q))
        return false;
    const float r = 1.f / std::sqrt(q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3]);
    for (int i = 0; i < 4; ++i)
        q[i] *= r;
    return true;
}
// Same pole, reach and planted foot as hl_pose. seg = hip->knee and knee->ankle
// in their respective bones' spaces (includes the body's actual scale).
bool al_solve(const float* parent, const float seg[2][3], const float game[3][4], float lift, float out[3][4])
{
    float qt[4], qc[4], qf[4], a[3], b[3];
    hl_qmul(parent, game[0], qt);
    hl_qmul(qt, game[1], qc);
    hl_qmul(qc, game[2], qf);
    st_qrot(qt, seg[0], a);
    st_qrot(qc, seg[1], b);
    const float l1 = hl_len(a), l2 = hl_len(b);
    float dir[3] = {a[0] + b[0], a[1] + b[1], a[2] + b[2] - lift};
    const float d = hl_len(dir);
    if (!(l1 > 0.001f && l2 > 0.001f && d > 0.001f))
        return false;
    for (float& v : dir)
        v /= d;
    const float dist = std::min(d, (l1 + l2) * 0.998f);
    const float x = (l1*l1 - l2*l2 + dist*dist) / (2.f * dist);
    const float y = std::sqrt(std::max(0.f, l1*l1 - x*x));
    float pole[3];
    auto project = [&](const float* v, float sign) {
        const float dot = v[0]*dir[0] + v[1]*dir[1] + v[2]*dir[2];
        for (int i = 0; i < 3; ++i)
            pole[i] = sign * (v[i] - dir[i]*dot);
        return hl_len(pole);
    };
    float pl = project(a, 1.f);
    if (pl < 1e-4f)
        pl = project(b, -1.f);
    if (!(pl >= 1e-5f))
        return false;  // dead straight with no pole, as in hl_pose
    float nk[3], nf[3];
    for (int i = 0; i < 3; ++i) {
        nk[i] = dir[i]*x + pole[i]/pl*y;
        nf[i] = dir[i]*dist - nk[i];
    }
    float r1[4], r2[4], b1[3], t[4], nt[4], nc[4], inv[4];
    hl_arc(a, nk, r1);
    st_qrot(r1, b, b1);
    hl_arc(b1, nf, r2);
    hl_qmul(r1, qt, nt);
    hl_qmul(r1, qc, t);
    hl_qmul(r2, t, nc);
    al_inverse(parent, inv);
    hl_qmul(inv, nt, out[0]);
    al_inverse(nt, inv);
    hl_qmul(inv, nc, out[1]);
    al_inverse(nc, inv);
    hl_qmul(inv, qf, out[2]);
    return al_unit(out[0]) && al_unit(out[1]) && al_unit(out[2]);
}
// The GUARDED reads below are of the destination of this job only. Never use
// a previous frame's size, nor fill an absent component from an earlier pose.
void al_put(HlBody& B, uintptr_t to, uintptr_t from, size_t lim, int role, const HlBody::Rig& r, float lift)
{
    HlBody::LegFr e{}, src{};
    e.f = to;
    {
        HlLock lk;
        if (const auto* x = hl_lf_get(B, from))
            src = *x;
        hl_lf_set(B, e);
    }
    if (!(lift >= 0.002f && lift <= 0.5f))
        return;
    // GUESS: Jason's SKEL_ROOT -> Pelvis -> both thighs chain (also verified
    // at bind). A constant track may be absent: keep the measured parent then.
    float parent[4] = {};
    bool live = false;
    if (r.pelvis >= 0) {
        const float *root = hl_frame_q(to, r.map, 0, lim), *pel = hl_frame_q(to, r.map, r.pelvis, lim);
        if (root && pel && hl_q_unit(root) && hl_q_unit(pel)) {
            hl_qmul(root, pel, parent);
            live = al_unit(parent);
        }
    }
    if (!live)
        ++g_al_parent;
    for (int k = 0; k < 2; ++k) {
        if (!(r.mask & (1u << k))) {
            ++g_al_skip;
            continue;
        }
        float* p[3] = {};
        float q[3][4], o[3][4];
        bool ok = true;
        for (int j = 0; j < 3; ++j) {
            const int i = k * 3 + j, bone = r.bone[k][j];
            int why = 0;
            p[j] = hl_frame_q(to, r.map, bone, lim, &why);
            if (!p[j]) {
                ++(why == 2 ? g_al_empty : g_al_range);
                if (why == 2 && &B == &g_hlb[0])
                    ++g_al_empty0[j];
                ok = false;
                break;
            }
            const bool ours = (src.mask & (1u << i)) && !memcmp(p[j], src.put[i], 16);
            if (ours)
                ++g_hl_kn_had;
            memcpy(e.game[i], ours ? src.game[i] : p[j], 16);
            memcpy(q[j], e.game[i], 16);
            if (!al_unit(q[j])) {
                ++g_al_invalid;
                ok = false;
                break;
            }
        }
        if (!ok || !al_solve(live ? parent : r.parent[k], r.segment[k], q, lift, o)) {
            if (ok)
                ++g_al_skip;
            else
                ++g_hl_kn_part;
            continue;
        }
        for (int j = 0; j < 3; ++j) {
            const int i = k*3 + j;
            memcpy(e.put[i], o[j], 16);
            e.mask |= static_cast<uint8_t>(1u << i);
        }
        // Only commit a complete leg, after validation of all three rotations.
        for (int j = 0; j < 3; ++j)
            memcpy(p[j], o[j], 16);
    }
    if (!e.mask)
        return;
    ++g_hl_kn_put;
    ++(role == 1 ? g_al_out : g_al_state);
    {
        HlLock lk;
        if (r.skel != B.skel.load() || r.map != B.map.load())
            return;
        hl_lf_set(B, e);
    }
}
// lock NOT held. The input copy (the stored state back into the working frame): every leg bone still holding our turn
// gets the game's own back. Like the lift, our legs never go into the frame the game moves the body from.
void hl_legs_back(HlBody& B, uintptr_t to, uintptr_t from, uintptr_t map, size_t lim)
{
    HlBody::LegFr e{}, gone{};
    gone.f = to;
    {
        HlLock lk;
        const HlBody::LegFr* x = hl_lf_get(B, from);
        if (x)
            e = *x;  // snapshot before forgetting the destination, even for an in-place copy
        hl_lf_set(B, gone);
        if (to == from && g_knee_fix.load(std::memory_order_relaxed))
            g_al_alias.fetch_add(1, std::memory_order_relaxed);
        if (!x)
            return;
    }
    int back = 0;
    for (int i = 0; i < 6; ++i) {
        if (!(e.mask & (1u << i)))
            continue;
        float* p = hl_frame_q(to, map, B.legb[i / 3][i % 3], lim);
        if (p && memcmp(p, e.put[i], 16) == 0) {
            memcpy(p, e.game[i], 16);
            ++back;
        }
    }
    if (back)
        g_hl_kn_back.fetch_add(1, std::memory_order_relaxed);
}
// Pose routine, before the lift is worked out: when the skeleton was posed from a working frame that still holds
// our turns (the frame of the last pass posed again), its legs hold them too and get the game's own back - the
// straightening works from the game's pose, never from its own.
int hl_legs_unwork(HlBody& B, uintptr_t frame, uintptr_t buf)
{
    HlBody::LegFr e{};
    {
        HlLock lk;
        const HlBody::LegFr* x = hl_lf_get(B, frame);
        if (!x)
            return 0;
        e = *x;
    }
    int back = 0;
    for (int i = 0; i < 6; ++i) {
        if (!(e.mask & (1u << i)))
            continue;
        float* l = reinterpret_cast<float*>(buf + static_cast<size_t>(B.leg[i / 3][i % 3]) * 48);
        const float dot = l[0] * e.put[i][0] + l[1] * e.put[i][1] + l[2] * e.put[i][2] + l[3] * e.put[i][3];
        const float nn = std::sqrt((l[0] * l[0] + l[1] * l[1] + l[2] * l[2] + l[3] * l[3]) *
                                   (e.put[i][0] * e.put[i][0] + e.put[i][1] * e.put[i][1] + e.put[i][2] * e.put[i][2] + e.put[i][3] * e.put[i][3]));
        if (nn > 0.5f && std::fabs(dot) / nn > 0.99999f) {  // the pose routine may not copy bit for bit: the same rotation, either sign
            memcpy(l, e.game[i], 16);
            ++back;
        }
    }
    if (back)
        g_hl_kn_unw.fetch_add(1, std::memory_order_relaxed);
    return back;
}
void hl_pose_frame(uintptr_t skel, uintptr_t frame, uintptr_t fmap, size_t limit);
// Called after the game's pose job: tells which character's jobs are the played character's.
void hl_posejob(uintptr_t job)
{
    const uintptr_t skel = *reinterpret_cast<const uintptr_t*>(job + 0x30);
    HlBody* pb = skel ? hl_by_skel(skel) : nullptr;
    if (!pb)
        return;
    HlBody& B = *pb;
    const uintptr_t map = *reinterpret_cast<const uintptr_t*>(job + 0x38);
    const uintptr_t owner = *reinterpret_cast<const uintptr_t*>(job + 0x40);
    const uintptr_t f = *reinterpret_cast<const uintptr_t*>(job + 0x28);
    const bool pending = B.deferred.exchange(false);
    size_t bytes = 0;
    {
        HlLock lk;
        if (B.skel.load() != skel) return;
        if (pending && f >= 0x10000 && !(f & 15) && owner >= 0x10000 &&
            owner == B.owner.load() && map == B.map.load() &&
            f == B.copy_source && owner == B.copy_owner && map == B.copy_map)
            bytes = B.copy_size;
        B.copy_source = 0;
    }
    // Stack recovery can be unavailable for the entire session. Use the
    // matching pose job itself, with the extent observed on this pass.
    if (bytes >= 16)
        hl_pose_frame(skel, f, map, bytes);
    if (B.owner.load() && (B.owner.load() != owner || B.map.load() != map)) {
        HlLock lk;
        if (B.skel.load() != skel) return;
        B.state.store(0);
        B.input.store(0);
        B.state_bytes.store(0);
        B.work_n.store(0);
        B.rig_owner = 0;
        for (auto& x : B.fr) x = {};
        for (auto& x : B.lf) x.f = 0;
        if (f) hl_note_work(B, f);
    }
    if (g_knee_fix.load()) {
        HlLock lk;
        if (B.skel.load() != skel)
            return;
        if (B.staged.skel == skel && B.staged.frame == f && B.staged.map == map) {
            B.rig = B.staged;
            B.rig_owner = owner;
        } else if (B.rig.map != map || B.rig_owner != owner)
            B.rig_owner = 0;
        B.staged.gen = 0;
        B.staged.frame = 0;
    }
    g_hl_map.store(map, std::memory_order_relaxed);
    g_hl_owner.store(owner, std::memory_order_release);
    hl_ev(1, 0, 0, 0, *reinterpret_cast<const uintptr_t*>(job + 0x28), skel, 0, 0);
}
// Called after the game's motion tree job (trace only).
void hl_treejob(uintptr_t job)
{
    if (g_hl_ev_n.load(std::memory_order_relaxed) >= HL_EV_MAX)
        return;
    const uintptr_t owner = *reinterpret_cast<const uintptr_t*>(job + 0x48);
    HlBody* pb = owner >= 0x10000 ? hl_by_owner(owner) : nullptr;
    if (!pb)
        return;
    HlBody& B = *pb;
    const uintptr_t f = *reinterpret_cast<const uintptr_t*>(job + 0x28);
    const float* z = hl_frame_z(f, g_hl_map.load(std::memory_order_relaxed), 0);
    hl_ev(3, 0, 0, 0, f, 0, z ? *z : 0.f, 0);
}
// Called after one of the game's frame copies.
void hl_copyjob(uintptr_t job)
{
    if (!g_hl_copy.load(std::memory_order_relaxed))
        return;
    const uintptr_t owner = *reinterpret_cast<const uintptr_t*>(job + 0x58);
    HlBody* pb = owner >= 0x10000 ? hl_by_owner(owner) : nullptr;
    if (!pb)
        return;
    HlBody& B = *pb;
    if (!*reinterpret_cast<const uint8_t*>(job + 0x40)) {  // another layout: not a plain copy
        hl_ev(2, 9, *reinterpret_cast<const uint8_t*>(job + 0x48), *reinterpret_cast<const uint32_t*>(job + 0x50), *reinterpret_cast<const uintptr_t*>(job + 0x28),
              *reinterpret_cast<const uintptr_t*>(job + 0x30), 0, 0);
        return;
    }
    const uintptr_t to = *reinterpret_cast<const uintptr_t*>(job + 0x28), from = *reinterpret_cast<const uintptr_t*>(job + 0x30);
    const uintptr_t map = g_hl_map.load(std::memory_order_relaxed);
    const size_t lim = *reinterpret_cast<const uint32_t*>(job + 0x50);
    float* zt = hl_frame_z(to, map, lim);
    const float* zf = hl_frame_z(from, map, lim);
    if (!zt || !zf || lim < 16 || to == from)
        return;
    g_hl_cp_seen.fetch_add(1, std::memory_order_relaxed);
    float lift = g_hl_now.load(std::memory_order_relaxed);
    const float vt = *zt, vf = *zf;  // read (and so proven readable) before the lock is taken
    {
        HlLock lk;
        if (B.owner.load() != owner || B.map.load() != map || !B.off.load()) return;
        B.copy_source = from;
        B.copy_owner = owner;
        B.copy_map = map;
        B.copy_size = lim;
    }
    const uint8_t fl = *reinterpret_cast<const uint8_t*>(job + 0x48);
    const int mode = g_hl_copy.load(std::memory_order_relaxed);
    int role = 1;  // 1 output, 2 stored state, 3 input
    // The first confirmed input tells us the stored state and its extent.
    // The next state -> work copy can use a brand new address. The copies
    // for hair and clothes run before the pose can record that address.
    const uintptr_t state = B.state.load(std::memory_order_acquire);
    const bool known = hl_is_work(B, to);
    const bool full = state && lim == B.state_bytes.load();
    const bool rotating = full && from == state && !known && !memcmp(&vt, &vf, 4);
    if (to == state)
        role = 2;
    else if (known || rotating) {
        role = 3;
        B.state_bytes.store(lim);
        B.input.store(to);
        B.state.store(from, std::memory_order_release);
        if (rotating) ++B.switched;
    }
    if (role == 3)  // Restore any previous turns even when the option has just been disabled.
        hl_legs_back(B, to, from, map, lim);
    if (role == 3 && mode < 3) {  // the input never carries a lift: when the stored state still holds ours, it comes out
        float had = 0;
        if (memcmp(&vt, &vf, 4) == 0) {
            HlLock lk;
            had = hl_fr_get(B, from, vf);
        }
        if (had > 0) {
            *zt = vt - had;
            g_hl_cp_leak.fetch_add(1, std::memory_order_relaxed);
        }
        {
            HlLock lk;
            hl_fr_set(B, to, vt - had, 0.f);
        }
        hl_ev(2, static_cast<uint8_t>(had > 0 ? 8 : 7), fl, static_cast<uint32_t>(lim), to, from, vt, vf);
        return;
    }
    if (role > mode || (!hl_is_work(B, from) && !(full && from == B.input.load()) && role != 3)) {
        hl_ev(2, static_cast<uint8_t>(4 + role), fl, static_cast<uint32_t>(lim), to, from, vt, vf);
        return;
    }
    if (role != 3 && g_knee_fix.load()) {
        HlBody::Rig rig;
        float had = 0;
        {
            HlLock lk;
            rig = B.rig;
            if (B.rig_owner != owner || rig.skel != B.skel.load() || rig.map != map || !rig.gen) {
                ++g_al_skip;
                return;
            }
            if (!memcmp(&vt, &vf, 4))
                had = hl_fr_get(B, from, vf);
        }
        lift = rig.lift;
        al_put(B, to, from, lim, role, rig, had > 0 ? had : std::isfinite(vt) ? lift : 0.f);
    }
    HlLock lk;
    const float had = memcmp(&vt, &vf, 4) == 0 ? hl_fr_get(B, from, vf) : 0.f;
    if (had > 0) {  // a copy of a frame that is raised already
        hl_fr_set(B, to, vt, had);
        g_hl_cp_inh.fetch_add(1, std::memory_order_relaxed);
        hl_ev(2, 2, fl, static_cast<uint32_t>(lim), to, from, vt, vf);
    } else if (lift >= 0.002f && lift <= 0.5f && std::isfinite(vt)) {
        *zt = vt + lift;
        ++B.raised;
        hl_fr_set(B, to, vt + lift, lift);
        g_hl_cp_put.fetch_add(1, std::memory_order_relaxed);
        hl_ev(2, 1, fl, static_cast<uint32_t>(lim), to, from, vt, vf);
    } else {
        hl_fr_set(B, to, vt, 0);
        hl_ev(2, 0, fl, static_cast<uint32_t>(lim), to, from, vt, vf);
    }
}
float hl_filtered_lift(float target, float prev, float up, bool smooth, double dt, bool first)
{
    if (!std::isfinite(target) || target > 0.5f) return prev;
    target = std::max(0.f, target);
    // Only a newly bound standing skeleton starts at its target. A stride
    // crossing zero and a missed pose pass both retain the same filter.
    if (!smooth || (first && up >= 0.999f)) return target;
    return prev + (target - prev) * static_cast<float>(1.0 - std::exp(-dt / 0.1));
}
void hl_pose(uintptr_t skel)
{
    auto* b = hl_by_skel(skel);
    if (!b) return;
    uintptr_t f = 0, map = 0;
    const bool ok = g_hl_frame.load(std::memory_order_relaxed) && hl_job_frame(skel, f, map);
    b->deferred.store(!ok && g_hl_frame.load());
    hl_pose_frame(skel, ok ? f : 0, ok ? map : 0, 0);
}
void hl_pose_frame(uintptr_t skel, uintptr_t frame, uintptr_t fmap, size_t limit)
{
    HlBody* pb = hl_by_skel(skel);
    if (!pb)
        return;
    HlBody& B = *pb;
    const float off = g_hl_off.load(std::memory_order_relaxed);
    const int slot = g_hl_slot.load(std::memory_order_relaxed);
    if (off == 0 || slot < 0)
        return;
    struct Clock {
        bool on;
        LARGE_INTEGER t0;
        explicit Clock(bool o) : on(o)
        {
            if (on)
                QueryPerformanceCounter(&t0);
        }
        ~Clock()
        {
            if (!on)
                return;
            LARGE_INTEGER t1;
            QueryPerformanceCounter(&t1);
            g_hl_qpc.fetch_add(t1.QuadPart - t0.QuadPart, std::memory_order_relaxed);
            g_hl_qn.fetch_add(1, std::memory_order_relaxed);
        }
    } clock(pb != &g_hlb[0]);
    struct Now {  // whatever way this pass ends, the copies of the next one get the lift it really gave
        std::atomic<float>* to;
        float v = 0;
        ~Now() { to->store(v, std::memory_order_relaxed); }
    } now_lift{&B.now};
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || slot >= n)
        return;
    for (auto& lg : g_hl_leg)
        for (int sl : lg)
            if (sl < 0 || sl >= n)
                return;
    const auto L = [&](int sl) { return reinterpret_cast<float*>(buf + static_cast<size_t>(sl) * 48); };
    const auto G = [&](int sl) { return reinterpret_cast<float*>(buf + static_cast<size_t>(n + 1 + sl) * 48); };
    const auto upd = reinterpret_cast<void (*)(uintptr_t)>(g_base + S_SKEL_UPDATE.rva);
    float* d = L(slot);
    // The frame this pose came from, and whether it was raised already (it is a copy we raised, or the frame of the last
    // pass posed again): then the skeleton holds that lift too, and it comes out first.
    float* fz = frame ? hl_frame_z(frame, fmap, limit) : nullptr;
    float pre = 0;
    // Raising the skeleton alone leaves lashes, brows and hair at the old
    // height. A missing or different animation frame cannot follow this pose.
    if (!fz || !std::isfinite(*fz) || !std::isfinite(d[6]) || std::fabs(*fz - d[6]) >= 1e-4f) {
        if (g_hl_seen && d[4] == g_hl_last[0] && d[5] == g_hl_last[1] && d[6] == g_hl_last[2]) {
            B.deferred.store(false);
            now_lift.v = g_hl_now.load(std::memory_order_relaxed);
            return;
        }
        if (fz) ++B.mismatch;
        else { ++B.lost; ++g_hl_fr_miss; }
        g_hl_seen = false;
        HlLock lk;
        B.staged = {};
        B.rig_owner = 0;
        return;
    }
    if (limit) ++B.recovered;
    hl_note_work(B, frame);
    if (fz) {
        const float v = *fz;
        {
            HlLock lk;
            pre = hl_fr_get(B, frame, v);
        }
        if (!(pre > 0 && std::fabs(d[6] - v) < 1e-4f))
            pre = 0;
    }
    hl_ev(0, pre > 0, fz != nullptr, 0, frame, skel, fz ? *fz : 0.f, d[6]);
    if (pre > 0) {
        d[6] -= pre;
        upd(skel);
        g_hl_pre.fetch_add(1, std::memory_order_relaxed);
    }
    if (fz && hl_legs_unwork(B, frame, buf))  // legs posed from our own turns get the game's back first
        upd(skel);
    g_hl_base[0] = d[4], g_hl_base[1] = d[5], g_hl_base[2] = d[6];
    // before: where the feet are (they stay there) and how high the hips stand over the lower foot
    float F[2][3], Qf[2][4], T0[2][3];
    for (int k = 0; k < 2; ++k) {
        memcpy(F[k], G(g_hl_leg[k][2]) + 4, 12);
        memcpy(Qf[k], G(g_hl_leg[k][2]), 16);
        memcpy(T0[k], G(g_hl_leg[k][0]) + 4, 12);
    }
    const float hip = std::min(T0[0][2], T0[1][2]) - std::min(F[0][2], F[1][2]);
    // only a body that stands on its legs is raised: seated, in a car, lying or swimming the hips are where they belong.
    // And never further than both legs reach, so no foot leaves the ground.
    float cap = 1e9f, legs = 0;
    for (int k = 0; k < 2; ++k) {
        const float* K = G(g_hl_leg[k][1]) + 4;
        const float a[3] = {K[0] - T0[k][0], K[1] - T0[k][1], K[2] - T0[k][2]}, b[3] = {F[k][0] - K[0], F[k][1] - K[1], F[k][2] - K[2]};
        const float reach = (hl_len(a) + hl_len(b)) * 0.995f;
        const float dx = F[k][0] - T0[k][0], dy = F[k][1] - T0[k][1], dz = T0[k][2] - F[k][2];
        const float room = reach * reach - dx * dx - dy * dy;
        cap = std::min(cap, room > 0 ? std::sqrt(room) - dz : 0.f);
        legs = std::max(legs, reach);
    }
    if (!(legs > 0.05f))
        return;
    // 0 seated ... 1 standing. Judged on the hips where the lift would put them: the game holds the hips at the rig's own
    // height, so a larger body squats by exactly its size share and the plain ratio would call every tall body "seated".
    float up = std::clamp((hip * (1.f + off) / legs - 0.62f) / 0.14f, 0.f, 1.f);
    // In or on a vehicle the seat carries the body, also with a foot on the ground at a stop: there the hips looked
    // "standing" and were raised off the seat, the hands off the bars with them (12-10, a body of 1.25 on a small bike).
    // Not raised; a lift that is on goes down at the usual few millimetres a pass.
    if (B.seat.load(std::memory_order_relaxed))
        up = 0;
    // The reach of the stretched leg changes abruptly within a stride (tens of millimetres from one pass to the next), and
    // a lift that followed it made the whole body judder. The lift moves towards its target by a few millimetres per pass;
    // for the passes in between the stretched leg simply ends a little short of its foot's place.
    // The hips are measured from the ankle, and a larger body also stands higher on its feet: its ankle is over the
    // ground by its size share more as well. Without that the lift came out short by the ankle's share - about 40 mm at
    // 1.25 (12-10: "tall people are still bending their knees a bit"), 6 mm at 1.0 on Lucia. Never past the legs' reach.
    if (!std::isfinite(up) || !std::isfinite(hip) || !std::isfinite(cap)) return;
    constexpr float HL_ANKLE = 0.09f;  // the rig's ankle over the ground, sole and all
    float lift = std::min(off * (hip + HL_ANKLE * (1.f + off)) * up * up * (3 - 2 * up), cap);
    {
        const auto mm = [](float v) { return std::isfinite(v) ? static_cast<int>(std::clamp(v, -1e5f, 1e5f) * 1000) : -1; };
        B.geo[0].store(mm(hip), std::memory_order_relaxed), B.geo[1].store(mm(cap), std::memory_order_relaxed);
        B.geo[2].store(mm(legs), std::memory_order_relaxed);
        B.geo[3].store(mm(off * (hip + HL_ANKLE * (1.f + off))), std::memory_order_relaxed);
        B.geo[4].store(mm(G(slot)[6]), std::memory_order_relaxed);
        B.geo[5].store(mm(std::min(F[0][2], F[1][2])), std::memory_order_relaxed);
        B.geo[6].store(mm(std::min(T0[0][2], T0[1][2])), std::memory_order_relaxed);
        B.geo[8].store(static_cast<int>(up * 1000), std::memory_order_relaxed);
        B.passes.fetch_add(1, std::memory_order_relaxed);
    }
    {
        // The step is the rate's share of the time since this body's last pass (the rate is per pass at 60 passes a
        // second). A step per pass left a body that is posed seldom low for a long time: the editor's stand-in is posed
        // about 3 times a second and stood with bent knees for 15 s and more, people of the world about 10 times.
        static const double qf = [] {
            LARGE_INTEGER f;
            QueryPerformanceFrequency(&f);
            return double(f.QuadPart);
        }();
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        const long long was = B.last_qpc.exchange(t.QuadPart, std::memory_order_relaxed);
        const double dt = was ? std::clamp(double(t.QuadPart - was) / qf, 1.0 / 240.0, 0.5) : 0.5;
        const float prev = B.filtered.load(std::memory_order_relaxed);
        lift = hl_filtered_lift(lift, prev, up, g_hl_rate.load(std::memory_order_relaxed) > 0, dt, was == 0);
        B.filtered.store(lift, std::memory_order_relaxed);
    }
    g_hl_up.store(static_cast<int>(up * 1000), std::memory_order_relaxed);
    g_hl_dbg[0].store(static_cast<int>(lift * 1000), std::memory_order_relaxed);
    B.geo[9].store(static_cast<int>(lift * 1000), std::memory_order_relaxed);
    if (!std::isfinite(lift) || lift < 0.002f || lift > 0.5f) {
        if (fz && g_knee_fix.load()) {
            HlLock lk;
            B.staged = {};
            B.staged.skel = skel, B.staged.map = fmap, B.staged.frame = frame;
            B.staged.gen = ++B.generation;
        }
        g_hl_seen = false;
        return;
    }
    d[6] = g_hl_base[2] + lift;
    if (fz) {
        if (std::fabs(*fz - (g_hl_base[2] + pre)) < 1e-4f) {
            *fz = d[6];
            HlLock lk;
            hl_fr_set(B, frame, d[6], lift);
            g_hl_fr_put.fetch_add(1, std::memory_order_relaxed);
        } else
            g_hl_fr_diff.fetch_add(1, std::memory_order_relaxed);
    }
    {
        const int ch = static_cast<int>(std::fabs(lift - g_hl_now.load(std::memory_order_relaxed)) * 100000);
        if (ch > g_hl_step.load(std::memory_order_relaxed))
            g_hl_step.store(ch, std::memory_order_relaxed);
    }
    now_lift.v = lift;
    g_hl_last[0] = d[4], g_hl_last[1] = d[5], g_hl_last[2] = d[6];
    g_hl_seen = true;
    upd(skel);
    int err[2] = {};
    const bool al = fz && g_knee_fix.load();
    HlBody::Rig rig;
    if (al) {
        rig.skel = skel, rig.map = fmap, rig.frame = frame, rig.lift = lift, rig.pelvis = B.pelvis;
        memcpy(rig.bone, B.legb, sizeof rig.bone);
    }
    for (int k = 0; k < 2; ++k) {
        const int st = g_hl_leg[k][0], sc = g_hl_leg[k][1], sf = g_hl_leg[k][2];
        float T[3], K[3], E[3], Qt[4], Qc[4];
        memcpy(T, G(st) + 4, 12), memcpy(K, G(sc) + 4, 12), memcpy(E, G(sf) + 4, 12);
        memcpy(Qt, G(st), 16), memcpy(Qc, G(sc), 16);
        const float a[3] = {K[0] - T[0], K[1] - T[1], K[2] - T[2]}, b[3] = {E[0] - K[0], E[1] - K[1], E[2] - K[2]};
        float tf[3] = {F[k][0] - T[0], F[k][1] - T[1], F[k][2] - T[2]};
        const float l1 = hl_len(a), l2 = hl_len(b);
        float dist = hl_len(tf);
        if (l1 < 1e-3f || l2 < 1e-3f || dist < 1e-3f)
            continue;
        const float reach = (l1 + l2) * 0.998f;
        const float dir[3] = {tf[0] / dist, tf[1] / dist, tf[2] / dist};
        if (dist > reach)
            dist = reach;
        // the knee stays on the side it is on now
        const float ad = a[0] * dir[0] + a[1] * dir[1] + a[2] * dir[2];
        float pole[3] = {a[0] - dir[0] * ad, a[1] - dir[1] * ad, a[2] - dir[2] * ad};
        float pl = hl_len(pole);
        if (pl < 1e-4f) {  // leg dead straight: bend forwards (the thigh bone's own forward is not known; use the foot's old offset)
            pole[0] = b[0] - dir[0] * (b[0] * dir[0] + b[1] * dir[1] + b[2] * dir[2]);
            pole[1] = b[1] - dir[1] * (b[0] * dir[0] + b[1] * dir[1] + b[2] * dir[2]);
            pole[2] = b[2] - dir[2] * (b[0] * dir[0] + b[1] * dir[1] + b[2] * dir[2]);
            pl = hl_len(pole);
            if (pl < 1e-5f)
                continue;
            pole[0] = -pole[0], pole[1] = -pole[1], pole[2] = -pole[2];
        }
        const float x = (l1 * l1 - l2 * l2 + dist * dist) / (2 * dist);
        const float y = std::sqrt(std::max(0.f, l1 * l1 - x * x));
        const float nk[3] = {dir[0] * x + pole[0] / pl * y, dir[1] * x + pole[1] / pl * y, dir[2] * x + pole[2] / pl * y};  // new knee, from the hip
        const float nf[3] = {dir[0] * dist - nk[0], dir[1] * dist - nk[1], dir[2] * dist - nk[2]};                          // new shin
        float r1[4], r2[4], b1[3], nQt[4], nQc[4], t[4];
        hl_arc(a, nk, r1);
        st_qrot(r1, b, b1);
        hl_arc(b1, nf, r2);
        hl_qmul(r1, Qt, nQt);
        hl_qmul(r1, Qc, t);
        hl_qmul(r2, t, nQc);
        // locals: local = inverse(parent's global) * global
        float* lt = L(st);
        float* lc = L(sc);
        float* lf = L(sf);
        float qp[4], inv[4], o[4];
        const float ltc[4] = {-lt[0], -lt[1], -lt[2], lt[3]};
        hl_qmul(Qt, ltc, qp);  // the thigh's parent, global
        inv[0] = -qp[0], inv[1] = -qp[1], inv[2] = -qp[2], inv[3] = qp[3];
        hl_qmul(inv, nQt, o);
        if (!std::isfinite(o[0] + o[1] + o[2] + o[3]))
            continue;
        float oc[4], of[4];
        inv[0] = -nQt[0], inv[1] = -nQt[1], inv[2] = -nQt[2], inv[3] = nQt[3];
        hl_qmul(inv, nQc, oc);
        inv[0] = -nQc[0], inv[1] = -nQc[1], inv[2] = -nQc[2], inv[3] = nQc[3];
        hl_qmul(inv, Qf[k], of);
        if (!std::isfinite(oc[0] + oc[1] + oc[2] + oc[3] + of[0] + of[1] + of[2] + of[3]))
            continue;
        {  // knee fix: the turn each bone gets (the game's local is still in the skeleton here)
            const float* was[3] = {lt, lc, lf};
            const float* fresh[3] = {o, oc, of};
            float t3[3][4];
            bool fine = true;
            for (int j = 0; j < 3; ++j) {
                const float inv_was[4] = {-was[j][0], -was[j][1], -was[j][2], was[j][3]};
                hl_qmul(fresh[j], inv_was, t3[j]);
                const float nn = std::sqrt(t3[j][0] * t3[j][0] + t3[j][1] * t3[j][1] + t3[j][2] * t3[j][2] + t3[j][3] * t3[j][3]);
                if (!std::isfinite(nn) || nn < 0.5f) {
                    fine = false;
                    break;
                }
                for (float& c : t3[j])
                    c /= nn;
                if (t3[j][3] < 0)  // the short way round: an identity turn reads w = 1
                    for (float& c : t3[j])
                        c = -c;
            }
            if (fine) {
                if (al && hl_q_unit(Qt) && hl_q_unit(Qc)) {
                    float it[4], ic[4];
                    al_inverse(Qt, it);
                    al_inverse(Qc, ic);
                    st_qrot(it, a, rig.segment[k][0]);
                    st_qrot(ic, b, rig.segment[k][1]);
                    memcpy(rig.parent[k], qp, 16);
                    if (al_unit(rig.parent[k]))
                        rig.mask |= 1u << k;
                }
            }
        }
        memcpy(lt, o, 16), memcpy(lc, oc, 16), memcpy(lf, of, 16);
        err[k] = 1;
    }
    if (al) {
        HlLock lk;
        if (B.skel.load() == skel && B.off.load() > 0) {
            rig.gen = ++B.generation;
            B.staged = rig;  // published with the owner by the matching pose job
        }
    }
    upd(skel);
    for (int k = 0; k < 2; ++k) {
        const float* e = G(g_hl_leg[k][2]) + 4;
        const float dv[3] = {e[0] - F[k][0], e[1] - F[k][1], e[2] - F[k][2]};
        g_hl_dbg[2 + k].store(err[k] ? static_cast<int>(hl_len(dv) * 1000) : -1, std::memory_order_relaxed);
    }
    g_hl_dbg[1].store(static_cast<int>((G(g_hl_leg[0][0])[6] - T0[0][2]) * 1000), std::memory_order_relaxed);
    {
        float best = 0;
        for (int k = 0; k < 2; ++k) {
            const float *t = G(g_hl_leg[k][0]) + 4, *c = G(g_hl_leg[k][1]) + 4, *e = G(g_hl_leg[k][2]) + 4;
            const float a[3] = {c[0] - t[0], c[1] - t[1], c[2] - t[2]}, b[3] = {e[0] - c[0], e[1] - c[1], e[2] - c[2]}, te[3] = {e[0] - t[0], e[1] - t[1], e[2] - t[2]};
            const float full = hl_len(a) + hl_len(b);
            if (full > 0.05f)
                best = std::max(best, hl_len(te) / full);
        }
        B.geo[7].store(static_cast<int>(best * 1000), std::memory_order_relaxed);
        B.lifted.fetch_add(1, std::memory_order_relaxed);
    }
    g_hl_hits.fetch_add(1, std::memory_order_relaxed);
}
void hl_fault();
#ifndef MODMEE_CHARACTER
namespace model_pose {
void clothCopy(uintptr_t job);
void clothPose(uintptr_t job);
}
#endif
// The two job hooks the copies need (same kind of permanent stub as the pose hook; found again after this DLL is replaced).
void hl_copyjob_cb(uintptr_t job)
{
    if (g_pose_apart.load(std::memory_order_relaxed)) {  // posehook.inc: one stop per part
        pose_one(PP_COPY, &hl_copyjob, job);
#ifndef MODMEE_CHARACTER
        pose_one(PP_COPY_CLOTH, &model_pose::clothCopy, job);
#endif
        return;
    }
    __try {
        hl_copyjob(job);
#ifndef MODMEE_CHARACTER
        model_pose::clothCopy(job);
#endif
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        hl_fault();
    }
}
void hl_posejob_cb(uintptr_t job)
{
    if (g_pose_apart.load(std::memory_order_relaxed)) {
        pose_one(PP_JOB, &hl_posejob, job);
#ifndef MODMEE_CHARACTER
        pose_one(PP_JOB_CLOTH, &model_pose::clothPose, job);
#endif
        return;
    }
    __try {
        hl_posejob(job);
#ifndef MODMEE_CHARACTER
        model_pose::clothPose(job);
#endif
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        hl_fault();
    }
}
struct HlJobHook {
    const char* what;
    const char* env;
    uint64_t magic;
    Site site;
    void (*cb)(uintptr_t);
    StHook* h;
};
HlJobHook g_hl_jh[2] = {
    {"copy job", "MODMEE_COPY_HOOK", 0x324845454D444F4DULL,
     {0x048ADB00, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x38}}, &hl_copyjob_cb, nullptr},
    {"pose job", "MODMEE_POSEJOB_HOOK", 0x334845454D444F4DULL,
     {0x048AB3F0, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x30, 0x48, 0x8b, 0x41, 0x40}}, &hl_posejob_cb, nullptr},
};
// Older combined editors left these same two job registrations available
// after unloading. Only reuse an idle, detached instance with its original
// interface and saved bytes intact. Never claim an active plugin's callback.
StHook* hl_job_registered(const HlJobHook& J,const char* key,uint64_t magic)
{
    char v[40]={};
    const auto n=GetEnvironmentVariableA(key,v,sizeof v);
    if (!n || n>=sizeof v) return nullptr;
    char* end=nullptr;
    const auto a=static_cast<uintptr_t>(_strtoui64(v,&end,16));
    StHook probe{};
    const size_t len=J.site.bytes.size();
    if (end!=v+n || a<0x10000 || a%alignof(StHook) || len<14 || len>sizeof probe.saved ||
        !readable(a,sizeof probe) || !safe_read(a,&probe,sizeof probe) || probe.magic!=magic ||
        probe.target!=g_base+J.site.rva || probe.installed!=1 || probe.cb || probe.busy)
        return nullptr;
    if (g_cfg.hook_chain ? !entry_sound(probe,a,J.site) : probe.tramp!=a+offsetof(StHook,tramp_code) ||
        memcmp(probe.saved,J.site.bytes.data(),len) || memcmp(probe.tramp_code,probe.saved,len))
        return nullptr;
    return reinterpret_cast<StHook*>(a);
}
StHook* hl_jh_find(const HlJobHook& J)
{
    if (auto* current=hl_job_registered(J,J.env,J.magic)) return current;
    const bool copy=&J==&g_hl_jh[0];
    return hl_job_registered(J,copy?"MOTES_STUDIO_HOOK2":"MOTES_STUDIO_HOOK3",
                              copy?0x324B485345544F4DULL:0x334B485345544F4DULL);
}
// Plan and done as in dressgate.inc: several places can go in with one hold of the game's threads.
std::string hl_jh_plan(StWrite (&w)[2])
{
    for (size_t k = 0; k < std::size(g_hl_jh); ++k) {  // both can be had, or neither is written
        HlJobHook& J = g_hl_jh[k];
        if (!J.h)
            J.h = hl_jh_find(J);
        if (J.h && J.h->installed && !g_cfg.hook_chain)
            continue;
        EntryWrite e;
        if (std::string why = entry_plan(e, J.h, J.site, J.env, J.what, g_cfg.hook_chain ? ENTRY_ANY : 0,
                                         [&](StHook* h) { st_hook_build(h, g_base + J.site.rva, J.site.bytes.size(), J.magic); });
            !why.empty()) {
            w[0].n = w[1].n = 0;
            return why;
        }
        st_write_entry(w[k], e);
    }
    return "";
}
std::string hl_jh_done(const StWrite (&w)[2])
{
    std::string why;
    for (size_t k = 0; k < std::size(g_hl_jh); ++k) {
        HlJobHook& J = g_hl_jh[k];
        if (!w[k].n)
            continue;
        if (const std::string no = st_write_booked(w[k], J.h); !no.empty()) {
            if (why.empty())
                why = std::string(J.what) + ": " + no;
            continue;
        }
        logf("standing height: %s hook in place at %p (stub %p, %d threads held for the write)%s", J.what, reinterpret_cast<void*>(w[k].target), static_cast<void*>(J.h->stub), w[k].result,
             w[k].beside);
    }
    return why;
}
std::string hl_jh_install()
{
    StWrite w[2];
    if (const std::string why = hl_jh_plan(w); !why.empty())
        return why;
    if (w[0].n || w[1].n)
        st_patch_all(w, 2);
    return hl_jh_done(w);
}
// The first lift needs the pose routine and both jobs. With one hold for the three (the three holds one after the other
// were the pictures of 102 and 161 ms under "hairstyle keep", run 1223-025601). What does not go in here is asked for again, and answered for,
// by st_hook_install and hl_jh_ready as before.
void hl_hooks_together()
{
    static bool done = false;
    if (done || !g_cfg.hooks_together)
        return;
    done = true;
    StWrite w[3], job[2];
    if (!st_hook_plan(w[0]).empty())
        w[0].n = 0;
    if (!hl_jh_plan(job).empty())
        job[0].n = job[1].n = 0;
    w[1] = job[0], w[2] = job[1];
    if (int(w[0].n != 0) + int(w[1].n != 0) + int(w[2].n != 0) < 2)
        return;  // nothing to be saved: the usual way
    st_patch_all(w, 3, 3);
    if (w[0].n && w[0].result > 0)
        st_hook_done(w[0]);
    for (int k = 0; k < 2; ++k) {
        job[k] = w[k + 1];
        if (job[k].result <= 0)
            job[k].n = 0;
    }
    hl_jh_done(job);
}
bool hl_jh_ready()
{
    static bool said = false;
    const std::string why = hl_jh_install();
    if (!why.empty()) {
        if (!said)
            logf("standing height: hair and lashes may not follow a taller body: %s", why.c_str());
        said = true;
        return false;
    }
    for (auto& J:g_hl_jh) {
        void* const mine=reinterpret_cast<void*>(J.cb);
        void* prior=InterlockedCompareExchangePointer(&J.h->cb,mine,nullptr);
        if (prior && prior!=mine) {
            for (auto& installed:g_hl_jh)
                InterlockedCompareExchangePointer(&installed.h->cb,nullptr,reinterpret_cast<void*>(installed.cb));
            if (!said) logf("standing height: another plugin owns the %s",J.what);
            said=true;
            return false;
        }
    }
    static bool ready=false;
    if (!ready) logf("standing height: copy and pose callbacks active (copy=%s, pose=%s)",
        g_hl_jh[0].h->magic==g_hl_jh[0].magic?"current":"inherited",
        g_hl_jh[1].h->magic==g_hl_jh[1].magic?"current":"inherited");
    ready=true;
    return true;
}
void hl_jh_detach()
{
    for (auto& J:g_hl_jh)
        if (J.h) InterlockedCompareExchangePointer(&J.h->cb,nullptr,reinterpret_cast<void*>(J.cb));
    for (HlJobHook& J : g_hl_jh)
        if (J.h)
            for (int i = 0; i < 2000 && J.h->busy > 0; ++i)
                Sleep(1);
}
void hl_fault()
{
    for (HlBody& B : g_hlb) {
        g_hl_off.store(0);
        g_hl_skel.store(0);
        g_hl_owner.store(0);
    }
}
// off: share of the hip height (0.15 = hips 15 % higher, legs straightened to keep the feet where they are); 0 = off
constexpr float HL_MAX = 0.45f;  // above the largest size the sliders give over the smallest own size (1.25 / 0.942)
std::string g_hl_bone = "skel_root";
// Game thread only. Keep an existing valid lift through the outgoing shot.
// No new bindings while the switch camera is replacing the two rigs.
bool g_hl_transition = false;
std::string hl_set(float off, int body = 0, uintptr_t of = 0)
{
    HlBody& B = g_hlb[std::clamp(body, 0, HL_N - 1)];
    if (off == 0) {
        g_hl_off.store(0);
        HlLock lk;
        B.rig_owner = 0;
        B.rig = {};
        B.staged = {};
        return "hip lift off";
    }
    if (g_hl_transition && !g_hl_off.load())
        return {};
    StSkel s;
    const uintptr_t pp = body ? of : player_ptr();
    // A new detail level can reuse both the entity and the skeleton object.
    // Stop using a previous mapping while the replacement is incomplete.
    const auto unavailable = [&](std::string why) {
        g_hl_off.store(0);
        g_hl_skel.store(0);
        g_hl_owner.store(0);
        return why;
    };
    if (!pp || !site_ok(S_BONE_ID_TO_IDX) || !st_open(pp, s))
        return unavailable("no player skeleton");
    const auto slot_of = [&](const char* nm, int* number = nullptr) -> int {
        const int b = un_bone_idx(s.obj, st_bone_id(nm));
        int16_t sl = -1;
        if (b < 0 || b >= static_cast<int>(s.count) || !rd(s.slot_tab() + size_t(b) * 2, sl) || sl < 0 || sl >= s.n)
            return -1;
        if (number) *number = b;
        return sl;
    };
    const int slot = slot_of(g_hl_bone.c_str());
    const char* names[2][3] = {{"skel_l_thigh", "skel_l_calf", "skel_l_foot"}, {"skel_r_thigh", "skel_r_calf", "skel_r_foot"}};
    int leg[2][3], legb[2][3];
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 3; ++j)
            if ((leg[k][j] = slot_of(names[k][j], &legb[k][j])) < 0)
                return unavailable(std::string("no bone ") + names[k][j]);
    if (slot < 0)
        return unavailable("no root bone on this body");
    // Compare the actual bone-to-slot mapping at the normal game-thread poll.
    // A stable address and root slot do not imply that the leg slots are stable.
    const bool same = g_hl_skel.load() == s.obj && g_hl_slot.load() == slot &&
                      !memcmp(g_hl_leg, leg, sizeof leg) && !memcmp(B.legb, legb, sizeof legb);
    if (g_hl_transition && !same)
        return unavailable({});
    if (same && g_hl_off.load() > 0) {
        // A slider changes the target on an already bound skeleton. Keep
        // smoothing and the installed callbacks while that binding is live.
        if (!g_hl_transition && g_hl_off.load() != off)
            g_hl_off.store(std::clamp(off, 0.f, HL_MAX));
        return {};
    }
    if (!same) {
        g_hl_off.store(0);
        g_hl_skel.store(0);
        g_hl_owner.store(0);
        g_hl_state.store(0);
        B.input.store(0);
        B.state_bytes.store(0);
        g_hl_work_n.store(0);
        B.deferred.store(false);
        g_hl_seen = false;
        memcpy(g_hl_leg, leg, sizeof leg);
        memcpy(B.legb, legb, sizeof legb);
        const auto parent_of = [&](int b) { return b >= 0 && b < int(s.count) ? fs_parent(s, b) : -1; };
        const int pelvis = parent_of(legb[0][0]);
        B.pelvis = pelvis > 0 && parent_of(legb[1][0]) == pelvis && parent_of(pelvis) == 0 ? pelvis : -1;
        {
            HlLock lk;
            B.rig = {};
            B.staged = {};
            B.rig_owner = 0;
            B.copy_source = 0;
            if (g_knee_fix.load()) {  // no old body's smoothed lift or frame notes on a new skeleton
                for (auto& x : B.fr)
                    x = {};
            }
            for (auto& x : B.lf)
                x.f = 0;
        }
        g_hl_slot.store(slot);
        g_hl_skel.store(s.obj, std::memory_order_release);
    }
    // An inactive skeleton can survive a change of look. Its next pose
    // starts with the new height, never the previous person's filtered lift.
    B.now.store(0);
    B.filtered.store(0);
    B.last_qpc.store(0);
    // Lashes and hair use copied frames. Only publish a standing lift when
    // they can follow it. Leave the selected body size alone and retry on
    // the normal scan. A fresh bind also discards stale lift history.
    const auto pause_lift = [&] {
        g_hl_off.store(0);
        g_hl_skel.store(0);
        g_hl_owner.store(0);
    };
    hl_hooks_together();
    if (const std::string why = st_hook_install(); !why.empty()) {
        pause_lift();
        return "cannot be applied - " + why;
    }
    st_hook_attach();
    if (!hl_jh_ready()) {
        pause_lift();
        return "standing lift deferred until hair and lash frames are available";
    }
    g_hl_off.store(std::clamp(off, 0.f, HL_MAX));
    char t[200];
    snprintf(t, sizeof t, "hip lift %.3f, root slot %d, legs %d %d %d / %d %d %d; last pass: lift asked %d mm, got %d mm, feet off by %d / %d mm", off, slot,
             leg[0][0], leg[0][1], leg[0][2], leg[1][0], leg[1][1], leg[1][2], g_hl_dbg[0].load(), g_hl_dbg[1].load(), g_hl_dbg[2].load(), g_hl_dbg[3].load());
    return t;
}
// Automatic: a body larger than the one the animations were made for (Lucia's own, or the played man's own) gets the
// share its legs are longer by. Game thread, about once a second.
bool cc_other();
extern float g_other_size;
float g_hl_manual = -1;  // test command: a fixed share; -1 = automatic
bool g_hl_said = false;
// Other people standing taller than their own size (the main character you are not playing, edited people of the
// world): the same lift, on their bodies. hl_want is called for each of them on every scan; one that is no longer
// asked for is let go. Game thread.
double g_hl_next_other = 0;
void hl_switch_tick(bool playing, bool signal)
{
    static bool last_signal = false;
    // Require two consecutive clear samples after a handoff. A preview or
    // body swap has its own lifetime and never waits on the story camera.
    const bool hold = playing && (signal || last_signal);
    last_signal = playing && signal;
    if (hold != g_hl_transition) {
        g_hl_transition = hold;
        g_hl_next_other = 0;
    }
}
void hl_drop(uintptr_t ped);
void hl_want(uintptr_t ped, float own, vise::NativeHandle h = {})
{
    if (!ped || own < 0.5f)
        return;
    HlBody* free_b = nullptr;
    for (int i = 1; i < HL_N; ++i) {
        HlBody& b = g_hlb[i];
        if (b.ped == ped) {
            b.own = own, b.want_at = g_now;
            if (h.valid())
                b.h = h;
            return;
        }
        if (!b.ped && !free_b)
            free_b = &b;
    }
    if (free_b) {
        g_hl_next_other = 0;  // bind a newly visible actor in the same scan
        free_b->ped = ped, free_b->own = own, free_b->want_at = g_now, free_b->h = h;
        free_b->seat.store(0, std::memory_order_relaxed);
    }
}
// In or on a vehicle? (game thread; -1: not known)
int hl_in_vehicle(vise::NativeHandle h)
{
    if (!h.valid() || !exists(h))
        return -1;
    vise::NativeCall nc{};
    nc.push_handle(h);
    return call(0xE2DA35F466854298ULL, nc) && nc.return_bool() ? 1 : 0;  // IS_PED_IN_ANY_VEHICLE
}
// the body's "size - 1" for the lift: the size this mod holds on it (frame_set), else the live slot (a body we
// do not size). Never the live slot of a body we hold: the game's own size shows there for part of a tick.
bool hl_size_of(uintptr_t ped, float& w)
{
    if (held_size(ped, w, 1.5))
        return std::isfinite(w) && std::fabs(w) < 0.3f;
    float m[16];
    if (!ped || !safe_read(ped + 0x40, m, sizeof m) || !std::isfinite(m[7]) || std::fabs(m[7]) >= 0.3f)
        return false;
    w = m[7];
    return true;
}
void hl_others_tick()
{
    static double say_at = 0;
    if (g_now < g_hl_next_other)
        return;
    g_hl_next_other = g_now + 0.5;
    int live = 0;
    for (int i = 1; i < HL_N; ++i) {
        HlBody& B = g_hlb[i];
        if (!B.ped)
            continue;
        float want = 0, m[16];
        if (g_now - B.want_at < 1.5 && g_cfg.stand && hl_size_of(B.ped, m[7])) {
            want = (1.f + m[7]) / B.own - 1.f;
            if (want < 0.01f)
                want = 0;
        }
        want = std::clamp(want, 0.f, HL_MAX);
        if (want == 0) {
            g_hl_off.store(0);
            g_hl_skel.store(0);
            g_hl_owner.store(0);
            if (g_now - B.want_at >= 1.5)
                B.ped = 0, B.h = {};
            continue;
        }
        B.seat.store(hl_in_vehicle(B.h) == 1 ? 1 : 0, std::memory_order_relaxed);  // seated in a vehicle: not raised
        ++live;
        const std::string r = hl_set(want, i, B.ped);
        if (r.empty())
            continue;
        logf("standing height (person %p in the world, body %d): %s", reinterpret_cast<void*>(B.ped), i, r.c_str());
    }
    if (live && g_now >= say_at) {
        say_at = g_now + 20.0;
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        const long long t = g_hl_qpc.exchange(0);
        const uint32_t n = g_hl_qn.exchange(0);
        if (n)
            logf("standing height: %d other bodies raised; %u passes since the last line, %.1f microseconds each", live, n, t * 1e6 / double(f.QuadPart) / n);
    }
}
float cc_size_now();
bool height_override(float size, float own, bool requested)
{
    return requested && std::isfinite(size) && std::isfinite(own) &&
           size > 0.5f && size < 2.f && own > 0.5f && std::fabs(size - own) > 0.004f;
}
bool player_height_override()
{
    const bool other = cc_other();
    const float own = other ? (g_other_size > 0 ? g_other_size : 1.f) : CC_MIN_SIZE;
    const bool requested = g_cc_size > 0 || (!other && g_cfg.enabled && g_src_frame > 0);
    return g_cfg.frame && !(g_subj.on && g_subj.cross) && height_override(cc_size_now(), own, requested);
}
// A streamed pose table can change in place between normal polls. Check
// the six cached indices on the game thread and refresh on the first
// mismatch. No bone name lookups or callback changes on a stable pass.
bool hl_slots_current(const HlBody& B, uintptr_t ped)
{
    StSkel s;
    if (!ped || !st_open(ped, s) || B.skel.load() != s.obj)
        return false;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 3; ++j) {
            const int b = B.legb[k][j];
            int16_t sl = -1;
            if (b < 0 || b >= int(s.count) || !rd(s.slot_tab() + size_t(b) * 2, sl) ||
                sl < 0 || sl >= s.n || sl != B.leg[k][j])
                return false;
        }
    return true;
}
extern uint32_t g_cc_who;
// phone_cam.inc (#38) variant B: while the phone is out the lift is asked down to (almost) nothing. Not 0: that
// would take the lift off at once (hl_set(0)); a lift asked this small goes down at its usual few millimetres a pass.
std::atomic<bool> g_pc_lift_down{false};
constexpr float HL_PHONE_DOWN = 1e-4f;
void hl_tick()
{
    HlBody& B = g_hlb[0];
    static uintptr_t played = 0, subject = 0;
    static uint32_t file = 0;
    static double next = 0, seat_next = 0;
    static bool last_transition = false;
    if (g_hl_transition != last_transition) {
        next = seat_next = 0;
        last_transition = g_hl_transition;
    }
    const uintptr_t main_ped = real_player_ptr(), current = player_ptr();
    // The game changes bodies before the editor necessarily sees the new file.
    // Retire both old roles before the world scan can bind the outgoing player.
    if (played != main_ped || subject != current || file != g_cc_who) {
        hl_drop(main_ped);
        if (g_hl_off.load() > 0) hl_set(0);
        g_hl_skel.store(0);
        g_hl_owner.store(0);
        next = seat_next = g_hl_next_other = 0;
        played = main_ped;
        subject = current;
        file = g_cc_who;
    }
    if (g_now >= seat_next) {
        seat_next = g_now + 0.25;
        B.seat.store(current && hl_in_vehicle(player_ped()) == 1 ? 1 : 0, std::memory_order_relaxed);
    }
    // A look can lose its size while loading and regain it within a single
    // poll. React to the requested size immediately in both directions.
    static float requested = 0;
    float want = 0;
    if (g_hl_manual >= 0)
        want = g_hl_manual;
    else if (current && g_cfg.stand && player_height_override()) {
        const float own = cc_other() ? (g_other_size > 0 ? g_other_size : 1.f) : CC_MIN_SIZE;
        want = cc_size_now() / own - 1.f;
        if (want < 0.01f)
            want = 0;
    }
    // Experimental ADS v2: the live VISE probe saw fpAim=0 during ADS,
    // but IS_AIM_CAM_ACTIVE and _IS_IN_FULL_FIRST_PERSON_MODE were both true.
    // Retain the original player's eligibility checks and phone lift behavior.
    static bool ads_down_last = false;
    static int ads_last_gate = -1, ads_last_aim = -3, ads_last_fp = -3;
    static double ads_log_at = 0;
    bool ads_down = false;
    if (g_cfg.ads_lift_down) {
        int gate = 0;
        if (!g_cfg.stand || g_hl_manual >= 0 || want <= 0) gate |= 1;
        if (g_subj.on || g_bs_on || g_hl_transition || g_load_screen || g_load_now) gate |= 2;
        if (!current || current != main_ped || !g_cc_who || g_cc_who != g_who_played) gate |= 4;
        if (!gate && !who_fresh()) gate |= 8;
        int aim = -2, full_fp = -2; // skipped; -1 means invoke failed
        if (!gate) {
            vise::NativeCall a{}, f{};
            aim = call(0x46F61F889670BA90ULL, a) ? int(a.return_bool()) : -1;
            full_fp = call(0x6BA55EF6A2A154F5ULL, f) ? int(f.return_bool()) : -1;
            ads_down = aim == 1 && full_fp == 1;
        }
        if (gate != ads_last_gate || aim != ads_last_aim || full_fp != ads_last_fp || g_now >= ads_log_at) {
            logf("ADS v2: gate=%d aim=%d fullFP=%d down=%d want=%.5f actual=%.1f mm",
                 gate, aim, full_fp, int(ads_down), want, 1000.f * B.now.load());
            ads_last_gate = gate;
            ads_last_aim = aim;
            ads_last_fp = full_fp;
            ads_log_at = g_now + 2.0;
        }
    }
    if (ads_down != ads_down_last) {
        ads_down_last = ads_down;
        logf("ADS lift: %s", ads_down ? "lowering for first-person aim" : "restoring normal standing lift");
    }
    if (ads_down)
        want = HL_PHONE_DOWN;
    want = std::clamp(want, 0.f, HL_MAX);
    if (want > 0 && g_pc_lift_down.load(std::memory_order_relaxed))
        want = HL_PHONE_DOWN;
    if (want == requested && g_now < next && (!g_hl_off.load() || hl_slots_current(B, current)))
        return;
    if (!g_subj.on && (!current || !g_cc_who || g_cc_who != g_who_played || !who_fresh())) {
        if (g_hl_off.load() > 0) hl_set(0);
        next = 0;
        return;
    }
    requested = want;
    next = g_now + 1.0;
    if (!want && !g_hl_off.load())
        return;
    const std::string r = hl_set(want);
    if (r.empty())
        return;
    if (want > 0 || g_hl_said)
        logf("standing height: %s", r.c_str());
    g_hl_said = want > 0;
}
void hl_ev_tick()
{
    static double next_alignment = 0;
    if (g_now >= next_alignment) {
        next_alignment = g_now + 10;
        auto& b = g_hlb[0];
        const auto switched = b.switched.exchange(0), lost = b.lost.exchange(0);
        const auto mismatch = b.mismatch.exchange(0), raised = b.raised.exchange(0);
        const auto recovered = b.recovered.exchange(0);
        if (switched || lost || mismatch || raised || recovered)
            logf("height sync: %s %08x, raised copies %u, rotated %u, missing %u, recovered %u, Z mismatch %u, lift %.1f mm",
                 g_subj.on ? "preview" : "world", g_cc_who, raised, switched, lost, recovered, mismatch, 1000.f * b.now.load());
    }
    if (g_hl_ev_dump == 0 || g_now < g_hl_ev_dump)
        return;
    g_hl_ev_dump = 0;
    g_hl_ev_n.store(HL_EV_MAX + 1000);
    static const char* kn[4] = {"pose", "posejob", "copy", "tree"};
    for (int i = 0; i < HL_EV_MAX; ++i) {
        const HlEv& e = g_hl_ev[i];
        if (!e.a)
            break;
        logf("hl %2d t%05u %-7s act %d flag %d lim %5u a %p b %p za %.4f zb %.4f", i, e.tid, kn[e.kind & 3], e.act, e.flag, e.lim, reinterpret_cast<void*>(e.a),
             reinterpret_cast<void*>(e.b), e.za, e.zb);
    }
}
bool jg_active(int group) { return g_jg_v[group]>0 || (group==1 && g_jg_v[JG_HEIGHT]!=0); }
bool jg_any() { return jg_active(0) || jg_active(1); }
double g_jg_proof_at = 0;
uint32_t g_jg_proof_hits = 0;
// (Re)binds the springs to the played character's skeleton. Game thread.
void jg_bind(bool say)
{
    JgSet* live = g_jg_live.load();
    if (!jg_any()) {
        if (live) {
            g_jg_live.store(nullptr, std::memory_order_release);  // the game writes its own values again on the next pose
            if (say)
                logf("jiggle: off - the game's own motion");
        }
        return;
    }
    StSkel s;
    const uintptr_t pp = player_ptr();
    if (!pp || !site_ok(S_BONE_ID_TO_IDX) || !st_open(pp, s))
        return;
    JgSet* S = live == &g_jg_sets[0] ? &g_jg_sets[1] : &g_jg_sets[0];
    *S = {};
    S->skel = s.obj, S->slots = s.n;
    S->rear_m = std::clamp(g_jg_v[JG_HEIGHT],-25.f,25.f) * 0.001f;
    S->amt[0] = std::clamp(g_jg_v[0], 0.f, 2.f), S->amt[1] = std::clamp(g_jg_v[1], 0.f, 2.f);
    const float hz = 6.0f - 3.5f * std::clamp(g_jg_v[2], 0.f, 1.f);       // soft: slower swing
    const float zeta = 0.45f - 0.37f * std::clamp(g_jg_v[3], 0.f, 1.f);  // settling 0: stops at once, 1: swings on
    const float w = 6.2831853f * hz;
    S->k = w * w, S->c = 2.f * zeta * w;
    int missing = 0;
    auto slot_of = [&](int b) {
        int16_t slot = -1;
        if (b < 0 || b >= static_cast<int>(s.count) || !rd(s.slot_tab() + size_t(b) * 2, slot) || slot < 0 || slot >= s.n)
            return -1;
        return static_cast<int>(slot);
    };
    for (int g = 0; g < 2; ++g)
        for (int k = 0; k < 2; ++k) {
            if (!jg_active(g))
                continue;
            const int b = un_bone_idx(s.obj, st_bone_id(g_jg_bone[g][k].c_str()));
            const int sl = slot_of(b), ps = b >= 0 ? slot_of(fs_parent(s, b)) : -1;
            if (sl < 0 || ps < 0) {
                ++missing;
                continue;
            }
            JgEnt& e = S->e[S->n++];
            e.slot = sl, e.pslot = ps, e.grp = g, e.side = k;
            if (live && live->skel == S->skel)  // keep what is known about the game's own values, and the swing
                for (int i = 0; i < live->n; ++i)
                    if (live->e[i].slot == sl)
                        e = live->e[i], e.grp = g, e.side = k;
        }
    if (S->rear_m != 0) {
        int bound = 0;
        for (int i=0;i<S->n;++i) if (S->e[i].grp==1) ++bound;
        if (bound!=2) S->rear_m=0; // never change just one side
    }
    S->last = 0;
    g_jg_live.store(S, std::memory_order_release);
    if (const std::string why = st_hook_install(); !why.empty()) {
        if (say)
            logf("jiggle: cannot be applied - %s", why.c_str());
        return;
    }
    st_hook_attach();
    if (say) {
        logf("jiggle: bound to skeleton %p - %d bones on springs (%d not on this body), breast %.2f butt %.2f, %.1f swings a second, damping %.2f",
             reinterpret_cast<void*>(s.obj), S->n, missing, S->amt[0], S->amt[1], hz, zeta);
        g_jg_proof_at = g_now + 3.0;
        g_jg_proof_hits = g_jg_hits.load();
        g_jg_peak.store(0);
    }
}
void jg_tick()
{
    if (g_bs_on)
        return;  // bodyswap.inc: the played one is on another body
    hl_ev_tick();
    if (g_subj.on && g_subj.cross) {  // the editor's stand-in is the body of the look's own person: nothing of his swings on it
        if (g_jg_live.load()) {
            g_jg_live.store(nullptr, std::memory_order_release);  // the game writes its own values again on the next pose
            g_jg_dirty = true;                                    // bound again once his own body is the one worked on
        }
        return;
    }
    static uintptr_t last_skel = 0;
    static double next_look = 0;
    JgSet* live = g_jg_live.load();
    if (!jg_any() && !live && !g_jg_dirty)
        return;
    bool again = g_jg_dirty;
    if (g_now >= next_look) {  // Bones can finish loading without a change of skeleton or slot count.
        next_look = g_now + 1.0;
        StSkel s;
        if (jg_any() && st_open(player_ptr(), s) && (!live || !live->n || s.obj != last_skel || live->slots != s.n)) {
            last_skel = s.obj;
            again = true;
        }
    }
    if (again) {
        const bool say = g_jg_dirty;
        g_jg_dirty = false;
        jg_bind(say);
    }
    if (g_jg_proof_at > 0 && g_now >= g_jg_proof_at) {
        g_jg_proof_at = 0;
        logf("jiggle: %u pose passes in the last 3 seconds, largest swing written %.1f mm%s", g_jg_hits.load() - g_jg_proof_hits, g_jg_peak.load() / 100.f,
             g_jg_faults.load() ? " - a fault stopped it" : "");
    }
}
// Before this DLL is swapped: the springs stop; the game writes its own values on its next pose.
void jg_shutdown()
{
    for (HlBody& B : g_hlb) {
        g_hl_off.store(0);
        g_hl_skel.store(0);
    }
    if (g_jg_live.load()) {
        g_jg_live.store(nullptr, std::memory_order_release);
        Sleep(40);
    }
    hl_jh_detach();
    st_hook_detach();
}
int jg_find(const std::string& key)
{
    for (int c = 0; c < JG_N; ++c)
        if (key == JG_CTLS[c].key)
            return c;
    return -1;
}
