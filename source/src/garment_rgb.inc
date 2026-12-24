#include "garment_rgb.hpp"
namespace clothing_rgb
{
constexpr int toggle = 972, next = 973, apply = 974, reset = 975, prev = 976;
bool &open = material_rgb::garmentPage;
std::vector<Snapshot> worn;
std::vector<Preview> edits;
size_t current = 0;
int revision = 1;
uint32_t session = 1;
void prime();
bool valid(uintptr_t a)
{
    return a >= 0x10000 && a < 0x7ffffffff000ULL && !(a & 7);
}
bool ptrAt(uintptr_t a, uintptr_t &p)
{
    return rd(a, p) && valid(p);
}
// A layout mismatch disables dyeing independently of preset selection.
// Check both the request path and the code consuming the layer colours.
bool profile()
{
    static const Site request{0x4d36f0, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53,
                                         0x48, 0x81, 0xec, 0x90, 0,    0,    0,    0x48, 0x89, 0xce}};
    static const Site setup{0x35b55d5, {0x0f, 0xb6, 0x54, 0x08, 0x25, 0x44, 0x0f, 0xb6, 0x4c, 0x08, 0x24,
                                        0x48, 0x89, 0xf1, 0x89, 0x54, 0x24, 0x20, 0x44, 0x89, 0xf2}};
    static const Site populate{0x4d3b83,
                               {0x4c, 0x89, 0xf1, 0xe8, 0xf5, 0x7e, 0x2f, 0x01, 0xba, 0, 0x0f, 0, 0, 0x4c, 0x89, 0xf1}};
    static const Site commit{0x4d3910, {0x89, 0xd0, 0x48, 0xc1, 0xe0, 0x07, 0x44, 0x89, 0x44, 0x01, 0x74, 0xc3}};
    return site_ok(request) && site_ok(setup) && site_ok(populate) && site_ok(commit);
}
bool offsetOk(uint32_t v)
{
    return v > 0 && !(v % 0xf00) && v < 320 * 0xf00;
}
// garment_any (modmee.ini): bit 1 = the forced tile colour route for pieces that have a
// material preset but no live tile colour; bit 2 = the tint probe; bit 4 = route 2, a block of
// our own for pieces with no preset at all; bit 8 (with 4) = route 2 borrows a worn preset
// instead of the bare one. 0 (the default) keeps 0.35 behaviour exactly.
bool anyRoute(int bit)
{
    return (g_cfg.garment_any & bit) != 0;
}
// Why a slot is or is not colourable. The census logs it for every worn piece.
enum PieceStage : int
{
    stLayered = 0,  // live tile colour: the proven route
    stForced,       // preset without a live tile colour: garment_any=1 route
    stLists,        // the actor's piece lists are not readable
    stNotReady,     // the piece record is not marked built, or its gate is closed
    stNoPreset,     // no material preset: the colour comes from a texture or palette
    stFields,       // a field of the record is unreadable or out of range
    stNoTable,      // the preset's parameter list is empty and unreadable
    stNoBlock,      // no own parameter block (offset 0 or out of range)
    stKeptBlock,    // no preset and the game keeps the block of every material: no route
};
// stNoPreset is a piece the game gives the default block (route 2 with garment_any bit 4).
const char *stageName(int st)
{
    static const char *const names[] = {"layered", "forced", "lists", "not-ready", "no-preset", "fields", "no-table", "no-block",
                                        "kept-block"};
    return st >= 0 && st < int(sizeof names / sizeof *names) ? names[st] : "?";
}
// Route 2 (garment_any bit 4) reads, all mirrored from the game's own loop:
// 1 when every material of the model carries shader variable 99177ad3 (or it has none): the
// loop then leaves the piece's block offset alone (0x35b5622..0x35b565f, lookup 0x4f42240),
// the block belongs to something else. 0 when one lacks it: the loop gives the piece the
// default block (0x35b56af). -1 unreadable.
int keepsBlock(uintptr_t model)
{
    uintptr_t group = 0, mats = 0;
    uint16_t n = 0;
    if (!ptrAt(model + 0x10, group) || !rd(group + 0x18, n) || n > 256 || (n && !ptrAt(group + 0x10, mats)))
        return -1;
    for (unsigned k = 0; k < n; ++k)
    {
        uintptr_t material = 0, shader = 0, vars = 0;
        uint8_t count = 0;
        uint16_t at = 0;
        if (!ptrAt(mats + k * 8, material) || !ptrAt(material, shader) || !ptrAt(shader + 0xc98, vars) ||
            !rd(vars + 8 + 3, count) || !rd(vars + 8 + 0xe, at))
            return -1;
        bool found = false;
        for (unsigned j = 0; j < count && !found; ++j)
        {
            uint32_t entry = 0;
            if (!rd(vars + 8 + at + j * 8, entry))
                return -1;
            found = entry >> 2 == (0x99177ad3u & 0x3fffffffu);
        }
        if (!found)
            return 0;
    }
    return 1;
}
// Blocks route 2 put on a piece (per actor, slot and item), so the reader still admits the
// piece once its offset is no longer 0, and Restore can put back render+0x5c, which the
// request sets to -1 when the piece has no wrinkle texture (0x4d384a).
struct OwnBlock
{
    uintptr_t actor;
    uint32_t slot, item, offset, wrinkle;
};
std::vector<OwnBlock> owned;
bool ownedBlock(const Garment &g, uint32_t offset)
{
    return offset && std::any_of(owned.begin(), owned.end(), [&](const OwnBlock &o) {
               return o.actor == g.actor && o.slot == g.slot && o.item == g.item && o.offset == offset;
           });
}
// After a request: the new offset; the value of render+0x5c from before the FIRST request stays.
void own(const Garment &g, uint32_t offset, uint32_t wrinkle)
{
    for (auto &o : owned)
        if (o.actor == g.actor && o.slot == g.slot && o.item == g.item)
        {
            o.offset = offset;
            return;
        }
    if (owned.size() >= 128)
        owned.erase(owned.begin());
    owned.push_back({g.actor, g.slot, g.item, offset, wrinkle});
}
// After Restore: forget the piece; `wrinkle` gets the value from before our first request.
bool disown(const Garment &g, uint32_t &wrinkle)
{
    for (auto it = owned.begin(); it != owned.end(); ++it)
        if (it->actor == g.actor && it->slot == g.slot && it->item == g.item)
        {
            wrinkle = it->wrinkle;
            owned.erase(it);
            return true;
        }
    return false;
}
uintptr_t donorOf(uintptr_t ped);
// A worn piece without a preset (the game's loop 0x35b55f1). Admitted for route 2 only when the
// game gives it the default block: offset 0, or a block of ours.
bool sampleBare(uintptr_t ped, unsigned i, Snapshot &s, uintptr_t models, int routes, int &st)
{
    auto &g = s.g;
    const auto rec = g.list + 0x110 * i;
    st = stFields;
    if (!rd(rec + 0x24, g.wear) || !rd(rec + 0x25, g.blend) || !g.item || g.item == 0xffffffffu)
        return false;
    uintptr_t model = 0;
    for (int k : {48, 24, 0})
        if (ptrAt(models + i * 80 + k, model))
        {
            g.piece = model;
            break;
        }
    // No model: the loop does no block work for the piece at all.
    if (!g.piece)
        return false;
    const int keeps = keepsBlock(g.piece);
    if (keeps < 0)
        return false;
    st = stKeptBlock;
    if (keeps)
        return false;
    // The loop sets 0; anything else is ours or the loop has not run since the piece changed.
    st = stNotReady;
    if (s.offset && !ownedBlock(g, s.offset))
        return false;
    st = stNoPreset;
    if (!(routes & 4))
        return false;
    s.route = routeBare;
    s.donor = routes & 8 ? donorOf(ped) : 0;
    return true;
}
// Read one bounded slot only after all parallel arrays cover it. The renderer
// owns offset. The stock material table must never be modified in place.
// `routes`: the garment_any bits that may admit a piece (1 forced, 4 no preset, 8 borrow);
// `stage` reports the first reason a slot was refused.
bool sampleAny(uintptr_t ped, unsigned i, Snapshot &s, int routes, int *stage)
{
    const bool any = (routes & 1) != 0;
    auto &g = s.g;
    g.actor = ped;
    g.slot = i;
    int unused = 0;
    int &st = stage ? *stage : unused;
    st = stLists;
    uint32_t count = 0, n = 0, gate = 0, capacity = 0;
    uintptr_t state = 0, models = 0, model = 0;
    uint8_t ready = 0;
    if (!valid(ped) || i >= 64 || !ptrAt(ped + 0x28, g.handler) || !ptrAt(g.handler + 0x150, g.appearance) ||
        !rd(g.appearance + 0x1c, count) || count > 64 || i >= count || !ptrAt(g.appearance + 0x20, g.list) ||
        !rd(g.appearance + 0x28, n) || n > 64 || i >= n || !ptrAt(g.appearance + 0x30, models) ||
        !ptrAt(g.handler + 0x300, g.render) || !ptrAt(g.handler + 0x870, state) || !rd(state + 12, capacity) ||
        capacity > 128 || i >= capacity || !ptrAt(state + 16, g.textureList))
        return false;
    auto rec = g.list + 0x110 * i;
    st = stFields;
    if (!rd(rec + 0x10, g.item) || !rd(rec + 0x1c, g.place) || !rd(g.render + i * 128 + 0x74, s.offset))
        return false;
    // Same checks, in the order of the game's per-piece loop (0x35b55a4..0x35b55cf), so the
    // census names the branch the game took: gate 0 = no block request at all; no preset =
    // 0x35b55f1 (the offset is left alone when every material of the piece carries shader
    // variable 99177ad3, else set to 0); not built (+0x26 != 1) or no parameter table =
    // offset 0, the default block.
    st = stNotReady;
    if (!rd(g.handler + 0x318 + i * 4, gate) || !gate)
        return false;
    st = stFields;
    uintptr_t raw = 0;
    if (!rd(rec + 8, raw))
        return false;
    if (!raw)
        return sampleBare(ped, i, s, models, routes, st);
    if (!ptrAt(rec + 8, g.preset))
        return false;
    st = stNotReady;
    if (!rd(rec + 0x26, ready) || ready != 1)
        return false;
    st = stNoPreset;
    if (!ptrAt(g.preset + 8, g.table))
        return false;
    st = stFields;
    if (!rd(rec + 0x24, g.wear) || !rd(rec + 0x25, g.blend) || !g.item || g.item == 0xffffffffu ||
        !rd(g.table + 4, g.flags) || !rd(g.table + 0x7c, g.size) || g.size > 512)
        return false;
    st = stNoTable;
    // An empty list has no array to read; only the forced route can use it.
    if (g.size ? !ptrAt(g.table + 0x80, g.colours) : !any || !rd(g.table + 0x80, g.colours))
        return false;
    st = stFields;
    for (int k : {48, 24, 0})
        if (ptrAt(models + i * 80 + k, model))
        {
            g.piece = model;
            break;
        }
    if (!g.piece)
        return false;
    s.params.resize(g.size);
    if (g.size && !safe_read(g.colours, s.params.data(), g.size * sizeof(Parameter)))
        return false;
    st = stNoBlock;
    if (!offsetOk(s.offset))
        return false;
    if (std::any_of(s.params.begin(), s.params.end(), usable))
    {
        st = stLayered;
        return true;
    }
    st = stForced;
    if (!any)
        return false;
    s.route = routeForced;
    return true;
}
// garment_any bit 8: the first preset the same actor wears whose colour list is in key order
// (the forced route's insertion relies on it). One search per actor and frame.
uint32_t donorItem = 0;
uintptr_t donorOf(uintptr_t ped)
{
    static uintptr_t lastPed = 0, lastDonor = 0;
    static double lastAt = -1;
    if (ped == lastPed && g_now == lastAt)
        return lastDonor;
    lastPed = ped;
    lastAt = g_now;
    lastDonor = 0;
    for (unsigned i = 0; i < 64 && !lastDonor; ++i)
    {
        Snapshot d;
        if (sampleAny(ped, i, d, 1, nullptr) && d.g.preset && d.params.size() + forcedSlots <= 512 &&
            std::is_sorted(d.params.begin(), d.params.end(), [](const Parameter &a, const Parameter &b) { return a.key < b.key; }))
        {
            lastDonor = d.g.preset;
            donorItem = d.g.item;
        }
    }
    return lastDonor;
}
bool sample(uintptr_t ped, unsigned i, Snapshot &s)
{
    return sampleAny(ped, i, s, g_cfg.garment_any, nullptr);
}
// GUESS G3 (garment_any bit 2, a probe, not a feature): pieces without a material preset take
// their colour from a texture every wearer shares. The only per-character operation known for
// them is the entity material vector native (colour-material.md section 3: peds pass its entity
// check; whether a ped draw honours it is unproven, and it cannot pick one piece). The probe
// sets `tintoverride` to magenta on the F5 copy only, never on the played character or an NPC;
// the copy goes away when F5 closes, so nothing is left to undo (GUESS G4). T-G4 reads the result.
void probeTint(uintptr_t ped)
{
    static uintptr_t done = 0;
    if (!ped || ped == done)
        return;
    if (ped == real_player_ptr())
    {
        logf("Garment any: tint probe skipped, the editor is on the played character itself");
        return;
    }
    done = ped;
    const auto handle = entity_guid(ped);
    const auto pack = [](float a, float b) {
        return uint64_t(std::bit_cast<uint32_t>(a)) | uint64_t(std::bit_cast<uint32_t>(b)) << 32;
    };
    int accepted = 0;
    for (int slot = 0; slot < 6; ++slot)
    {
        vise::NativeCall nc{};
        nc.push_handle(handle);
        nc.push_i32(slot);
        nc.push_u32(0xf08653a5u);  // joaat("tintoverride")
        nc.push_u64(pack(1.f, 0.f));
        nc.push_u64(pack(1.f, 1.f));
        accepted += call(0x81DAE8386FD92B07ULL, nc);  // _SET_MATERIAL_VECTOR_FOR_ENTITY
    }
    logf("Garment any: tint probe on the F5 copy, %d of 6 slots accepted (magenta tintoverride)", accepted);
}
// One line per worn piece of the F5 copy whenever its outfit changes: which pieces the wheel
// reaches and why the others are refused. Reads only; runs with garment_any=0 too.
struct WornPiece
{
    uint32_t item, place;
    int stage;
    bool operator==(const WornPiece &) const = default;
};
std::vector<WornPiece> seen;
int stageOf(uint32_t item)
{
    for (auto &e : seen)
        if (e.item == item)
            return e.stage;
    return -1;
}
void census(uintptr_t ped)
{
    std::vector<WornPiece> now;
    struct Line
    {
        unsigned slot;
        uint32_t offset, size, tiles, live;
        bool sorted;
    };
    // Which pieces the wheel reaches with the switch as it is now.
    auto reaches = [](int st) {
        return st == stLayered || (st == stForced && anyRoute(1)) || (st == stNoPreset && anyRoute(4));
    };
    std::vector<Line> lines;
    for (unsigned i = 0; i < 64; ++i)
    {
        Snapshot s;
        int st = stLists;
        sampleAny(ped, i, s, 1 | 4, &st);
        if (st == stLists || !s.g.item || s.g.item == 0xffffffffu)
            continue;
        now.push_back({s.g.item, s.g.place, st});
        // sorted 0: the colour list is not in ascending key order, which the builder's single
        // cursor (see Copy::prepare) relies on; the forced route would then not be read.
        lines.push_back({i, s.offset, uint32_t(s.params.size()),
                         uint32_t(std::count_if(s.params.begin(), s.params.end(), tileSlot)),
                         uint32_t(std::count_if(s.params.begin(), s.params.end(), usable)),
                         std::is_sorted(s.params.begin(), s.params.end(),
                                        [](const Parameter &a, const Parameter &b) { return a.key < b.key; })});
    }
    // A new garment_any value logs every piece again (its wheel flag may have changed).
    static int bits = -1;
    if (now == seen && bits == g_cfg.garment_any)
        return;
    const bool again = bits != g_cfg.garment_any;
    bits = g_cfg.garment_any;
    // Only new or changed pieces get a line: an outfit change does not repeat the whole body.
    const auto old = again ? std::vector<WornPiece>{} : std::move(seen);
    seen = std::move(now);
    size_t reach = 0;
    for (size_t k = 0; k < seen.size(); ++k)
    {
        const auto &e = seen[k];
        const auto &l = lines[k];
        reach += reaches(e.stage);
        if (std::find(old.begin(), old.end(), e) == old.end())
            logf("Garment any: slot %u item %08x place %08x %s, %u entries, %u tile, %u live, block %u, sorted %d, wheel %d",
                 l.slot, e.item, e.place, stageName(e.stage), l.size, l.tiles, l.live, l.offset, int(l.sorted),
                 int(reaches(e.stage)));
    }
    logf("Garment any: %zu worn pieces, wheel reaches %zu, garment_any=%d", seen.size(), reach, g_cfg.garment_any);
    if (anyRoute(2) && std::any_of(seen.begin(), seen.end(), [](const WornPiece &e) {
            return e.stage == stNoPreset || e.stage == stKeptBlock;
        }))
        probeTint(ped);
}
uintptr_t actor()
{
    if (!g_cc.open || g_cc.cmp || g_load_screen || g_load_now)
        return 0;
    if (g_pe.on)
    {
        // An Any person edit is local to its current copy, including on close.
        auto p = cc_doll_ptr();
        if (!p || !g_doll.want || cc_doll_unseen() || g_doll.mir || g_pe.session <= 0 || !g_pe.base_ok || g_pe.look_apply ||
            !g_pe.model || g_pe.model != g_doll.model || g_pe.who != g_doll.who || g_doll.want_who != g_doll.who)
            return 0;
        auto real = real_player_ptr();
        return real && real != p && ped_ptr_by_handle(g_doll.h) == p ? p : 0;
    }
    if (g_npc_browse || (g_cc_who != PERSCHAR_LUCIA && g_cc_who != PERSCHAR_JASON))
        return 0;
    return cc_pose_target();
}
void refresh()
{
    static double due = 0;
    static uintptr_t last = 0;
    if (open && !material_rgb::garmentActive())
        open = false;
    // Discover editable pieces before offering the button. Avoid moving
    // the catalogue rows under the cursor while a temporary outfit is on.
    auto p = g_cc.open && (g_ed_on || g_cc.page == P_WHO || material_rgb::clothes()) ? actor() : 0;
    if (!open && p && last == p && su_tryon_on())
        return;
    if (!g_cc.open)
        edits.clear();
    if (!p)
    {
        open = false;
        seen.clear();
        if (last || !worn.empty())
        {
            worn.clear();
            current = 0;
            last = 0;
            ++revision;
            ++session;
        }
        return;
    }
    if (last == p && g_now < due)
        return;
    due = g_now + 0.35;
    bool changed = last != p;
    last = p;
    std::vector<Snapshot> now;
    bool ok = profile();
    if (ok)
        for (unsigned i = 0; i < 64; ++i)
        {
            Snapshot s;
            if (sample(p, i, s))
                now.push_back(std::move(s));
        }
    if (ok)
        census(p);
    if (now.empty()) open = false;
    if (changed || now != worn)
    {
        // A card opens the controls for a single item. Never silently point
        // its wheel at the next piece when the outfit is rebuilt.
        if (open && !g_pe.on && (changed || current >= now.size() || current >= worn.size() ||
            worn[current].g.item != now[current].g.item || worn[current].g.place != now[current].g.place))
            open = false;
        edits.erase(std::remove_if(edits.begin(), edits.end(),
                                   [&](auto &e) {
                                       return std::none_of(now.begin(), now.end(), [&](auto &s) { return e.matches(s); });
                                   }),
                    edits.end());
        if (current >= now.size())
            current = 0;
        worn = std::move(now);
        ++session;
        if (open) prime();
        ++revision;
    }
}
// The game calls below sit in functions of their own without C++ objects (MSVC: __try cannot
// share a function with object unwinding, C2712).
bool request(const Garment &g, uintptr_t arg)
{
    using Request = void (*)(uintptr_t, uint32_t, uintptr_t, uint32_t, uint32_t);
    __try
    {
        reinterpret_cast<Request>(g_base + 0x4d36f0)(g.handler, g.slot, arg, g.wear, g.blend);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}
// 0x4d3910(render, i, v): render+i*0x80+0x74 = v (the block offset); 0x4d3920(handler+0x2f0, i, v):
// handler+0x418+i*4 = v. The game's loop calls both with 0 for a piece without a preset.
bool store(uint32_t rva, uintptr_t first, uint32_t slot)
{
    using Store = void (*)(uintptr_t, uint32_t, uint32_t);
    __try
    {
        reinterpret_cast<Store>(g_base + rva)(first, slot, 0);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}
bool poke(uintptr_t at, uint32_t v)
{
    __try
    {
        *reinterpret_cast<volatile uint32_t *>(at) = v;
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}
bool profileBare()
{
    static const Site loopStore{0x4d3920, {0x48, 0x63, 0xc2, 0x44, 0x89, 0x84, 0x81, 0x28, 0x01, 0x00, 0x00, 0xc3}};
    return site_ok(loopStore);
}
// arg: our preset copy, or the piece's own preset to restore it. A piece without a preset
// (route 2) has g.preset 0, so its restore comes here with arg 0.
bool invoke(const Garment &g, uintptr_t arg)
{
    if (g.preset)
        return arg && request(g, arg);
    if (!profileBare() || !valid(g.render) || !valid(g.handler) || g.slot >= 64)
        return false;
    const uintptr_t wrinkleAt = g.render + g.slot * 128 + 0x5c, offsetAt = g.render + g.slot * 128 + 0x74;
    uint32_t wrinkle = 0, before = 0, after = 0;
    if (!arg)
    {
        // Route 2 Restore: the game's own step for a piece without a preset (0x35b561d, 0x35b56bc).
        if (!store(0x4d3920, g.handler + 0x2f0, g.slot) || !store(0x4d3910, g.render, g.slot))
            return false;
        uint32_t now = 0;
        if (disown(g, wrinkle) && wrinkle != 0xffffffffu && rd(wrinkleAt, now) && now == 0xffffffffu)
            poke(wrinkleAt, wrinkle);
        return true;
    }
    if (!rd(wrinkleAt, wrinkle) || !rd(offsetAt, before) || !request(g, arg) || !rd(offsetAt, after))
        return false;
    if (after)
        own(g, after, wrinkle);
    // One line per piece and mode, not per wheel step. The bare table is zero from +4 to +0x48
    // (flags, base materials, tiles); a borrowed one carries the donor's.
    uintptr_t table = 0;
    bool borrowed = false;
    if (rd(arg + 8, table))
        for (uint32_t at = 4, v = 0; at < 0x48 && !borrowed; at += 4)
            borrowed = rd(table + at, v) && v;
    static uint64_t told = 0;
    const uint64_t key = uint64_t(g.item) << 1 | uint64_t(borrowed);
    if (told != key)
    {
        told = key;
        if (borrowed)
            logf("Garment any: item %08x slot %u own block %u -> %u, preset borrowed from item %08x", g.item, g.slot, before, after,
                 donorItem);
        else
            logf("Garment any: item %08x slot %u own block %u -> %u, bare preset", g.item, g.slot, before, after);
    }
    return true;
}
// garment_any: colours kept across game starts, per character and item (the 0.35 choices last
// one session). Only while the switch is on: with garment_any=0 the file is neither read nor
// written. A kept choice is an ordinary session choice again after loading, so the same
// checks decide when it is put on (the exact item, place and original colours, worn once).
std::filesystem::path keepPath()
{
    return g_dir / MM_BASE L"_garment_colours.txt";
}
constexpr char keepTitle[] = "Modmee garment colours 1";
std::string keepText(const std::vector<Choice> &all)
{
    std::string out = std::string(keepTitle) + "\n";
    for (auto &c : all)
    {
        if (c.restore || c.source.params.size() > 512)
            continue;
        char b[96];
        snprintf(b, sizeof b, "%08x %08x %08x %08x %u %06x %u ", c.who, c.source.g.item, c.source.g.place, c.source.g.flags,
                 unsigned(c.source.route), c.rgb & 0xffffff, unsigned(c.source.params.size()));
        out += b;
        for (auto &p : c.source.params)
        {
            snprintf(b, sizeof b, "%08x%08x%02x%02x%04x", p.key, p.value, unsigned(p.layer), unsigned(p.part), unsigned(p.reserved));
            out += b;
        }
        out += "\n";
    }
    return out;
}
// Strict: one malformed line refuses the whole file, and nothing is guessed.
bool keepParse(std::istream &in, std::vector<Choice> &out)
{
    std::string line;
    if (!std::getline(in, line) || line != keepTitle)
        return false;
    auto hex = [](const std::string &t, size_t at, size_t n, uint32_t &v) {
        if (at + n > t.size())
            return false;
        v = 0;
        for (size_t i = at; i < at + n; ++i)
        {
            const char c = t[i];
            const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (d < 0)
                return false;
            v = v << 4 | uint32_t(d);
        }
        return true;
    };
    while (std::getline(in, line))
    {
        // who item place flags route rgb count, then count entries of 24 hex digits
        uint32_t who = 0, item = 0, place = 0, flags = 0, route = 0, rgb = 0;
        if (out.size() >= 64 || line.size() < 46 || line[8] != ' ' || line[17] != ' ' || line[26] != ' ' || line[35] != ' ' ||
            line[37] != ' ' || line[44] != ' ' || !hex(line, 0, 8, who) || !hex(line, 9, 8, item) || !hex(line, 18, 8, place) ||
            !hex(line, 27, 8, flags) || !hex(line, 36, 1, route) || !hex(line, 38, 6, rgb) || route > routeBare || !item ||
            item == 0xffffffffu)
            return false;
        const auto gap = line.find(' ', 45);
        if (gap == std::string::npos || gap == 45 || gap > 48 || line.find_first_not_of("0123456789", 45) != gap)
            return false;
        const auto count = size_t(atoi(line.c_str() + 45));
        // Route 2 pieces have no colour list of their own.
        if (count > 512 || line.size() != gap + 1 + count * 24 || (route == routeBare && (count || flags)))
            return false;
        Choice c{who, {}, rgb, false, {}, {}};
        auto &s = c.source;
        s.g.item = item;
        s.g.place = place;
        s.g.flags = flags;
        s.g.size = uint32_t(count);
        s.route = uint8_t(route);
        s.params.resize(count);
        for (size_t k = 0; k < count; ++k)
        {
            const auto at = gap + 1 + k * 24;
            uint32_t layer = 0, part = 0, reserved = 0;
            auto &q = s.params[k];
            if (!hex(line, at, 8, q.key) || !hex(line, at + 8, 8, q.value) || !hex(line, at + 16, 2, layer) ||
                !hex(line, at + 18, 2, part) || !hex(line, at + 20, 4, reserved))
                return false;
            q.layer = uint8_t(layer);
            q.part = uint8_t(part);
            q.reserved = uint16_t(reserved);
        }
        // The layered route needs a live tile colour in the kept list; the forced route none.
        if ((baseColour(s) < 0) || (route == routeLayered) != std::any_of(s.params.begin(), s.params.end(), usable))
            return false;
        if (std::any_of(out.begin(), out.end(), [&](const Choice &o) { return o.who == who && sameDesign(o.source, s); }))
            return false;
        out.push_back(std::move(c));
    }
    return in.eof();
}
void keep(const std::vector<Choice> &choices)
{
    if (!g_cfg.garment_any)
        return;
    static std::string last;
    const auto text = keepText(choices);
    if (text == last)
        return;
    std::error_code ec;
    const auto tmp = g_dir / MM_BASE L"_garment_colours.tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f.write(text.data(), std::streamsize(text.size()));
        f.flush();
        if (!f)
        {
            std::filesystem::remove(tmp, ec);
            return;
        }
    }
    std::filesystem::rename(tmp, keepPath(), ec);
    if (ec)
    {
        std::filesystem::remove(tmp, ec);
        return;
    }
    last = text;
}
void recall(std::vector<Choice> &choices)
{
    // Read once, at the first sync with the switch on (modmee.ini is re-read every second).
    static bool done = false;
    if (done || !g_cfg.garment_any)
        return;
    done = true;
    std::error_code ec;
    const auto size = std::filesystem::file_size(keepPath(), ec);
    if (ec || size > 2000000)
        return;
    std::ifstream f(keepPath(), std::ios::binary);
    std::vector<Choice> kept;
    if (!keepParse(f, kept))
    {
        logf("Garment any: kept colours not readable, left alone");
        return;
    }
    for (auto &c : kept)
        if (choices.size() < 64 && std::none_of(choices.begin(), choices.end(), [&](const Choice &o) {
                return o.who == c.who && sameDesign(o.source, c.source);
            }))
            choices.push_back(std::move(c));
    logf("Garment any: %zu kept colours read", kept.size());
}
std::vector<Choice> choices;
bool fault = false;
void remember(const Snapshot &source, uint32_t rgb, bool restore)
{
    auto owner = g_cc_who;
    ownlook::dye_put(owner, source.g.item, source.g.place, restore ? -1 : int(rgb));
    for (auto &choice : choices)
        if (choice.who == owner && sameDesign(source, choice.source))
        {
            choice.rgb = rgb;
            choice.restore = restore;
            choice.doll = source;
            choice.retries = 0;
            choice.since = -1;
            choice.pending = true;
            choice.dollBack = restore;
            keep(choices);
            return;
        }
    if (!restore)
    {
        choices.push_back({owner, source, rgb, false, {}, source});
        keep(choices);
    }
}
bool busy();
bool eligibleWorld();
using MaterialResult=modmee::material::Result;
modmee::material::Session materialSession()
{
    const bool editor=g_cc.open;
    return {editor ? actor() : eligibleWorld() ? real_player_ptr() : 0,
            editor ? g_cc_who : g_who_played,g_load_over_gen,g_wd_gen,
            editor && g_subj.on ? g_subj.since : 0,editor,g_pe.on};
}
MaterialResult submitMaterial(const modmee::material::Session& owner,const Snapshot& s,
                              uintptr_t argument,Snapshot& after)
{
    return modmee::material::commit(s,after,
        [&]{return owner.actor && owner.actor==s.g.actor && owner==materialSession() && !busy();},
        [&](Snapshot& snap){return sample(owner.actor,s.g.slot,snap);},
        [&]{return invoke(s.g,argument);});
}
// LinkoArts (fork): the dyes of the look (own_colours.inc: its text, Undo, the window outside) are what the choices follow.
void follow(uint32_t owner, const std::vector<Snapshot> &all)
{
    const auto renew = [](Choice &c) { c.pending = true, c.dollBack = false, c.retries = 0, c.since = -1; };
    const auto &want = ownlook::dyes(owner);
    for (const auto &d : want)
    {
        const Snapshot *one = nullptr;
        bool two = false;
        for (const auto &s : all)
            if (s.g.item == d.item && s.g.place == d.place) two = one != nullptr, one = &s;
        if (!one || two)
            continue;
        const auto at = std::find_if(choices.begin(), choices.end(), [&](const Choice &c) { return c.who == owner && sameDesign(c.source, *one); });
        if (at == choices.end())
        {
            if (choices.size() < 64) choices.push_back({owner, *one, d.rgb, false, {}, {}});
        }
        else if (at->rgb != d.rgb || at->restore)
            at->rgb = d.rgb, at->restore = false, at->doll = {}, renew(*at);
    }
    for (auto &c : choices)
        if (c.who == owner && !c.restore && std::none_of(want.begin(), want.end(), [&](const ownlook::Dye &d) { return d.item == c.source.g.item && d.place == c.source.g.place; }))
            c.restore = true, renew(c);
}
void sync()
{
    static double due = 0;
    static modmee::material::Session last{};
    static std::vector<Snapshot> previous;
    recall(choices);
    if (fault || (choices.empty() && ownlook::dyes(g_cc.open ? g_cc_who : g_who_played).empty()) || g_pe.on || g_load_screen || g_load_now)
    {
        last = {};
        return;
    }
    if (g_now < due)
        return;
    due = g_now + (g_cc.open && g_now < ownlook::g_hurry ? 0.06 : 0.45);
    const auto key=materialSession();
    const bool editor=key.editor;
    const auto ped=key.actor;
    static double reportAt = 0;
    const bool report = !editor && g_now >= reportAt;
    if (report)
        reportAt = g_now + 30;
    if (!ped || busy() || !profile())
    {
        if (report)
            logf("Garment RGB waiting for player %d, busy %d, profile %d", !!ped, busy(), profile());
        last = {};
        return;
    }
    const auto owner=key.who;
    std::vector<Snapshot> all;
    for (unsigned i = 0; i < 64; ++i)
    {
        Snapshot s;
        if (sample(ped, i, s))
            all.push_back(std::move(s));
    }
    if (report)
        logf("Garment RGB player %08x, %zu layered items, %zu choices, stable %d", owner, all.size(), choices.size(),
             last == key && all == previous);
    if (last != key || all != previous)
    {
        last = key;
        previous = all;
        return;
    }
    follow(owner, all);
    for (auto it = choices.begin(); it != choices.end();)
    {
        auto &pick = *it;
        if (pick.who != owner || !pick.allow(g_now) || (editor && pick.restore && pick.dollBack))
        {
            ++it;
            continue;
        }
        const auto *selected = uniqueMatch(all, pick.source);
        auto &bound = editor ? pick.doll : pick.world;
        // Reset only a world material that is still in the exact state we left it in.
        if (pick.restore && editor && (!selected || !bound.g.actor || *selected != bound))
        {
            pick.dollBack = true;  // nothing of ours on this copy; the player's own waits for the editor to close
            ++it;
            continue;
        }
        if (pick.restore && (!selected || !bound.g.actor || *selected != bound))
        {
            it = choices.erase(it);
            keep(choices);
            continue;
        }
        if (!selected)
        {
            if (report)
            {
                logf("Garment RGB no unique match for %08x at %08x", pick.source.g.item, pick.source.g.place);
                // Which field keeps a worn piece of the same item from matching the choice.
                for (const auto &a : all)
                    if (a.g.item == pick.source.g.item)
                        logf("Garment RGB candidate %08x slot %u place %08x/%08x flags %x/%x entries %zu/%zu same %d route %u/%u",
                             a.g.item, a.g.slot, a.g.place, pick.source.g.place, a.g.flags, pick.source.g.flags, a.params.size(),
                             pick.source.params.size(), int(a.params == pick.source.params), unsigned(a.route),
                             unsigned(pick.source.route));
            }
            ++it;
            continue;
        }
        auto &s = *selected;
        if (!pick.restore && (editor || !pick.pending) && bound == s)
        {
            if (editor && std::none_of(edits.begin(), edits.end(), [&](const auto &e) { return e.matches(s); }))
                edits.push_back({s, s.offset, pick.rgb});
            ++it;
            continue;
        }
        Copy copy;
        if (!pick.restore && !copy.prepare(s, pick.rgb, safe_read))
        {
            ++it;
            continue;
        }
        Snapshot after;
        const auto result=submitMaterial(key,s,pick.restore ? s.g.preset : uintptr_t(copy.preset.data()),after);
        if (result==MaterialResult::Stale || result==MaterialResult::Changed) {
            last={};
            return;
        }
        if (result==MaterialResult::Refused) {
            fault=true;
            logf("Garment RGB stopped after a failed refresh");
            return;
        }
        if (result==MaterialResult::Unchanged) {
            ++pick.retries;
            ++it;
            continue;
        }
        logf("Garment RGB %s %s %u #%06x %u -> %u route %u", editor ? "preview" : "world", pick.restore ? "restore" : "wear",
             s.g.slot, pick.rgb, s.offset, after.offset, unsigned(s.route));
        if (pick.restore && editor)
        {
            edits.erase(std::remove_if(edits.begin(), edits.end(), [&](const auto &e) { return e.base.g.slot == s.g.slot; }), edits.end());
            pick.dollBack = true, bound = after;
            ++it;
            continue;
        }
        if (pick.restore)
        {
            choices.erase(it);
            keep(choices);
            return;
        }
        if (editor)
        {
            edits.erase(std::remove_if(edits.begin(), edits.end(), [&](const auto &e) {
                return e.base.g.slot == s.g.slot;
            }), edits.end());
            edits.push_back({s, after.offset, pick.rgb});
        }
        else
            pick.pending = false;
        bound = after;
        ++pick.retries;
    }
}

void press(int action, int rev, bool live = false)
{
    if ((g_cc.page != P_WHO && !material_rgb::clothes()) || !actor() || g_cc.cmp)
        return;
    if (action == toggle)
    {
        if (!open && (fault || worn.empty() || worn.front().g.actor != actor()))
            return;
        open = !material_rgb::garmentActive();
        ++session;
        material_rgb::garmentHost = g_cc.page;
        if (material_rgb::clothes())
        {
            if (open)
            {
                const int kind = g_wd_sel[cc_wd_index(g_cc.page)];
                for (size_t i = 0; i < worn.size(); ++i)
                    if (wd_kind_of(worn[i].g.item) == kind) { current = i; break; }
            }
            g_cc.top = g_cc.sel = 0;
            g_cc.search.clear();
            g_clothcolour.kind = -1;
        }
        if (open) prime();
        ++revision;
        return;
    }
    if ((!material_rgb::garmentActive() && !(live && material_rgb::clothes())) ||
        worn.empty() || current >= worn.size() || rev != revision)
        return;
    if (action == next || action == prev)
    {
        current = (current + (action == next ? 1 : worn.size() - 1)) % worn.size();
        ++session;
        prime();
        ++revision;
        return;
    }

    static double due = 0;
    if (fault || !profile())
    {
        g_cc_note = "Garment RGB unavailable on this build.";
        return;
    }
    if (busy() || (!live && action != reset && g_now < due))
    {
        g_cc_note = "Unavailable during a transition or save.";
        return;
    }
    auto &s = worn[current];
    auto it = std::find_if(edits.begin(), edits.end(), [&](auto &e) { return e.matches(s); });
    bool undo = action == reset;
    if (undo && it == edits.end())
        return;
    if (!undo && action != apply)
        return;
    if (!undo && !g_pe.on && choices.size() >= 64 && std::none_of(choices.begin(), choices.end(), [&](const auto &c) {
            return c.who == g_cc_who && sameDesign(c.source, s);
        }))
    {
        g_cc_note = "Session colour limit reached.";
        return;
    }
    if (!uniqueMatch(worn, s))
    {
        g_cc_note = "Matching pieces cannot be separated.";
        return;
    }
    auto rgb = uint32_t(material_rgb::garment.rgb);
    Copy copy;
    if (!undo && !copy.prepare(s, rgb, safe_read))
    {
        g_cc_note = "The material changed. Reselect the piece.";
        return;
    }
    Snapshot after;
    const auto result=submitMaterial(materialSession(),s,undo ? s.g.preset : uintptr_t(copy.preset.data()),after);
    if (result==MaterialResult::Stale || result==MaterialResult::Changed) {
        ++session;
        ++revision;
        g_cc_note="Outfit changed. Wait for it to settle.";
        return;
    }
    due=g_now+.10;
    if (result==MaterialResult::Refused) {
        fault=true;
        logf("Garment RGB request failed, disabled");
        g_cc_note="Preview disabled for this session.";
        return;
    }
    if (undo)
    {
        if (after.offset == s.offset && s.offset != it->base.offset)
        {
            g_cc_note = "Reset not confirmed.";
            return;
        }
        edits.erase(it);
        g_cc_note = "Original preset requested.";
    }
    else
    {
        if (after.offset == s.offset)
        {
            // On the forced route this is the sign that the builder ignored our entries (T-G1 fail A).
            static uint32_t told = 0;
            if (s.route != routeLayered && told != s.g.item)
            {
                told = s.g.item;
                logf("Garment any: item %08x kept block %u on route %u (#%06x)", s.g.item, s.offset, unsigned(s.route), rgb);
            }
            g_cc_note = "The renderer kept the same colour.";
            return;
        }
        if (it != edits.end())
        {
            it->offset = after.offset;
            it->rgb = rgb;
        }
        else
            edits.push_back({s, after.offset, rgb});
        g_cc_note =
            g_pe.on ? "Preview only. Closing discards this colour." : "Colour applied. Close F5 to wear it this session.";
    }
    if (!g_pe.on)
    {
        logf("Garment RGB %s for %08x item %08x at %08x route %u", undo ? "reset" : "apply", g_cc_who, s.g.item, s.g.place,
             unsigned(s.route));
        remember(after, rgb, undo);
    }
    s.offset = after.offset;
    if (undo) {
        ++session;
        prime();
    }
    ++revision;
}
void rows(CcView &v)
{
    if (!actor() || (!open && (fault || worn.empty() || worn.front().g.actor != actor())))
        return;
    const bool clothes = material_rgb::clothes();
    const bool expanded = material_rgb::garmentActive();
    const bool accessories = clothes && cc_wd_index(g_cc.page) == 4;
    if (!expanded && !g_pe.on) return;
    const char *labelText = !expanded ? "Preview garment colour" :
                            accessories ? "Back to accessories" : clothes ? "Back to clothes" : "Back";
    cc_row(v, 0, labelText, toggle, 0, g_pe.on ? "Preview only" : expanded ? "This session" : "Dye worn pieces");
    if (!expanded)
        return;
    if (fault || !profile())
    {
        cc_row(v, 4, "Garment RGB unavailable on this build.");
        return;
    }
    if (worn.empty())
    {
        cc_row(v, 4, "No editable colour layers on this copy.");
        return;
    }
    auto &s = worn[current];
    const int base = baseColour(s);
    if (base < 0)
        return;
    char label[80];
    snprintf(label, sizeof label, "Piece %u   /   original #%06X", s.g.slot + 1, unsigned(base));
    const auto *piece = wd_find(s.g.item);
    const auto *extra = piece ? nullptr : wd_extra(s.g.item);
    const std::string name = piece ? wd_label(*piece) : extra ? extra->label : label;
    if (clothes)
        cc_row(v, 2, cc_upper(name));
    const std::string position = std::to_string(current + 1) + " / " + std::to_string(worn.size());
    if (g_pe.on) {
        cc_row(v, 0, "Next garment", next, revision, clothes ? position : name);
        cc_row(v, 0, "Previous garment", prev, revision);
    }
    material_rgb::garment.draw(v, clothes ? "Colour" : "Garment dye", material_rgb::garmentTrack);
    if (g_pe.on)
        cc_row(v, 0, "Preview colour", apply, revision, "Copy only");
    else
        cc_row(v, 0, "Done", toggle, 0, "Live colour");
    for (auto &e : edits)
        if (e.matches(s))
        {
            cc_row(v, 0, "Restore original colour", reset, revision);
            break;
        }
}

// Keep the regular catalogue, colour variants and search intact while collapsed.
// An expanded panel owns the wheel and never renders try-on cards underneath.
bool clothesPanel(CcView &v)
{
    if (!material_rgb::clothes() || !actor())
        return false;
    const bool expanded = material_rgb::garmentActive();
    if (!expanded && (!g_pe.on || !g_cc.search.empty() || g_clothcolour.kind >= 0))
        return false;
    rows(v);
    if (expanded)
    {
        g_wd_strip_kinds.clear();
        v.keys = g_pe.on ? "Adjust colour and choose Preview colour" : "Live colour   Drag the wheel or RGB sliders   Done returns to the wardrobe";
    }
    return expanded;
}
} // namespace clothing_rgb
