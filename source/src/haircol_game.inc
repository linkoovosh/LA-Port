// ---- Any colour for hair, beard and eyebrows: the game side ------------------------------------------------------------
// How the game colours strand hair (1.0.2.1, each point read from its code; HANDOVER-feat-b.md has the addresses):
//  - a hair piece on a person is one or more "hair" objects in a pool; the name of its colour set is at +0x1F0. One
//    function writes it, once, when the appearance is built (0x53DCE0); the draw set-up reads it every frame
//    (0x2BD4FE3) and looks the set up in a table of sets (0x7BDFEF0), which names four ramps in a table of ramps
//    (0x7BDFDC0). A ramp holds its 16 baked colours; the draw copies them into a row of a texture, at the latest a few
//    frames after they change (it throws a tenth of the rows away every frame).
// So a colour of our own is data only, no code of the game is changed: a set and four ramps of ours are entered in the
// two tables once (as skin.inc enters its presets: whole node first, then one pointer store at the head of its bucket,
// memory from the game's own allocator, never taken out again), and the name of our set is written over the game's on
// the hair of the people who have a colour. The game writes its own name back whenever it builds the appearance anew (a
// change of clothes, a switch, a load): hc_tick sees that on the next tick and writes ours again. The game's name is
// kept per hair, so "off" puts it back.
const Site S_HC_RAMP_FIND{0x0076A8F0, {0x85, 0xc9, 0x74, 0x38, 0x44, 0x8b, 0x05, 0xcd, 0x54, 0x47, 0x07, 0x45, 0x85, 0xc0, 0x74, 0x2c}};  // the ramp look-up: key % buckets, node +0x100 next, returns node+0x10
const Site S_HC_RAMP_WALK{0x0076A911, {0xd1, 0x31, 0xc0, 0x48, 0x85, 0xd2, 0x74, 0x12, 0x31, 0xc0, 0x39, 0x0a, 0x74, 0x10, 0x48, 0x8b, 0x92, 0x00, 0x01, 0x00, 0x00, 0x48, 0x85}};
const Site S_HC_SET_FIND{0x00874610, {0x85, 0xc9, 0x74, 0x35, 0x44, 0x8b, 0x05, 0xdd, 0xb8, 0x36, 0x07, 0x45, 0x85, 0xc0, 0x74, 0x29}};  // the set look-up: node +0x20 next, returns node+4
const Site S_HC_SET_WALK{0x00874631, {0xd1, 0x31, 0xc0, 0x48, 0x85, 0xd2, 0x74, 0x0f, 0x31, 0xc0, 0x39, 0x0a, 0x74, 0x0d, 0x48, 0x8b, 0x52, 0x20, 0x48, 0x85}};
const Site S_HC_DRAW_READ{0x02BD4FE3, {0x41, 0x8b, 0x8e, 0xf0, 0x01, 0x00, 0x00, 0xe8, 0x71, 0x01, 0x00, 0x00}};  // each frame: ecx = [hair+0x1F0], call the row look-up
const Site S_HC_WRITER{0x0053DCFB, {0x8b, 0x03, 0x89, 0x86, 0xf0, 0x01, 0x00, 0x00, 0x8b, 0x43, 0x04, 0x89, 0x86, 0xf4, 0x01, 0x00, 0x00}};  // the only writer: [hair+0x1F0] = colour set, [hair+0x1F4] = material set
const Site S_HC_RAMP_NODE{0x01E46C53, {0xb9, 0x10, 0x01, 0x00, 0x00, 0xc5, 0xf8, 0x77, 0xe8, 0xd0, 0x04, 0x15, 0x03}};  // the table's own node: new(0x110)
const Site S_HC_SET_NODE{0x01E28B2E, {0xb9, 0x28, 0x00, 0x00, 0x00, 0xe8, 0xf8, 0xe5, 0x16, 0x03}};  // the table's own node: new(0x28)
const Site S_HC_POOL_GET{0x04E4F7C0, {0x83, 0xf9, 0xff, 0x74, 0x23, 0x48, 0x8b, 0x15, 0xac, 0x7f, 0xdc, 0x02, 0x0f, 0xb7, 0xc1, 0x8b, 0x14, 0x82, 0x31, 0xca, 0xf7, 0xc2, 0x00, 0x00, 0xff, 0x00, 0x75, 0x0c, 0x48, 0x8b, 0x0d, 0xc5}};  // hair handle -> hair: the two tables, generation in bits 16..23
const Site S_HC_LOOK_GET{0x05177610, {0x48, 0x8b, 0x81, 0x50, 0x01, 0x00, 0x00, 0xc3}};  // the appearance of a person's handler: [handler+0x150]
const Site S_HC_WALK_A{0x035E1EC6, {0xff, 0x90, 0x18, 0x01, 0x00, 0x00}};  // the game's own walk over the played one's hair: handler->appearance()
const Site S_HC_WALK_B{0x035E1EE5, {0x48, 0x89, 0xd9, 0x48, 0xc1, 0xe9, 0x05, 0x8b, 0x8c, 0x8f, 0x84, 0x03, 0x00, 0x00, 0x0f, 0xa3, 0xd9, 0x73, 0x5e, 0x48, 0x8b, 0x4f, 0x20, 0x48, 0x69, 0xd3, 0x10, 0x01, 0x00, 0x00, 0x81, 0x7c}};  // pieces in use (+0x384), the piece array (+0x20, 0x110 each), its place (+0x1C)
const Site S_HC_WALK_C{0x035E1F0D, {0x48, 0x8b, 0x8f, 0xe0, 0x00, 0x00, 0x00, 0x48, 0x89, 0xda, 0x48, 0xc1, 0xe2, 0x04, 0x44, 0x0f, 0xb7, 0x74, 0x11, 0x08, 0x4d, 0x85, 0xf6, 0x74, 0x30, 0x4c, 0x8b, 0x3c, 0x11, 0x41, 0xc1, 0xe6}};  // the hair of a piece: [appearance+0xE0] + piece * 16 = {handles, count u16 at +8}
constexpr uint32_t RVA_HC_RAMPS = 0x07BDFDC0;     // the ramp table: buckets, u32 bucket count at +8 (node 0x110: key, record at +0x10, next at +0x100)
constexpr uint32_t RVA_HC_SETS = 0x07BDFEF0;      // the set table, the same (node 0x28: key, record at +4, next at +0x20)
constexpr uint32_t RVA_HC_INST_GEN = 0x07C17778;  // the hair pool: a u32 per place, the generation in bits 16..23
constexpr uint32_t RVA_HC_INST_PTR = 0x07C177A8;  // and the hair of each place
constexpr uint32_t HC_STOCK_RAMP = 0x2F94D443u;   // joaat("black_jet_000"): four stops of 18, 18, 18 - the lay-out check
constexpr int HC_SLOTS = 22;                       // sets of ours per target: Lucia, Jason, a stand-in, the body of a look's person, two to spare; and (LinkoArts, fork) other players (ED_PEERS_HAIR)
// a ramp record (0xF0): +0 name, +0x10 four stops (16 bytes each: r g b as floats), +0x50 its curve (0x50), +0xA0 its
// average, +0xA4 the 16 baked colours (R G B 255). A set record (0x18): +0 name, +4 four ramp names, +0x14 its average.
constexpr size_t HC_R_STOPS = 0x10, HC_R_CURVE = 0x50, HC_R_AVG = 0xA0, HC_R_PX = 0xA4;
struct HcMap {
    uint32_t rva, node, next, rec;
};
constexpr HcMap HC_RAMP_MAP{RVA_HC_RAMPS, 0x110, 0x100, 0x10}, HC_SET_MAP{RVA_HC_SETS, 0x28, 0x20, 0x04};

int g_hc_state = 0;                // 0 not checked yet, 1 ready, -1 off for this run (the log says why)
uint8_t g_hc_curve[0x50] = {};     // a curve of the game's own for our ramps (nothing reads ours: the colours are baked here)
uint32_t g_hc_h[HC_SLOTS][HC_N][5];  // our names: four ramps and the set, per slot and target
struct HcSlot {
    uint64_t key = 0;  // whose: a model, or a body's address with bit 63 (a stand-in of another model)
    HcSpec spec;       // wanted now
    bool live = false, was_live = false;
    HcCol baked[HC_N];  // what the records hold
    bool made[HC_N] = {}, have[HC_N] = {};
    int fails[HC_N] = {};               // times its records could not be made or written (hc_slot_ready: tried again later, a few times)
    double retry_at[HC_N] = {};
    uint32_t game_name[HC_N] = {};      // the set the game last gave hair of this slot (for hair that comes with our name on it: hc_apply)
    double used = -1e9;
};
HcSlot g_hc_slot[HC_SLOTS];
struct HcPed {
    uintptr_t ped;
    uint64_t model;
    int slot;
};
std::vector<HcPed> g_hc_peds;  // the bodies that get a colour (looked for again every quarter second)
struct HcOrig {
    uint32_t orig;  // the set the game gave this hair
    uint32_t gen;   // the last sweep in which it was wanted
    int back = 0;   // the flicker guard (hc_apply): times the game's name came back on this hair since back_t
    double back_t = 0;
    uintptr_t inst = 0;  // nopoll N7 evidence: the hair object it was on last time (the same one again = a hook on the
                         // game's writer, S_HC_WRITER, could give it our name itself, with no repaint)
};
std::unordered_map<uint32_t, HcOrig> g_hc_orig;  // by the hair's handle (a new hair in the same place has another)
uint32_t g_hc_gen = 1;
double g_hc_scan_at = 0, g_hc_pause_until = 0;
// The flicker guard (hc_apply): the game's name back on ONE hair that had ours more than HC_FIGHT times within
// HC_FIGHT_S seconds (over 12 times a second, whatever the frame rate) is not a new look, it is a fight. Changes of
// clothes, even ten a second, never get there.
constexpr int HC_FIGHT = 24;
constexpr double HC_FIGHT_S = 2.0;
bool g_hc_fight = false;
std::string g_hc_why;  // g_hc_state -1: why, in the panel's words (hc_note)
long g_hc_writes = 0, g_hc_restores = 0;
struct HcMem {
    uint32_t who = 0;
    uint64_t model = 0;  // the model they are played with
    HcSpec spec;
};
HcMem g_hc_mem[4];  // each story character's choice as last seen in their file (the one not edited now keeps theirs)

bool hc_poke(uintptr_t at, const void* src, size_t n)
{
    __try {
        memcpy(reinterpret_cast<void*>(at), src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool hc_poke32(uintptr_t at, uint32_t v)
{
    g_wc.hair.fetch_add(1, std::memory_order_relaxed);
    __try {
        *reinterpret_cast<volatile uint32_t*>(at) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool hc_cas(uintptr_t slot, uintptr_t node, uintptr_t head)
{
    __try {
        return InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(slot), reinterpret_cast<void*>(node), reinterpret_cast<void*>(head)) ==
               reinterpret_cast<void*>(head);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// a key in one of the two tables, as the game's own look-up walks it. 1: found (node), 0: not in it, -1: the table
// cannot be read. slot: the bucket the key belongs in; tab: the bucket array and its size as read for this look-up.
struct HcTab {
    uintptr_t b = 0;
    uint32_t n = 0;
    bool operator==(const HcTab&) const = default;
};
bool hc_tab(const HcMap& m, HcTab& t) { return g_base && rd(g_base + m.rva, t.b) && rd(g_base + m.rva + 8, t.n) && t.b >= 0x10000 && !(t.b & 7) && t.n >= 16 && t.n <= 0x100000; }
int hc_find(const HcMap& m, uint32_t key, uintptr_t& node, uintptr_t* slot = nullptr, HcTab* tab = nullptr)
{
    node = 0;
    uintptr_t p = 0;
    HcTab t;
    if (!key || !hc_tab(m, t))
        return -1;
    const uintptr_t b = t.b;
    const uint32_t n = t.n;
    if (tab)
        *tab = t;
    const uintptr_t at = b + size_t(key % n) * 8;
    if (!rd(at, p))
        return -1;
    if (slot)
        *slot = at;
    for (int guard = 0; p; ++guard) {
        uint32_t k = 0;
        if (guard > 10000 || p < 0x10000 || (p & 7) || !rd(p, k))
            return -1;
        if (k == key) {
            node = p;
            return 1;
        }
        if (!safe_read(p + m.next, &p, 8))
            return -1;
    }
    return 0;
}
// A node of ours into its table, unless the key is there already (an earlier copy of the mod made it: found, not made
// twice). Built whole first, then one pointer store at the head of its bucket: a reader sees the old list or the new
// one, never half a node. The game's own allocator (16-aligned, as its table code asks for), so the game's own clear
// frees it as one of its own. nullptr: in the table now.
// The game's own loader of these tables takes a lock and can lay the table out anew (a new bucket array, the old one
// freed) when it adds a colour; its look-ups take no lock. It runs when the game reads its colour files (at its start;
// whether ever later is not known). So the table is read again right before the store and right after it: if it is
// not the same array any more, nothing is stored (before) or the entry is looked for again (after). skin.inc enters
// its presets the same way (shown in the game).
const char* hc_enter(const HcMap& m, const uint8_t* img)
{
    uint32_t key = 0;
    memcpy(&key, img, 4);
    uintptr_t node = 0, n = 0;
    for (int tries = 0; tries < 4; ++tries) {
        uintptr_t slot = 0, head = 0;
        HcTab t0, t1;
        const int f = hc_find(m, key, node, &slot, &t0);
        if (f < 0 || (f == 0 && !slot))
            return "the game's colour table cannot be read";
        if (f == 1)
            return n && node != n ? "the game's look-up finds another entry of our name" : nullptr;
        if (!n) {
            n = sk_game_alloc(m.node);
            if (!n || (n & 15))
                return "the game's allocator gave no node";
            if (!hc_poke(n, img, m.node))
                return "the new node cannot be written";
        }
        if (!safe_read(slot, &head, 8) || !hc_poke(n + m.next, &head, 8))
            return "the bucket cannot be read";
        _mm_sfence();
        if (!hc_tab(m, t1) || !(t1 == t0))
            continue;  // the game laid its table out anew meanwhile: found again in the new one
        if (!hc_cas(slot, n, head))
            continue;
        if (hc_tab(m, t1) && t1 == t0 && hc_find(m, key, node) == 1 && node == n)
            return nullptr;
        // else: looked for again - found (the game moved it with its own), or entered once more in the table as it is now
    }
    return "the game's colour table kept changing";
}
// the record of a ramp of ours for these four stops; avg: its average colour
void hc_ramp_image(uint8_t* rec, uint32_t name, const float stops[4][3], uint32_t& avg, const uint32_t* exact = nullptr)
{
    memset(rec, 0, 0xF0);
    memcpy(rec, &name, 4);
    for (int s = 0; s < 4; ++s)
        memcpy(rec + HC_R_STOPS + size_t(s) * 0x10, stops[s], 12);
    memcpy(rec + HC_R_CURVE, g_hc_curve, sizeof g_hc_curve);
    uint32_t px[16];
    if (!exact) {
        hc_bake_ramp(stops, px, avg);
    } else {
        memcpy(px, exact, sizeof px);
        float a[3] = {};
        for (int j = 0; j < 16; ++j) {
            float rgb[3];
            hc_unpack(px[j], rgb);
            if (j % 5 == 0)
                memcpy(rec + HC_R_STOPS + (j / 5) * 0x10, rgb, sizeof rgb);
            for (int ch = 0; ch < 3; ++ch)
                a[ch] += std::pow(rgb[ch], 2.4f);
        }
        for (float& val : a)
            val = std::pow(val / 16.f, 1.f / 2.4f);
        avg = hc_pack(a);
    }
    memcpy(rec + HC_R_AVG, &avg, 4);
    memcpy(rec + HC_R_PX, px, sizeof px);
}
uint32_t hc_set_avg(const uint32_t avg[4])  // the four ramps' averages as one colour (mixed in linear light)
{
    float a[3];
    for (int ch = 0; ch < 3; ++ch) {
        float sum = 0;
        for (int r = 0; r < 4; ++r)
            sum += std::pow(static_cast<float>((avg[r] >> (ch * 8)) & 0xFF) / 255.f, 2.4f);
        a[ch] = std::pow(sum / 4.f, 1.f / 2.4f);
    }
    return hc_pack(a);
}
// our four ramps and our set of this slot and target are in the game's tables (the ramps first: the game reads a set's
// ramps without asking whether they are there)
const char* hc_make(int s, int t, const HcCol& c)
{
    HcMapColours rendered;
    if (c.mapped) hc_palette(c,rendered);
    float st[4][4][3];
    hc_stops(c, st);
    uint32_t avg[4] = {};
    for (int r = 0; r < 4; ++r) {
        alignas(16) uint8_t img[0x110] = {};
        memcpy(img, &g_hc_h[s][t][r], 4);
        hc_ramp_image(img + HC_RAMP_MAP.rec, g_hc_h[s][t][r], st[r], avg[r], c.mapped ? rendered.px[r] : nullptr);
        if (const char* e = hc_enter(HC_RAMP_MAP, img))
            return e;
    }
    uint8_t img[0x28] = {};
    const uint32_t name = g_hc_h[s][t][4], sa = hc_set_avg(avg);
    memcpy(img, &name, 4);
    memcpy(img + 4, &name, 4);
    for (int r = 0; r < 4; ++r)
        memcpy(img + 8 + size_t(r) * 4, &g_hc_h[s][t][r], 4);
    memcpy(img + 0x18, &sa, 4);
    return hc_enter(HC_SET_MAP, img);
}
// the colours of this slot and target into the records that are in the tables: stops, average and the 16 baked colours
// of each ramp, then the set's average. The names in the records never change, so a reader in the game always finds
// whole records; a row copied while we write shows a mix of the old and the new colour until its next refresh.
bool hc_bake(int s, int t, const HcCol& c)
{
    HcMapColours rendered;
    if (c.mapped) hc_palette(c,rendered);
    float st[4][4][3];
    hc_stops(c, st);
    uint32_t avg[4] = {};
    for (int r = 0; r < 4; ++r) {
        uintptr_t node = 0;
        if (hc_find(HC_RAMP_MAP, g_hc_h[s][t][r], node) != 1)
            return false;
        uint8_t rec[0xF0];
        hc_ramp_image(rec, g_hc_h[s][t][r], st[r], avg[r], c.mapped ? rendered.px[r] : nullptr);
        const uintptr_t at = node + HC_RAMP_MAP.rec;
        if (!hc_poke(at + HC_R_PX, rec + HC_R_PX, 64) || !hc_poke(at + HC_R_AVG, rec + HC_R_AVG, 4) || !hc_poke(at + HC_R_STOPS, rec + HC_R_STOPS, 0x40))
            return false;
    }
    uintptr_t node = 0;
    if (hc_find(HC_SET_MAP, g_hc_h[s][t][4], node) != 1)
        return false;
    const uint32_t sa = hc_set_avg(avg);
    return hc_poke(node + HC_SET_MAP.rec + 0x14, &sa, 4);
}
bool hc_is_ours(uint32_t h)
{
    if (!h)
        return false;
    for (int s = 0; s < HC_SLOTS; ++s)
        for (int t = 0; t < HC_N; ++t)
            if (g_hc_h[s][t][4] == h)
                return true;
    return false;
}
void hc_names()
{
    for (int s = 0; s < HC_SLOTS; ++s)
        for (int t = 0; t < HC_N; ++t)
            for (int r = 0; r < 5; ++r) {
                char b[64];
                if (r < 4)
                    snprintf(b, sizeof b, "modmee_haircol_%d_%d_r%d", s, t, r);
                else
                    snprintf(b, sizeof b, "modmee_haircol_%d_%d", s, t);
                g_hc_h[s][t][r] = vise::game::joaat32(std::string(b));
            }
}
// Once: the game's code is the code this was read from, its tables are filled, and its own black ramp is laid out and
// baked as we would bake it (the same check tells that our offsets and our colour packing are right).
int hc_init()
{
    static double next = 0;
    static std::string said;
    if (g_hc_state)
        return g_hc_state;
    if (g_now < next)
        return 0;
    next = g_now + 2.0;
    for (const Site* s : {&S_HC_RAMP_FIND, &S_HC_RAMP_WALK, &S_HC_SET_FIND, &S_HC_SET_WALK, &S_HC_DRAW_READ, &S_HC_WRITER, &S_HC_RAMP_NODE, &S_HC_SET_NODE,
                          &S_HC_POOL_GET, &S_HC_LOOK_GET, &S_HC_WALK_A, &S_HC_WALK_B, &S_HC_WALK_C, &S_SK_ALLOC16})
        if (!site_ok(*s)) {
            g_hc_state = -1;
            g_hc_why = "Any colour needs version 1.0.2.1 of the game. This is another one: the list's colours stay.";
            logf("hair colour: off - the game's code at %08X is not what this build expects (any colour needs game 1.0.2.1)", s->rva);
            return -1;
        }
    uintptr_t node = 0;
    const int f = hc_find(HC_RAMP_MAP, HC_STOCK_RAMP, node);
    std::string why;
    float stops[4][4] = {};
    uint32_t px[16] = {};
    if (f < 0)
        why = "the game's colour table cannot be read yet";
    else if (f == 0)
        why = "the game's colour table does not hold its own colours yet";
    else if (!safe_read(node + HC_RAMP_MAP.rec + HC_R_STOPS, stops, sizeof stops) || !safe_read(node + HC_RAMP_MAP.rec + HC_R_PX, px, sizeof px) ||
             !safe_read(node + HC_RAMP_MAP.rec + HC_R_CURVE, g_hc_curve, sizeof g_hc_curve))
        why = "the game's own black cannot be read";
    if (why.empty()) {
        // The game fills these tables when it reads its colour files, and its loader may lay a table out anew while it
        // adds a colour (hc_enter). Nothing of ours is entered before both tables have stood still for 5 s outside a
        // loading screen.
        static uint64_t sig = 0;
        static double still = 0;
        uint64_t now_sig = 0x9E3779B97F4A7C15ull;
        for (const HcMap* m : {&HC_RAMP_MAP, &HC_SET_MAP}) {
            HcTab t;
            uint32_t cnt = 0;
            hc_tab(*m, t);
            rd(g_base + m->rva + 0x10, cnt);  // how many the table holds
            for (const uint64_t x : {static_cast<uint64_t>(t.b), static_cast<uint64_t>(t.n), static_cast<uint64_t>(cnt)})
                now_sig = (now_sig ^ x) * 0x100000001B3ull;
        }
        if (now_sig != sig || in_load())
            sig = now_sig, still = g_now;
        if (g_now - still < 5.0)
            why = "the game may still be filling its colour tables (they must stand still for 5 s)";
    }
    if (!why.empty()) {
        if (why != said)
            logf("hair colour: waiting - %s", why.c_str());
        said = why;
        return 0;
    }
    float s3[4][3];
    for (int i = 0; i < 4; ++i)
        for (int ch = 0; ch < 3; ++ch)
            s3[i][ch] = stops[i][ch];
    uint32_t mine[16], avg = 0;
    hc_bake_ramp(s3, mine, avg);
    bool same = std::isfinite(s3[0][0]) && s3[0][0] > 0.02f && s3[0][0] < 0.2f;
    for (int i = 0; i < 16 && same; ++i) {
        for (int ch = 0; ch < 3; ++ch)
            same = same && std::abs(static_cast<int>((px[i] >> (ch * 8)) & 0xFF) - static_cast<int>((mine[i] >> (ch * 8)) & 0xFF)) <= 1;
        same = same && (px[i] >> 24) == 0xFF;
    }
    if (!same) {
        g_hc_state = -1;
        g_hc_why = "The game's colours are not laid out as this version of the mod expects: the list's colours stay.";
        logf("hair colour: off - the game's own black is not laid out as expected (stop %.4f %.4f %.4f, baked %08X .. %08X, ours %08X)", s3[0][0], s3[0][1], s3[0][2], px[0],
             px[15], mine[0]);
        return -1;
    }
    hc_names();
    g_hc_state = 1;
    uint32_t nr = 0, ns = 0;
    rd(g_base + RVA_HC_RAMPS + 8, nr);
    rd(g_base + RVA_HC_SETS + 8, ns);
    logf("hair colour: ready - the game's tables read (%u ramp buckets, %u set buckets), its black bakes as ours (%08X)", nr, ns, px[0]);
    return 1;
}

// ---- whose hair ------------------------------------------------------------------------------------------------------
// The places (slots of a look) whose strand hair a target colours. Nothing else is touched: fur on clothes and
// eyelashes keep the game's colours.
int hc_target_of(uint32_t place)
{
    switch (place) {
    case 0x864B03AEu:  // hairstyle (the place the game itself reads the played one's hair colour from, 0x35E1F03)
    case 0x5438003Cu:
    case 0x83BC550Au:  // hair colour
        return 0;
    case 0x44D2709Fu:  // beard
    case 0x129C4311u:
    case 0x1A19EE85u:
    case 0x5A0F0F72u:
    case 0xF693CF81u:
    case 0x670E0AE9u:  // beard and eyebrow colour
    case 0x435C1AA9u:
    case 0x9B1A6338u:
    case 0x01FE84EEu:
    case 0xBD42380Eu:
    case 0xC9469A2Bu:  // eyebrows
    case 0x775184B7u:  // chest hair
        return 1;
    }
    return -1;
}
uintptr_t hc_inst(uint32_t handle)  // a hair handle -> the hair, as 0x4E4F7C0 does it (0: gone)
{
    uintptr_t gen = 0, ptrs = 0, inst = 0;
    uint32_t g = 0;
    if (handle == 0xFFFFFFFFu || !rd(g_base + RVA_HC_INST_GEN, gen) || !rd(g_base + RVA_HC_INST_PTR, ptrs) || gen < 0x10000 || ptrs < 0x10000)
        return 0;
    const size_t i = handle & 0xFFFF;
    if (!rd(gen + i * 4, g) || ((g ^ handle) & 0xFF0000) || !rd(ptrs + i * 8, inst) || inst < 0x10000 || (inst & 7))
        return 0;
    return inst;
}
struct HcHair {
    uint32_t handle;
    uintptr_t inst;
    uint32_t place, item;
    int piece, target;
};
// The strand hair of a person, as the game walks it for the played one (0x35E1E90): handler -> appearance, the pieces
// in use, the hair handles of each. Read only. `bare`: the pieces of our places that are in use and have no strand hair.
bool hc_walk(uintptr_t ped, std::vector<HcHair>& out, std::vector<HcHair>* bare = nullptr, uintptr_t* app_out = nullptr)
{
    out.clear();
    uintptr_t h = 0, app = 0, pieces = 0, lists = 0;
    uint32_t n = 0, bits[7] = {};  // 224 pieces at most: the bits end before the appearance's state byte at +0x3A2
    if (!rd(ped + 0x28, h) || h < 0x10000 || !rd(h + 0x150, app) || app < 0x10000)
        return false;
    if (app_out)
        *app_out = app;
    if (!rd(app + 0x1C, n) || n > 224 || !rd(app + 0x20, pieces) || !safe_read(app + 0xE0, &lists, 8) || !safe_read(app + 0x384, bits, sizeof bits))
        return false;
    if (!n)
        return true;
    if (pieces < 0x10000)
        return false;
    for (uint32_t i = 0; i < n; ++i) {
        if (!((bits[i >> 5] >> (i & 31)) & 1))
            continue;
        uint32_t place = 0, item = 0;
        if (!rd(pieces + size_t(i) * 0x110 + 0x1C, place) || !rd(pieces + size_t(i) * 0x110 + 0x10, item))
            return false;
        int target = hc_target_of(place);
        if (target < 0 && std::binary_search(std::begin(zt::PUBIC), std::end(zt::PUBIC), item))
            target = 2;  // the lower hair (the game's own): by the piece, wherever it sits
        struct {
            uintptr_t p;
            uint16_t cnt;
        } L{};
        const bool strands = !(lists < 0x10000 || !safe_read(lists + size_t(i) * 0x10, &L, 10) || !L.cnt || L.cnt > 64 || L.p < 0x10000);
        if (target == 2) {  // GUESS (12-13): the pubic hair is strand hair like the chest hair - said once per piece, either way
            static std::unordered_set<uint32_t> said;
            if (said.insert(item).second)
                logf("hair colour: lower hair piece %08x at place %08x %s", item, place,
                     strands ? "is strand hair - any colour reaches it" : "has NO strand hair - its colour is its texture, any colour cannot reach it");
        }
        if (!strands) {
            if (bare && target >= 0)
                bare->push_back({0, 0, place, item, static_cast<int>(i), target});
            continue;
        }
        uint32_t hs[64];
        if (!safe_read(L.p, hs, size_t(L.cnt) * 4))
            continue;
        for (uint16_t k = 0; k < L.cnt; ++k)
            if (const uintptr_t inst = hc_inst(hs[k]))
                out.push_back({hs[k], inst, place, item, static_cast<int>(i), target});
    }
    return true;
}
// Identifiers only. Keep duplicate strand bindings and any readable subset.
// The NPC path never exports palette bytes, instance pointers or handles.
bool hc_variant_ids(uintptr_t ped,std::vector<Item>& ids)
{
    ids.clear();
    if (!ped || g_hc_state!=1 || in_load() || g_now<g_hc_pause_until) return false;
    std::vector<HcHair> strands;
    if (!hc_walk(ped,strands)) return false;
    bool complete=true;
    for (const auto& piece:strands) {
        uint32_t name=0;
        if (ids.size()>=255) return false;
        if (!piece.item || !rd(piece.inst+0x1F0,name) || !name || hc_is_ours(name)) {
            complete=false;
            continue;
        }
        ids.push_back({piece.item,name});
    }
    return complete;
}
// Start local edits from the actual preview, including the selected NPC colour.
// Never seed one character from another, or use a half-loaded set.
bool hc_read_palette(uintptr_t ped, HcMapColours& out)
{
    if (!ped || g_hc_state != 1 || in_load() || g_now < g_hc_pause_until)
        return false;
    std::vector<HcHair> hair;
    if (!hc_walk(ped, hair))
        return false;
    uint32_t key = 0;
    for (const auto& x : hair) {
        if (x.target != 0)
            continue;
        uint32_t name = 0;
        if (!rd(x.inst + 0x1F0, name) || hc_is_ours(name) || !name)
            return false;
        if (x.place == 0x864B03AEu || !key)
            key = name;
        if (x.place == 0x864B03AEu)
            break;
    }
    uintptr_t node = 0;
    uint32_t names[4];
    if (!key || hc_find(HC_SET_MAP, key, node) != 1 || !safe_read(node + HC_SET_MAP.rec + 4, names, sizeof names))
        return false;
    HcMapColours fresh;
    for (int i = 0; i < 4; ++i) {
        if (hc_find(HC_RAMP_MAP, names[i], node) != 1 ||
            !safe_read(node + HC_RAMP_MAP.rec + HC_R_PX, fresh.px[i], sizeof fresh.px[i]))
            return false;
    }
    out = fresh;
    return true;
}
bool hc_from_preview(HcMapColours& out)
{
    if (g_pe.on || !g_cc.open || !g_subj.on || g_subj.who != g_cc_who || g_wd_copy.st == 1 ||
        (wd_cur().has(32) && g_wd_copy_gen != g_wd_gen))
        return false;
    return hc_read_palette(cc_doll_ptr(), out);
}
// Private build check. Run the edit against a local snapshot only.
void hc_check_snapshot()
{
    static int attempts = 0;
    static double next = 0;
    if (attempts >= 3 || g_now < next || g_cc.open || !g_cc.loaded || !g_who_played || in_load())
        return;
    ++attempts;
    next = g_now + 5;
    HcCol test;
    if (!hc_read_palette(real_player_ptr(), test.colours)) {
        logf("hair presets: no readable strand palette on the played body this pass");
        return;
    }
    attempts = 3;
    test.mapped = true;
    const HcMapColours base = test.colours;
    int distinct = 0, passed = 0;
    for (int r = 0; r < 4; ++r) {
        bool unique = true;
        for (int k = 0; k < r; ++k)
            unique = unique && memcmp(base.px[r], base.px[k], sizeof base.px[r]) != 0;
        distinct += unique;
        for (int i = 0; i < 4; ++i) {
            test.colours = base;
            hc_paint(test, {r + 1, i + 1}, 300, 100, 100);
            bool ok = test.colours.px[r][i*5] == 0xffff00ffu;
            for (int k = 0; k < 4; ++k)
                for (int j = 0; j < 16; ++j)
                    if (k != r || std::abs(j - i*5) >= 5)
                        ok = ok && base.px[k][j] == test.colours.px[k][j];
            passed += ok;
        }
    }
    logf("hair presets: live palette, %d distinct ramps, %d/16 isolated edits on local copy (no writes)", distinct, passed);
}
HcMem* hc_mem(uint32_t who)
{
    if (!who)
        return nullptr;
    for (auto& m : g_hc_mem)
        if (m.who == who)
            return &m;
    for (auto& m : g_hc_mem)
        if (!m.who) {
            m.who = who;
            return &m;
        }
    return nullptr;
}
int hc_slot_of(uint64_t key)
{
    if (!key)
        return -1;
    for (int s = 0; s < HC_SLOTS; ++s)
        if (g_hc_slot[s].key == key)
            return s;
    return -1;
}
constexpr uint64_t HC_BODY = 1ull << 63;  // a slot's key with this bit: one body, by its address
// the live slot of a body: its own (by address) first, else its model's. (A slot by address that is not wanted any
// more keeps its key until the slot is used again: never taken for a new body that happens to be at that address.)
int hc_slot_for(uintptr_t p, uint64_t m)
{
    int s = hc_slot_of(static_cast<uint64_t>(p) | HC_BODY);
    if (s < 0 || !g_hc_slot[s].live)
        s = ed_peer(p) ? -1 : hc_slot_of(m);  // LinkoArts (fork): another player never gets the played one's
    return s >= 0 && g_hc_slot[s].live ? s : -1;
}
// A model a story character is played or copied with. The body of a look's own person (bodyswap.inc: the played one on
// that person's body) is none of them: other people of the world have that model too, and a colour by model would be
// on all of them.
bool hc_own_model(uint64_t m) { return sk_story_model(m); }
// A draft can tint the active actor. On switching, the companion returns
// to the same saved snapshot used by the face, size and wardrobe readers.
void hc_mem_files()
{
    static uint64_t serial[2]{};
    for (const uint32_t who:{PERSCHAR_LUCIA,PERSCHAR_JASON}) {
        auto* m=hc_mem(who);
        if (!m) continue;
        const unsigned i=who==PERSCHAR_JASON ? 1u : 0u;
        if (!m->model) m->model=i ? CC_DOLL_JASON : CC_DOLL_MODEL;
        if (g_cc.loaded && g_cc_who==who) {
            serial[i]=0;
            continue;
        }
        const auto& profile=cc_mirror(who);
        if (serial[i]==profile.serial) continue;
        m->spec={};
        for (const auto& row:profile.document.lines) hc_read_line(row.c_str(),m->spec);
        serial[i]=profile.serial;
    }
}
// Who gets which colour now. Lucia and Jason by their model (the played body, the editor's copy and the other one when
// they are about - each with the choice of their own file). A body of any other model - the editor's stand-in for a
// look of the other sex, the body of a look's person the played one is on (bodyswap.inc) - by its own address, never
// by that model.
void hc_wants()
{
    for (auto& s : g_hc_slot)
        s.was_live = s.live, s.live = false;
    auto want = [&](uint64_t key, const HcSpec& spec) {
        if (!key || !spec.any())
            return;
        int s = hc_slot_of(key);
        if (s < 0) {  // a free slot, else the one longest out of use (its hair has been given back since)
            for (int k = 0; k < HC_SLOTS; ++k)
                if (!g_hc_slot[k].live && !g_hc_slot[k].was_live && g_now - g_hc_slot[k].used > 5.0 && (s < 0 || g_hc_slot[k].used < g_hc_slot[s].used))
                    s = k;
            if (s < 0)
                return;
            const HcSlot old = g_hc_slot[s];
            HcSlot& S = g_hc_slot[s];
            S = HcSlot{};
            for (int t = 0; t < HC_N; ++t)  // its records stay in the game's tables: they get the new colour
                S.made[t] = old.made[t], S.fails[t] = old.fails[t], S.retry_at[t] = old.retry_at[t];
            S.key = key;
        }
        const HcSpec sp = spec;  // (may be the slot's own)
        for (int t = 0; t < HC_N; ++t)
            if (g_hc_slot[s].spec.t[t].on != sp.t[t].on)
                g_hc_scan_at = 0;  // a colour switched on or off: acted on in this tick, not at the next quarter second
        g_hc_slot[s].spec = sp;
        g_hc_slot[s].live = true;
        g_hc_slot[s].used = g_now;
    };
    hc_mem_files();
    for (const auto& c : g_sk_chars)  // the model each is played with, as skin.inc learnt it (never the body of a look's person)
        if (c.who && hc_own_model(c.model))
            if (HcMem* m = hc_mem(c.who))
                m->model = c.model;
    if (g_cc.loaded)
        if (HcMem* m = hc_mem(g_cc_who))
            m->spec = g_cc_hair;
    for (const auto& m : g_hc_mem)
        if (m.who && m.model)
            want(m.model, m.spec);
    if (g_subj.on && g_subj.cross && g_subj.ptr && g_cc.loaded && g_cc_who == g_subj.who)
        want(static_cast<uint64_t>(g_subj.ptr) | HC_BODY, g_cc_hair);
    if (const uintptr_t me = real_player_ptr(); me && me != g_subj.ptr)
        if (const uint64_t mm = sk_model_of(me); mm && !hc_own_model(mm)) {
            const uint64_t key = static_cast<uint64_t>(me) | HC_BODY;
            if (!g_subj.on) {
                if (g_cc.loaded && g_cc_who && g_cc_who == g_who_played)
                    want(key, g_cc_hair);
            } else if (const int s = hc_slot_of(key); s >= 0)
                want(key, g_hc_slot[s].spec);  // the editor is open on a stand-in or a copy: the played body keeps what it had
        }
    size_t others = 0;
    for (const auto& e : g_ed_peers)  // LinkoArts (fork)
        if (e.hair.any() && others < ED_PEERS_HAIR && sk_model_of(e.ped) == e.model && !model_child(e.model))
            ++others, want(static_cast<uint64_t>(e.ped) | HC_BODY, e.hair);
    for (const auto& s : g_hc_slot)
        if (s.live != s.was_live)
            g_hc_scan_at = 0;  // someone new, or someone who has none any more: looked for (given back) now
}
// the records of a live slot hold its colours (made on first use); false: this target cannot be shown (now)
constexpr int HC_TRIES = 4;
bool hc_slot_ready(int s, int t)
{
    HcSlot& S = g_hc_slot[s];
    const HcCol& c = S.spec.t[t];
    if (S.fails[t] >= HC_TRIES || g_now < S.retry_at[t])
        return false;
    auto fail = [&](const char* what, const char* e) {
        ++S.fails[t];
        S.retry_at[t] = g_now + 5.0;
        S.have[t] = false;
        logf("hair colour: %s for %s - %s (%s)", what, hc_target_name(t), e, S.fails[t] >= HC_TRIES ? "left alone for this run of the game" : "tried again in 5 s");
        return false;
    };
    if (!S.made[t]) {
        if (in_load())
            return false;  // nothing new into the game's tables while it loads (its own loader may be at them)
        if (const char* e = hc_make(s, t, c))
            return fail("no colour of our own", e);
        S.made[t] = true;
    }
    if (!S.have[t] || !(S.baked[t] == c)) {
        if (!hc_bake(s, t, c))
            return fail("our colour cannot be written", "our records are not found in the game's tables");
        S.baked[t] = c;
        S.have[t] = true;
        S.fails[t] = 0;
        float rgb[3], tip[3];
        hc_rgb(c.h, c.s, c.v, rgb);
        hc_rgb(c.th, c.ts, c.tv, tip);
        if (c.mapped)
            logf("hair colour: group %d, part %d, hsv %d %d %d - set %08X", c.last.group, c.last.part, c.h, c.s, c.v, g_hc_h[s][t][4]);
        else if (c.tip)
            logf("hair colour: %s is %s (%d %d %d), tips %s (%d %d %d), streaks %d - set %08X", hc_target_name(t), hc_words(c.h, c.s, c.v).c_str(),
                 int(rgb[0] * 255 + .5f), int(rgb[1] * 255 + .5f), int(rgb[2] * 255 + .5f), hc_words(c.th, c.ts, c.tv).c_str(), int(tip[0] * 255 + .5f), int(tip[1] * 255 + .5f),
                 int(tip[2] * 255 + .5f), c.streak, g_hc_h[s][t][4]);
        else
            logf("hair colour: %s is %s (%d %d %d), streaks %d - set %08X", hc_target_name(t), hc_words(c.h, c.s, c.v).c_str(), int(rgb[0] * 255 + .5f),
                 int(rgb[1] * 255 + .5f), int(rgb[2] * 255 + .5f), c.streak, g_hc_h[s][t][4]);
    }
    return true;
}
// One body: every strand hair of our places names our set. The name the game gave is kept (the first time, and again
// whenever the game has written its own back: it built the appearance anew).
void hc_apply(const HcPed& p)
{
    static std::vector<HcHair> v;  // script thread only
    HcSlot& S = g_hc_slot[p.slot];
    if (!hc_walk(p.ped, v))
        return;
    int wrote = 0, again = 0, again_same = 0;
    uint32_t had = 0;
    for (const HcHair& x : v) {
        if (x.target < 0 || !S.spec.t[x.target].on || !hc_slot_ready(p.slot, x.target))
            continue;
        uint32_t cur = 0;
        if (!rd(x.inst + 0x1F0, cur))
            continue;
        const uint32_t ours = g_hc_h[p.slot][x.target][4];
        auto it = g_hc_orig.find(x.handle);
        if (hc_is_ours(cur)) {
            if (it == g_hc_orig.end()) {
                // Hair that has a name of ours and none kept: the game copied the name from another hair (a copy of a
                // body), or an earlier copy of the mod went without giving it back. The name the game last gave hair
                // of this kind here is kept for it, so "From the list" can put it back.
                if (S.game_name[x.target])
                    it = g_hc_orig.emplace(x.handle, HcOrig{S.game_name[x.target], g_hc_gen, 0, g_now, x.inst}).first;
                else if (static bool said = false; !said) {
                    said = true;
                    logf("hair colour: hair %08X of body %p came with our set %08X on it and the game's own is not known - it keeps ours until the game builds the look anew",
                         x.handle, reinterpret_cast<void*>(p.ped), cur);
                }
            }
            if (it != g_hc_orig.end())
                it->second.gen = g_hc_gen;
            if (cur == ours)
                continue;
        } else {  // the game's own name: kept for "off"
            HcOrig o{cur, g_hc_gen, 0, g_now, x.inst};
            if (it != g_hc_orig.end()) {  // on a hair that had ours: the game built the look anew - or it writes all the time
                ++again;
                again_same += it->second.inst == x.inst;
                if (g_now - it->second.back_t <= HC_FIGHT_S)
                    o.back = it->second.back, o.back_t = it->second.back_t;
                if (++o.back > HC_FIGHT) {
                    g_hc_fight = true;
                    return;  // not written again: hc_tick lets the colour rest
                }
            }
            g_hc_orig[x.handle] = o;
            S.game_name[x.target] = cur;
            had = cur;
        }
        if (hc_poke32(x.inst + 0x1F0, ours))
            ++wrote, ++g_hc_writes;
    }
    if (wrote) {
        static double said = -1e9;
        static int quiet = 0;
        if (g_now - said > 0.5) {
            char objs[48] = "";
            if (again)
                snprintf(objs, sizeof objs, " (same hair object %d of %d)", again_same, again);
            logf("hair colour: %d strand piece%s of body %p (model %016llx) named to our set%s%s; the game had %08X%s", wrote, wrote == 1 ? "" : "s", reinterpret_cast<void*>(p.ped),
                 static_cast<unsigned long long>(p.model), again ? " again - the game had built the look anew" : "", objs, had, quiet ? " (more such lines left out)" : "");
            said = g_now, quiet = 0;
        } else
            ++quiet;
    }
}
// the hair nobody wanted since the last sweep gets the game's own name back (a colour switched off, a body that lost its
// colour); hair that is gone is forgotten
void hc_sweep(bool all)
{
    int back = 0;
    for (auto it = g_hc_orig.begin(); it != g_hc_orig.end();) {
        if (!all && it->second.gen == g_hc_gen) {
            ++it;
            continue;
        }
        uint32_t cur = 0;
        if (const uintptr_t inst = hc_inst(it->first); inst && rd(inst + 0x1F0, cur) && hc_is_ours(cur)) {
            if (!hc_poke32(inst + 0x1F0, it->second.orig)) {
                ++it;  // still ours on it: kept, tried again at the next sweep
                continue;
            }
            ++back, ++g_hc_restores;
        }
        it = g_hc_orig.erase(it);
    }
    if (back)
        logf("hair colour: %d strand piece%s got the game's own colour back", back, back == 1 ? "" : "s");
    ++g_hc_gen;
}
void hc_add(uintptr_t p, uint64_t m)
{
    if (!p || !m || g_hc_peds.size() >= 64 || hc_slot_for(p, m) < 0)
        return;
    for (const HcPed& x : g_hc_peds)
        if (x.ped == p)
            return;
    g_hc_peds.push_back({p, m, -1});
}
void hc_scan()
{
    g_hc_peds.clear();
    bool any = false;
    for (const auto& s : g_hc_slot)
        any = any || s.live;
    if (!any)
        return;
    sk_each_ped([&](uintptr_t p, uint64_t m) { hc_add(p, m); });
}
void hc_tick()
{
    if (!g_base || g_hc_state < 0)
        return;
    hc_wants();
    const int st = hc_init();  // until it is ready: a read-only look at the game's code and tables every 2 s
    if (st == 1)
        hc_check_snapshot();
    bool any = false;
    for (const auto& s : g_hc_slot)
        any = any || s.live;
    if (!any && g_hc_orig.empty())
        return;  // nobody has a colour of ours and none is left on anyone: nothing of the game is read
    if (st != 1 || g_now < g_hc_pause_until)
        return;
    const bool scan = g_now >= g_hc_scan_at;
    if (scan) {
        g_hc_scan_at = g_now + 0.25;
        hc_scan();
    }
    if (any)  // the bodies we know without a scan (a new one of them does not wait a quarter second for its colour)
        for (const uintptr_t p : {real_player_ptr(), g_subj.on ? g_subj.ptr : uintptr_t(0), cc_doll_ptr()})
            hc_add(p, sk_model_of(p));
    const long before = g_hc_writes;
    for (HcPed& p : g_hc_peds) {
        const uint64_t m = sk_model_of(p.ped);
        if (!m || m != p.model)
            continue;  // the body is gone (found again by the next scan if another is in its place)
        p.slot = hc_slot_for(p.ped, m);
        if (p.slot >= 0)
            hc_apply(p);
    }
    // Something writes the game's name back as fast as we write ours: that would show as a flicker. Never seen (one
    // function writes it, once per build of the appearance) - if it happens the colour is left alone for a while: on
    // one hair over and over (hc_apply), or far too many writes over all. All hair gets the game's own colour for
    // that time (one look, not half of it ours); the third time it stays so for this run of the game.
    static double win_t = 0;
    static long win_n = 0;
    if (g_now - win_t > 2.0)
        win_t = g_now, win_n = 0;
    win_n += g_hc_writes - before;
    if (g_hc_fight || win_n > 400) {
        static int fights = 0;
        const bool one = g_hc_fight;
        win_n = 0;
        g_hc_fight = false;
        hc_sweep(true);
        g_hc_peds.clear();
        if (++fights >= 3) {
            g_hc_state = -1;
            g_hc_why = "The game kept putting its own colour back: any colour is off until the game is started again.";
            logf("hair colour: off for this run of the game - it put its own colour back three times over");
            return;
        }
        g_hc_pause_until = g_now + 30.0;
        logf("hair colour: the game keeps putting its own colour back (%s) - the game's colours for 30 s, then ours again", one ? "on one hair, over and over" : "hundreds of times in 2 s");
        return;
    }
    if (scan)
        hc_sweep(false);
}
// for the panel: why any colour does not show now (nullptr: it does)
const char* hc_note(int t)
{
    if (g_hc_state < 0)
        return g_hc_why.c_str();
    if (g_hc_state == 0)
        return "One moment: the game is still loading its colours.";
    if (g_now < g_hc_pause_until)
        return "The game keeps putting its own colour back. Any colour rests for half a minute.";
    for (const auto& s : g_hc_slot)
        if (s.live && t >= 0 && t < HC_N && s.fails[t] >= HC_TRIES)
            return "Any colour could not be set up in this run of the game. The log says why.";
    return nullptr;
}
void hc_shutdown()  // this copy of the mod goes: the hair gets the game's names back (our records stay in its tables)
{
    if (g_hc_state == 1 && !g_hc_orig.empty())
        hc_sweep(true);
    g_hc_peds.clear();
}
