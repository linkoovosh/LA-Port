// ------------------------------------------------------------------------------------------------
// skin.inc - skin tone through the game's own skin shading.
// The skin shader shifts melanin / melanin blend / hemoglobin per body zone (0 head, 1 upper body, 2 lower body, 3, 4)
// from "overlay presets" and multiplies the painted skin by LUT(shifted chromophores) / LUT(base) - the same shading the
// game uses for blush. When a person's appearance is built, the game sorts its presets into the five zones (0x27BF6C0)
// and builds one layer stack per zone (0x10D5320) into the appearance (+0x220 .. +0x240).
// The game ships no layer that covers a whole zone evenly (every melanin layer has a mask), so:
//  - a block of our own records (preset -> layer ref -> layer -> material, copied from one of the game's own mode-4
//    presets, mask off, melanin delta set) lives outside this DLL and is entered in the game's preset table (0xA9D6368),
//    so the game's own look-up (0xECA500) finds it;
//  - a small permanent stub on the sorter (like the pose hook) adds our preset, at the chosen strength, to every
//    appearance the game builds for a model that has a tone;
//  - an appearance built before (at the start of the game, or while this DLL was being replaced) is built again here:
//    a person's entity +0x28 is their draw handler, handler +0x150 the appearance they show; what the game put in its
//    zones is read back from the built stacks, built again with ours added, and the new stacks are put in.
// A zone's stack takes at most three tint layers (the game's slots 12-14, 0x51EE7B0: the first three in the order the
// presets come, the rest are left out). Ours is one of them, so it goes in AHEAD of the game's own presets; were it last,
// a person whose own presets already bring three to the head and the upper body would keep the game's tone there and
// show ours on the legs only. An appearance the game built with ours left out of a zone is built again like the others.
// With ours in, a zone whose own presets bring three tint layers or more has one place too few, and which of the game's
// own gives way must not hang on the order its presets happen to come in: a tan that gives way on the head and the upper
// body but stays on the legs (which had a place to spare) leaves a line at the waist (issue #2). So in such a zone the
// tint-only presets change places among themselves before ours goes in: pigment (the tan) ahead of flush, within each the
// stronger ahead of the weaker - the weakest flush gives way. Zones where everything fits are not touched.
// The people of the models with a tone are looked at twice a second, so the tone stays on through new clothes, changes
// of detail and reloads. Who gets which tone: the played character's file (skin <percent>) and the saved records of
// people of the world (adults only, as every person edit).
// ------------------------------------------------------------------------------------------------

const Site S_SK_SORT{0x027BF6C0,
                     {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xec, 0x78, 0x07, 0x00, 0x00}};
const Site S_SK_FIND{0x00ECA500, {0x44, 0x8b, 0x05, 0x69, 0xbe, 0xb0, 0x09, 0x45, 0x85, 0xc0, 0x74, 0x29, 0x89, 0xc8, 0x31, 0xd2}};
const Site S_SK_ALLOC16{0x04F97130, {0xba, 0x10, 0x00, 0x00, 0x00, 0xe9, 0x36, 0x50, 0xe0, 0xff}};  // mov edx,16; jmp alloc(size, align)
constexpr uintptr_t RVA_SK_BUCKETS = 0x0A9D6368, RVA_SK_NBUCKETS = 0x0A9D6370, RVA_SK_COUNT = 0x0A9D6378, RVA_SK_RECORDS = 0x0A9D7548;
constexpr size_t SK_PRE = 0x58, SK_REF = 0x80, SK_LAY = 0x60, SK_MAT = 0xB0;
constexpr int SK_ZONES = 5;
constexpr int SK_KINDS = 2;      // 0 darker, 1 lighter
constexpr int SK_N = SK_ZONES * SK_KINDS;
constexpr int SK_SLOT = 13;      // the game's second mode-4 slot (12 = flush, 13 = pigment; group 12..14 holds 3 per zone)
constexpr float SK_DMEL = 0.5f;  // melanin shift at 100 %: 0.5 is the whole width of the shader's melanin axis
constexpr uint32_t SK_TEMPLATE = 0xA4EEE66A;  // a game preset: zone 0, one mode-4 layer in slot 12 (flush)

// ---- the permanent block (outside this DLL: survives core rebuilds) ----------------------------------------
constexpr uint64_t SK_BLOCK_MAGIC = 0x314B534545444F4DULL;  // "MODEESK1"
struct SkBlock {
    uint64_t magic;
    uint64_t size;
    uintptr_t rec_base;  // the game's record array base when our presets were placed
    uint32_t hash[SK_N];          // our preset names
    uint32_t lay_hash[SK_N], mat_hash[SK_N];
    uint32_t placed;              // 1 = records written
    uint32_t pad;
    uintptr_t pre[SK_N];          // where our preset records are (index-aligned to the game's array)
    alignas(16) uint8_t ref[SK_N][SK_REF];
    alignas(16) uint8_t lay[SK_N][SK_LAY];
    alignas(16) uint8_t mat[SK_N][SK_MAT];
    alignas(16) uint8_t area[1];  // preset records go here (placed at base + k * 0x58)
};
SkBlock* g_skb = nullptr;
SkBlock* g_warm = nullptr;
// Keep the original block layout across reloads. Tone and warmth travel together
// as one atomic value. A plain tone from an older save still means neutral warmth.
int sk_pair(int tone, int warmth) {
    return std::clamp(tone,-100,100) + 256*std::clamp(warmth,-100,100);
}
int sk_warm(int pair) {
    const int v=std::clamp(pair,-25700,25700);
    return (v+(v>=0?128:-128))/256;
}
int sk_tone(int pair) { return std::clamp(pair-sk_warm(pair)*256,-100,100); }

constexpr size_t SK_BLOCK_BYTES = 0x10000;

// ---- the sorter stub --------------------------------------------------------------------------------------
constexpr uint64_t SK_HOOK_MAGIC = 0x3148534545444F4DULL;  // "MODEESH1"
struct SkHook {
    uint64_t magic;
    uint64_t target;
    void* volatile cb;   // void (*)(uint64_t* regs), or null
    volatile LONG busy;  // threads inside the callback
    uint32_t installed;
    uint8_t saved[24];
    uint64_t tramp;  // address of tramp_code (the stub jumps through it)
    RUNTIME_FUNCTION rf;
    alignas(4) uint8_t unwind[16];
    uint8_t stub[0x60];
    uint8_t tramp_code[0x40];
};
SkHook* g_skh = nullptr;

// ---- the tone per model (written by the script thread, read on the game's build threads in the stub) ----------------
// A slot is filled pct first, then model; freed pct first, then model: a reader never pairs one model with another's pct.
constexpr int SK_WHO = 64;
struct SkWho {
    std::atomic<uint64_t> model{0};  // 64-bit model hash; 0 = free slot
    std::atomic<int> pct{0};         // -100..100: negative = lighter
    std::atomic<int> zones{0};       // bodysteal skin match: per-zone amounts on top (sk_zpack), filled before model too
};
SkWho g_sk_who[SK_WHO];
constexpr int SK_ZMASK = 0x17;  // zones we add to: 0 head, 1 upper, 2 lower, 4 (3 is hair and the like: it went grey)
std::atomic<int> g_sk_zmask{SK_ZMASK};
std::atomic<int> g_sk_on{0};
std::atomic<int> g_sk_log{0};
std::atomic<int> g_sk_first{1};  // ours ahead of the game's own presets (0 = behind them, as it was: for comparing)
std::atomic<int> g_sk_order{1};  // in a zone the game's own tint layers fill: the weakest gives way to ours (0 = whichever comes last, as it was: for comparing)
std::atomic<uint32_t> g_sk_calls{0}, g_sk_adds{0}, g_sk_faults{0}, g_sk_full{0}, g_sk_ordered{0};
thread_local bool t_sk_rebuild = false;  // this thread builds an appearance again on our behalf, with t_sk_pct
thread_local int t_sk_pct = 0;
thread_local int t_sk_body = 0;  // only on a verified actor rebuild, never published by model
thread_local int t_sk_zones = 0;  // bodysteal: the per-zone amounts of that rebuild (sk_zpack)

// bodysteal skin match: three
// amounts on top of the one tone - [0] the head (zone 0), [1] the upper body (zone 1, and zone 4: GUESS T-BS9, the game's
// fifth zone is read as the arms / hands with the torso), [2] the lower body (zone 2). Hair (zone 3) never. Packed into
// one int (three signed bytes) so a reader on a game thread gets the three together.
int sk_zpack(const int (&z)[3])
{
    int out = 0;
    for (int i = 0; i < 3; ++i)
        out |= (std::clamp(z[i], -100, 100) & 0xFF) << (8 * i);
    return out;
}
int sk_zof(int packed, int i) { return static_cast<int>(static_cast<int8_t>((packed >> (8 * i)) & 0xFF)); }
int sk_zone_extra(int zones, int zone)
{
    return !zones ? 0 : zone == 0 ? sk_zof(zones, 0) : zone == 1 || zone == 4 ? sk_zof(zones, 1) : zone == 2 ? sk_zof(zones, 2) : 0;
}
int sk_zone_tone(int tone, int shift, int zone, int zones = 0)
{
    // One correction for the entire body. Leave the head and hair alone (bodysteal: a skin match's own amount per zone).
    const int t = zone == 1 || zone == 2 || zone == 4 ? tone + shift : tone;
    return zones || t != tone ? std::clamp(t + sk_zone_extra(zones, zone), -100, 100) : tone;
}

struct SkList {
    uint32_t cap, count;
    uint32_t* data;
};

// ring of what the sorter saw (filled on game threads, written to the log by the script thread)
struct SkSeen {
    uint64_t item, model, out;
    uint32_t tid;
    uint16_t np, ng, nop;
    uint8_t added, again;
    uint32_t pre[10];
    int32_t op[10];
    uint32_t grp[4];
};
constexpr int SK_RING = 256;
SkSeen g_sk_ring[SK_RING];
std::atomic<uint32_t> g_sk_ring_w{0};
uint32_t g_sk_ring_r = 0;

// the appearances the stub saw built, with the texture list each was built with (to build one again with masks right)
struct SkSeenApp {
    std::atomic<uint64_t> app{0}, tex{0};
};
constexpr int SK_APPS = 512;
SkSeenApp g_sk_apps[SK_APPS];
std::atomic<uint32_t> g_sk_apps_w{0};

uintptr_t sk_find(uint32_t h)
{
    if (!site_ok(S_SK_FIND))
        return 0;
    __try {
        return reinterpret_cast<uintptr_t (*)(uint32_t)>(g_base + S_SK_FIND.rva)(h);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
int sk_zone_of(uintptr_t pre)
{
    uint8_t z = 0xFF;
    return rd(pre + 0x50, z) ? z : -1;
}
int sk_who_pct(uint64_t model)
{
    if (!model)
        return 0;
    for (auto& w : g_sk_who)
        if (w.model.load(std::memory_order_acquire) == model)
            return w.pct.load(std::memory_order_acquire);
    return 0;
}
int sk_who_zones(uint64_t model)
{
    if (!model)
        return 0;
    for (auto& w : g_sk_who)
        if (w.model.load(std::memory_order_acquire) == model)
            return w.zones.load(std::memory_order_acquire);
    return 0;
}

// ---- which of the game's own tint layers gives way to ours (any thread: reads only, no mod state) --------------------
// What a preset brings to its zone's three tint places (the game's slots 12-14, counted as sk_tints_of counts them).
struct SkTint {
    int layers = 0;        // tint layers
    bool only = false;     // it has a layer in no other slot (so its place in the list matters to the tint places only)
    bool pigment = false;  // a layer shifts melanin or its blend (a tan); otherwise hemoglobin only (a flush)
    float weight = 0;      // how far its strongest layer moves the skin at this strength, in the shader's own axes
};
constexpr int SK_ORD_MAX = 16;    // tint-only presets of one zone looked at; a zone with more keeps the game's order
constexpr uint32_t SK_ORD_LIST = 1024;  // a preset list longer than this is not looked at
bool sk_tint_of(uintptr_t pre, uint32_t pct, SkTint& t)  // false: the record cannot be read
{
    int8_t slot[29] = {};
    uintptr_t refs = 0;
    t = SkTint{};
    if (!safe_read(pre + 0x18, slot, sizeof slot) || !rd(pre + 0x40, refs))
        return false;
    t.only = true;
    const float share = static_cast<float>(std::min<uint32_t>(pct, 100)) / 100.0f;
    for (int s = 0; s < 29; ++s) {
        const int8_t i = slot[s];
        if (i < 0)
            continue;
        if (s < 12 || s > 14) {
            t.only = false;
            continue;
        }
        uint8_t on = 0;
        uintptr_t lay = 0, mat = 0;
        if (refs < 0x10000 || !rd(refs + size_t(i) * SK_REF + 0x75, on) || !rd(refs + size_t(i) * SK_REF + 0x60, lay))
            return false;
        if (on != 1 || !lay)
            continue;
        if (!rd(lay + 0x40, mat))
            return false;
        if (!mat)
            continue;
        float opa = 1.0f, d[3] = {};  // the ref's opacity; the material's melanin, melanin blend and hemoglobin shifts
        if (!rd(refs + size_t(i) * SK_REF + 0x6C, opa) || !safe_read(mat + 0x80, d, sizeof d))
            return false;
        if (!std::isfinite(opa) || !std::isfinite(d[0]) || !std::isfinite(d[1]) || !std::isfinite(d[2]))
            return false;
        const float k = share * std::clamp(opa, 0.0f, 1.0f);
        // the shader reads its table at (2 x melanin, blend, hemoglobin), each held to 0..1
        const float u = std::clamp(2.0f * d[0] * k, -1.0f, 1.0f), v = std::clamp(d[1] * k, -1.0f, 1.0f), w = std::clamp(d[2] * k, -1.0f, 1.0f);
        t.weight = std::max(t.weight, std::sqrt(u * u + v * v + w * w));
        t.pigment = t.pigment || d[0] != 0.0f || d[1] != 0.0f;
        ++t.layers;
    }
    return true;
}
// The first n entries of a preset list with its percents, for the zones in 'zones' (bits): in a zone whose own presets
// bring three tint layers or more, the tint-only presets change places among themselves - pigment first, then by weight,
// equals in the order they came - so the sorter, which fills a zone's three tint places in list order, leaves out the
// weakest. Nothing else moves: every other entry keeps its index, and a zone with a record that cannot be read, or with
// more tint-only presets than SK_ORD_MAX, stays as it came. Returns the zones (bits) where something changed place.
// The caller owns both lists and has made sure each holds n entries.
uint8_t sk_order_tints(SkList* pres, SkList* ops, uint32_t n, int zones, int reserve)
{
    struct Ent {
        uint32_t at, hash, pct;
        float weight;
        bool pigment;
    };
    if (!n || n > SK_ORD_LIST || !zones)
        return 0;
    Ent e[SK_ZONES][SK_ORD_MAX];
    int cnt[SK_ZONES] = {}, layers[SK_ZONES] = {};
    bool skip[SK_ZONES] = {};
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t h = pres->data[i];
        const uintptr_t pre = h ? sk_find(h) : 0;
        if (!pre)
            continue;  // not in the game's table: the sorter finds nothing either
        const int z = sk_zone_of(pre);
        if (z < 0 || z >= SK_ZONES || !(zones & (1 << z)) || skip[z])
            continue;
        SkTint t;
        if (!sk_tint_of(pre, ops->data[i], t)) {
            skip[z] = true;
            continue;
        }
        if (!t.layers)
            continue;
        layers[z] += t.layers;
        if (!t.only)
            continue;  // it brings other layers too: it keeps its place, and its tint layers count
        if (cnt[z] == SK_ORD_MAX) {
            skip[z] = true;
            continue;
        }
        e[z][cnt[z]++] = Ent{i, h, ops->data[i], t.weight, t.pigment};
    }
    uint8_t changed = 0;
    for (int z = 0; z < SK_ZONES; ++z) {
        const int c = cnt[z];
        if (skip[z] || layers[z] <= 3 - reserve || c < 2)
            continue;
        uint32_t at[SK_ORD_MAX];  // the places these presets hold in the list, rising
        for (int i = 0; i < c; ++i)
            at[i] = e[z][i].at;
        for (int i = 1; i < c; ++i) {  // insertion sort: equals keep their order
            const Ent x = e[z][i];
            int j = i;
            while (j > 0 && (x.pigment != e[z][j - 1].pigment ? x.pigment : x.weight > e[z][j - 1].weight)) {
                e[z][j] = e[z][j - 1];
                --j;
            }
            e[z][j] = x;
        }
        bool moved = false;
        for (int i = 0; i < c; ++i)
            moved = moved || e[z][i].at != at[i];
        if (!moved)
            continue;
        for (int i = 0; i < c; ++i) {
            pres->data[at[i]] = e[z][i].hash;
            ops->data[at[i]] = e[z][i].pct;
        }
        changed |= static_cast<uint8_t>(1 << z);
    }
    return changed;
}

// ---- on game threads: the sorter is about to sort one appearance's presets ------------------------------------------
// r[0] r9 = percents, r[1] r8 = presets, r[2] rdx = group percents, r[3] rcx = groups, r[4] return address,
// r[9] = the texture list (item + 0x240), r[10] = model value, r[11] = where the 5 stacks go (appearance + 0x220)
void sk_sort_inner(uint64_t* r)
{
    g_sk_calls.fetch_add(1, std::memory_order_relaxed);
    auto* pres = reinterpret_cast<SkList*>(r[1]);
    auto* ops = reinterpret_cast<SkList*>(r[0]);
    auto* grps = reinterpret_cast<SkList*>(r[3]);
    const uint64_t model = r[10];
    const bool again = t_sk_rebuild;
    if (!again) {  // the game's own build: keep its texture list
        const uint32_t i = g_sk_apps_w.fetch_add(1, std::memory_order_relaxed) % SK_APPS;
        g_sk_apps[i].app.store(0, std::memory_order_relaxed);
        g_sk_apps[i].tex.store(r[9], std::memory_order_relaxed);
        g_sk_apps[i].app.store(r[11] - 0x220, std::memory_order_release);
    }
    int pct = 0, zones = 0;
    if (again)
        pct = t_sk_pct, zones = t_sk_zones;
    else if (g_sk_on.load(std::memory_order_relaxed))
        pct = sk_who_pct(model), zones = sk_who_zones(model);
    const int tone=sk_tone(pct), warmth=sk_warm(pct);
    uint8_t added = 0;
    const int shift = again ? t_sk_body : 0;
    if ((pct || shift || zones) && g_skb && g_skb->placed && pres && ops && pres->data && ops->data) {
        if (warmth && (!g_warm || !g_warm->placed)) return;
        const int zm = g_sk_zmask.load(std::memory_order_relaxed);
        const uint32_t n0 = pres->count;
        // the game pairs percents with presets only when both lists are the same length; otherwise every preset gets 100 %.
        // Keep that: fill missing percents with 100 for the presets already there, then add ours.
        const bool paired = ops->count == n0;
        int zs[SK_ZONES * 2], amount[SK_ZONES * 2];
        SkBlock* blocks[SK_ZONES * 2];
        uint32_t k = 0;
        for (int z = 0; z < SK_ZONES; ++z)
            if (zm & (1 << z))
            {
                if (const int v = sk_zone_tone(tone, shift, z, zones)) { blocks[k]=g_skb; amount[k]=v; zs[k++]=z; }
                if (warmth) { blocks[k]=g_warm; amount[k]=warmth; zs[k++]=z; }
            }
        const uint32_t cap = std::min(pres->cap, ops->cap);
        const uint32_t room = cap > n0 ? cap - n0 : 0;
        if (k > room) {
            g_sk_full.fetch_add(1, std::memory_order_relaxed);
            k = 0;  // leave the original appearance intact rather than tinting only some zones
        }
        if (k) {
            if (!paired) {
                for (uint32_t i = 0; i < n0; ++i)
                    ops->data[i] = 100;
                ops->count = n0;
            }
            // Ours ahead of the game's own (the header says why): the lists move up by k, ours take the first places.
            const bool first = g_sk_first.load(std::memory_order_relaxed) != 0;
            // With ours ahead, a zone the game's own tint layers fill has one too many: the weakest of them gives way,
            // not whichever comes last (the header says why). Before ours goes in: the first n0 entries are the game's.
            if (first && n0 && g_sk_order.load(std::memory_order_relaxed)) {
                int masks[3] = {};
                for (int z = 0; z < SK_ZONES; ++z)
                    if (zm & (1 << z))
                        masks[(sk_zone_tone(tone, shift, z, zones) != 0) + (warmth != 0)] |= 1 << z;
                const auto one = sk_order_tints(pres, ops, n0, masks[1], 1);
                const auto two = sk_order_tints(pres, ops, n0, masks[2], 2);
                if (one || two)
                    g_sk_ordered.fetch_add(1, std::memory_order_relaxed);
            }
            if (first && n0) {
                memmove(pres->data + k, pres->data, size_t(n0) * 4);
                memmove(ops->data + k, ops->data, size_t(n0) * 4);
            }
            const uint32_t at = first ? 0 : n0;
            for (uint32_t i = 0; i < k; ++i) {
                pres->data[at + i] = blocks[i]->hash[zs[i] * SK_KINDS + (amount[i]<0)];
                ops->data[at + i] = static_cast<uint32_t>(std::abs(amount[i]));
                added |= static_cast<uint8_t>(1 << zs[i]);
            }
            pres->count = n0 + k;
            ops->count = n0 + k;
            g_sk_adds.fetch_add(1, std::memory_order_relaxed);
        }
    }
    if (g_sk_log.load(std::memory_order_relaxed)) {
        const uint32_t i = g_sk_ring_w.fetch_add(1, std::memory_order_relaxed) % SK_RING;
        SkSeen& s = g_sk_ring[i];
        s.item = r[9] - 0x240;
        s.model = model;
        s.out = r[11];
        s.tid = GetCurrentThreadId();
        s.np = static_cast<uint16_t>(pres ? pres->count : 0);
        s.nop = static_cast<uint16_t>(ops ? ops->count : 0);
        s.ng = static_cast<uint16_t>(grps ? grps->count : 0);
        s.added = added;
        s.again = again;
        for (int k = 0; k < 10; ++k) {
            s.pre[k] = pres && pres->data && k < static_cast<int>(pres->count) ? pres->data[k] : 0;
            s.op[k] = ops && ops->data && k < static_cast<int>(ops->count) ? static_cast<int32_t>(ops->data[k]) : -1;
        }
        for (int k = 0; k < 4; ++k)
            s.grp[k] = grps && grps->data && k < static_cast<int>(grps->count) ? grps->data[k] : 0;
    }
}
void sk_sort_cb(uint64_t* r)
{
    __try {
        sk_sort_inner(r);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_sk_faults.fetch_add(1, std::memory_order_relaxed);
    }
}

// ---- the stub -------------------------------------------------------------------------------------------------
void sk_emit(uint8_t*& p, std::initializer_list<uint8_t> b)
{
    for (uint8_t x : b)
        *p++ = x;
}
void sk_rel(uint8_t*& p, const volatile void* target)  // rel32 that ends its instruction
{
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<intptr_t>(const_cast<void*>(target)) - reinterpret_cast<intptr_t>(p + 4));
    memcpy(p, &rel, 4);
    p += 4;
}
void sk_hook_build(SkHook* h, uintptr_t target, size_t length, uint64_t magic)
{
    memset(h, 0, sizeof *h);
    h->magic = magic;
    h->target = target;
    memcpy(h->saved, reinterpret_cast<const void*>(target), length);
    uint8_t* t = h->tramp_code;  // the routine's own first instructions, then on into the routine
    memcpy(t, h->saved, length);
    t += length;
    sk_emit(t, {0xFF, 0x25, 0, 0, 0, 0});
    const uint64_t back = target + length;
    memcpy(t, &back, 8);
    h->tramp = reinterpret_cast<uint64_t>(h->tramp_code);
    uint8_t* p = h->stub;
    sk_emit(p, {0x51, 0x52, 0x41, 0x50, 0x41, 0x51});  // push rcx; push rdx; push r8; push r9
    sk_emit(p, {0x48, 0x83, 0xEC, 0x28});              // sub rsp,28h   (prologue: 10 bytes)
    sk_emit(p, {0xF0, 0xFF, 0x05});                    // lock inc [busy]
    sk_rel(p, &h->busy);
    sk_emit(p, {0x48, 0x8B, 0x05});  // mov rax,[cb]
    sk_rel(p, &h->cb);
    sk_emit(p, {0x48, 0x85, 0xC0, 0x74, 0x07});        // test rax,rax; jz +7
    sk_emit(p, {0x48, 0x8D, 0x4C, 0x24, 0x28});        // lea rcx,[rsp+28h]  (the saved r9, r8, rdx, rcx, then the caller's frame)
    sk_emit(p, {0xFF, 0xD0});                          // call rax
    sk_emit(p, {0xF0, 0xFF, 0x0D});                    // lock dec [busy]
    sk_rel(p, &h->busy);
    sk_emit(p, {0x48, 0x83, 0xC4, 0x28, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59});  // add rsp,28h; pop r9; pop r8; pop rdx; pop rcx
    sk_emit(p, {0xFF, 0x25});                          // jmp [tramp]
    sk_rel(p, &h->tramp);
    // unwind data: version 1, prologue 10 bytes, 5 codes (alloc 0x28 at 10, push r9 at 6, r8 at 4, rdx at 2, rcx at 1)
    const uint8_t uw[16] = {0x01, 0x0A, 0x05, 0x00, 0x0A, 0x42, 0x06, 0x90, 0x04, 0x80, 0x02, 0x20, 0x01, 0x10, 0x00, 0x00};
    memcpy(h->unwind, uw, sizeof uw);
    const auto base = reinterpret_cast<uintptr_t>(h);
    h->rf.BeginAddress = static_cast<DWORD>(reinterpret_cast<uintptr_t>(h->stub) - base);
    h->rf.EndAddress = static_cast<DWORD>(reinterpret_cast<uintptr_t>(p) - base);
    h->rf.UnwindData = static_cast<DWORD>(reinterpret_cast<uintptr_t>(h->unwind) - base);
}
SkHook* sk_hook_find(const char* key="MODMEE_SKIN_HOOK",uint64_t magic=SK_HOOK_MAGIC,const Site& site=S_SK_SORT)
{
    char v[40] = {};
    if (!GetEnvironmentVariableA(key, v, sizeof v))
        return nullptr;
    const auto a = static_cast<uintptr_t>(_strtoui64(v, nullptr, 16));
    SkHook probe{};
    if (a < 0x10000 || !readable(a, sizeof(SkHook)) || !safe_read(a, &probe, sizeof probe) || probe.magic != magic ||
        probe.target != g_base + site.rva)
        return nullptr;
    return reinterpret_cast<SkHook*>(a);
}
std::string sk_install_skin_site(SkHook*& activeHook,const Site& site,const char* key,uint64_t magic,void (*callback)(uint64_t*))
{
    const auto length=site.bytes.size();
    if (length<14 || length>24) return "unsupported skin routine";
    if (!activeHook)
        activeHook = sk_hook_find(key,magic,site);
    if (activeHook && activeHook->installed && !g_cfg.hook_chain) {
        InterlockedExchangePointer(&activeHook->cb, reinterpret_cast<void*>(callback));
        return "";
    }
    EntryWrite w;
    std::string why = entry_plan(w, activeHook, site, key, "skin routine", g_cfg.hook_chain ? ENTRY_ANY : 0,
                                 [&](SkHook* h) { sk_hook_build(h, g_base + site.rva, length, magic); });
    if (!why.empty())
        return why;
    InterlockedExchangePointer(&activeHook->cb, reinterpret_cast<void*>(callback));
    int held = 0;
    why = entry_write(w, activeHook, held);
    if (!why.empty()) {
        InterlockedExchangePointer(&activeHook->cb, nullptr);
        return why;
    }
    if (w.n)
        logf("skin: %s in place at %p (stub %p, %d threads held for the write)%s", key, reinterpret_cast<void*>(w.target), static_cast<void*>(activeHook->stub), held,
             w.beside);
    return "";
}
std::string sk_hook_install()
{
    return sk_install_skin_site(g_skh,S_SK_SORT,"MODMEE_SKIN_HOOK",SK_HOOK_MAGIC,sk_sort_cb);
}
#include "skin_definition.inc"
// Before this DLL is replaced: clear the callback and wait until no thread is inside it. The stub stays (it runs the
// sorter as before when there is no callback).
void sk_shutdown()
{
    surface::detach();
    if (!g_skh)
        g_skh = sk_hook_find();
    if (!g_skh)
        return;
    InterlockedExchangePointer(&g_skh->cb, nullptr);
    for (int i = 0; i < 2000 && g_skh->busy > 0; ++i)
        Sleep(1);
}
// ---- our records ----------------------------------------------------------------------------------------------
SkBlock* sk_block_find(bool warm=false)
{
    char v[40] = {};
    if (!GetEnvironmentVariableA(warm ? "MODMEE_WARM_BLOCK" : "MODMEE_SKIN_BLOCK", v, sizeof v))
        return nullptr;
    const auto a = static_cast<uintptr_t>(_strtoui64(v, nullptr, 16));
    uint64_t m = 0;
    if (a < 0x10000 || !readable(a, SK_BLOCK_BYTES) || !rd(a, m) || m != SK_BLOCK_MAGIC)
        return nullptr;
    return reinterpret_cast<SkBlock*>(a);
}
// The game finds a preset as records + index * 0x58 with a 32-bit index: our records must sit above the array, at a
// whole number of records from it, within 0x58 * 4G. A free 64 KB region above the array is taken for that.
SkBlock* sk_block_alloc(uintptr_t base)
{
    MEMORY_BASIC_INFORMATION mbi{};
    uintptr_t a = (base + 0x100000 + 0xFFFF) & ~uintptr_t(0xFFFF);
    const uintptr_t limit = base + uintptr_t(0x58) * 0xFFFF0000ull;
    for (int n = 0; n < 200000 && a < limit; ++n) {
        if (!VirtualQuery(reinterpret_cast<const void*>(a), &mbi, sizeof mbi))
            return nullptr;
        const uintptr_t rb = reinterpret_cast<uintptr_t>(mbi.BaseAddress), re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t s = (std::max(a, rb) + 0xFFFF) & ~uintptr_t(0xFFFF);
            if (s + SK_BLOCK_BYTES <= re)
                if (void* p = VirtualAlloc(reinterpret_cast<void*>(s), SK_BLOCK_BYTES, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))
                    return static_cast<SkBlock*>(p);
        }
        if (re <= a)
            break;
        a = re;
    }
    return nullptr;
}
uint32_t sk_name(const char* what, int i)
{
    char b[64];
    snprintf(b, sizeof b, "modmee_skin_%s_%d", what, i);
    return vise::game::joaat32(std::string(b));
}
uintptr_t sk_game_alloc(size_t n)  // the game's own allocator (16-aligned), as its table code uses for nodes
{
    __try {
        return reinterpret_cast<uintptr_t (*)(size_t)>(g_base + S_SK_ALLOC16.rva)(n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
// Write our records from the template (one of the game's own mode-4 presets) and enter them in the game's table.
std::string sk_register_block(SkBlock*& block, bool warm)
{
    if (!site_ok(S_SK_FIND) || !site_ok(S_SK_ALLOC16))
        return "the preset look-up is not what this build expects";
    uintptr_t base = 0, buckets = 0;
    uint32_t nb = 0, cnt = 0;
    if (!rd(g_base + RVA_SK_RECORDS, base) || !rd(g_base + RVA_SK_BUCKETS, buckets) || !rd(g_base + RVA_SK_NBUCKETS, nb) ||
        !rd(g_base + RVA_SK_COUNT, cnt) || base < 0x10000 || buckets < 0x10000 || nb == 0 || nb > 0x100000)
        return "the preset table is not filled yet";
    const uintptr_t tp = sk_find(SK_TEMPLATE);
    if (!tp || !readable(tp, SK_PRE))
        return "the template preset is not in the table";
    int8_t slots[29];
    uintptr_t refs = 0;
    if (!safe_read(tp + 0x18, slots, sizeof slots) || slots[12] < 0 || !rd(tp + 0x40, refs) || !readable(refs + size_t(slots[12]) * SK_REF, SK_REF))
        return "the template preset has no layer in slot 12";
    const uintptr_t tref = refs + size_t(slots[12]) * SK_REF;
    uintptr_t tlay = 0, tmat = 0;
    if (!rd(tref + 0x60, tlay) || !readable(tlay, SK_LAY) || !rd(tlay + 0x40, tmat) || !readable(tmat, SK_MAT))
        return "the template's layer or material is not readable";
    if (!block)
        block = sk_block_find(warm);
    if (!block) {
        block = sk_block_alloc(base);
        if (!block)
            return "no free memory above the game's preset array";
        memset(block, 0, SK_BLOCK_BYTES);
        block->magic = SK_BLOCK_MAGIC;
        block->size = SK_BLOCK_BYTES;
        char v[40];
        snprintf(v, sizeof v, "%llx", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(block)));
        SetEnvironmentVariableA(warm ? "MODMEE_WARM_BLOCK" : "MODMEE_SKIN_BLOCK", v);
    }
    SkBlock& B = *block;
    // place the preset records: base + k * 0x58, inside our area (a new spot when the game's array moved)
    const bool write = !B.placed || B.rec_base != base;  // records already written stay as they are (builds may read them)
    if (write) {
        const uintptr_t area = reinterpret_cast<uintptr_t>(B.area), end = reinterpret_cast<uintptr_t>(block) + SK_BLOCK_BYTES;
        uintptr_t from = area;
        if (B.placed)  // keep the old copies as they are (built stacks may point at them): place after them
            from = B.pre[SK_N - 1] + SK_PRE;
        if (from <= base)
            return "our block is below the game's array";
        uintptr_t k = (from - base + SK_PRE - 1) / SK_PRE;
        uintptr_t first = base + k * SK_PRE;
        if ((first & 7) != 0) {  // the array's records are 8-aligned; keep ours so too
            for (int i = 0; i < 8 && (first & 7); ++i)
                first = base + (++k) * SK_PRE;
        }
        if ((first & 7) || first + SK_N * SK_PRE > end || k + SK_N > 0xFFFFFFFFull)
            return "no index-aligned room for our presets";
        for (int i = 0; i < SK_N; ++i)
            B.pre[i] = first + size_t(i) * SK_PRE;
        B.rec_base = base;
    }
    for (int z = 0; z < SK_ZONES && write; ++z)
        for (int kind = 0; kind < SK_KINDS; ++kind) {
            const int i = z * SK_KINDS + kind;
            B.hash[i] = sk_name(warm ? (kind ? "cool" : "warm") : kind ? "light" : "dark", z);
            B.lay_hash[i] = sk_name(warm ? (kind ? "cool_layer" : "warm_layer") : kind ? "light_layer" : "dark_layer", z);
            B.mat_hash[i] = sk_name(warm ? (kind ? "cool_mat" : "warm_mat") : kind ? "light_mat" : "dark_mat", z);
            uint8_t* m = B.mat[i];
            uint8_t* l = B.lay[i];
            uint8_t* f = B.ref[i];
            auto* p = reinterpret_cast<uint8_t*>(B.pre[i]);
            if (!safe_read(tmat, m, SK_MAT) || !safe_read(tlay, l, SK_LAY) || !safe_read(tref, f, SK_REF) || !safe_read(tp, p, SK_PRE))
                return "the template could not be copied";
            // material: no textures, our melanin shift, full strength, mode 4
            for (int t = 0; t < 3; ++t) {
                memset(m + t * 0x10, 0, 8);  // texture name
                m[t * 0x10 + 8] = 0;         // enable
            }
            const float flush = warm ? (kind ? -0.15f : 0.15f) : 0.f;
            const float dmel = warm ? 0.f : kind ? -SK_DMEL : SK_DMEL, zero = 0.f, one = 1.f;
            memcpy(m + 0x74, &B.mat_hash[i], 4);
            memcpy(m + 0x78, &one, 4);
            memcpy(m + 0x7C, &zero, 4);
            memcpy(m + 0x80, &dmel, 4);
            memcpy(m + 0x84, &zero, 4);
            memcpy(m + 0x88, &flush, 4);
            memcpy(m + 0xA0, &one, 4);
            m[0xA8] = 4;
            // layer: mask off, our material
            memset(l + 0x00, 0, 8);
            l[0x08] = 0;
            const uintptr_t mp = reinterpret_cast<uintptr_t>(m);
            memcpy(l + 0x40, &mp, 8);
            memcpy(l + 0x48, &B.lay_hash[i], 4);
            memcpy(l + 0x4C, &B.mat_hash[i], 4);
            memcpy(l + 0x50, &one, 4);
            l[0x5C] = 4;
            l[0x5D] = static_cast<uint8_t>(z);
            // layer entry of the preset: no mask override, our layer, full strength, our slot, on
            memset(f + 0x18, 0, 8);
            f[0x20] = 0;
            const uintptr_t lp = reinterpret_cast<uintptr_t>(l);
            memcpy(f + 0x60, &lp, 8);
            memcpy(f + 0x68, &B.lay_hash[i], 4);
            memcpy(f + 0x6C, &one, 4);
            const uint8_t slot = warm ? 12 : SK_SLOT;
            f[0x74] = slot;
            f[0x75] = 1;
            // preset: one entry, in our slot, our name and zone
            memset(p + 0x18, 0xFF, 29);
            p[0x18 + slot] = 0;
            const uint32_t one_u = 1;
            memcpy(p + 0x38, &one_u, 4);
            memcpy(p + 0x3C, &one_u, 4);
            const uintptr_t fp = reinterpret_cast<uintptr_t>(f);
            memcpy(p + 0x40, &fp, 8);
            memcpy(p + 0x48, &B.hash[i], 4);
            p[0x50] = static_cast<uint8_t>(z);
        }
    B.placed = 1;
    // enter the ones the game's look-up does not find yet (new node at the head of its bucket: readers see the old
    // list or the new one, never a half node; the game's own allocator, so the game's clear frees them as its own)
    int added = 0, there = 0;
    for (int i = 0; i < SK_N; ++i) {
        const uintptr_t got = sk_find(B.hash[i]);
        if (got == B.pre[i]) {
            ++there;
            continue;
        }
        if (got)
            return "one of our names is taken by a game preset";
        const uint64_t k = (B.pre[i] - base) / SK_PRE;
        const uintptr_t node = sk_game_alloc(0x10);
        if (!node)
            return "the game's allocator gave no node";
        const uint32_t b = B.hash[i] % nb;
        uintptr_t head = 0;
        if (!rd(buckets + size_t(b) * 8, head))
            return "the bucket array is not readable";
        *reinterpret_cast<uint32_t*>(node) = B.hash[i];
        *reinterpret_cast<uint32_t*>(node + 4) = static_cast<uint32_t>(k);
        *reinterpret_cast<uintptr_t*>(node + 8) = head;
        _mm_sfence();
        InterlockedExchangePointer(reinterpret_cast<void* volatile*>(buckets + size_t(b) * 8), reinterpret_cast<void*>(node));
        InterlockedIncrement(reinterpret_cast<volatile LONG*>(g_base + RVA_SK_COUNT));
        ++added;
        if (sk_find(B.hash[i]) != B.pre[i])
            return "entered, but the look-up does not return our record";
    }
    logf("skin: %d presets entered, %d were there (table %u buckets, %u entries; array %p; ours from %p, block %p)", added, there, nb,
         cnt + added, reinterpret_cast<void*>(base), reinterpret_cast<void*>(B.pre[0]), static_cast<void*>(block));
    return "";
}


std::string sk_register() {
    const auto why=sk_register_block(g_skb,false);
    if (!why.empty()) return why;
    return sk_register_block(g_warm,true);
}

// ---- building a person's appearance again (script thread) -----------------------------------------------------------
using SkSortFn = void (*)(SkList*, SkList*, SkList*, SkList*, uint64_t, uint64_t, uintptr_t*);
bool sk_call_sort(SkList* g, SkList* gp, SkList* p, SkList* o, uint64_t tex, uint64_t model, uintptr_t* out)
{
    __try {
        reinterpret_cast<SkSortFn>(g_base + S_SK_SORT.rva)(g, gp, p, o, tex, model, out);  // through our stub: ours is added
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
SkList g_sk_notex{0, 0, nullptr};  // no texture list: enough for a build that holds only our layer (it has no mask)
std::atomic<uint32_t> g_sk_swaps{0}, g_sk_old{0}, g_sk_crowd{0};

bool sk_is_ours(uint32_t h, int& idx)
{
    if (!g_skb || !h)
        return false;
    for (int i = 0; i < SK_N; ++i)
        if (g_warm && g_warm->hash[i] == h) {
            idx = SK_N+i;
            return true;
        } else if (g_skb->hash[i] == h) {
            idx = i;
            return true;
        }
    return false;
}
// What an appearance holds now, read from its built stacks: the game's own presets with their strengths (in the order the
// game sorted them) and our tone if it is there. A stack holds {preset record, strength} per entry, 16 bytes each, the
// count at +0x1D0, at most 29 (0x10D5320).
constexpr int SK_GAME_MAX = 150;
struct SkAppRead {
    int counts[SK_ZONES]={};
    uintptr_t stacks[SK_ZONES] = {};
    uint32_t pre[SK_GAME_MAX] = {}, op[SK_GAME_MAX] = {};
    int n = 0;           // the game's own entries
    int dirty = 0;  // zones with a missing, wrong or duplicate layer
    int tints[SK_ZONES] = {};  // tint layers the game's own presets bring to each zone (three fit)
    int left_out = 0;          // zones (bits) where ours stands behind three of those: the game left it out there
};
// How many tint layers (the game's slots 12-14) a preset brings to its zone's stack, as 0x51EE7B0 counts them: the slot
// has a layer ref, the ref is on, and it has its layer and that its material. -1: the record cannot be read.
int sk_tints_of(uintptr_t pre)
{
    int8_t slot[3] = {};
    uintptr_t refs = 0;
    if (!safe_read(pre + 0x18 + 12, slot, sizeof slot) || !rd(pre + 0x40, refs))
        return -1;
    int n = 0;
    for (int8_t i : slot) {
        if (i < 0)
            continue;
        uint8_t on = 0;
        uintptr_t lay = 0, mat = 0;
        if (refs < 0x10000 || !rd(refs + size_t(i) * SK_REF + 0x75, on) || !rd(refs + size_t(i) * SK_REF + 0x60, lay))
            return -1;
        if (on != 1 || !lay)
            continue;
        if (!rd(lay + 0x40, mat))
            return -1;
        if (mat)
            ++n;
    }
    return n;
}
bool sk_read_app(uintptr_t app, SkAppRead& a, int want, int shift, int zones = 0)
{
    a = SkAppRead{};
    if (!safe_read(app + 0x220, a.stacks, sizeof a.stacks))
        return false;
    const int zm = g_sk_zmask.load();
    for (int z = 0; z < SK_ZONES; ++z) {
        const uintptr_t s = a.stacks[z];
        const bool enabled = (zm & (1 << z)) != 0;
        const int expected[] = {enabled ? sk_zone_tone(sk_tone(want), shift, z, zones) : 0, enabled ? sk_warm(want) : 0};
        bool found[2] = {};
        if (!s) {
            if (expected[0] || expected[1]) a.dirty |= 1 << z;
            continue;
        }
        int32_t cnt = 0;
        if (s < 0x10000 || !rd(s + 0x1D0, cnt) || cnt < 0 || cnt > 29)
            return false;
        a.counts[z]=cnt;
        int taken = 0;  // tint places of this zone filled so far, in the order the game fills them (three in all)
        for (int i = 0; i < cnt; ++i) {
            uintptr_t p = 0;
            float o = 0;
            uint32_t h = 0;
            if (!rd(s + size_t(i) * 16, p) || !rd(s + size_t(i) * 16 + 8, o) || p < 0x10000 || !rd(p + 0x48, h) || !std::isfinite(o))
                return false;
            const int pc = static_cast<int>(std::lround(std::clamp(o, 0.f, 1.f) * 100.f));
            int k = -1;
            if (sk_is_ours(h, k)) {
                const int v = k % SK_KINDS ? -pc : pc;
                const int channel=k/SK_N;
                if ((k%SK_N) / SK_KINDS != z || found[channel] || v != expected[channel])
                    a.dirty |= 1 << z;
                found[channel] = true;
                if (taken >= 3)
                    a.left_out |= 1 << z;
                else
                    ++taken;
                continue;
            }
            if (const int t = sk_tints_of(p); t > 0) {
                a.tints[z] += t;
                taken = std::min(3, taken + t);
            }
            if (a.n >= SK_GAME_MAX)
                return false;
            a.pre[a.n] = h;
            a.op[a.n] = static_cast<uint32_t>(pc);
            ++a.n;
        }
        for (int ch = 0; ch < 2; ++ch)
            if (found[ch] != (expected[ch] != 0)) a.dirty |= 1 << z;
    }
    return true;
}
// The texture list the appearance was built with (the masks of the game's own layers are looked up in it): the build's
// note of (appearance, entity, item) in the appearance (0x27BE7F0) or in the handler (0x1183200), else what the stub saw.
// The list must still hold as many entries as the appearance took from it.
uint64_t sk_tex_of(uintptr_t ent, uintptr_t h, uintptr_t app)
{
    uint32_t want_n = 0;
    if (!rd(app + 0x2BC, want_n) || want_n > 4096)
        return 0;
    auto ok = [&](uint64_t tex) -> bool {
        uint32_t n = 0;
        uintptr_t d = 0;
        return tex > 0x10000 && rd(tex + 4, n) && n == want_n && rd(tex + 8, d) && (!n || (d > 0x10000 && readable(d, size_t(n) * 4)));
    };
    uintptr_t c[3] = {};
    if (safe_read((app + 0x317) & ~uintptr_t(0xF), c, sizeof c) && c[0] == app && c[1] == ent && c[2] > 0x10000 && ok(c[2] + 0x240))
        return c[2] + 0x240;
    if (safe_read((h + 0x9E7) & ~uintptr_t(0xF), c, sizeof c) && c[0] == h && c[1] == ent && c[2] > 0x10000 && ok(c[2] + 0x240))
        return c[2] + 0x240;
    const uint32_t w = g_sk_apps_w.load(std::memory_order_acquire);
    for (uint32_t k = 1; k <= SK_APPS && k <= w; ++k) {
        const SkSeenApp& e = g_sk_apps[(w - k) % SK_APPS];
        if (e.app.load(std::memory_order_acquire) != app)
            continue;
        const uint64_t tex = e.tex.load(std::memory_order_relaxed);
        return ok(tex) ? tex : 0;  // the newest build of this appearance only
    }
    return 0;
}
// Per appearance: at most one build every 0.12 s (a slider being dragged), and the same tone at most 3 times in 10 s (one
// that does not stay is left alone, and said once).
struct SkLim {
    uintptr_t app = 0;
    int want = 0, shift = 0, n = 0;
    double t0 = 0, last = -1e9;
    bool said = false;
};
SkLim g_sk_lim[48];
int sk_limit(uintptr_t app, int want, int shift)  // 0 go, 1 wait a moment, 2 given up for now
{
    SkLim* e = nullptr;
    for (auto& x : g_sk_lim)
        if (x.app == app)
            e = &x;
    if (!e) {
        e = &g_sk_lim[0];
        for (auto& x : g_sk_lim)
            if (x.last < e->last)
                e = &x;
        *e = SkLim{};
        e->app = app, e->want = want, e->t0 = g_now;
    }
    if (e->want != want || e->shift != shift || g_now - e->t0 > 10.0)
        e->want = want, e->shift = shift, e->n = 0, e->t0 = g_now, e->said = false;
    if (g_now - e->last < 0.12)
        return 1;
    if (e->n >= 3) {
        if (!e->said) {
            e->said = true;
            logf("skin tone: appearance %p does not keep the tone %d %% (built 3 times) - left alone for now", reinterpret_cast<void*>(app), sk_tone(want));
        }
        return 2;
    }
    ++e->n;
    e->last = g_now;
    return 0;
}
enum SkRes { SK_OK, SK_DONE, SK_NOAPP, SK_BUSY, SK_UNREAD, SK_NOTEX, SK_WAIT, SK_GAVEUP, SK_FAULT, SK_MOVED };
// The person's appearance as they show it now gets the tone 'want' (0: the game's own): built again from what it holds,
// with ours added, and the new stacks put in - each only if the game did not put another there meanwhile. The old stacks
// are not freed (the renderer may still hold them this frame): a few KB per change.
// Track only layers actually added to our own actor's stack. An identical
// stock layer on a different stack must survive Reset and character changes.
struct DetailReceipt {
    uintptr_t actor=0,app=0,stack=0;
    unsigned mask=0;
};
DetailReceipt detailReceipts[2][3];
struct DetailPlan {
    unsigned owned[3]={};
    uint32_t key=0;
    bool active=false,unavailable=false;
    void merge(SkAppRead& a,uintptr_t ent,uintptr_t app,DetailReceipt* prior,const finish::Settings& cfg){
        for(int i=0;i<int(std::size(finish::details));++i) {
            const auto& d=finish::details[i];
            const int z=d.zone;
            const unsigned bit=1u<<i;
            const auto& old=prior[z];
            const bool ours=old.actor==ent && old.app==app && old.stack==a.stacks[z] && (old.mask&bit);
            const int x=cfg.v[d.field];
            if (!ours && !x) continue;
            int slot=0;
            while(slot<a.n && a.pre[slot]!=d.id) ++slot;
            if (slot<a.n && !ours) continue;
            if (!x) {
                if(slot<a.n){
                    for(int k=slot;k+1<a.n;++k) {a.pre[k]=a.pre[k+1]; a.op[k]=a.op[k+1];}
                    --a.n;
                    a.dirty|=1<<z;
                }
                continue;
            }
            if(slot==a.n){
                if (!(surface::requested.load()&(1u<<z))) { unavailable=true;continue; }
                const auto record=sk_find(d.id);
                if(!record || sk_zone_of(record)!=z || a.n>=SK_GAME_MAX || a.counts[z]>=27) { unavailable=true;continue; }
                a.pre[a.n]=d.id;
                a.op[a.n++]=0;
                ++a.counts[z];
            }
            owned[z]|=bit;
            active=true;
            key|=uint32_t(x)<<(7*(d.field-finish::Stretch));
            if (a.op[slot]!=unsigned(x)) {
                a.op[slot]=unsigned(x);
                a.dirty|=1<<z;
            }
        }
    }
};
int sk_apply(uintptr_t ent, uint64_t model, int want, int shift = 0, int zones = 0, bool localActor=false)
{
    uintptr_t h = 0, app = 0;
    if (!rd(ent + 0x28, h) || h < 0x10000 || !rd(h + 0x150, app) || app < 0x10000)
        return SK_NOAPP;
    uint8_t st = 0;
    if (!rd(app + 0x3A2, st) || !(st & 2))
        return SK_BUSY;  // its overlay stage has not run yet: the stub adds ours when it does
    static SkAppRead a;  // script thread only
    if (!sk_read_app(app, a, want, shift, zones))
        return SK_UNREAD;
    DetailPlan plan;
    auto* prior=detailReceipts[g_subj.on?1:0];
    if(localActor) {
        plan.merge(a,ent,app,prior,g_finish_allowed ? g_finish : finish::Settings{});
        surface::waiting=plan.unavailable;
    }
    const bool left_out = a.left_out && g_sk_first.load(std::memory_order_relaxed);
    if (left_out) a.dirty |= a.left_out;
    if (!a.dirty)
        return SK_OK;
    uint64_t tex = 0;
    if (a.n) {  // the game's own layers have masks: the list they were built with
        tex = sk_tex_of(ent, h, app);
        if (!tex) {
            if(plan.active) surface::waiting=true;
            return SK_NOTEX;
        }
    } else
        tex = reinterpret_cast<uint64_t>(&g_sk_notex);
    if (const int l = sk_limit(app, want, int(unsigned(shift) ^ (unsigned(zones)<<7) ^ plan.key)))
        return l == 1 ? SK_WAIT : SK_GAVEUP;
    static uint32_t pre[SK_GAME_MAX + 16], op[SK_GAME_MAX + 16], grp[4], gp[4];
    memcpy(pre, a.pre, size_t(a.n) * 4);
    memcpy(op, a.op, size_t(a.n) * 4);
    SkList P{SK_GAME_MAX + 16, static_cast<uint32_t>(a.n), pre}, O{SK_GAME_MAX + 16, static_cast<uint32_t>(a.n), op}, G{4, 0, grp}, GP{4, 0, gp};
    uintptr_t out[SK_ZONES] = {};
    t_sk_rebuild = true;
    t_sk_pct = want;
    t_sk_body = shift;
    t_sk_zones = zones;
    const bool ok = sk_call_sort(&G, &GP, &P, &O, tex, model, out);
    t_sk_rebuild = false;
    t_sk_pct = t_sk_body = t_sk_zones = 0;
    if (!ok) {
        g_sk_faults.fetch_add(1);
        return SK_FAULT;
    }
    uintptr_t now_app = 0;
    if (!rd(h + 0x150, now_app) || now_app != app)
        return SK_MOVED;  // a new appearance came meanwhile (built through the stub: it has ours)
    int put = 0;
    for (int z = 0; z < SK_ZONES; ++z) {
        if (!(a.dirty & (1 << z))) { ++put; continue; }
        if(localActor && (z==1 || z==2) && plan.owned[z] && !out[z]) {
            surface::waiting=true;
            continue;
        }
        auto* slot = reinterpret_cast<void* volatile*>(app + 0x220 + size_t(z) * 8);
        void* const was = reinterpret_cast<void*>(a.stacks[z]);
        if (InterlockedCompareExchangePointer(slot, reinterpret_cast<void*>(out[z]), was) == was) {
            if(localActor && (z==1 || z==2))
                prior[z]={ent,app,out[z],plan.owned[z]};
            ++put;
            if (was)
                g_sk_old.fetch_add(1);
        }
    }
    g_sk_swaps.fetch_add(1);
    if (left_out && put == SK_ZONES)
        g_sk_crowd.fetch_add(1);
    return put == SK_ZONES ? SK_DONE : SK_MOVED;
}

// ---- who gets which tone (script thread) ------------------------------------------------------------------------------
struct SkWant {
    uint64_t model;
    int pct;
    int zones = 0;  // bodysteal skin match (sk_zpack)
};
std::vector<SkWant> g_sk_wants;                   // now
std::unordered_map<uint64_t, double> g_sk_clear;  // models that had a tone: their people lose ours (until then)
std::unordered_map<uint64_t, int> g_sk_test;      // test command: model -> tone (not saved)
// Lucia and Jason: the model each was last seen played with, and the tone of their file then (the one not played keeps
// theirs when they are about); a model is taken once it stayed 2 s, so a switch in progress is not mixed up
struct SkChar {
    uint32_t who = 0;
    uint64_t model = 0;
    int pct = 0;
    int zones = 0;  // bodysteal skin match: the file's per-zone amounts (g_cc_zone)
};
SkChar g_sk_chars[4];
uint64_t sk_model_of(uintptr_t ent)
{
    uintptr_t arch = 0;
    uint64_t m = 0;
    return ent && rd(ent + 0x20, arch) && arch > 0x10000 && rd(arch + 0x60, m) ? m : 0;
}
bool sk_story_model(uint64_t m)
{
    return m && (m == CC_DOLL_JASON || m == CC_DOLL_MODEL || m == g_lucia_model);
}
void sk_chars_tick()
{
    static uint32_t who_seen = 0;
    static uint64_t model_seen = 0;
    static double since = 0;
    // Draft settings go to the verified copy only, never to the model table.
    if (g_cc.open || g_subj.on || g_pe.on || g_cc.cmp)
        return;
    const uint32_t who = g_who_played;
    const uint64_t m = who_fresh() ? sk_model_of(real_player_ptr()) : 0;
    if (who != who_seen || m != model_seen)
        who_seen = who, model_seen = m, since = g_now;
    if (!who || !sk_story_model(m) || g_now - since < 2.0 || !g_cc.loaded)
        return;
    SkChar* e = nullptr;
    for (auto& c : g_sk_chars)
        if (c.who == who)
            e = &c;
    if (!e)
        for (auto& c : g_sk_chars)
            if (!c.who) {
                e = &c;
                break;
            }
    if (!e)
        return;
    e->who = who;
    for (auto& c : g_sk_chars)  // one model, one character
        if (&c != e && c.model == m)
            c = SkChar{};
    e->model = m;
    if (g_cc_who == who) {
        e->pct = sk_pair(g_cc_skin,g_cc_warmth);
        e->zones = sk_zpack(g_cc_zone);
    }
}
void sk_wants(std::vector<SkWant>& w)
{
    w.clear();
    auto add = [&](uint64_t m, int pct, int zones = 0) {
        if (!m || (!pct && !zones))
            return;
        pct = sk_pair(sk_tone(pct),sk_warm(pct));
        for (auto& x : w)
            if (x.model == m) {
                x.pct = pct, x.zones = zones;
                return;
            }
        w.push_back({m, pct, zones});
    };
    for (const auto& c : g_sk_chars)
        if (sk_story_model(c.model))
            add(c.model, c.pct, c.zones);
    // Unsaved skin edits belong only to the editor copy. Never publish them by model.
    for (const NpcEdit& e : g_npc_edits)
        if (e.skin && !model_child(e.model))
            add(e.model, e.skin);
    for (const auto& [m, p] : g_sk_test)
        add(m, p);
}
// the wanted tones into the table the stub reads; true when something changed
bool sk_sync(const std::vector<SkWant>& w)
{
    bool changed = false;
    for (auto& s : g_sk_who) {
        const uint64_t m = s.model.load();
        if (!m)
            continue;
        const SkWant* x = nullptr;
        for (const auto& y : w)
            if (y.model == m)
                x = &y;
        if (!x) {
            s.pct.store(0);
            s.zones.store(0);
            s.model.store(0);
            g_sk_clear[m] = g_now + 60.0;
            changed = true;
        } else if (s.pct.load() != x->pct || s.zones.load() != x->zones) {
            s.pct.store(x->pct);
            s.zones.store(x->zones);
            changed = true;
        }
    }
    for (const auto& x : w) {
        bool there = false;
        for (auto& s : g_sk_who)
            there = there || s.model.load() == x.model;
        if (there)
            continue;
        bool put = false;
        for (auto& s : g_sk_who)
            if (!s.model.load()) {
                s.pct.store(x.pct);
                s.zones.store(x.zones);
                s.model.store(x.model);
                put = true;
                break;
            }
        if (!put) {
            static double said = -1e9;
            if (g_now - said > 60.0) {
                said = g_now;
                logf("skin tone: more than %d people have a tone - %016llx waits for a free place", SK_WHO, static_cast<unsigned long long>(x.model));
            }
            continue;
        }
        g_sk_clear.erase(x.model);
        changed = true;
    }
    return changed;
}
// every ped in the game's pool: (entity, model)
template <class F>
void sk_each_ped(F&& f)
{
    uintptr_t pp = 0;
    RawPool raw{};
    if (!rd(g_base + RVA_PED_POOL, pp) || pp < 0x10000 || !rd(pp, raw) || raw.storage < 0x10000 || raw.slots < 0x10000 || raw.stride < 0x40 ||
        raw.stride > 0x4000 || !raw.capacity || raw.capacity > 16384 || !raw.mask)
        return;
    static std::vector<uint32_t> st;
    st.resize(raw.capacity);
    if (!safe_read(raw.slots, st.data(), st.size() * 4))
        return;
    for (size_t i = 0; i < st.size(); ++i) {
        if ((st[i] & raw.mask) != raw.mask)
            continue;
        const uintptr_t p = raw.storage + i * raw.stride;
        if (const uint64_t m = sk_model_of(p))
            f(p, m);
    }
}
// The people of the models with a tone (or losing one): each shows the tone wanted. True while one waits for its turn.
struct SkTally {
    int seen = 0, ok = 0, done = 0, moved = 0, notex = 0, busy = 0, unread = 0, gaveup = 0, fault = 0, wait = 0;
};
SkTally g_sk_tally;
double g_sk_tally_at = 0;
bool sk_pass(uintptr_t local = 0, uintptr_t hold = 0)
{
    const uintptr_t draft = g_pe.on && g_cc.open && g_pe.base_ok ? cc_doll_ptr() : 0;
    if (!draft && g_sk_wants.empty() && g_sk_clear.empty() && g_ed_peers.empty())
        return false;
    SkTally t;
    sk_each_ped([&](uintptr_t p, uint64_t m) {
        if (p == local || p == hold) return;
        int want = 0, zones = 0;
        bool hit = false;
        for (const auto& x : g_sk_wants)
            if (x.model == m) {
                want = x.pct, zones = x.zones, hit = true;
                break;
            }
        if (draft && p == draft && m == g_pe.model && !model_child(m))
            want = g_pe.skin, zones = 0, hit = true;
        if (const EdPeer* e = ed_peer(p); e && e->model == m && !model_child(m))
            want = e->skin, zones = 0, hit = true;  // LinkoArts (fork): another player's body, its own tone
        if (!hit && !g_sk_clear.count(m))
            return;
        ++t.seen;
        switch (sk_apply(p, m, want, 0, zones)) {
        case SK_OK: ++t.ok; break;
        case SK_DONE: ++t.done; break;
        case SK_MOVED: ++t.moved; break;
        case SK_NOTEX: ++t.notex; break;
        case SK_BUSY: ++t.busy; break;
        case SK_UNREAD: ++t.unread; break;
        case SK_GAVEUP: ++t.gaveup; break;
        case SK_FAULT: ++t.fault; break;
        case SK_WAIT: ++t.wait; break;
        default: break;
        }
    });
    for (auto it = g_sk_clear.begin(); it != g_sk_clear.end();)
        it = g_now > it->second ? g_sk_clear.erase(it) : std::next(it);
    // what was done, in one line at most every 2 s
    SkTally& g = g_sk_tally;
    g.seen = std::max(g.seen, t.seen), g.done += t.done, g.moved += t.moved, g.fault += t.fault;
    g.notex = std::max(g.notex, t.notex), g.unread = std::max(g.unread, t.unread), g.gaveup = std::max(g.gaveup, t.gaveup);
    if ((g.done || g.moved || g.fault) && g_now - g_sk_tally_at > 2.0) {
        static uint32_t crowd_said = 0;
        const uint32_t crowd = g_sk_crowd.load();
        logf("skin tone: %d built again with the tone (%d changed by the game meanwhile, %d failed); %d people with a tone or losing one,"
             " %d without the build's texture list, %d not readable, %d left alone; %u of them because the game's own tint layers had"
             " left ours out of a zone (ours goes ahead of them now)",
             g.done, g.moved, g.fault, g.seen, g.notex, g.unread, g.gaveup, crowd - crowd_said);
        crowd_said = crowd;
        g = SkTally{};
        g_sk_tally_at = g_now;
    }
    return t.wait > 0;
}

// ---- script thread ---------------------------------------------------------------------------------------------------
void sk_flush_ring()
{
    const uint32_t w = g_sk_ring_w.load(std::memory_order_acquire);
    if (w - g_sk_ring_r > SK_RING) {
        logf("skin: %u sorter calls not logged (ring full)", w - g_sk_ring_r - SK_RING);
        g_sk_ring_r = w - SK_RING;
    }
    for (; g_sk_ring_r != w; ++g_sk_ring_r) {
        const SkSeen s = g_sk_ring[g_sk_ring_r % SK_RING];
        char line[700];
        int n = snprintf(line, sizeof line, "skin sort: item %llx model %016llx out %llx tid %u presets %u percents %u groups %u%s%s:",
                         (unsigned long long)s.item, (unsigned long long)s.model, (unsigned long long)s.out, s.tid, s.np, s.nop, s.ng,
                         s.added ? " +ours" : "", s.again ? " (built again here)" : "");
        for (int k = 0; k < std::min<int>(s.np, 10); ++k) {
            const uintptr_t pp = sk_find(s.pre[k]);
            n += snprintf(line + n, sizeof line - n, " %08x(z%d,%d%%)", s.pre[k], pp ? sk_zone_of(pp) : -1, s.op[k]);
        }
        for (int k = 0; k < std::min<int>(s.ng, 4); ++k)
            n += snprintf(line + n, sizeof line - n, " group %08x", s.grp[k]);
        logf("%s", line);
    }
}
// Exact item, variant and zone only. The measured RGB medians are a
// proxy for the neck, not a shader calibration. Never derive colour from
// the demographic tags. The native heads have no measurements, so use
// the torso they shipped with as their reference.
const UnColour* sk_sample(Item part, int zone)
{
    auto row = std::lower_bound(std::begin(UN_SKIN), std::end(UN_SKIN), part.h,
        [](const UnColour& c, uint32_t id) { return c.item < id; });
    const UnColour* hit = nullptr;
    for (; row != std::end(UN_SKIN) && row->item == part.h; ++row) {
        if (row->variant != part.v || row->priority != zone) continue;
        if (hit && (hit->r != row->r || hit->g != row->g || hit->b != row->b)) return nullptr;
        hit = &*row;
    }
    return hit;
}
int sk_neck(uint32_t who, const std::vector<Item>& items)
{
    using namespace story_body;
    const bool j = who == PERSCHAR_JASON;
    if ((!j && who != PERSCHAR_LUCIA) || items.size() > 255 || foreign_anatomy(who, items)) return 0;
    int heads = 0, torsos = 0, legs = 0, faces = 0;
    for (const Item& i : items) {
        if (!i.h || in(zt::CHILD_ITEMS, i.h)) return 0;
        const auto sl = place(i.h);
        heads += sl == head; torsos += sl == upper; legs += sl == lower; faces += sl == face;
    }
    if (heads != 1 || torsos != 1 || legs != 1 || faces > 1 || !story_ok(who, items)) return 0;
    const auto s = inspect(items);
    if (own(who, s)) return 0;
    const Item nativeHead{j ? 0x1ffa54dcu : 0x144e6ee3u, base};
    const Item nativeTop{j ? 0xb9bab173u : 0x492eee75u, base};
    if (s.h == nativeHead) {
        auto original = s;
        original.u = nativeTop;
        original.l = {j ? 0x25789079u : 0x07d27af3u, base};
        if (!own(who, original)) return 0;
    }
    const auto* h = s.h == nativeHead ? sk_sample(nativeTop, 1) : sk_sample(s.h, 2);
    const auto* u = sk_sample(s.u, 1);
    if (!h || !u || !sk_sample(s.l, 0)) return 0;
    // Ignore small differences and opposing channel directions. Use a
    // restrained luminance approximation, capped at 12 slider points.
    const int r = u->r - h->r, g = u->g - h->g, b = u->b - h->b;
    if (std::min({r,g,b}) < 0 && std::max({r,g,b}) > 0) return 0;
    const int gap = (3*r + 6*g + b) / 10;
    return std::abs(gap) <= 8 ? 0 : std::clamp(gap / 3, -12, 12);
}
struct SkLocal {
    uintptr_t actor = 0;
    uint64_t model = 0;
    int pct = 0, shift = 0;
    int zones = 0;  // bodysteal skin match (g_cc_zone, the draft's on the F5 copy)
};
SkLocal sk_local()
{
    const uint32_t who = g_cc_who;
    const bool j = who == PERSCHAR_JASON;
    if ((!j && who != PERSCHAR_LUCIA) || !g_cc.loaded || g_pe.on || g_bs_on || g_load_now ||
        g_load_screen || g_cc_busy || who != g_who_played || bs_game_switching()) return {};
    const bool copy = g_subj.on;
    if (!copy && g_cc.open) return {};
    if (copy && (!g_cc.open || g_subj.cross || !g_subj.tick || g_subj.who != who ||
                 !g_subj.ptr || g_subj.ptr != cc_doll_ptr() ||
                 g_subj.ptr == real_player_ptr())) return {};
    const auto actor = copy ? g_subj.ptr : real_player_ptr();
    if (!actor || played_character() != (copy ? g_subj.real_who : who) || !story_model(who,actor)) return {};
    if (copy) {
        // One render state cannot serve a preview and its original independently.
        auto appearance = [](uintptr_t p) {
            uintptr_t handler = 0, app = 0;
            return p && rd(p+0x28,handler) && handler >= 0x10000 && rd(handler+0x150,app) ? app : uintptr_t{};
        };
        const auto original = appearance(real_player_ptr()), draft = appearance(actor);
        if (!original || !draft || draft == original) return {};
    }
    SkLocal local{actor, sk_model_of(actor), g_cc.cmp ? 0 : sk_pair(g_cc_skin,g_cc_warmth)};
    local.zones = g_cc.cmp ? 0 : sk_zpack(g_cc_zone);
    if (local.zones)
        return local;  // bodysteal: a skin match brings its own amounts per zone (no neck estimate on top)
    if (UN_SKIN.empty() || g_cc.cmp || full_pending(who) || (g_full_model && g_full_model != lc_model()) ||
        (copy && g_subj.real_who != who) || !g_wd_slots_done) return local;
    // Jason's Off state never consumes the look kick. Only a verified native
    // preset on this very copy can stand in for look_in for colour sampling.
    const bool verifyCopy = copy && !g_subj.look_in;
    const auto& preset = body_preset::active;
    const auto& proof = preset.receipt;
    if (verifyCopy && (!j || !g_ol_kick || g_ol.st != OlState::Off || !g_ol.loaded ||
        g_ol.who != who || g_ol.read_only || !g_cfg.body_meshes ||
        preset.id.who != who || preset.id.look || preset.id.head || !preset.id.body ||
        proof.colourCopy != actor || proof.colourVisit != g_subj.since ||
        !proof.owner || proof.owner != real_player_ptr() || proof.load != g_load_over_gen ||
        proof.wardrobe != g_wd_gen || proof.marks != g_cc_marks)) return local;
    const auto eligible = [&](uint64_t m) {
        return model_adult(m) && !model_child(m) && wd_sex_of_model(m) == (j ? 2 : 1);
    };
    if (j ? (ol_busy() || (ol_on() && (g_ol.who != who || g_ol.read_only || !g_ol.loaded || !eligible(g_ol.model)))) :
        (g_cfg.enabled && (g_stage != Stage::Ready || g_src_active != g_cfg.src_model || !eligible(g_src_active) ||
         (head_on() && (g_head_active != g_cfg.head_model || !eligible(g_head_active)))))) return local;
    const auto ped = player_ped();
    if (!ped.valid() || ped_ptr_by_handle(ped) != actor) return {};
    const auto seq = g_story_dresses.load();
    const auto c = coll_new();
    if (!coll_valid(c)) return local;
    bool complete = false;
    const auto items = coll_capture(c,ped) ? coll_items(c,&complete) : std::vector<Item>{};
    coll_release(c);
    if (seq != g_story_dresses.load() || ped_ptr_by_handle(ped) != actor || sk_model_of(actor) != local.model) return {};
    if (complete && (!verifyCopy || (preset.worn(who,items) &&
        std::is_permutation(items.begin(),items.end(),proof.items.begin(),proof.items.end()))))
    {
        local.shift = sk_neck(who,items);
        if (g_finish_allowed && g_finish.v[finish::Seam] && story_ok(who,items) &&
            !story_body::foreign_anatomy(who,items)) {
            const auto parts=story_body::inspect(items);
            const auto* top=sk_sample(parts.u,1);
            const auto* leg=sk_sample(parts.l,0);
            const bool native=parts.h.h==(j?0x1ffa54dcu:0x144e6ee3u);
            const auto* head=native ? sk_sample({j?0xb9bab173u:0x492eee75u,story_body::base},1) : sk_sample(parts.h,2);
            if (head && top && leg && !story_body::own(who,parts)) {
                const int strength=g_finish.v[finish::Seam];
                int offsets[3]={0,finish::match(*head,*top,strength),finish::match(*head,*leg,strength)};
                local.zones=sk_zpack(offsets);
                local.shift=0;
            }
        }
    }
    return local;
}
double g_sk_ready_at = 0, g_sk_check_at = 0, g_sk_pass_at = 0;
bool g_sk_busy = false;
std::string g_sk_why = "-";
void sk_tick()
{
    if (!g_skb)
        g_skb = sk_block_find();  // a block from before a reload: ours is known (and can be taken off)
    if (g_sk_log.load(std::memory_order_relaxed))
        sk_flush_ring();
    sk_chars_tick();
    static std::vector<SkWant> w;
    sk_wants(w);
    const bool due = g_now >= g_sk_pass_at;
    SkLocal local;
    if (due || g_sk_busy) local = sk_local();
    if (due) g_sk_pass_at = g_now + 0.5;
    if (((g_finish_allowed && g_finish.overlays()) || !w.empty() || local.pct || local.shift || local.zones || (g_pe.on && g_pe.skin) || (g_skb && g_skb->placed)) && !g_sk_on.load() && g_now >= g_sk_ready_at) {
        // first: our presets in the game's table and the stub in place
        g_sk_ready_at = g_now + 2.0;
        std::string why = sk_register();
        if (why.empty())
            why = sk_hook_install();
        g_sk_on.store(why.empty());
        if (why != g_sk_why) {
            g_sk_why = why;
            logf("skin tone: %s%s", why.empty() ? "ready (our presets in the game's table, the stub in place)" : "not ready yet - ", why.c_str());
        }
    }
    if (!g_sk_on.load())
        return;
    const bool changed = sk_sync(w);
    g_sk_wants = w;
    if (g_now >= g_sk_check_at) {  // our presets drop out of the game's table when the game rebuilds it: enter them again
        g_sk_check_at = g_now + 2.0;
        bool ok = g_skb && g_skb->placed && g_warm && g_warm->placed;
        for (int i = 0; i < SK_N && ok; ++i)
            ok = sk_find(g_skb->hash[i]) == g_skb->pre[i] && sk_find(g_warm->hash[i]) == g_warm->pre[i];
        if (!ok) {
            const std::string why = sk_register();
            logf("skin tone: our presets were gone from the game's table - entered again%s%s", why.empty() ? "" : ": ", why.c_str());
        }
    }
    if (changed || g_sk_busy || due) {
        if (!due && !g_sk_busy) local = sk_local();
        g_sk_busy = sk_pass(local.actor, (g_cc.open || g_subj.on) && !g_pe.on ? real_player_ptr() : 0);
        if (local.actor && sk_model_of(local.actor) == local.model &&
            sk_apply(local.actor, local.model, local.pct, local.shift, local.zones,true) == SK_WAIT) g_sk_busy = true;
    }
}

