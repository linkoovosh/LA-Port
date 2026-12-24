// ------------------------------------------------------------------------------------------------
// Modmee clothes fit: the clothes are adjusted to the body, not the body to the clothes. A garment hangs
// on bones of its own (GM_...), set in rings around the chest, waist, hips, legs and shoulders. Each time
// the game poses the skeleton, those bones are moved outward (or inward) from the body bone they hang on,
// by so many centimetres per region. The offset goes on top of the game's own value. 0 = the game's fit.
// Each story actor owns its held pose across swaps. The editor has its own binding.
// ------------------------------------------------------------------------------------------------
struct CfCtl {
    const char *key, *label;
    float lo;  // centimetres; the build rows only go up from the character's own (never narrower or shorter)
};
const CfCtl CF_CTLS[] = {
    {"chest", "Clothes at the chest", -6.f}, {"waist", "Clothes at the waist", -6.f}, {"hips", "Clothes at the hips", -6.f},
    {"legs", "Clothes at the legs", -6.f},   {"shoulders", "Clothes at the shoulders and neck", -6.f}, {"bust", "Bust of the clothes", -6.f},
    // build: body bones moved along their own line, so the body and what is worn on it move together
    {"shoulderw", "Shoulder width (each side)", 0.f}, {"arms", "Arm length", 0.f},
};
constexpr int CF_AXIAL = 6;  // groups from here on move along the bone, not outward from it
constexpr int CF_N = static_cast<int>(std::size(CF_CTLS));
constexpr float FIT_LO = -6.f, FIT_HI = 10.f;  // centimetres
float g_cf_v[CF_N] = {};
bool g_cf_dirty = true;
namespace finish = modmee::finish;
finish::Settings g_finish;
bool g_finish_allowed = false;
struct CfBone {
    const char* name;
    int grp;
    int field = -1; // body scale, separate from garment translation
};
const CfBone CF_BONES[] = {
    {"gm_bra_c_spine4_c", 5},
    {"gm_bra_l_breast01_c", 5},
    {"gm_bra_l_breast02_c", 5},
    {"gm_bra_l_breast02_i", 5},
    {"gm_bra_l_breast02_o", 5},
    {"gm_bra_l_breast03_c", 5},
    {"gm_bra_l_breast03_i", 5},
    {"gm_bra_l_breast03_o", 5},
    {"gm_bra_l_breast04_c", 5},
    {"gm_bra_l_breast04_i", 5},
    {"gm_bra_l_strap01_c", 5},
    {"gm_bra_r_breast01_c", 5},
    {"gm_bra_r_breast02_c", 5},
    {"gm_bra_r_breast02_i", 5},
    {"gm_bra_r_breast02_o", 5},
    {"gm_bra_r_breast03_c", 5},
    {"gm_bra_r_breast03_i", 5},
    {"gm_bra_r_breast03_o", 5},
    {"gm_bra_r_breast04_c", 5},
    {"gm_bra_r_breast04_i", 5},
    {"gm_bra_r_strap01_c", 5},
    {"gm_l01_c_pelvis_cb", 2},
    {"gm_l01_c_pelvis_cf", 2},
    {"gm_l01_c_pelvis_cm", 2},
    {"gm_l01_c_pelvis_l", 2},
    {"gm_l01_c_pelvis_lb", 2},
    {"gm_l01_c_pelvis_lf", 2},
    {"gm_l01_c_pelvis_r", 2},
    {"gm_l01_c_pelvis_rb", 2},
    {"gm_l01_c_pelvis_rf", 2},
    {"gm_l01_c_spine0_cb", 1},
    {"gm_l01_c_spine0_cf", 1},
    {"gm_l01_c_spine0_l", 1},
    {"gm_l01_c_spine0_lb", 1},
    {"gm_l01_c_spine0_lf", 1},
    {"gm_l01_c_spine0_r", 1},
    {"gm_l01_c_spine0_rb", 1},
    {"gm_l01_c_spine0_rf", 1},
    {"gm_l01_c_spine1_cb", 1},
    {"gm_l01_c_spine1_cf", 1},
    {"gm_l01_c_spine1_l", 1},
    {"gm_l01_c_spine1_lb", 1},
    {"gm_l01_c_spine1_lf", 1},
    {"gm_l01_c_spine1_r", 1},
    {"gm_l01_c_spine1_rb", 1},
    {"gm_l01_c_spine1_rf", 1},
    {"gm_l01_l_knee_cb", 3},
    {"gm_l01_l_knee_cf", 3},
    {"gm_l01_l_knee_i", 3},
    {"gm_l01_l_knee_o", 3},
    {"gm_l01_l_thigh01_cb", 3},
    {"gm_l01_l_thigh01_cf", 3},
    {"gm_l01_l_thigh01_i", 3},
    {"gm_l01_l_thigh01_o", 3},
    {"gm_l01_l_thigh02_cb", 3},
    {"gm_l01_l_thigh02_cf", 3},
    {"gm_l01_l_thigh02_i", 3},
    {"gm_l01_l_thigh02_o", 3},
    {"gm_l01_l_thighbutt_cb", 2},
    {"gm_l01_r_knee_cb", 3},
    {"gm_l01_r_knee_cf", 3},
    {"gm_l01_r_knee_i", 3},
    {"gm_l01_r_knee_o", 3},
    {"gm_l01_r_thigh01_cb", 3},
    {"gm_l01_r_thigh01_cf", 3},
    {"gm_l01_r_thigh01_i", 3},
    {"gm_l01_r_thigh01_o", 3},
    {"gm_l01_r_thigh02_cb", 3},
    {"gm_l01_r_thigh02_cf", 3},
    {"gm_l01_r_thigh02_i", 3},
    {"gm_l01_r_thigh02_o", 3},
    {"gm_l01_r_thighbutt_cb", 2},
    {"gm_u01_c_neck1_cb", 4},
    {"gm_u01_c_neck1_cf", 4},
    {"gm_u01_c_neck1_lb", 4},
    {"gm_u01_c_neck1_lf", 4},
    {"gm_u01_c_neck1_rb", 4},
    {"gm_u01_c_neck1_rf", 4},
    {"gm_u01_c_pelvis_cb", 2},
    {"gm_u01_c_pelvis_cf", 2},
    {"gm_u01_c_pelvis_l", 2},
    {"gm_u01_c_pelvis_lb", 2},
    {"gm_u01_c_pelvis_lf", 2},
    {"gm_u01_c_pelvis_r", 2},
    {"gm_u01_c_pelvis_rb", 2},
    {"gm_u01_c_pelvis_rf", 2},
    {"gm_u01_c_spine0_cb", 1},
    {"gm_u01_c_spine0_cf", 1},
    {"gm_u01_c_spine0_l", 1},
    {"gm_u01_c_spine0_lb", 1},
    {"gm_u01_c_spine0_lf", 1},
    {"gm_u01_c_spine0_r", 1},
    {"gm_u01_c_spine0_rb", 1},
    {"gm_u01_c_spine0_rf", 1},
    {"gm_u01_c_spine1_cb", 1},
    {"gm_u01_c_spine1_cf", 1},
    {"gm_u01_c_spine1_l", 1},
    {"gm_u01_c_spine1_lb", 1},
    {"gm_u01_c_spine1_lf", 1},
    {"gm_u01_c_spine1_r", 1},
    {"gm_u01_c_spine1_rb", 1},
    {"gm_u01_c_spine1_rf", 1},
    {"gm_u01_c_spine3_cb", 0},
    {"gm_u01_c_spine3_cf", 0},
    {"gm_u01_c_spine3_l", 0},
    {"gm_u01_c_spine3_lb", 0},
    {"gm_u01_c_spine3_lf", 0},
    {"gm_u01_c_spine3_r", 0},
    {"gm_u01_c_spine3_rb", 0},
    {"gm_u01_c_spine3_rf", 0},
    {"gm_u01_c_spine4_cb", 0},
    {"gm_u01_c_spine4_cf", 0},
    {"gm_u01_c_spine4_lb", 0},
    {"gm_u01_c_spine4_lf", 0},
    {"gm_u01_c_spine4_rb", 0},
    {"gm_u01_c_spine4_rf", 0},
    {"gm_u01_c_spine5_cb", 0},
    {"gm_u01_c_spine5_cf", 0},
    {"gm_u01_c_spine5_lb", 0},
    {"gm_u01_c_spine5_lf", 0},
    {"gm_u01_c_spine5_rb", 0},
    {"gm_u01_c_spine5_rf", 0},
    {"gm_u01_c_thigh01_cb", 3},
    {"gm_u01_c_thigh01_cf", 3},
    {"gm_u01_c_trap", 4},
    {"gm_u01_l_armpit", 0},
    {"gm_u01_l_delt_b", 4},
    {"gm_u01_l_delt_f", 4},
    {"gm_u01_l_delt_o", 4},
    {"gm_u01_l_thigh01_cb", 3},
    {"gm_u01_l_thigh01_cf", 3},
    {"gm_u01_l_thigh01_o", 3},
    {"gm_u01_l_trap", 4},
    {"gm_u01_r_armpit", 0},
    {"gm_u01_r_delt_b", 4},
    {"gm_u01_r_delt_f", 4},
    {"gm_u01_r_delt_o", 4},
    {"gm_u01_r_thigh01_cb", 3},
    {"gm_u01_r_thigh01_cf", 3},
    {"gm_u01_r_thigh01_o", 3},
    {"gm_u01_r_trap", 4},
    {"gm_l01_l_calf01_cb", 3},
    {"gm_l01_l_calf01_cf", 3},
    {"gm_l01_l_calf01_i", 3},
    {"gm_l01_l_calf01_o", 3},
    {"gm_l01_l_calf02_cb", 3},
    {"gm_l01_l_calf02_cf", 3},
    {"gm_l01_l_calf02_i", 3},
    {"gm_l01_l_calf02_o", 3},
    {"gm_l01_r_calf01_cb", 3},
    {"gm_l01_r_calf01_cf", 3},
    {"gm_l01_r_calf01_i", 3},
    {"gm_l01_r_calf01_o", 3},
    {"gm_l01_r_calf02_cb", 3},
    {"gm_l01_r_calf02_cf", 3},
    {"gm_l01_r_calf02_i", 3},
    {"gm_l01_r_calf02_o", 3},
    {"bm_stomach", -1, finish::Waist},
    {"bm_stomachupper", -1, finish::Waist},
    {"bm_stomach_low", -1, finish::Waist},
    {"bm_l_butt", -1, finish::HipL},
    {"bm_r_butt", -1, finish::HipR},
    {"bm_l_thigh", -1, finish::ThighL},
    {"bm_r_thigh", -1, finish::ThighR},
    {"bm_l_calf", -1, finish::CalfL},
    {"bm_r_calf", -1, finish::CalfR},
    {"bm_l_breast", -1, finish::ChestL},
    {"bm_r_breast", -1, finish::ChestR},
    {"skel_l_upperarm", 6},
    {"skel_r_upperarm", 6},
    {"skel_l_forearm", 7},
    {"skel_r_forearm", 7},
    {"skel_l_hand", 7},
    {"skel_r_hand", 7}
};
struct CfEnt {
    int slot = -1, grp = 0, pslot = -1, fol = -1;  // fol: the jiggle spring this bone goes along with, fw: how much of it
    int bone = -1, parent = -1;
    float extra = 0;
    float fw = 0;
    float bt[3] = {}, lt[3] = {};
    bool seen = false, release = false;
};
struct CfIdentity {
    uintptr_t actor=0;
    uint64_t lo=0, hi=0;
    uint32_t load=0, owner=0;
    uintptr_t pool=0, storage=0, slots=0;
    uint32_t state=0, index=0, stride=0;
    uint64_t model=0;
    bool (*current)(const CfIdentity&)=nullptr;
    bool operator==(const CfIdentity&) const = default;
};
struct CfSet {
    CfIdentity key{};
    uintptr_t map=0;
    uintptr_t skel = 0;
    uintptr_t actor = 0;
    int n = 0, slots = 0, count = 0;
    bool retire = false;
    float off[CF_N] = {};  // metres
    CfEnt e[std::size(CF_BONES)];
};
struct CfTrack {
    CfSet sets[2];
    std::atomic<CfSet*> live{nullptr};
    std::atomic<bool> enabled{false};
    std::atomic_flag busy{};
    // Script-only cache. Never read the mutable pose history without busy.
    finish::Settings shape;
    bool primary=false;
    double retry=0;
    float own[CF_N] = {};  // LinkoArts (fork): another player's body: its own centimetres
    bool moved() const { return std::any_of(own, own+CF_N, [](float v){return v!=0;}); }
};
CfTrack g_cf_tracks[3]; // preview/legacy, Lucia and Jason
void ed_shape_pose(uintptr_t skel);  // edshape.inc (LinkoArts' fork): other players' bodies
void ed_shape_fault();
auto& g_cf_live=g_cf_tracks[0].live;
std::atomic<uint32_t> g_cf_hits{0}, g_cf_wrote{0};
void cf_pause() {
    for(auto& t:g_cf_tracks) t.enabled.store(false);
}
void cf_fault() {
    cf_pause();
    for(auto& t:g_cf_tracks) t.live.store(nullptr);
    ed_shape_fault();
}
// Which jiggle spring a garment bone lies over: 0/1 left/right breast, 2/3 left/right butt; -1 none.
int cf_follow(const char* n, float& w)
{
    const std::string s = n;
    auto has = [&](const char* k) { return s.find(k) != std::string::npos; };
    w = 1.f;
    if (has("gm_bra_l_"))
        return 0;
    if (has("gm_bra_r_"))
        return 1;
    if (has("thighbutt"))
        return has("_l_thighbutt") ? 2 : 3;
    w = 0.6f;
    if (has("spine4_lf") || has("spine5_lf"))
        return 0;
    if (has("spine4_rf") || has("spine5_rf"))
        return 1;
    if (has("pelvis_lb") || has("gm_u01_l_thigh01_cb") || has("gm_l01_l_thigh01_cb"))
        return 2;
    if (has("pelvis_rb") || has("gm_u01_r_thigh01_cb") || has("gm_l01_r_thigh01_cb"))
        return 3;
    return -1;
}
bool cf_need()
{
    for (float v : g_cf_v)
        if (v != 0)
            return true;
    return jg_any() || (g_finish_allowed && g_finish.scaled());
}
// Wardrobe swaps can reuse a skeleton with the same slot count. Check
// the whole binding, including spring parents, before touching any slot.
bool cf_mapping(const CfSet& set, int count, const int16_t* map)
{
    if (count != set.count || count <= 0 || count > 4096 || !map) return false;
    for (int i = 0; i < set.n; ++i) {
        const auto& e = set.e[i];
        if (e.bone < 0 || e.bone >= count || map[e.bone] != e.slot ||
            (e.fol >= 0 && (e.parent < 0 || e.parent >= count || map[e.parent] != e.pslot))) return false;
    }
    return true;
}
// Called by the pose hook on whatever thread posed this skeleton.
void cf_write(CfTrack& track,uintptr_t skel)
{
    CfSet* S = track.live.load(std::memory_order_acquire);
    if (!track.enabled.load() || !S || S->skel != skel || (S->key.current && !S->key.current(S->key)))
        return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots || S->map!=buf+size_t(2*n+1)*48 || !cf_mapping(*S, *reinterpret_cast<int32_t*>(skel + 0x1D4),
            reinterpret_cast<const int16_t*>(buf + size_t(2*n + 1)*48)))
        return;
    uint32_t wrote = 0;
    const JgSet* J = g_jg_live.load(std::memory_order_acquire);
    const bool swing = J && J->skel == skel;  // g_jg_out is of this pass
    for (int i = 0; i < S->n; ++i) {
        CfEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n)
            continue;
        float* local = reinterpret_cast<float*>(buf + static_cast<size_t>(e.slot) * 48);
        if (e.grp < 0) {
            // Scale the body helpers, never the articulated joints. Preserve bone
            // length along X and recover held axes before applying a fresh pose.
            float* scale=local+8;
            if (e.release) {
                if (e.seen) for (int a=1;a<=2;++a)
                    if (scale[a]==e.lt[a]) { scale[a]=e.bt[a]; ++wrote; }
                e.seen=false;
                continue;
            }
            if (!pose_base(e.seen,scale,e.lt,e.bt,3)) continue;
            if (e.bt[1]<=0 || e.bt[2]<=0 || e.bt[1]>8 || e.bt[2]>8) continue;
            for (int a=1;a<=2;++a) scale[a]=e.bt[a]*e.extra;
            memcpy(e.lt,scale,sizeof e.lt);
            e.seen=true;
            ++wrote;
            continue;
        }
        if (e.release) {
            // A held preview pose can still contain the previous slider output.
            // Restore only a complete match, once. Never overwrite new animation.
            if (e.seen && !memcmp(local + 4, e.lt, sizeof e.lt)) {
                memcpy(local + 4, e.bt, sizeof e.bt);
                ++wrote;
            }
            e.seen = false;
            continue;
        }
        float jl[3] = {0, 0, 0};  // the swing of the body under this bone, in the bone's own parent space
        if (swing && e.fol >= 0 && e.pslot >= 0 && e.pslot < n) {
            const float* P = reinterpret_cast<const float*>(buf + static_cast<size_t>(n + 1 + e.pslot) * 48);
            const float qc[4] = {-P[0], -P[1], -P[2], P[3]};
            const float wo[3] = {g_jg_out[e.fol][0] * e.fw, g_jg_out[e.fol][1] * e.fw, g_jg_out[e.fol][2] * e.fw};
            st_qrot(qc, wo, jl);
            for (int a = 0; a < 3; ++a)
                jl[a] = std::fabs(P[8 + a]) > 1e-3f ? jl[a] / P[8 + a] : 0.f;
            if (!std::isfinite(jl[0] + jl[1] + jl[2]))
                jl[0] = jl[1] = jl[2] = 0;
        }
        float* d = local;
        if (!pose_base(e.seen, d + 4, e.lt, e.bt, 3))
            continue;
        if (e.grp >= CF_AXIAL) {  // longer along its own line; the arm length is shared by upper arm and forearm
            const float al = std::sqrt(e.bt[0] * e.bt[0] + e.bt[1] * e.bt[1] + e.bt[2] * e.bt[2]);
            const float ao = std::max(0.f, S->off[e.grp]) * (e.grp == CF_AXIAL + 1 ? 0.5f : 1.f);
            if (!std::isfinite(al) || al < 0.01f)
                continue;
            const float k = 1.f + ao / al;
            const float at[3] = {e.bt[0] * k, e.bt[1] * k, e.bt[2] * k};
            d[4] = at[0], d[5] = at[1], d[6] = at[2];
            memcpy(e.lt, at, 12);
            e.seen = true;
            ++wrote;
            continue;
        }
        // outward: away from the body bone's own line (its x axis runs along the bone)
        const float len = std::sqrt(e.bt[1] * e.bt[1] + e.bt[2] * e.bt[2]);
        if (!std::isfinite(len))
            continue;
        float o = len < 0.01f ? 0.f : S->off[e.grp]+e.extra;
        if (o < -len * 0.8f)
            o = -len * 0.8f;  // never through the bone
        const float ul = len < 0.01f ? 1.f : len;
        const float nt[3] = {e.bt[0] + jl[0], e.bt[1] + e.bt[1] / ul * o + jl[1], e.bt[2] + e.bt[2] / ul * o + jl[2]};
        d[4] = nt[0], d[5] = nt[1], d[6] = nt[2];
        memcpy(e.lt, nt, 12);
        e.seen = true;
        ++wrote;
    }
    if (wrote)
        reinterpret_cast<void (*)(uintptr_t)>(g_base + S_SKEL_UPDATE.rva)(skel);
    g_cf_wrote.store(wrote, std::memory_order_relaxed);
    g_cf_hits.fetch_add(1, std::memory_order_relaxed);
    if (S->retire) track.live.compare_exchange_strong(S, nullptr);
}
void cf_pose(uintptr_t skel)
{
    for(auto& t:g_cf_tracks) {
        if(!t.enabled.load() || t.busy.test_and_set(std::memory_order_acquire)) continue;
#ifdef _MSC_VER
        __try { cf_write(t,skel); }
        __finally { t.busy.clear(std::memory_order_release); }
#else
        cf_write(t,skel);
        t.busy.clear(std::memory_order_release);
#endif
    }
    ed_shape_pose(skel);
}
bool cf_any()
{
    for (float v : g_cf_v)
        if (v != 0)
            return true;
    return false;
}
double g_cf_proof_at = 0;
uint32_t g_cf_proof_hits = 0;
void cf_build(CfTrack& track,const CfIdentity& key,StSkel& s,const finish::Settings& shape,bool primary,bool say)
{
    CfSet* live=track.live.load();
    const bool need=primary ? cf_need() : shape.scaled() || track.moved();
    if (!need && !live) return;
    const uintptr_t pp=key.actor;
    CfSet* S=live==&track.sets[0] ? &track.sets[1] : &track.sets[0];
    *S={};
    S->key=key;
    S->map=s.slot_tab();
    S->actor = pp, S->skel = s.obj, S->slots = s.n, S->count = int(s.count);
    const float* own = primary ? g_cf_v : track.own;
    for(int c=0;c<CF_N;++c)
        S->off[c] = std::isfinite(own[c]) ? std::clamp(own[c], CF_CTLS[c].lo, FIT_HI) * 0.01f : 0.f;
    const bool reuse=live && live->key==key && live->map==S->map && live->skel==S->skel &&
        live->count==S->count && live->slots==S->slots;
    bool taken[2048] = {};
    int per[CF_N] = {};
    int followers = 0;
    for (const CfBone& b : CF_BONES) {
        const bool scaling=b.field>=0;
        float extra=0;
        if (scaling) {
            if (shape.v[b.field]==100) continue;
            extra=float(shape.v[b.field])*.01f;
        } else if (shape.scaled()) extra=shape.offset(b.name,b.grp);
        float fw = 0;
        int fol = cf_follow(b.name, fw);
        if (fol >= 0 && (!primary || !jg_active(fol / 2)))
            fol = -1;
        if (!scaling && !extra && S->off[b.grp] == 0 && fol < 0)
            continue;
        const int bi = un_bone_idx(s.obj, st_bone_id(b.name));
        int16_t slot = -1, pslot = -1;
        if (bi < 0 || bi >= static_cast<int>(s.count) || !rd(s.slot_tab() + size_t(bi) * 2, slot) || slot < 0 || slot >= s.n)
            continue;
        const int pb = fol >= 0 ? fs_parent(s, bi) : -1;
        if (fol >= 0 && (pb < 0 || pb >= static_cast<int>(s.count) || !rd(s.slot_tab() + size_t(pb) * 2, pslot) || pslot < 0 || pslot >= s.n))
            fol = -1, pslot = -1;
        if (!scaling && !extra && S->off[b.grp] == 0 && fol < 0)
            continue;
        if (taken[slot]) return; // two named bones alias the same transform
        taken[slot] = true;
        CfEnt& e = S->e[S->n++];
        e.slot = slot, e.grp = b.grp, e.bone = bi;
        followers += fol >= 0;
        if (!scaling) ++per[b.grp];
        if (reuse)  // keep what is known about the game's own values
            for (int i = 0; i < live->n; ++i)
                if (live->e[i].slot == slot && live->e[i].bone == bi && live->e[i].grp == b.grp)
                    e = live->e[i];
        e.extra=extra;
        e.release = false;
        e.parent = pb, e.pslot = pslot, e.fol = fol, e.fw = fw;
    }
    if (reuse) {
        for (int i = 0; i < live->n && S->n < int(std::size(S->e)); ++i) {
            const auto& old = live->e[i];
            int16_t slot = -1;
            if (!old.seen || taken[old.slot] || !rd(s.slot_tab() + size_t(old.bone)*2, slot) || slot != old.slot) continue;
            auto& restore = S->e[S->n++];
            restore = old;
            restore.release = true;
            restore.fol = -1;
        }
    }
    S->retire = !need;
    if (!S->n) { if (!need) track.live.store(nullptr); return; }
    static int said_fol = -1;
    if (primary && followers != said_fol) {
        said_fol = followers;
        logf("clothes fit: %d garment bones go along with the bounce", followers);
    }

    if (const std::string why = st_hook_install(); !why.empty()) {
        static std::string said;  // it is asked for again every second: one line per reason
        if (say && said != why) {
            said = why;
            logf("clothes fit: cannot be applied - %s", why.c_str());
        }
        return;
    }
    st_hook_attach();
    track.shape=shape;
    track.primary=primary;
    track.retry=g_now+1;
    track.live.store(S,std::memory_order_release);
    track.enabled.store(true);
    if (say) {
        static double said_at = -10;
        if (g_now - said_at > 0.5)  // not on every step of a drag
            logf("clothes fit: bound to skeleton %p - %d bones (chest %d waist %d hips %d legs %d shoulders %d bust %d, build %d %d); cm: %.1f %.1f %.1f %.1f %.1f %.1f, build %.1f %.1f",
                 reinterpret_cast<void*>(s.obj), S->n, per[0], per[1], per[2], per[3], per[4], per[5], per[6], per[7], g_cf_v[0], g_cf_v[1], g_cf_v[2], g_cf_v[3],
                 g_cf_v[4], g_cf_v[5], g_cf_v[6], g_cf_v[7]);
        said_at = g_now;
        g_cf_proof_at = g_now + 2.0;
        g_cf_proof_hits = g_cf_hits.load();
    }
}
// Binding never races a pose. Contention drops this frame, never waits on a game thread.
void cf_sync(CfTrack& t,const CfIdentity& key,const finish::Settings& shape,bool primary,bool dirty,bool say=false)
{
    const bool need=primary ? cf_need() : shape.scaled() || t.moved();
    if(!key.actor || (!need && !t.live.load())) { t.enabled.store(false); return; }
    if(t.busy.test_and_set(std::memory_order_acquire)) { t.enabled.store(false); return; }
    struct Release { CfTrack& t; ~Release(){ t.busy.clear(std::memory_order_release); } } release{t};
    StSkel s;
    const bool active=t.enabled.exchange(false);
    if(!site_ok(S_BONE_ID_TO_IDX) || (key.current && !key.current(key)) || !st_open(key.actor,s)) return;
    auto* old=t.live.load();
    if(!dirty && active && old && old->key==key && t.primary==primary && old->skel==s.obj &&
       old->map==s.slot_tab() && old->slots==s.n && old->count==int(s.count) &&
       t.shape==shape && g_now<t.retry && g_now>=t.retry-1.) {
        t.enabled.store(true);
        return;
    }
    cf_build(t,key,s,shape,primary,say);
}
void cf_bind(bool say){
    cf_sync(g_cf_tracks[0],{player_ptr()},g_finish_allowed?g_finish:finish::Settings{},true,true,say);
}
void cf_frame(CfIdentity player,CfIdentity other,const finish::Settings& shape,bool blocked)
{
    g_cf_tracks[0].enabled.store(false);
    if(blocked || !player.actor || player.owner>1) { cf_pause();return; }
    auto& p=g_cf_tracks[1+player.owner];
    auto& c=g_cf_tracks[2-player.owner];
    if(!other.actor || other.actor==player.actor || other.owner==player.owner ||
       (player.lo==other.lo && player.hi==other.hi)) other={};
    if(!other.actor) c.enabled.store(false);
    else {
        StSkel a,b;
        if(!st_open(player.actor,a) || !st_open(other.actor,b) || a.obj==b.obj || a.slot_tab()==b.slot_tab()) {
            cf_pause();
            return;
        }
    }
    static bool springs[2]{};
    bool dirty=g_cf_dirty;
    for(int i=0;i<2;++i){
        const bool active=jg_active(i);
        if(active!=springs[i]) dirty=true;
        springs[i]=active;
    }
    cf_sync(p,player,g_finish_allowed?g_finish:finish::Settings{},true,dirty,g_cf_dirty);
    g_cf_dirty=false;
    if(other.actor)cf_sync(c,other,shape,false,false);
    const auto* a=p.live.load();
    const auto* b=c.live.load();
    if(a && b && p.enabled.load() && c.enabled.load() && (a->skel==b->skel || a->map==b->map))cf_pause();
}
void cf_tick()
{
    if (g_bs_on || g_load_now || (g_subj.on && g_subj.cross)) {  // the editor's stand-in is the body of the look's own person: her clothes fit as they are
        if (g_cf_live.load()) {
            g_cf_live.store(nullptr, std::memory_order_release);  // the game writes its own values again on the next pose
            g_cf_dirty = true;                                    // bound again once his own body is the one worked on
        }
        return;
    }
    static uintptr_t last_skel = 0;
    static double next_look = 0;
    CfSet* live = g_cf_live.load();
    static float jg_was[2] = {-1, -1};
    if (jg_was[0] != g_jg_v[0] || jg_was[1] != float(jg_active(1))) {  // the bounce was switched: other bones go along with it
        const bool edge = (jg_was[0] > 0) != (g_jg_v[0] > 0) || (jg_was[1] > 0) != jg_active(1);
        jg_was[0] = g_jg_v[0], jg_was[1] = float(jg_active(1));
        if (edge)
            last_skel = 0;
    }
    if (!cf_need() && !live && !g_cf_dirty)
        return;
    bool again = g_cf_dirty || (live && live->actor != player_ptr());
    if (g_now >= next_look) {  // another body or other clothes (the garment bones come and go with them): bind again
        next_look = g_now + 1.0;
        StSkel s;
        if (live && live->retire && !again) {
            cf_fault(); // no pose arrived during the reset
            return;
        }
        if (cf_need()) {
            int16_t map[4096];
            if (!st_open(player_ptr(), s) || !safe_read(s.slot_tab(), map, s.count * sizeof(*map))) {
                cf_fault();
                return;
            }
            if (!live || !live->n || s.obj != last_skel || s.obj != live->skel || s.n != live->slots ||
                !cf_mapping(*live, int(s.count), map))
                again = true;
            last_skel = s.obj;
        }
    }
    if (again) {
        const bool say = g_cf_dirty;
        g_cf_dirty = false;
        cf_bind(say);
    }
    if (g_cf_proof_at > 0 && g_now >= g_cf_proof_at) {
        g_cf_proof_at = 0;
        logf("clothes fit: %u pose passes in the last 2 seconds, %u garment bones written in the last one", g_cf_hits.load() - g_cf_proof_hits, g_cf_wrote.load());
    }
}
void cf_shutdown()
{
    cf_fault();
    Sleep(40);
}
