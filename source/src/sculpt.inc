// ------------------------------------------------------------------------------------------------
// Modmee face shape. The face skin is not on bones: the game shapes it on the graphics card from the head mesh's own
// positions. So the jaw, chin, cheek, nose and lip sliders reshape the head mesh itself in the game's memory
// (facemesh.inc finds it; Lucia's and Jason's heads), and the game's face animation keeps working on top. The head
// size, eye, ear, teeth and neck sliders move and scale the character's OWN head bones, written on top of the game's
// pose each time the game poses the skeleton (the pose hook). Nobody's look is copied.
//
// The teeth (head_bones, 12-15): under another person's head they go to that head's mouth (teeth_fit.inc, Auto), and the
// Teeth group's sliders move them on top of that.
//
// ADULTS ONLY, fixed in code: the ranges are small and the head and the eyes can only grow a little
// (FS_HEAD_MAX, FS_EYE_MAX); the mesh sliders move the skin a few millimetres at most; with the size floor of the
// creator (CC_MIN_SIZE) no child-like proportions can be made. Do not widen these or add a switch.
// ------------------------------------------------------------------------------------------------
#include "teeth_fit.inc"
enum { FS_SW, FS_SU, FS_SF, FS_SA, FS_MS, FS_MU, FS_MF, FS_MB };  // scale side/up/forward/all, move side (mirrored)/up/forward/back
constexpr float FS_HEAD_MAX = 0.10f, FS_EYE_MAX = 0.12f;
// the face skin's shapes (the head mesh): see fs_field
enum { FM_JAW_S, FM_JAW_W, FM_JAW_F, FM_JAW_U, FM_CHIN_S, FM_CHIN_W, FM_CHIN_F, FM_CHIN_U, FM_CHEEK_S, FM_CHEEK_O, FM_CHEEK_U,
       FM_NOSE_W, FM_NOSE_L, FM_NOSE_U, FM_NOSE_B, FM_LIP_F, FM_MOUTH_W };
struct FsCtl {
    const char *key, *label, *sect, *bone[2];
    int kind;  // the bones' move, and for the mesh sliders how the value reads: FS_SW..FS_SA percent, else millimetres
    float lo, hi;
    bool rnd;       // "Surprise me" moves it
    int mesh = -1;  // >= 0: a shape of the face skin (FM_*), no bones
    bool toggle = false;  // an on/off row, no bones and no mesh: 0 on (the start), lo off (teeth_fit: Auto)
};
const FsCtl FS_CTLS[] = {
    {"head_w", "Head width", "Head", {"bm_head", nullptr}, FS_SW, -0.15f, FS_HEAD_MAX, true},
    {"head_h", "Head height", "Head", {"bm_head", nullptr}, FS_SU, -0.15f, FS_HEAD_MAX, true},
    {"head_d", "Head depth", "Head", {"bm_head", nullptr}, FS_SF, -0.15f, FS_HEAD_MAX, true},
    {"jaw_s", "Jaw size", "Jaw and chin", {nullptr, nullptr}, FS_SA, -0.12f, 0.12f, true, FM_JAW_S},
    {"jaw_wm", "Jaw width", "Jaw and chin", {nullptr, nullptr}, FS_MS, -0.010f, 0.012f, true, FM_JAW_W},  // not "jaw_w": that was a bone scale
    {"jaw_f", "Jaw forward", "Jaw and chin", {nullptr, nullptr}, FS_MF, -0.008f, 0.008f, true, FM_JAW_F},
    {"jaw_u", "Jaw length", "Jaw and chin", {nullptr, nullptr}, FS_MU, -0.008f, 0.008f, true, FM_JAW_U},
    {"chin_s", "Chin size", "Jaw and chin", {nullptr, nullptr}, FS_SA, -0.30f, 0.30f, true, FM_CHIN_S},
    {"chin_w", "Chin width", "Jaw and chin", {nullptr, nullptr}, FS_SW, -0.30f, 0.30f, true, FM_CHIN_W},
    {"chin_f", "Chin forward", "Jaw and chin", {nullptr, nullptr}, FS_MF, -0.010f, 0.010f, true, FM_CHIN_F},
    {"chin_u", "Chin height", "Jaw and chin", {nullptr, nullptr}, FS_MU, -0.008f, 0.008f, true, FM_CHIN_U},
    {"cheek_s", "Cheek fullness", "Cheeks", {nullptr, nullptr}, FS_SA, -0.30f, 0.30f, true, FM_CHEEK_S},
    {"cheek_o", "Cheekbones out", "Cheeks", {nullptr, nullptr}, FS_MS, -0.008f, 0.010f, true, FM_CHEEK_O},
    {"cheek_u", "Cheekbone height", "Cheeks", {nullptr, nullptr}, FS_MU, -0.006f, 0.006f, true, FM_CHEEK_U},
    {"nose_w", "Nose width", "Nose", {nullptr, nullptr}, FS_SW, -0.30f, 0.30f, true, FM_NOSE_W},
    {"nose_l", "Nose length (shorter)", "Nose", {nullptr, nullptr}, FS_MF, -0.006f, 0.f, true, FM_NOSE_L},
    {"nose_u", "Nose tip height", "Nose", {nullptr, nullptr}, FS_MU, -0.005f, 0.005f, true, FM_NOSE_U},
    {"nose_b", "Nose bridge", "Nose", {nullptr, nullptr}, FS_MF, -0.005f, 0.005f, true, FM_NOSE_B},
    {"lip_f", "Lip fullness", "Lips", {nullptr, nullptr}, FS_SA, -0.30f, 0.30f, true, FM_LIP_F},
    {"mouth_w", "Mouth width", "Lips", {nullptr, nullptr}, FS_SW, -0.25f, 0.25f, true, FM_MOUTH_W},
    {"eye_s", "Eye size", "Eyes", {"fb_l_eyeball", "fb_r_eyeball"}, FS_SA, -0.12f, FS_EYE_MAX, true},
    {"eye_o", "Eyes apart", "Eyes", {"fb_l_eyeball", "fb_r_eyeball"}, FS_MS, -0.004f, 0.004f, true},
    {"eye_u", "Eye height", "Eyes", {"fb_l_eyeball", "fb_r_eyeball"}, FS_MU, -0.004f, 0.004f, true},
    {"eye_f", "Eye depth", "Eyes", {"fb_l_eyeball", "fb_r_eyeball"}, FS_MF, -0.004f, 0.004f, true},
    {"iris_s", "Iris size", "Eyes", {"fb_l_iris", "fb_r_iris"}, FS_SA, -0.25f, 0.25f, false},
    {"pupil_s", "Pupil size", "Eyes", {"fb_l_pupil", "fb_r_pupil"}, FS_SA, -0.50f, 0.80f, false},
    {"ear_s", "Ear size", "Ears", {"earrig_l_canal", "earrig_r_canal"}, FS_SA, -0.25f, 0.30f, true},
    {"ear_o", "Ears out", "Ears", {"earrig_l_canal", "earrig_r_canal"}, FS_MS, -0.008f, 0.008f, true},
    {"ear_u", "Ear height", "Ears", {"earrig_l_canal", "earrig_r_canal"}, FS_MU, -0.008f, 0.008f, true},
    {"ear_lobe", "Earlobe size", "Ears", {"earrig_l_lobe", "earrig_r_lobe"}, FS_SA, -0.40f, 0.60f, true},
    {"ear_top_u", "Ear tips: height", "Ears", {"earrig_l_top", "earrig_r_top"}, FS_MU, -0.006f, 0.008f, true},
    {"ear_top_o", "Ear tips: out", "Ears", {"earrig_l_top", "earrig_r_top"}, FS_MS, -0.006f, 0.008f, true},
    // head_bones (12-15): Auto puts the teeth into the mouth of the head worn (teeth_fit.inc); the sliders move them on top
    {"teeth_fit", "Teeth: fit the head worn", "Teeth", {nullptr, nullptr}, FS_SA, -1.f, 0.f, false, -1, true},
    {"teeth_u", "Teeth up / down", "Teeth", {"fb_teeth_root_top", "fb_teeth_root_bot"}, FS_MU, -0.010f, 0.010f, false},
    {"teeth_f", "Teeth forward / back", "Teeth", {"fb_teeth_root_top", "fb_teeth_root_bot"}, FS_MF, -0.010f, 0.010f, false},
    {"teeth_s", "Teeth size", "Teeth", {"fb_teeth_root_top", "fb_teeth_root_bot"}, FS_SA, -0.12f, 0.15f, false},
    {"occ", "Back of the head", "Head and neck", {"bm_occipitalis", nullptr}, FS_MB, -0.010f, 0.012f, true},
    {"throat", "Throat (Adam's apple)", "Head and neck", {"bm_throat2", nullptr}, FS_MF, -0.008f, 0.010f, true},
    {"neck_w", "Neck sides", "Head and neck", {"bm_l_mastoid2", "bm_r_mastoid2"}, FS_MS, -0.008f, 0.010f, true},
};
constexpr int FS_N = static_cast<int>(std::size(FS_CTLS));
float g_fs_v[FS_N] = {};
bool g_fs_dirty = true;
// the index of a control by its key (-1: none)
inline int fs_ctl(const char* key)
{
    for (int c = 0; c < FS_N; ++c) {
        const char *a = FS_CTLS[c].key, *b = key;
        while (*a && *a == *b)
            ++a, ++b;
        if (*a == *b)
            return c;
    }
    return -1;
}
const int FS_TEETH_FIT = fs_ctl("teeth_fit");
// Auto of the Teeth group is on in these values (the row at its start)
inline bool fs_teeth_auto(const float* v) { return FS_TEETH_FIT < 0 || v[FS_TEETH_FIT] == 0; }
// head_bones (teeth_fit_game.inc, after creator.inc): where Auto puts the teeth of the played body or one of its other
// bodies (nullptr: nowhere, as the game puts them), and its tick
const teethfit::Fit* tf_fit_for(uint32_t who);
void tf_tick();

struct FsEnt {
    int slot = -1, bone = -1;
    float t[3] = {0, 0, 0}, s[3] = {1, 1, 1};
    float lt[3] = {}, bt[3] = {}, ls[3] = {}, bs[3] = {1, 1, 1};
    bool seen = false;
};
constexpr int FS_MAX_ENT = 40;
struct FsSet {
    uintptr_t skel = 0;
    int n = 0, slots = 0;
    FsEnt e[FS_MAX_ENT];
    int count = 0;
    bool pending = false;  // a nonzero request could not bind yet
};
// The face can be streamed into an existing skeleton without changing the
// slot count. Never steer a slot after it has become another facial joint.
bool fs_mapping(const FsSet& s, int n, int count, const int16_t* map)
{
    if (!map || n!=s.slots || count!=s.count || count<=0 || count>4096 || n<=0 || n>2048)
        return false;
    for (int i=0;i<s.n;++i) {
        const FsEnt& e=s.e[i];
        if(e.bone<0 || e.bone>=count || e.slot<0 || e.slot>=n || map[e.bone]!=e.slot) return false;
    }
    return true;
}
bool fs_current(const FsSet& v, const StSkel& s)
{
    if(v.skel!=s.obj || v.slots!=s.n || v.count!=int(s.count)) return false;
    // One bounded read instead of one process read for every facial joint.
    // Validate every bound slot, even if the skeleton address was reused.
    int16_t map[4096];
    return v.count>0 && v.count<=4096 && safe_read(s.slot_tab(),map,size_t(v.count)*sizeof(int16_t))
        && fs_mapping(v,s.n,v.count,map);
}
FsSet g_fs_sets[2];
std::atomic<FsSet*> g_fs_live{nullptr};
std::atomic<uint32_t> g_fs_hits{0};
// (game4 12-11, Fluxer report: "in cutscenes the face goes back, only the body stays changed") The other bodies of a
// main character - a cutscene's or a shop's copy of the played one, the main character you are not playing (in the
// world and in his cutscenes) - get the face shape of whose body they are, each on its own skeleton. Bound when such a
// body is seen (and again when its skeleton changes); let go when it is gone. Nothing is written on a timer: the pose
// hook puts the offsets on top of the game's own pose, as on the played body.
constexpr int FS_XN = 6;
struct FsXtra {
    uintptr_t ped = 0;
    uint32_t who = 0;
    double want_at = 0, next_bind = 0, free_at = 0, proof_at = 0, inspected = -1;
    bool dirty = true, said_fail = false;
    uintptr_t said_skel = 0;
    uint32_t proof_hits = 0;
    int missing = 0;           // of the list not on this body at the last bind
    double partial_since = 0;  // a partial bind since then (tried again each second for 60 s)
    float v[FS_N] = {};
    uint32_t tf_gen = 0;  // head_bones: the Auto teeth fit it was bound with
    FsSet sets[2];
    std::atomic<FsSet*> live{nullptr};
    std::atomic<uint32_t> hits{0};
};
FsXtra g_fs_x[FS_XN];
uint32_t g_tf_gen = 0;  // head_bones: changes with every new Auto teeth fit (the other bodies bind again)
std::atomic<int> g_fs_xn{0};  // the pose hook looks at this many
bool g_fs_x_test_off = false;  // an A/B switch: the other bodies keep the game's own values
bool g_fs_failed = false;     // the played body's last bind found no head bones to steer by: tried again each second
double g_fs_fail_since = 0;
// (game4 12-11) a bind that found only part of the list (a body half made, a respawn: "1 head bones steered, 30 of the
// list not on this body" at 08:26:32) is tried again each second for up to 60 s; a try that finds fewer is not taken
int g_fs_missing = 0;
double g_fs_partial_since = 0;
std::string g_fs_raw_bone;
int g_fs_raw_kind = 0;
float g_fs_raw_v = 0;

// A pose can update one axis and reuse our output on the others. Keep
// each untouched axis on its unmodified base, including across slider changes.
bool pose_base(bool seen, const float* now, const float* last, float* base, int count)
{
    for (int i = 0; i < count; ++i)
        if (!std::isfinite(now[i])) return false;
    for (int i = 0; i < count; ++i)
        if (!seen || now[i] != last[i]) base[i] = now[i];
    return true;
}
void fs_adjust(FsEnt& e, float* d)
{
    float bt[3], bs[3], nt[3], ns[3];
    memcpy(bt, e.bt, sizeof bt);
    memcpy(bs, e.bs, sizeof bs);
    if (!pose_base(e.seen, d + 4, e.lt, bt, 3) || !pose_base(e.seen, d + 8, e.ls, bs, 3)) return;
    for (int i = 0; i < 3; ++i) {
        nt[i] = bt[i] + e.t[i];
        ns[i] = bs[i] * e.s[i];
        if (!std::isfinite(nt[i]) || !std::isfinite(ns[i])) return;
    }
    memcpy(e.bt, bt, sizeof bt);
    memcpy(e.bs, bs, sizeof bs);
    memcpy(d + 4, nt, sizeof nt);
    memcpy(d + 8, ns, sizeof ns);
    memcpy(e.lt, nt, sizeof nt);
    memcpy(e.ls, ns, sizeof ns);
    e.seen = true;
}

// Called by the pose hook on whatever thread posed this skeleton.
void fs_pose(uintptr_t skel)
{
    FsSet* S = g_fs_live.load(std::memory_order_acquire);
    std::atomic<uint32_t>* hits = &g_fs_hits;
    if (!S || S->skel != skel) {
        S = nullptr;
        const int xn = g_fs_xn.load(std::memory_order_acquire);
        for (int i = 0; i < xn && i < FS_XN; ++i) {
            FsSet* X = g_fs_x[i].live.load(std::memory_order_acquire);
            if (X && X->skel == skel) {
                S = X, hits = &g_fs_x[i].hits;
                break;
            }
        }
        if (!S)
            return;
    }
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots || !fs_mapping(*S,n,*reinterpret_cast<int32_t*>(skel+0x1D4),
            reinterpret_cast<const int16_t*>(buf+size_t(2*n+1)*48)))
        return;
    for (int i = 0; i < S->n; ++i) {
        FsEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n)
            continue;
        float* d = reinterpret_cast<float*>(buf + static_cast<size_t>(e.slot) * 48);
        fs_adjust(e, d);
    }
    reinterpret_cast<void (*)(uintptr_t)>(g_base + S_SKEL_UPDATE.rva)(skel);
    hits->fetch_add(1, std::memory_order_relaxed);
}

// ---- the face skin: the head mesh (facemesh.inc) ----
float fs_ss(float e0, float e1, float x)  // smoothstep; e0 > e1 runs the other way
{
    float t = (x - e0) / (e1 - e0);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}
struct FsLm {
    float tipY = 0, tipZ = 0, mZ = 0, mouthZ = 0, pogZ = 0, subZ = 0;
};
// Landmarks from the head's own shape: the nose tip is the most forward point, the chin's lowest front point on the
// middle line below it (menton); mouth, chin point and the base of the nose lie at fixed parts of that height.
bool fs_landmarks(const FmHead& h, FsLm& m)
{
    if (h.n < 1000 || h.P.size() != size_t(h.n) * 3)
        return false;
    uint32_t t = 0;
    for (uint32_t i = 1; i < h.n; ++i)
        if (h.P[3 * i + 1] < h.P[3 * t + 1])
            t = i;
    m.tipY = static_cast<float>(h.P[3 * t + 1]), m.tipZ = static_cast<float>(h.P[3 * t + 2]);
    float mZ = 1e9f;
    for (uint32_t i = 0; i < h.n; ++i) {
        const float x = static_cast<float>(h.P[3 * i]), y = static_cast<float>(h.P[3 * i + 1]), z = static_cast<float>(h.P[3 * i + 2]);
        if (std::fabs(x) < 0.006f && y < m.tipY + 0.035f && z < m.tipZ && z < mZ)
            mZ = z;
    }
    const float L = m.tipZ - mZ;
    if (!(L > 0.05f && L < 0.13f))
        return false;
    m.mZ = mZ, m.mouthZ = m.tipZ - 0.43f * L, m.pogZ = m.tipZ - 0.80f * L, m.subZ = m.tipZ - 0.21f * L;
    return true;
}
// Teeth, gums and grills follow animated bones, while jaw and chin sliders
// reshape the skin alone. Keep the area around the teeth in place, then
// blend into the jaw toward the sides, underside and back of the head.
// Scale the vertical transition with this head's mouth-to-chin distance.
float fs_jaw_weight(float side, float depth, float height, const FsLm& m)
{
    const float front = 1 - fs_ss(0.050f, 0.100f, depth);
    const float center = 1 - fs_ss(0.024f, 0.070f, side);
    const float mouth = 1 - fs_ss(0.018f, m.mouthZ - m.mZ + 0.010f, std::fabs(height - m.mouthZ));
    return 1 - front * center * mouth;
}
// How far one vertex (model X, Y, Z; the face looks to -Y) moves for one shape at value v.
void fs_field(int f, float v, const float* p, const FsLm& m, float* d)
{
    const float X = p[0], Y = p[1], Z = p[2];
    const float ax = std::fabs(X), sx = X < 0 ? -1.f : X > 0 ? 1.f : 0.f, ry = Y - m.tipY;
    if (f >= FM_JAW_S && f <= FM_CHIN_U)
        v *= fs_jaw_weight(ax, ry, Z, m);
    const float jy = 1 - fs_ss(0.104f, 0.144f, ry);
    auto jz = [&] { return fs_ss(m.mZ - 0.03f, m.mZ, Z) * (1 - fs_ss(m.mouthZ - 0.005f, m.mouthZ + 0.03f, Z)); };
    auto chin = [&] {
        return fs_ss(m.mZ - 0.03f, m.mZ - 0.005f, Z) * (1 - fs_ss(m.pogZ + 0.004f, m.mouthZ - 0.007f, Z)) * (1 - fs_ss(0.022f, 0.04f, ax)) * (1 - fs_ss(0.06f, 0.09f, ry));
    };
    auto zyg = [&] {
        return fs_ss(m.tipZ - 0.015f, m.tipZ, Z) * (1 - fs_ss(m.tipZ + 0.012f, m.tipZ + 0.024f, Z)) * fs_ss(0.035f, 0.055f, ax) * (1 - fs_ss(0.09f, 0.12f, ry));
    };
    auto tip = [&] {
        const float r = std::sqrt(X * X + (Z - m.tipZ) * (Z - m.tipZ));
        return (1 - fs_ss(0.006f, 0.026f, r)) * (1 - fs_ss(0.012f, 0.03f, ry));
    };
    switch (f) {
    case FM_JAW_W:
        d[0] += sx * v * jz() * jy * fs_ss(0.015f, 0.05f, ax);
        break;
    case FM_JAW_F:
        d[1] += -v * fs_ss(m.mZ - 0.03f, m.mZ, Z) * (1 - fs_ss(m.subZ - 0.008f, m.subZ + 0.012f, Z)) * jy;
        break;
    case FM_JAW_U:
        d[2] += -v * (1 - fs_ss(m.mZ + 0.005f, m.mouthZ - 0.004f, Z)) * fs_ss(m.mZ - 0.035f, m.mZ - 0.005f, Z) * jy;
        break;
    case FM_JAW_S: {
        const float w = v * jz() * jy;
        d[0] += w * X, d[1] += w * (Y - (m.tipY + 0.06f)), d[2] += w * (Z - m.mouthZ);
        break;
    }
    case FM_CHIN_S: {
        const float w = v * chin();
        d[0] += w * X, d[1] += w * (Y - (m.tipY + 0.035f)), d[2] += w * (Z - m.pogZ);
        break;
    }
    case FM_CHIN_W:
        d[0] += X * v * chin();
        break;
    case FM_CHIN_F:
        d[1] += -v * chin();
        break;
    case FM_CHIN_U:
        d[2] += v * chin();
        break;
    case FM_CHEEK_S: {
        const float w = fs_ss(m.mouthZ - 0.02f, m.mouthZ, Z) * (1 - fs_ss(m.tipZ + 0.005f, m.tipZ + 0.02f, Z)) * fs_ss(0.024f, 0.04f, ax) *
                        (1 - fs_ss(0.066f, 0.08f, ax)) * (1 - fs_ss(0.08f, 0.11f, ry));
        d[0] += sx * 0.75f * 0.02f * v * w, d[1] += -0.66f * 0.02f * v * w;
        break;
    }
    case FM_CHEEK_O:
        d[0] += sx * v * zyg();
        break;
    case FM_CHEEK_U:
        d[2] += v * zyg();
        break;
    case FM_NOSE_W:
        d[0] += X * v * fs_ss(m.subZ - 0.006f, m.subZ, Z) * (1 - fs_ss(m.tipZ + 0.004f, m.tipZ + 0.016f, Z)) * (1 - fs_ss(0.018f, 0.03f, ax)) *
                (1 - fs_ss(0.025f, 0.045f, ry));
        break;
    case FM_NOSE_L:
        d[1] += -v * tip();
        break;
    case FM_NOSE_U:
        d[2] += v * tip();
        break;
    case FM_NOSE_B:
        d[1] += -v * fs_ss(m.tipZ + 0.006f, m.tipZ + 0.014f, Z) * (1 - fs_ss(m.tipZ + 0.026f, m.tipZ + 0.034f, Z)) * (1 - fs_ss(0.006f, 0.012f, ax)) *
                (1 - fs_ss(0.025f, 0.035f, ry));
        break;
    case FM_LIP_F: {
        const float w = fs_ss(m.mouthZ - 0.018f, m.mouthZ - 0.010f, Z) * (1 - fs_ss(m.mouthZ + 0.008f, m.mouthZ + 0.016f, Z)) * (1 - fs_ss(0.018f, 0.028f, ax)) *
                        (1 - fs_ss(0.015f, 0.03f, ry));
        const float dz = Z - m.mouthZ;
        d[1] += -v * 0.012f * w;
        d[2] += (dz < 0 ? -1.f : dz > 0 ? 1.f : 0.f) * v * 0.008f * w * fs_ss(0.002f, 0.006f, std::fabs(dz));  // the lips' line stays shut
        break;
    }
    case FM_MOUTH_W:
        d[0] += X * v * fs_ss(m.mouthZ - 0.02f, m.mouthZ - 0.01f, Z) * (1 - fs_ss(m.mouthZ + 0.01f, m.mouthZ + 0.02f, Z)) * (1 - fs_ss(0.032f, 0.045f, ax)) *
                (1 - fs_ss(0.03f, 0.05f, ry));
        break;
    }
}
bool fs_mesh_any()
{
    for (int c = 0; c < FS_N; ++c)
        if (FS_CTLS[c].mesh >= 0 && g_fs_v[c] != 0)
            return true;
    return false;
}
// The head of whose choices are loaded (creator.inc): 0 Lucia, 1 Jason, -1 nobody with such a head.
int fs_mesh_who();
bool bs_game_switching();  // bodyswap.inc
// Puts the mesh sliders' shape into that head; checks every second that it is still in (the game may load the head again).
bool mf_editor_open();
// F5CLEAN GUESS F2. Debounce only repeated edits of the same applied mesh. A new body,
// a reload or a missing shape must be handled immediately. Continuous drags still update
// within 240 ms. The final value is read again every tick, never replayed from this cache.
struct F5Slider {
    uintptr_t head = 0;
    double visit = 0, start = 0, changed = 0;
    std::vector<float> last;
    bool wait(uintptr_t at, double since, const std::vector<float>& want, double now, int ms)
    {
        if (!at || !ms) {
            head = 0;
            return false;
        }
        if (head != at || visit != since) {
            head = at, visit = since, start = changed = now;
            last = want;
        } else if (last != want)
            changed = now, last = want;
        if (now - changed < ms * 0.001 && now - start < 0.24)
            return true;
        head = 0;
        return false;
    }
};
// Evidence from the current actor only, after the load/switch safety window.
uintptr_t g_fs_seen_actor = 0;
double g_fs_seen_at = -10;
bool fs_head_visible(uintptr_t actor, uint32_t who)
{
    const int w = fs_mesh_who();
    if (w < 0 || !actor || actor != g_fs_seen_actor || who != g_who_played || g_now - g_fs_seen_at > 1.5 ||
        g_subj.on || g_load_now || bs_game_switching())
        return false;
    const FmHead& h = g_fmh[w];
    return h.at && fm_head_there(h) && fm_ped_head(actor) == h.at;
}
using FsSharedHead = bool (*)(uintptr_t);
void fs_mesh_tick(FsSharedHead shared = nullptr)
{
    static double next_check = 0, next_find = 0, next_say = 0;
    static double find_wait = 10;  // between two searches for a head that is not there: 10 s, then longer each time
    static double last_find = -100;
    static F5Slider slider;
    static uintptr_t confirmed = 0, confirmed_ped = 0;
    static uint32_t confirmed_load = 0, confirmed_who = 0;
    static double absent_since = -1;
    static int puts_back = 0;
    fm_tick();  // a finished search: which head is whose
    // 12-10: the game crashed twice as it switched Lucia -> Jason. A switch (and a load) unloads and moves the
    // protagonists' heads, and the new character's shape was written at once into the head found before the switch -
    // memory the game was already using for something else. So: nothing is written while a switch or a load runs, nor
    // for 8 s after the played character changed or the mod's ticks stopped (a load, the pause menu); then the heads
    // are searched again, and only after that search is a head written to. Each write also checks the head first.
    {
        static uint32_t who_seen = 0;
        static double last_tick = 0, quiet_until = 0;
        static int refind = 0;  // 1: a search has to start, 2: that search runs
        const bool gap = last_tick > 0 && g_now - last_tick > 1.0;
        last_tick = g_now;
        const bool switching = g_load_now || bs_game_switching();
        if (switching || gap || g_who_played != who_seen) {
            g_fs_seen_actor = 0;
            confirmed = slider.head = 0;
            for (auto& h : g_fmh)
                if (h.display.owner.actor) h.display.pending = true;
            absent_since = -1;
            if (g_now >= quiet_until && (g_fmh[0].at || g_fmh[1].at))
                logf("face mesh: %s - the heads are left alone until 8 s after it, then looked for again",
                     switching ? "the game switches the played character or loads" : gap ? "the mod's ticks stopped (a load or a pause)"
                                                                                  : "the played character changed");
            who_seen = g_who_played;
            quiet_until = g_now + 8.0;
            refind = 1;
            find_wait = 10, next_find = 0;
            g_fm_roots.clear();  // the game loads other models where these were
        }
        if (g_now < quiet_until) {
            static double next_notice = 0;
            if (mf_editor_open() && fs_mesh_any() && g_now >= next_notice) {
                logf("face mesh: waiting %.1f s before checking the head (load or switch %d, tick gap %d)",
                     quiet_until - g_now, int(switching), int(gap));
                next_notice = g_now + 8.0;
            }
            return;
        }
        if (refind == 1 && fm_relist())
            refind = 0;  // the body names its own head: no search of the whole memory after every load and pause
        if (refind == 1) {
            if (g_fmf.state.load() == 0) {  // an older search ends first (fm_tick takes it)
                fm_find_start(false);
                refind = 2;
            }
            return;
        }
        if (refind == 2) {
            if (g_fmf.state.load() != 0)
                return;  // ours runs, or fm_tick takes it at the next tick
            refind = 0;
        }
    }
    const int w = fs_mesh_who();
    std::vector<float> want;
    for (int c = 0; c < FS_N; ++c)
        if (FS_CTLS[c].mesh >= 0)
            want.push_back(std::clamp(g_fs_v[c], FS_CTLS[c].lo, FS_CTLS[c].hi));
    const bool any = fs_mesh_any();
    if (w < 0)
        return;
    const auto release_shared = [&](uintptr_t at) {
        if (!at || !shared || !shared(at)) return false;
        static double next_report = 0;
        if (mf_editor_open() && g_now >= next_report) {
            logf("face mesh: %s's close-up head is shared or its model is unknown - mesh edits paused", FM_WHO[w]);
            next_report = g_now + 5.0;
        }
        fm_head_route(w, 0);
        next_find = std::max(next_find, next_check);  // a listed shared head needs no new scan
        g_fs_seen_actor = 0;
        return true;
    };
    const bool check = g_now >= next_check;
    if (check)
        next_check = g_now + 1.0;
    if (check && !g_fm_ranges.empty()) {
        // whose head: the one the body in the editor (or the played body) wears, found from that body
        const uintptr_t ped = player_ptr(), at = fm_ped_head(ped);
        const FmHead& held = g_fmh[w];
        const auto listed = [](uintptr_t v) { return v && std::any_of(g_fm_blobs.begin(), g_fm_blobs.end(), [&](const FmBlob& x) { return x.at == v; }); };
        // F5CLEAN GUESS F1. 16:26:02.745 and four later misses gave the same 8983-vertex head
        // back to the game for a second at a time. This can happen across the player -> copy
        // change, before AL1's first positive read on the new ped. Retain only a verified,
        // already shaped story head, through a short *absence*. Never infer a replacement
        // or write through a miss. A real head, load, changed bytes or reset wins immediately.
        // Closed editor, the same body as at the last look: the game takes the list of pieces down for a moment while it
        // dresses them. The face went back to the game's own shape for a second each time (players' logs, 12-21).
        const bool copy_on = mf_editor_open() && g_subj.on && !g_subj.cross && g_subj.ptr == ped && g_subj.who == g_subj.real_who &&
                             g_subj.who == g_who_played;
        const bool same_body = !mf_editor_open() && !g_subj.on && ped == confirmed_ped;
        if (g_cfg.f5_face_hold && !at && ped && (copy_on || same_body) &&
            confirmed_who == g_who_played && confirmed_load == g_load_over_gen && confirmed && held.at == confirmed &&
            any && held.mine && listed(held.at) && fm_holds(held, held.cur)) {
            if (absent_since < 0) {
                absent_since = g_now;
                logf("F5CLEAN face: retaining verified head %p through a missing read", reinterpret_cast<void*>(held.at));
            }
            if (g_now - absent_since < 2.5) {
                next_check = g_now + 0.20;
                return;
            }
        }
        if (absent_since >= 0)
            logf("F5CLEAN face: %s after %.2f s", at && at == confirmed ? "same head" : "released", g_now - absent_since);
        absent_since = -1;
        confirmed = at, confirmed_load = g_load_over_gen, confirmed_who = g_who_played, confirmed_ped = ped;
        static uintptr_t said_none = 1;
        if (!at && any && said_none != player_ptr()) {
            said_none = player_ptr();
            face_display::report("waiting for a compatible close-up head");
            logf("face mesh: the body %s shows wears no head of the kind the jaw, chin, cheek, nose and lip sliders can shape (%zu such heads in memory) - those sliders rest", FM_WHO[w],
                 g_fm_blobs.size());
        }
        // A borrowed head may still be the donor's live resource. Release our
        // deformation if they now share it. Per-skeleton controls remain local.
        if ((any || held.mine) && release_shared(at)) return;
        fm_head_route(w, at);
        g_fs_seen_actor = at && !g_subj.on ? ped : 0;
        g_fs_seen_at = g_now;
    }
    FmHead& h = g_fmh[w];
    if (!h.at) {
        // Another body or other pieces, in memory no head was seen in yet (a look taken off after a long time): the long
        // wait was for the ones before. In three seconds, when they are all in, but not twice in a minute.
        if (static uint64_t unknown = 0; any && check)
            if (const uint64_t now = fm_ped_unknown(player_ptr()); now != unknown) {
                unknown = now;
                if (now)
                    find_wait = std::min(find_wait, 60.0), next_find = std::min(next_find, std::max(last_find + 60, g_now + 3));
            }
        if (any && g_now >= next_find) {
            if (mf_editor_open())
                logf("face mesh: no matching close-up head on %s yet (%zu listed), requesting another scan", FM_WHO[w], g_fm_blobs.size());
            last_find = g_now;
            next_find = g_now + find_wait;
            find_wait = std::min(find_wait * 2, 600.0);  // a look with a head of another kind never has one
            fm_find_start(false);
        }
        return;
    }
    find_wait = 10;
    if (check && !fm_head_there(h)) {
        logf("face mesh: %s's head is gone from %p (the game unloaded it) - looking for it again", FM_WHO[w], reinterpret_cast<void*>(h.at));
        h = FmHead{};
        next_find = 0;
        return;
    }
    if (check) face_display::check_layout();
    const FaceBackend1021 backend(h);
    if (check && (h.mine || !h.applied.empty())) {  // still what we left there?
        std::vector<uint64_t> now(h.n);
        if (backend.read(h, now)) {
            const std::vector<uint64_t>& expect = h.mine ? h.cur : h.orig;
            if (now != expect) {
                if (h.mine && now == h.orig)
                    ++puts_back;  // the game put its own back: ours goes in again below
                else {           // other words: the game loaded the head again, maybe changed. That is its own now.
                    h.orig = now;
                    fm_decode_all(h);
                    logf("face mesh: %s's head has new words from the game - taken as its own", FM_WHO[w]);
                }
                h.mine = false;
                h.applied.clear();
                h.display = {};
            }
        }
    }
    if (puts_back && g_now >= next_say) {
        next_say = g_now + 30.0;
        logf("face mesh: the game put %s's own head back %d times (put on again each time)", FM_WHO[w], puts_back);
        puts_back = 0;
    }
    // The CPU stream can outlive the renderer's copy. Re-submit a verified
    // edit or reset once for a new actor/visit, without rewriting positions.
    const auto& context = backend.owner;
    const auto present = [&](const std::vector<uint64_t>& words) {
        h.display.record(context,backend.submit(h, words));
    };
    if (check && g_ml_direct >= 0 && want == h.applied && h.display.due(context)) {
        const bool changed = !(context == h.display.owner);
        present(h.mine ? h.cur : h.orig);
        if (changed)
            logf("face mesh: rechecked %s's unchanged stream after handoff or load (editor copy %d)", FM_WHO[w], int(g_subj.on));
    }
    const bool editing = g_subj.on && mf_editor_open() && h.mine && !h.applied.empty() && want != h.applied;
    if (slider.wait(editing ? h.at : 0, g_subj.since, want, g_now, g_cfg.f5_slider_ms) || want == h.applied)
        return;
    if (!fm_head_there(h)) {  // right before a write: still the same head there
        logf("face mesh: %s's head is gone from %p (the game unloaded it) - nothing written, looking for it again", FM_WHO[w], reinterpret_cast<void*>(h.at));
        h = FmHead{};
        next_find = 0;
        return;
    }
    if (!backend.attached(h))
        return;  // the body does not wear this head at this moment (a look just changed): the next look at it sorts it out
    if (!fm_holds(h, h.mine ? h.cur : h.orig)) {  // not exactly what was left there: never written over (looked at again)
        logf("face mesh: the head %s shows (%p) does not hold what was left in it - nothing written, taken anew", FM_WHO[w], reinterpret_cast<void*>(h.at));
        g_fm_ours.erase(h.at);
        h = FmHead{};
        return;
    }
    if (!any) {  // all at the start: the game's own words, exactly
        if (h.mine) {
            if (backend.write(h, h.orig) != FaceBackend1021::Result::Written)
                return;  // Keep the original and the pending reset until a verified write succeeds.
            present(h.orig);
            logf("face mesh: %s's face is back as the game made it", FM_WHO[w]);
        }
        g_fm_ours.erase(h.at);
        h.mine = false;
        h.cur.clear();
        h.applied = want;
        return;
    }
    FsLm m;
    if (!fs_landmarks(h, m)) {
        if (want != h.applied)
            face_display::report("unsupported head landmarks, mesh unchanged");
        if (h.applied.empty() || h.applied.size() != want.size())
            logf("face mesh: %s's head does not have the expected face shape - nothing changed", FM_WHO[w]);
        h.applied = want;
        return;
    }
    std::vector<uint64_t> out(h.orig);
    uint32_t moved = 0;
    float most = 0;
    for (uint32_t i = 0; i < h.n; ++i) {
        const float p[3] = {static_cast<float>(h.P[3 * i]), static_cast<float>(h.P[3 * i + 1]), static_cast<float>(h.P[3 * i + 2])};
        float d[3] = {0, 0, 0};
        size_t k = 0;
        for (int c = 0; c < FS_N; ++c)
            if (FS_CTLS[c].mesh >= 0) {
                if (want[k] != 0)
                    fs_field(FS_CTLS[c].mesh, want[k], p, m, d);
                ++k;
            }
        const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (!(len > 1e-6f) || !std::isfinite(len))
            continue;  // untouched: the game's own word
        out[i] = fm_encode(h, h.P[3 * i] + d[0], h.P[3 * i + 1] + d[1], h.P[3 * i + 2] + d[2]);
        ++moved;
        most = std::max(most, len);
    }
    if (g_cfg.f5_slider_ms && editing && out == h.cur) {
        h.applied = want;  // same quantized vertices, no refresh
        return;
    }
    // The periodic check can predate the first edit or a new bystander.
    // Only check off-cycle for a change that would actually be written.
    if (!check && release_shared(h.at)) return;
    // The drawable or stream may have changed while computing the new positions.
    const auto result = backend.write(h, out);
    if (result == FaceBackend1021::Result::Stale) return;
    if (result == FaceBackend1021::Result::Fault) {
        face_display::report("could not write the face positions");
        logf("face mesh: writing %s's head faulted - left alone", FM_WHO[w]);
        h = FmHead{};
        return;
    }
    h.cur = std::move(out);
    h.mine = true;
    h.applied = want;
    g_fm_ours[h.at] = FmOurs{h.orig, h.cur};
    present(h.cur);
    static double next_log = 0;
    if (g_now >= next_log) {
        next_log = g_now + 2.0;
        logf("face mesh: %s's face reshaped - %u of %u vertices moved, at most %.1f mm", FM_WHO[w], moved, h.n, most * 1000.f);
    }
}
bool fs_any()  // a bone slider is off its start (or Auto of the Teeth group moves the teeth of the played body)
{
    for (int c = 0; c < FS_N; ++c)
        if (FS_CTLS[c].mesh < 0 && !FS_CTLS[c].toggle && g_fs_v[c] != 0)
            return true;
    if (fs_teeth_auto(g_fs_v) && tf_fit_for(g_who_played))
        return true;
    return !g_fs_raw_bone.empty() && g_fs_raw_v != 0;
}
int fs_parent(const StSkel& s, int i)
{
    int16_t parent = -1;
    if (i < static_cast<int>(s.n0)) {
        uintptr_t sd = 0, par0 = 0;
        if (rd(s.obj + 0x18, sd) && sd > 0x10000 && rd(sd + 0x40, par0) && par0 > 0x10000)
            rd(par0 + size_t(i) * 2, parent);
    } else {
        uintptr_t par1 = 0;
        if (rd(s.obj + 0x198, par1) && par1 > 0x10000)
            rd(par1 + size_t(i - s.n0) * 2, parent);
    }
    return parent;
}
double g_fs_proof_at = 0;
uint32_t g_fs_proof_hits = 0;
// Works out the offsets of the values v on the skeleton of the body pp into S (not live). live: the set live now for
// that body (what is known of the game's own values is kept). Returns 0 done, 1 no skeleton, 2 no eye, head or neck
// bones to steer by, 3 the head's directions not readable. Game thread.
int fs_bind_set(uintptr_t pp, const float* v, bool raw, FsSet* S, const FsSet* live, int* missing_out, const teethfit::Fit* teeth = nullptr)
{
    StSkel s;
    if (!pp || !site_ok(S_BONE_ID_TO_IDX) || !site_ok(S_SKEL_WORLD_POS) || !site_ok(S_SKEL_WORLD_ROT) || !st_open(pp, s))
        return 1;
    auto idx = [&](const char* n) { return un_bone_idx(s.obj, st_bone_id(n)); };
    auto pos = [&](int b, float* o) {
        StV4 p;
        if (b < 0 || !st_world_pos(s.obj, b, p) || !std::isfinite(p.x + p.y + p.z))
            return false;
        o[0] = p.x, o[1] = p.y, o[2] = p.z;
        return true;
    };
    int missing = 0;
    auto rot = [&](int b, float* q) {
        StV4 p;
        if (b < 0 || !st_world_rot(s.obj, b, p) || !std::isfinite(p.x + p.y + p.z + p.w) ||
            !(p.x * p.x + p.y * p.y + p.z * p.z + p.w * p.w > 1e-8f)) {
            // A slot can exist before its pose is readable. Count this control as
            // missing so the partial bind retries it without a second slider edit.
            ++missing;
            S->pending = true;
            return false;
        }
        q[0] = p.x, q[1] = p.y, q[2] = p.z, q[3] = p.w;
        return true;
    };
    // the head's own directions in the world right now: side (to her left), up, forward
    float el[3], er[3], hd[3], nk[3];
    if (!pos(idx("fb_l_eyeball"), el) || !pos(idx("fb_r_eyeball"), er) || !pos(idx("skel_head"), hd) || !pos(idx("skel_neck1"), nk))
        return 2;
    auto norm = [](float* v) {
        const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (!(l > 1e-6f))
            return false;
        v[0] /= l, v[1] /= l, v[2] /= l;
        return true;
    };
    float side[3] = {el[0] - er[0], el[1] - er[1], el[2] - er[2]}, up[3] = {hd[0] - nk[0], hd[1] - nk[1], hd[2] - nk[2]};
    if (!norm(side))
        return 3;
    const float du = up[0] * side[0] + up[1] * side[1] + up[2] * side[2];
    for (int i = 0; i < 3; ++i)
        up[i] -= side[i] * du;
    if (!norm(up))
        return 3;
    float fwd[3] = {side[1] * up[2] - side[2] * up[1], side[2] * up[0] - side[0] * up[2], side[0] * up[1] - side[1] * up[0]};
    const float em[3] = {(el[0] + er[0]) / 2 - hd[0], (el[1] + er[1]) / 2 - hd[1], (el[2] + er[2]) / 2 - hd[2]};
    if (fwd[0] * em[0] + fwd[1] * em[1] + fwd[2] * em[2] < 0)
        fwd[0] = -fwd[0], fwd[1] = -fwd[1], fwd[2] = -fwd[2];
    const float* DIR[3] = {side, up, fwd};

    *S = {};
    S->skel = s.obj, S->slots = s.n, S->count=int(s.count);
    auto entry = [&](const char* bone) -> FsEnt* {
        const int b = idx(bone);
        int16_t slot = -1;
        if (b < 0 || b >= static_cast<int>(s.count) || !rd(s.slot_tab() + size_t(b) * 2, slot) || slot < 0 || slot >= s.n)
            return nullptr;
        for (int i = 0; i < S->n; ++i)
            if (S->e[i].slot == slot)
                return &S->e[i];
        if (S->n >= FS_MAX_ENT)
            return nullptr;
        FsEnt& e = S->e[S->n++];
        e.slot = slot, e.bone = b;
        if (live && live->skel == S->skel)  // keep what is known about the game's own values
            for (int i = 0; i < live->n; ++i)
                if (live->slots == s.n && live->e[i].slot == slot && live->e[i].bone == b && live->e[i].seen) {
                    memcpy(e.lt, live->e[i].lt, 12), memcpy(e.bt, live->e[i].bt, 12);
                    memcpy(e.ls, live->e[i].ls, 12), memcpy(e.bs, live->e[i].bs, 12);
                    e.seen = true;
                }
        return &e;
    };
    auto add = [&](const char* bone, int kind, float v, bool right) {
        FsEnt* e = entry(bone);
        if (!e) {
            ++missing;
            if (v != 0) S->pending = true;
            return;
        }
        if (v == 0)
            return;
        if (kind == FS_SA) {
            for (int i = 0; i < 3; ++i)
                e->s[i] *= 1.f + v;
        } else if (kind <= FS_SF) {
            float q[4];
            if (!rot(e->bone, q))
                return;
            const float* want = DIR[kind];
            int best = 0;
            float bd = -1;
            for (int a = 0; a < 3; ++a) {
                const float ax[3] = {a == 0 ? 1.f : 0.f, a == 1 ? 1.f : 0.f, a == 2 ? 1.f : 0.f};
                float w[3];
                st_qrot(q, ax, w);
                const float d = std::fabs(w[0] * want[0] + w[1] * want[1] + w[2] * want[2]);
                if (d > bd)
                    bd = d, best = a;
            }
            e->s[best] *= 1.f + v;
        } else {
            const int pa = fs_parent(s, e->bone);
            float q[4];
            if (!rot(pa, q))
                return;
            const float* want = DIR[kind == FS_MB ? 2 : kind - FS_MS];
            const float sg = (kind == FS_MS && right) || kind == FS_MB ? -1.f : 1.f;
            const float wv[3] = {want[0] * v * sg, want[1] * v * sg, want[2] * v * sg};
            const float qc[4] = {-q[0], -q[1], -q[2], q[3]};
            float lv[3];
            st_qrot(qc, wv, lv);
            if (!std::isfinite(lv[0] + lv[1] + lv[2]))
                return;
            for (int i = 0; i < 3; ++i)
                e->t[i] += lv[i];
        }
    };
    for (int c = 0; c < FS_N; ++c)
        for (int k = 0; k < 2; ++k)
            if (FS_CTLS[c].bone[k])
                add(FS_CTLS[c].bone[k], FS_CTLS[c].kind, std::clamp(v[c], FS_CTLS[c].lo, FS_CTLS[c].hi), k == 1);
    if (raw && !g_fs_raw_bone.empty())
        add(g_fs_raw_bone.c_str(), std::clamp(g_fs_raw_kind, 0, 7), std::clamp(g_fs_raw_v, -0.5f, 0.5f), false);
    // head_bones (teeth_fit.inc): Auto of the Teeth group - the teeth into the mouth of the head worn, by the same moves as
    // the Teeth sliders (up and forward of the head, in each bone's parent). The lower teeth's move goes to the tongue
    // too, unless the tongue hangs from them (then it follows them already). GUESS (T-HB4): fb_tongue_root is the tongue's
    // root bone (the name from the bone lists in the notes); a body without it: the teeth alone.
    if (teeth && teeth->on() && fs_teeth_auto(v)) {
        const int top = idx("fb_teeth_root_top"), bot = idx("fb_teeth_root_bot"), tongue = idx("fb_tongue_root");
        const bool bot_under_top = bot >= 0 && top >= 0 && fs_parent(s, bot) == top;
        if (top >= 0) {
            add("fb_teeth_root_top", FS_MU, teeth->top_up, false);
            add("fb_teeth_root_top", FS_MF, teeth->top_fwd, false);
        }
        if (bot >= 0) {
            add("fb_teeth_root_bot", FS_MU, teeth->bot_up - (bot_under_top ? teeth->top_up : 0.f), false);
            add("fb_teeth_root_bot", FS_MF, teeth->bot_fwd - (bot_under_top ? teeth->top_fwd : 0.f), false);
        }
        if (tongue >= 0 && fs_parent(s, tongue) != bot && fs_parent(s, tongue) != top) {
            add("fb_tongue_root", FS_MU, teeth->bot_up, false);
            add("fb_tongue_root", FS_MF, teeth->bot_fwd, false);
        }
        // headmesh GUESS (T-HM4, modmee.ini teeth_tuck): teeth that cannot reach the head's mouth are made smaller inside it -
        // the same scale as the Size slider (FS_SA) on the teeth roots and the tongue; a bone that hangs from another of
        // them follows its parent's scale (not scaled twice)
        if (teeth->tuck != 0) {
            if (top >= 0)
                add("fb_teeth_root_top", FS_SA, teeth->tuck, false);
            if (bot >= 0 && !bot_under_top)
                add("fb_teeth_root_bot", FS_SA, teeth->tuck, false);
            if (tongue >= 0 && fs_parent(s, tongue) != bot && fs_parent(s, tongue) != top)
                add("fb_tongue_root", FS_SA, teeth->tuck, false);
        }
    }
    if (missing_out)
        *missing_out = missing;
    return S->n ? 0 : 4;  // 4: none of the face bones in this skeleton (a far body's low detail): not bound yet
}
// (Re)binds the offsets to the played character's skeleton. Game thread.
void fs_bind(bool edited)
{
    FsSet* live = g_fs_live.load();
    FsSet* S = live == &g_fs_sets[0] ? &g_fs_sets[1] : &g_fs_sets[0];
    int missing = 0;
    const int r = fs_bind_set(player_ptr(), g_fs_v, true, S, live, &missing, tf_fit_for(g_who_played));
    if (r) {
        // (game4 12-11) At a load or the start of a cutscene the body can have no posed head yet. Before, that first try
        // was the only one until the skeleton changed (public 0.30.1: "no eye, head or neck bones" at 07:51:45 and no
        // face shape for the whole cutscene): now fs_tick tries again each second until it binds.
        if (!g_fs_failed)
            g_fs_fail_since = g_now;
        if (!g_fs_failed) {
            const char* reason = r == 1 ? "skeleton unavailable" : r == 2 ? "missing eye, head or neck bones" :
                                 r == 3 ? "head orientation unavailable" : "missing face bones";
            face_display::report(std::string("pose pending: ") + reason, false);
        }
        g_fs_failed = true;
        return;
    }
    const bool late = g_fs_failed;
    g_fs_failed = false;
    const bool partial_before = g_fs_partial_since > 0 && live && live->skel == S->skel && live->slots == S->slots;
    if (!edited && !late && partial_before && missing > g_fs_missing)
        return;  // less of the list than the partial set already steered: that set stays (the same: taken, the values may be new)
    if (missing > 0 && !partial_before) {
        g_fs_partial_since = g_now;
        logf("face shape: only part of the face bones on this body yet (%d steered, %d of the list not on it) - tried again each second for 60 s", S->n, missing);
    } else if (partial_before && missing != g_fs_missing)
        logf("face shape: %s (%d steered, %d of the list not on it; %.1f s after the partial bind)", missing ? "partial face binding changed" : "all face bones bound now", S->n,
             missing, g_now - g_fs_partial_since);
    if (!missing)
        g_fs_partial_since = 0;
    g_fs_missing = missing;
    if (const std::string why = st_hook_install(); !why.empty()) {
        // A valid skeleton alone does not mean the pose callback is ready.
        static std::string last_error;
        if (!late || last_error != why) {
            face_display::report("pose unavailable: " + why, false);
            last_error = why;
        }
        if (!late) g_fs_fail_since = g_now;
        g_fs_failed = true;
        return;
    }
    g_fs_live.store(S, std::memory_order_release);
    st_hook_attach();
    if (edited || late) {
        logf("face shape: bound to skeleton %p - %d head bones steered, %d of the list not on this body%s", reinterpret_cast<void*>(S->skel), S->n, missing,
             late ? " (on a later try)" : "");
        if (late)
            logf("face shape: bound %.1f s after the first unsuccessful try", g_now - g_fs_fail_since);
        g_fs_proof_at = g_now + 1.0;
        g_fs_proof_hits = g_fs_hits.load();
    }
}
// ---- the other bodies of a main character (see FsXtra) ----
bool fs_vals_any(const float* v)
{
    for (int c = 0; c < FS_N; ++c)
        if (FS_CTLS[c].mesh < 0 && !FS_CTLS[c].toggle && v[c] != 0)
            return true;
    return false;
}
// Asked by the scan (creator.inc fs_copies_scan) for every such body it sees, each time it sees it. Game thread.
void fs_x_want(uintptr_t ped, uint32_t who, const float* v)
{
    if (!ped)
        return;
    FsXtra* free_x = nullptr;
    for (auto& x : g_fs_x) {
        if (x.ped == ped) {
            if (x.who != who || memcmp(x.v, v, sizeof x.v) != 0)
                memcpy(x.v, v, sizeof x.v), x.who = who, x.dirty = true;
            x.want_at = g_now;
            return;
        }
        if (!x.ped && !free_x && g_now >= x.free_at && !x.live.load())
            free_x = &x;
    }
    if (!free_x)
        return;
    FsXtra& x = *free_x;
    x.ped = ped, x.who = who, x.want_at = g_now, x.next_bind = 0, x.dirty = true, x.said_fail = false, x.said_skel = 0, x.proof_at = 0, x.missing = 0, x.partial_since = 0;
    memcpy(x.v, v, sizeof x.v);
    int n = 0;
    for (int i = 0; i < FS_XN; ++i)
        if (g_fs_x[i].ped || g_fs_x[i].live.load())
            n = i + 1;
    g_fs_xn.store(std::max(n, g_fs_xn.load()), std::memory_order_release);
}
const char* fs_who_name(uint32_t who);  // creator.inc
bool gt_ped_live(uintptr_t ped);  // dressgate.inc: a person in the game's ped pool right now
void fs_x_tick()
{
    int n = 0;
    for (int i = 0; i < FS_XN; ++i) {
        FsXtra& x = g_fs_x[i];
        // gone (or no longer such a body); a body deleted (a cutscene's end, the test body) is let go at once: its
        // skeleton is never read or bound again, and a set left on freed memory could steer the next one made there
        if (x.ped && (g_now - x.want_at > 1.5 || g_bs_on || !gt_ped_live(x.ped))) {
            if (x.live.load())
                logf("face shape: %s's other body (ped %p) let go", fs_who_name(x.who), reinterpret_cast<void*>(x.ped));
            x.live.store(nullptr, std::memory_order_release);
            x.ped = 0, x.free_at = g_now + 0.5;  // a pose still running on its set is over by then
        }
        if (!x.ped) {
            if (x.live.load())
                n = i + 1;
            continue;
        }
        n = i + 1;
        FsSet* live = x.live.load();
        const teethfit::Fit* xteeth = fs_teeth_auto(x.v) ? tf_fit_for(x.who) : nullptr;  // head_bones: Auto of the Teeth group
        if (xteeth && x.tf_gen != g_tf_gen)
            x.tf_gen = g_tf_gen, x.dirty = true;
        if ((!fs_vals_any(x.v) && !xteeth) || g_fs_x_test_off) {  // nothing of the bone sliders for this one: the game's own values
            if (live)
                x.live.store(nullptr, std::memory_order_release);
            x.dirty = g_fs_x_test_off, x.said_skel = 0;  // (the A/B test: bound again when switched back)
            continue;
        }
        // With no binding or proof due, a retry is the only use of the skeleton.
        // Keep actor lifetime and reset checks above this point on every tick.
        if (!live && x.proof_at <= 0 && (g_now < x.next_bind || g_now - x.want_at >= 0.75))
            continue;
        // Pose callbacks still verify the complete slot map every time.
        // Avoid opening an unchanged extra skeleton on every script tick.
        if(live && !x.dirty && g_now>=x.inspected && g_now-x.inspected<.1 &&
           !(x.proof_at>0 && g_now>=x.proof_at))continue;
        x.inspected=g_now;
        StSkel s;
        if (!st_open(x.ped, s))
            continue;
        // (a partial bind - part of the list not on the body yet: once a second for 60 s, as for the played body)
        const bool partial = live && live->skel == s.obj && x.partial_since > 0 && g_now - x.partial_since < 60;
        const bool need = x.dirty || !live || !fs_current(*live,s) || partial;
        // (bound only to a body seen in the last look (each 0.5 s): a new person made in a deleted one's place is not it)
        if (need && g_now >= x.next_bind && g_now - x.want_at < 0.75) {
            x.next_bind = g_now + 1.0;
            FsSet* S = live == &x.sets[0] ? &x.sets[1] : &x.sets[0];
            int missing = 0;
            const int r = fs_bind_set(x.ped, x.v, false, S, live && live->skel == s.obj ? live : nullptr, &missing, xteeth);
            if (r) {
                if (!x.said_fail) {
                    x.said_fail = true;
                    logf("face shape: %s's other body (ped %p) has %s yet - tried again each second", fs_who_name(x.who), reinterpret_cast<void*>(x.ped),
                         r == 4 ? "no face bones in its skeleton (a far body's low detail)" : "no posed head");
                }
                if (live && live->skel != s.obj)
                    x.live.store(nullptr, std::memory_order_release);  // the old skeleton's set: not this body's any more
                continue;
            }
            const bool same_skel = live && live->skel == S->skel;
            if (same_skel && !x.dirty && x.partial_since > 0 && missing > x.missing)
                continue;  // fewer than the partial set already steered: that set stays
            if (same_skel && x.partial_since > 0 && missing != x.missing)
                logf("face shape: %s's other body (ped %p) - %s (%d steered, %d of the list not on it; %.1f s after the partial bind)", fs_who_name(x.who),
                     reinterpret_cast<void*>(x.ped), missing ? "more of the face bones bound" : "all face bones bound now", S->n, missing, g_now - x.partial_since);
            x.partial_since = !missing ? 0 : same_skel && x.partial_since > 0 ? x.partial_since : g_now;
            x.missing = missing;
            x.dirty = false;
            x.live.store(S, std::memory_order_release);
            if (!st_hook_install().empty())
                continue;
            st_hook_attach();
            if (x.said_skel != S->skel) {
                x.said_skel = S->skel;
                logf("face shape: %s's other body (ped %p) - bound to skeleton %p, %d head bones steered, %d of the list not on this body", fs_who_name(x.who),
                     reinterpret_cast<void*>(x.ped), reinterpret_cast<void*>(S->skel), S->n, missing);
                x.proof_at = g_now + 1.0;
                x.proof_hits = x.hits.load();
            }
        }
        if (x.proof_at > 0 && g_now >= x.proof_at) {
            x.proof_at = 0;
            std::string t;
            if (const FsSet* L = x.live.load())
                for (int k = 0; k < L->n && t.size() < 900; ++k) {
                    const FsEnt& e = L->e[k];
                    if (e.s[0] == 1 && e.s[1] == 1 && e.s[2] == 1 && e.t[0] == 0 && e.t[1] == 0 && e.t[2] == 0)
                        continue;
                    float now[12] = {};
                    uintptr_t buf = 0;
                    if (rd(L->skel, buf) && buf)
                        safe_read(buf + size_t(e.slot) * 48, now, 48);
                    char b[160];
                    snprintf(b, sizeof b, " [bone %d: game's size %.3f %.3f %.3f -> in the skeleton now %.3f %.3f %.3f]", e.bone, e.bs[0], e.bs[1], e.bs[2], now[8], now[9], now[10]);
                    t += b;
                }
            logf("face shape: %s's other body (ped %p): %u pose passes in the last second;%s", fs_who_name(x.who), reinterpret_cast<void*>(x.ped), x.hits.load() - x.proof_hits,
                 t.c_str());
        }
    }
    g_fs_xn.store(n, std::memory_order_release);
}
void fs_x_off()  // all other bodies back at the game's own values (before this DLL is swapped, a fault)
{
    for (auto& x : g_fs_x) {
        x.live.store(nullptr, std::memory_order_release);
        x.ped = 0;
    }
}
void fs_tick(FsSharedHead shared = nullptr)
{
    // The pose hook runs separately. A skipped tick alone leaves it steering
    // the previous skeleton throughout a body swap.
    if (g_bs_on || (g_subj.on && g_subj.cross)) {
        if (g_fs_live.load()) {
            g_fs_live.store(nullptr, std::memory_order_release);  // the game writes its own values again on the next pose
            g_fs_dirty = true;                                    // bound again once his own body is the one worked on
        }
        return;
    }
    fs_mesh_tick(shared);
    tf_tick();  // head_bones: the teeth into the mouth of the head worn (teeth_fit_game.inc; it sets g_fs_dirty when that moves)
    static uintptr_t last_skel = 0;
    static double next_look = 0;
    FsSet* live = g_fs_live.load();
    if (!fs_any() && !live)
        return;
    bool again = g_fs_dirty;
    if (g_now >= next_look) {  // another body (a look change, a load): bind again
        next_look = g_now + 1.0;
        StSkel s;
        if (st_open(player_ptr(), s) && (s.obj != last_skel || (live && !fs_current(*live,s)))) {
            last_skel = s.obj;
            again = true;
        }
        if (g_fs_failed)  // retry a pending reset too: a live set can still carry the old values
            again = true;
        if (!g_fs_failed && g_fs_partial_since > 0 && fs_any()) {  // a partial bind: once a second for 60 s
            static double next_partial = 0;
            if (g_now - g_fs_partial_since < 60)
                again = true;
            else if (live && live->pending) {
                // A face can stream into previously absent slots with the
                // same skeleton and counts. fs_current only sees bound slots.
                if (g_now >= next_partial) {
                    again = true;
                    next_partial = g_now + 5.0;
                }
            } else {
                logf("face shape: still %d of the list not on this body after 60 s - kept as it is", g_fs_missing);
                g_fs_partial_since = 0;
            }
        }
    }
    if (again) {
        const bool edited = g_fs_dirty;
        g_fs_dirty = false;
        fs_bind(edited);
    }
    if (g_fs_proof_at > 0 && g_now >= g_fs_proof_at) {
        g_fs_proof_at = 0;
        live = g_fs_live.load();
        std::string t;
        if (live)
            for (int i = 0; i < live->n; ++i) {
                const FsEnt& e = live->e[i];
                if (e.t[0] == 0 && e.t[1] == 0 && e.t[2] == 0 && e.s[0] == 1 && e.s[1] == 1 && e.s[2] == 1)
                    continue;
                float now[12] = {};
                uintptr_t buf = 0;
                if (rd(live->skel, buf) && buf)
                    safe_read(buf + size_t(e.slot) * 48, now, 48);
                char b[220];
                snprintf(b, sizeof b, " [bone %d: game's place %.4f %.4f %.4f size %.3f %.3f %.3f -> in the skeleton now %.4f %.4f %.4f size %.3f %.3f %.3f]", e.bone, e.bt[0], e.bt[1],
                         e.bt[2], e.bs[0], e.bs[1], e.bs[2], now[4], now[5], now[6], now[8], now[9], now[10]);
                t += b;
            }
        logf("face shape: %u pose passes in the last second;%s", g_fs_hits.load() - g_fs_proof_hits, t.empty() ? " nothing off the game's own values" : t.c_str());
    }
}
// Before this DLL is swapped: the game's own values go back in (a bone the game does not write each frame would keep ours).
void fs_shutdown()
{
    bool any = false;
    auto calm = [&](FsSet* S) {
        if (!S)
            return;
        any = true;
        for (int i = 0; i < S->n; ++i)
            for (int k = 0; k < 3; ++k)
                S->e[i].t[k] = 0, S->e[i].s[k] = 1;
    };
    calm(g_fs_live.load());
    for (auto& x : g_fs_x)
        calm(x.live.load());
    if (!any)
        return;
    Sleep(80);
    g_fs_live.store(nullptr, std::memory_order_release);
    fs_x_off();
    g_fs_xn.store(0, std::memory_order_release);
    Sleep(20);
}
int fs_find(const std::string& key)
{
    for (int c = 0; c < FS_N; ++c)
        if (key == FS_CTLS[c].key)
            return c;
    return -1;
}
void fs_fault()  // an offset went wrong inside the game's pose: all of them off (the other bodies' too)
{
    g_fs_live.store(nullptr, std::memory_order_release);
    for (auto& x : g_fs_x)
        x.live.store(nullptr, std::memory_order_release);
}
