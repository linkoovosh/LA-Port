// edshape.inc - LinkoArts' fork of Modmee (GPL-3.0-or-later, like Modmee itself): what else of a look is seen on other
// players' bodies: the proportions, how clothes sit, the rear's height, wet skin, the walk. The command "peers" of
// editapi.inc brings them as lines of the look's own text ("finish1 ...", "fit waist 2.0", "jiggle rear_height 5.000",
// "wet 40", "walkstyle ..."); fit.inc moves the bones of each body as it does the played one's.
constexpr int ED_SHAPES = 16;  // bodies shaped at once, the first ones named
struct EdRear {  // the two bones of the rear, moved up or down by so many metres
    CfIdentity key{};
    uintptr_t skel = 0, map = 0;
    int slots = 0, count = 0;
    float up = 0;
    struct { int bone = -1, parent = -1, slot = -1, pslot = -1; float bt[3] = {}, lt[3] = {}; bool seen = false; } e[2];
};
struct EdShape {
    CfTrack t;
    EdRear rear;  // under t.busy
    std::atomic<uintptr_t> rear_of{0};
    double look_at = 0;
};
EdShape g_ed_shapes[ED_SHAPES];
void ed_rear_write(EdRear& r, uintptr_t skel)
{
    if (!r.up || r.skel != skel || !r.key.current || !r.key.current(r.key)) return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8), count = *reinterpret_cast<int32_t*>(skel + 0x1D4);
    if (!buf || n != r.slots || count != r.count || r.map != buf + size_t(2 * n + 1) * 48) return;
    const auto* map = reinterpret_cast<const int16_t*>(r.map);
    for (const auto& e : r.e)
        if (map[e.bone] != e.slot || map[e.parent] != e.pslot) return;
    const auto update = reinterpret_cast<void (*)(uintptr_t)>(g_base + S_SKEL_UPDATE.rva);
    update(skel);  // the parents' places of this pose
    bool wrote = false;
    for (auto& e : r.e) {
        float* d = reinterpret_cast<float*>(buf + size_t(e.slot) * 48) + 4;
        const float* P = reinterpret_cast<const float*>(buf + size_t(n + 1 + e.pslot) * 48);
        if (!pose_base(e.seen, d, e.lt, e.bt, 3)) continue;
        const float back[4] = {-P[0], -P[1], -P[2], P[3]}, off[3] = {0, 0, r.up};
        float at[3];
        st_qrot(back, off, at);
        for (int a = 0; a < 3; ++a) at[a] = e.bt[a] + (std::fabs(P[8 + a]) > 1e-3f ? at[a] / P[8 + a] : 0.f);
        if (!std::isfinite(at[0] + at[1] + at[2])) continue;
        memcpy(d, at, sizeof at);
        memcpy(e.lt, at, sizeof at);
        e.seen = wrote = true;
    }
    if (wrote) update(skel);
}
// The pose hook, on whatever thread posed this skeleton. Another skeleton never takes the lock: with many bodies about,
// one posed at the same moment would lose its shape for that picture.
void ed_shape_pose(uintptr_t skel)
{
    for (auto& s : g_ed_shapes) {
        const CfSet* set = s.t.live.load(std::memory_order_acquire);
        if (!s.t.enabled.load() && !s.rear_of.load()) continue;
        if ((!set || set->skel != skel) && s.rear_of.load() != skel) continue;
        if (s.t.busy.test_and_set(std::memory_order_acquire)) continue;
#ifdef _MSC_VER
        __try { cf_write(s.t, skel); if (s.rear_of.load() == skel) ed_rear_write(s.rear, skel); }
        __finally { s.t.busy.clear(std::memory_order_release); }
#else
        cf_write(s.t, skel);
        if (s.rear_of.load() == skel) ed_rear_write(s.rear, skel);
        s.t.busy.clear(std::memory_order_release);
#endif
    }
}
void ed_shape_fault()
{
    for (auto& s : g_ed_shapes) s.t.enabled.store(false), s.t.live.store(nullptr), s.rear_of.store(0);
}
// Which slots of the skeleton the two bones have; false: not on this body (yet), and nothing is moved: never one side only.
bool ed_rear_bind(EdShape& s, const CfIdentity& key, StSkel& at, float mm)
{
    if (mm && s.rear_of.load() == at.obj && s.rear.key == key && s.rear.map == at.slot_tab() && s.rear.count == int(at.count) &&
        s.rear.up == mm * 0.001f)
        return true;
    if (s.t.busy.test_and_set(std::memory_order_acquire)) return false;
    EdRear next;
    next.key = key, next.skel = at.obj, next.map = at.slot_tab(), next.slots = at.n, next.count = int(at.count), next.up = mm * 0.001f;
    bool good = mm != 0;
    for (int k = 0; k < 2 && good; ++k) {
        auto& e = next.e[k];
        int16_t slot = -1, pslot = -1;
        e.bone = un_bone_idx(at.obj, st_bone_id(k ? "bm_r_butt" : "bm_l_butt"));
        good = e.bone >= 0 && e.bone < int(at.count) && (e.parent = fs_parent(at, e.bone)) >= 0 && e.parent < int(at.count) &&
               rd(at.slot_tab() + size_t(e.bone) * 2, slot) && rd(at.slot_tab() + size_t(e.parent) * 2, pslot) &&
               slot >= 0 && slot < at.n && pslot >= 0 && pslot < at.n;
        e.slot = slot, e.pslot = pslot;
        if (good && s.rear.skel == next.skel && s.rear.e[k].slot == slot)  // what is known of the game's own value
            memcpy(e.bt, s.rear.e[k].bt, sizeof e.bt), memcpy(e.lt, s.rear.e[k].lt, sizeof e.lt), e.seen = s.rear.e[k].seen;
    }
    s.rear = next;
    s.rear_of.store(good ? at.obj : 0);
    s.t.busy.clear(std::memory_order_release);
    return good;
}
void ed_shape_off(EdShape& s)
{
    s.t.enabled.store(false), s.t.live.store(nullptr), s.rear_of.store(0);
}
// One body's shape, on the game's thread; `own`: CF_N centimetres.
void ed_shape_sync(EdShape& s, const CfIdentity& key, const finish::Settings& shape, const float* own, float rear_mm)
{
    const CfSet* live = s.t.live.load();
    if (live && !(live->key == key)) ed_shape_off(s);
    const bool other = memcmp(s.t.own, own, sizeof s.t.own) != 0;
    if (!other && s.t.shape == shape && g_now < s.look_at) return;
    s.look_at = g_now + 0.25;  // (a change of skeleton is seen by the writer itself: it waits for this)
    memcpy(s.t.own, own, sizeof s.t.own);
    cf_sync(s.t, key, shape, false, other);
    StSkel at;
    if ((rear_mm || s.rear_of.load()) && st_open(key.actor, at) && !ed_rear_bind(s, key, at, rear_mm) && !rear_mm) s.rear_of.store(0);
    if (s.rear_of.load() && st_hook_install().empty()) st_hook_attach();
}
