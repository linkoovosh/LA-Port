// walkstyle.inc - Copy locomotion while keeping the original combat style.
//
// F5 "Fit and motion" page, group Walking style: Own (default) | The nearest person | the game's walking styles |
// the people of the list (search). The Copy page has a Walk chip (just their walk) and Everything copies the walk too.
// The pick is the edited character's (Lucia or Jason): a "walkstyle" line in their file, one Undo step.
//
// What the game has (game_scarlett_master.exe 1.0.2.1, read from the bytes with objdump; nothing here was run in game):
//  * PED::_SET_PED_WALK_STYLE 0x8FF7D24E3A0C8899 (handler +0x4BDAA60): (Ped, u32 style). +0x4BDFEB0: a style of 0 or no
//    ped does nothing; else component 0x2E of the ped (+0x4DD79F0(ped+0x9C)) gets +0x1610 = style. PROVEN (bytes).
//  * PED::_CLEAR_PED_WALK_STYLE 0xBA5FD42BD0178906 (+0x4BC8570): (Ped) -> that field = 0. PROVEN (bytes).
//  * The game's own resolver +0x8A17A0(u32* out, CPed*): the field when set (a script's), else the ped's own data
//    (component +0x4E59150), else its model's [[ped+0x20]+0x254]. 23 callers. PROVEN (bytes). Called here to read a person.
//  * 22 of the 23 look the value up in [+0x7612C88] (u16 count [+0x7612C90], 0x2B8 bytes an entry, the name hash first):
//    CPedSpeedData (data/pedspeeddata.meta: Name, WanderSpeeds Default/Combat/Flee, ItemSpeeds -> walk/run/sprint speed
//    ranges; names from the community hash index). So this "walk style" is the person's SPEED SET - how fast and in which
//    gaits they walk, jog, run and sprint - not their animation set. PROVEN (bytes + names), its look in game: T-WS2.
//  * Round 2 (walkmotion, 12-15): the walk ANIMATIONS are the person's Loco::Archetype (the game's parser data: struct
//    0xF479EE77, 0x220 bytes: +0x08 Name, +0x10 DefaultMotionTypeName, +0x2C UpperBodyName, +0x38 MotionTypeReferences;
//    filled at load by +0x5514C00: +0x30 the upper-body archetype, +0x50 a table motion type name -> MotionType). A ped's
//    motion component (+0x4D9F7C0) +0x1FD0 is its loco object: +0x150 the archetype HASH wanted, +0x158 the Archetype in
//    use. The game's own update +0x87B130 -> +0x87B1A0 switches the ped to the archetype of +0x150 whenever they differ
//    (registry +0x4F8BC0; an unknown hash changes nothing), and the upper body follows (+0x87B550). +0x150 is set from the
//    model's group (+0x87B710: [model+0x1FC] -> +0x4F8BE0 -> weighted pick +0x4F8C60) only when the game flags it
//    (+0x43F9). A person's archetype: +0x4F8B30(CPed*). All PROVEN (bytes). So walk_motion=1 writes the person's archetype
//    hash at the played one's loco +0x150 and the game itself switches; that this shows their walk in game: GUESS T-WM2.
//  * _SET_PED_DESIRED_LOCO_MOTION_TYPE 0x13334B63760A1852 (Ped, u32) -> +0x31F88B0: the hash is looked up in the ped's
//    OWN archetype's table (+0x424830 on [archetype+0x50]); not there -> nothing. So it picks among the ped's own motion
//    types by name and cannot carry another's look (PROVEN, bytes). Used here only AFTER their archetype is on: a motion
//    type a script asked for on them (+0x746EC0, e.g. a drunk walk) then means theirs. Assets: _REQUEST_PED_VIA_MOTION_
//    TYPE_ASSET 0x656E61FC0815DAF4 (u32, Ped), HAS_MOTION_TYPE_ASSET_LOADED 0x5E332FCB7AB4364E (u32, Ped). Args PROVEN.
//  * Jumping and landing are traversal data (Traversal::JumpData, CTaskJump), not in the archetype: GUESS they stay hers.
// KEEP OUR FIGHTING: what the speed set does in a fight is not known (its WanderSpeeds have a Combat entry, for AI), and
// the archetype carries WeaponMinGaitData and the upper body (how a weapon is held). So, GUESS (walk_style_fight=1): while
// Lucia or Jason aims, shoots, melees or goes into cover - and with walk_motion=1 also while a weapon is in hand or they
// strafe - ours comes off. Also listen for attack input before those states
// begin and wait for a quiet interval before resuming the borrowed walk.
// GUESS (walk_hold=1, #110 "your character won't be able to turn and shoot without constantly being refreshed", at a mounted
// machine gun): there no weapon is in hand, so between two bursts nothing said "fighting" and ours went back on after 0.85 s
// and off again with the next burst, each time a change on the body (players' logs: up to 176 fights in a session, two in
// five of them within 5 s after ours went back on). So once off, it stays off while they sit in a vehicle or at something
// they are attached to, where no walk can be seen; and when one fight follows another the quiet interval gets longer.
// Never polled back on: it goes on at the game's own events - a pick, F5 closing, a new body (model change, death, a
// switch), a load or black screen ending, a cutscene ending, being alive again, a fight ending. A style a mission puts
// on after ours (the field holds a third value) is left alone (GUESS: missions' own walks, T-WS7).
// ------------------------------------------------------------------------------------------------
namespace walk {
constexpr int A_OWN = 7701, A_NEAREST = 7702, A_PERSON = 7703, A_DATA = 7704;  // the F5 rows (arg: person / style index)
namespace nat {
constexpr uint64_t SET_PED_WALK_STYLE = 0x8FF7D24E3A0C8899ULL;          // (Ped, u32 style)
constexpr uint64_t CLEAR_PED_WALK_STYLE = 0xBA5FD42BD0178906ULL;        // (Ped)
constexpr uint64_t SET_DESIRED_LOCO_MOTION_TYPE = 0x13334B63760A1852ULL;   // (Ped, u32 motion type)
constexpr uint64_t CLEAR_DESIRED_LOCO_MOTION_TYPE = 0x2705DD77A70824A4ULL; // (Ped)
constexpr uint64_t REQUEST_MOTION_TYPE_ASSET = 0x656E61FC0815DAF4ULL;      // (u32 motion type, Ped)
constexpr uint64_t HAS_MOTION_TYPE_ASSET_LOADED = 0x5E332FCB7AB4364EULL;   // (u32 motion type, Ped) -> b
constexpr uint64_t IS_PED_AIMING = 0x4A3021953243129DULL;                  // (Ped) -> b
constexpr uint64_t IS_PED_SHOOTING = 0x32F80E5ECB9E97D7ULL;                // (Ped) -> b
constexpr uint64_t IS_PED_IN_MELEE_COMBAT = 0xE152AEA6B1DF64D3ULL;         // (Ped) -> b
constexpr uint64_t IS_PED_GOING_INTO_COVER = 0xC81A652A609A243AULL;        // (Ped) -> b (IS_PED_AIMING_FROM_COVER is a stub here)
constexpr uint64_t IS_PED_ARMED = 0xF5C1568E3496F097ULL;                   // (Ped, i32 flags 7) -> b: a weapon in hand
constexpr uint64_t IS_PED_STRAFING = 0xD21B81F61BA480DDULL;                // (Ped) -> b
constexpr uint64_t IS_PED_DEAD_OR_DYING = 0x7736AFC7CCE82124ULL;           // (Ped) -> b
constexpr uint64_t IS_CUTSCENE_PLAYING = 0x5729033625EDA6F2ULL;            // () -> b
constexpr uint64_t IS_PED_IN_ANY_VEHICLE = 0xE2DA35F466854298ULL;          // (Ped) -> b
constexpr uint64_t IS_ENTITY_ATTACHED = 0x40A63F48119529C5ULL;             // (Entity) -> b
}  // namespace nat
// the game's code this reads with (first bytes checked before any use; a part whose bytes differ stays off and says so)
const Site S_RESOLVE{0x008A17A0, {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x20, 0x8b, 0x9a, 0x9c, 0x00, 0x00, 0x00, 0x48, 0x89, 0xce,
                                  0x48, 0x89, 0xd7, 0x89, 0xd9, 0xe8, 0x36, 0x62}};
const Site S_STYLE_COMP{0x04DD79F0, {0x89, 0xc8, 0x25, 0x00, 0x00, 0x3e, 0x00, 0x3d, 0x00, 0x00, 0x06, 0x00, 0x75, 0x3a, 0x81, 0xe1,
                                     0xff, 0xff, 0x01, 0x00, 0x0f, 0xaf, 0x0d, 0xc1, 0x74, 0xde, 0x05, 0x48, 0x8b, 0x05, 0xc6, 0x74}};
const Site S_DESIRED_MOTION{0x00746EC0, {0x56, 0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xd6, 0xc7, 0x02, 0x00, 0x00, 0x00, 0x00, 0xe8, 0x6d,
                                         0x7b, 0x72, 0x04, 0x48, 0x85, 0xc0, 0x74, 0x1d}};
const Site S_MOTION_COMP{0x04D9F7C0, {0x89, 0xc8, 0x25, 0x00, 0x00, 0x3e, 0x00, 0x3d, 0x00, 0x00, 0x06, 0x00, 0x75, 0x3a, 0x81, 0xe1,
                                      0xff, 0xff, 0x01, 0x00, 0x0f, 0xaf, 0x0d, 0xf1, 0xf6, 0xe1, 0x05, 0x48, 0x8b, 0x05, 0xf6, 0xf6}};
// a reader of the speed-data table: its bytes hold the table's count address (rip +0x220BC0A at +0x22), so they prove it
const Site S_TABLE_READER{0x05407060, {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89, 0xce, 0x48, 0x8d, 0x7c, 0x24, 0x24, 0x48, 0x89,
                                       0xf9, 0x48, 0x89, 0xf2, 0xe8, 0x27, 0xa7, 0x49, 0xfb, 0x8b, 0x07, 0x85, 0xc0, 0x74, 0x23, 0x0f}};
// the loco archetypes (walk_motion): a ped's in use, one by its hash, a model's group by its hash, the group's weighted pick,
// an archetype's motion type table; and the game's own switch (not called: its bytes prove the +0x150 / +0x158 layout)
const Site S_PED_LOCO{0x004F8B30, {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x30, 0x8b, 0xb9, 0x9c, 0x00, 0x00, 0x00, 0x48, 0x89, 0xce,
                                   0x89, 0xf9, 0xe8, 0x79, 0x6c, 0x8a, 0x04, 0x48, 0x85, 0xc0, 0x75, 0x4a, 0x48, 0x8b, 0x56, 0x20}};
const Site S_LOCO_BY_HASH{0x004F8BC0, {0x48, 0x8b, 0x05, 0x61, 0xd1, 0x8c, 0x09, 0x41, 0x89, 0xc8, 0x8b, 0x88, 0x40, 0x06, 0x00, 0x00,
                                       0x48, 0x8b, 0x90, 0x48, 0x06, 0x00, 0x00, 0xe9, 0x64, 0xef, 0x67, 0x02}};
const Site S_GROUP_BY_HASH{0x004F8BE0, {0x48, 0x8b, 0x05, 0x41, 0xd1, 0x8c, 0x09, 0x41, 0x89, 0xc8, 0x8b, 0x88, 0x60, 0x06, 0x00, 0x00,
                                        0x48, 0x8b, 0x90, 0x68, 0x06, 0x00, 0x00, 0xe9, 0x44, 0xef, 0x67, 0x02}};
const Site S_GROUP_PICK{0x004F8C60, {0x56, 0x44, 0x8b, 0x51, 0x18, 0x49, 0x89, 0xd1, 0x45, 0x85, 0xd2, 0x74, 0x49, 0x41, 0x0f, 0xb7,
                                     0xc0, 0x31, 0xd2, 0x41, 0xf7, 0xf2, 0x44, 0x0f, 0xb7, 0x51, 0x10, 0x31, 0xc0, 0x4d, 0x85, 0xd2}};
const Site S_MOTION_MAP{0x00424830, {0x56, 0x57, 0x44, 0x8b, 0x15, 0x2f, 0x5a, 0xbe, 0x07, 0x45, 0x85, 0xd2, 0x0f, 0x84, 0xa6, 0x00,
                                     0x00, 0x00, 0x89, 0xd0, 0x4c, 0x8b, 0x05, 0x25, 0x5a, 0xbe, 0x07, 0x41, 0x89, 0xd1, 0x41, 0xff}};
const Site S_LOCO_SWITCH{0x0087B1A0, {0x56, 0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xce, 0x8b, 0x89, 0x50, 0x01, 0x00, 0x00, 0x48, 0x8b,
                                      0x86, 0x58, 0x01, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x05, 0x3b, 0x48, 0x08, 0x74, 0x31, 0xe8}};
constexpr uint32_t RVA_TABLE = 0x07612C88, RVA_TABLE_N = 0x07612C90;
constexpr uint32_t TABLE_ENTRY = 0x2B8;
constexpr uint32_t OFF_STYLE = 0x1610;       // in component 0x2E: the scripted style
constexpr uint32_t OFF_MODEL_STYLE = 0x254;  // in the archetype: the model's own
constexpr uint32_t OFF_MOTION = 0x1FD0;      // in the motion component: the loco part
constexpr uint32_t LOCO_WANT = 0x150;        // in the loco part: the archetype hash wanted (the game switches to it)
constexpr uint32_t LOCO_NOW = 0x158;         // in the loco part: the Archetype in use
constexpr uint32_t LOCO_REPICK = 0x43F9;     // in the loco part: 1 = the game picks again from the model's group
constexpr uint32_t LA_NAME = 0x08, LA_DEFAULT_MOTION = 0x10, LA_MOTION_TABLE = 0x50;  // in a Loco::Archetype
constexpr uint32_t OFF_MODEL_LOCO_GROUP = 0x1FC;  // in the model's archetype: its loco group hash (+0x4F8C00 reads it)
constexpr uint32_t UNREAD = 0xFFFFFFFFu;

// ---- the pick (the edited character's; in their file and in each Undo step)
struct Pick {
    int kind = 0;         // 0 their own, 1 a person's, 2 one of the game's styles
    uint32_t style = 0;   // the speed set (CPedSpeedData name hash) that goes on
    uint32_t motion = 0;  // walk_motion=1: a motion type a script asked for on them (0 none), on after their archetype
    uint64_t model = 0;   // kind 1: whose (their model)
    uint32_t loco = 0;    // walk_motion=1: their loco archetype (the walk animations; 0 none read)
    std::string name;     // kind 1: their name; kind 2: the style's label
    bool operator==(const Pick&) const = default;
};
std::string line_of(const Pick& p)  // "walkstyle <kind> <style> <motion> <model> [@<loco>] <name>" (round 1 builds: no @)
{
    char b[112];
    snprintf(b, sizeof b, "walkstyle %d %08x %08x %016llx ", p.kind, p.style, p.motion, static_cast<unsigned long long>(p.model));
    std::string l = b;
    if (p.loco) {
        snprintf(b, sizeof b, "@%08x ", p.loco);
        l += b;
    }
    return l + p.name;
}
bool parse(const char* line, Pick& out)
{
    int kind = 0, at = 0, at2 = 0;
    unsigned style = 0, motion = 0, loco = 0;
    unsigned long long model = 0;
    if (sscanf(line, "walkstyle %d %x %x %llx %n", &kind, &style, &motion, &model, &at) < 4)
        return false;
    Pick p;
    if (kind == 1 || kind == 2) {
        p.kind = kind, p.style = style, p.motion = motion, p.model = kind == 1 ? model : 0;
        if (at > 0 && line[at] == '@' && sscanf(line + at, "@%x %n", &loco, &at2) == 1 && at2 > 0)
            p.loco = loco, at += at2;
        if (at > 0)
            p.name = trim(line + at);
        if (p.name.size() > 80)
            p.name.resize(80);
        if (!p.style && !p.loco)
            p = Pick{};  // nothing to put on: their own
    }
    out = p;
    return true;
}
std::string who_name(uint32_t who) { return who == PERSCHAR_JASON ? "Jason" : "Lucia"; }
// The pick itself is creator.inc's g_walk_pick (its file line: the character file and each Undo step carry it as text, so
// creator.inc needs nothing of this file); read here through pick(), changed only through set_pick().
Pick g_pick;              // g_walk_pick read
std::string g_pick_line;  // the line it was read from
std::string pick_text(const Pick& p);
const Pick& pick()
{
    if (g_walk_pick != g_pick_line) {
        Pick k;
        if (!parse(g_walk_pick.c_str(), k))
            k = Pick{};
        if (!(k == g_pick))
            logf("walk style: %s's pick is %s now (the character's file, Undo or Redo)", who_name(g_cc_who).c_str(), pick_text(k).c_str());
        g_pick = k;
        g_pick_line = g_walk_pick;
    }
    return g_pick;
}
void set_pick(const Pick& k)
{
    g_pick = k;
    g_walk_pick = g_pick_line = line_of(k);
}
std::string hex8(uint32_t v)
{
    char b[12];
    snprintf(b, sizeof b, "%08x", v);
    return b;
}
std::string pick_text(const Pick& p)  // "Alicia's walk", "the game's style 3 (1a2b3c4d)"
{
    if (p.kind == 1)
        return p.name + "'s walk";
    if (p.kind == 2)
        return "the game's " + p.name;
    return "own walk";
}

// ---- reading the game (every read checked; the only writes are put_u32 on the played one's loco part, walk_motion=1)
int site_cached(const Site& s, int& c)
{
    if (c < 0) {
        c = site_ok(s) ? 1 : 0;
        if (!c)
            logf("walk style: the game's code at +%08x is not 1.0.2.1's - that part stays off", s.rva);
    }
    return c;
}
int g_ok_resolve = -1, g_ok_comp = -1, g_ok_motion = -1, g_ok_table = -1, g_ok_desired = -1;
int g_ok_ped_loco = -1, g_ok_loco_hash = -1, g_ok_group = -1, g_ok_pick = -1, g_ok_map = -1, g_ok_switch = -1;
#ifndef WALK_TEST_SEAM  // tests/walkstyle.py: stand-ins for the game's functions (no other code differs)
uintptr_t comp_guarded(uintptr_t fn, uint32_t id)  // the game's component look-up (a pure read of its tables)
{
    __try {
        return reinterpret_cast<uintptr_t (*)(uint32_t)>(fn)(id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
bool resolve_guarded(uintptr_t fn, uint32_t* out, uintptr_t ped)
{
    __try {
        reinterpret_cast<void (*)(uint32_t*, uintptr_t)>(fn)(out, ped);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool desired_guarded(uintptr_t fn, uint32_t id, uint32_t* out)  // a motion type a script asked for on them (0 none)
{
    __try {
        reinterpret_cast<void (*)(uint32_t, uint32_t*)>(fn)(id, out);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
uintptr_t arch_guarded(uintptr_t fn, uint64_t model)  // the archetype of a model hash (plugin.cpp model_id_of's look-up)
{
    uint32_t id = INVALID_MODEL_ID;
    __try {
        return reinterpret_cast<uintptr_t (*)(uint64_t, uint32_t*, uint8_t)>(fn)(model, &id, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
uintptr_t ped_loco_guarded(uintptr_t fn, uintptr_t ped)  // +0x4F8B30: the Loco::Archetype a ped moves with (pure reads)
{
    __try {
        return reinterpret_cast<uintptr_t (*)(uintptr_t)>(fn)(ped);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
uintptr_t by_hash_guarded(uintptr_t fn, uint32_t hash)  // +0x4F8BC0 an archetype / +0x4F8BE0 a group, by its hash (0 none)
{
    __try {
        return reinterpret_cast<uintptr_t (*)(uint32_t)>(fn)(hash);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
uint32_t group_pick_guarded(uintptr_t fn, uintptr_t group, uint16_t variation)  // +0x4F8C60: the group's weighted pick
{
    uint32_t out = 0;
    __try {
        reinterpret_cast<void (*)(uintptr_t, uint32_t*, uint16_t)>(fn)(group, &out, variation);
        return out;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
uintptr_t map_guarded(uintptr_t fn, uintptr_t table, uint32_t hash)  // +0x424830: an archetype's motion type by name (0 none)
{
    __try {
        return reinterpret_cast<uintptr_t (*)(uintptr_t, uint32_t)>(fn)(table, hash);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
bool put_guarded(uintptr_t a, uint32_t v, int bytes)  // the played one's loco part only (walk_motion=1)
{
    if (!readable(a, static_cast<size_t>(bytes)))
        return false;
    __try {
        if (bytes == 1)
            *reinterpret_cast<volatile uint8_t*>(a) = static_cast<uint8_t>(v);
        else
            *reinterpret_cast<volatile uint32_t*>(a) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
#endif
// the scripted style on a ped now (what _SET_PED_WALK_STYLE wrote; 0 none), UNREAD when it cannot be read
uint32_t field_of(uintptr_t ped)
{
    uint32_t id = 0, v = 0;
    if (!ped || !site_cached(S_STYLE_COMP, g_ok_comp) || !rd(ped + 0x9C, id))
        return UNREAD;
    const uintptr_t c = comp_guarded(g_base + S_STYLE_COMP.rva, id);
    return c && rd(c + OFF_STYLE, v) ? v : UNREAD;
}
// a motion type a script asked for on a ped (the desired parameter; 0 none / not readable). PROVEN: the setter's own value
uint32_t desired_of(uintptr_t ped)
{
    uint32_t id = 0, v = 0;
    if (!ped || !rd(ped + 0x9C, id))
        return 0;
    return site_cached(S_DESIRED_MOTION, g_ok_desired) && desired_guarded(g_base + S_DESIRED_MOTION.rva, id, &v) ? v : 0;
}
// the played one's loco part (motion component +0x1FD0), 0 when it cannot be reached or the layout is not 1.0.2.1's
uintptr_t loco_part(uintptr_t ped)
{
    uint32_t id = 0;
    if (!ped || !rd(ped + 0x9C, id) || !site_cached(S_MOTION_COMP, g_ok_motion) || !site_cached(S_LOCO_SWITCH, g_ok_switch))
        return 0;
    const uintptr_t c = comp_guarded(g_base + S_MOTION_COMP.rva, id);
    return c ? c + OFF_MOTION : 0;
}
uint32_t name_of_loco(uintptr_t la)  // a Loco::Archetype's name hash (+0x08)
{
    uint32_t v = 0;
    return la > 0x10000 && rd(la + LA_NAME, v) ? v : 0;
}
uint32_t loco_in_use(uintptr_t loco)  // the archetype the loco part moves with now ([+0x158]+8; 0 none resolved yet)
{
    uintptr_t la = 0;
    return loco && rd(loco + LOCO_NOW, la) ? name_of_loco(la) : 0;
}
uintptr_t loco_by_hash(uint32_t h)  // the game's archetype registry (0: the game does not know it - it would not switch)
{
    return h && site_cached(S_LOCO_BY_HASH, g_ok_loco_hash) ? by_hash_guarded(g_base + S_LOCO_BY_HASH.rva, h) : 0;
}
// the archetype (walk animations) a ped moves with: the game's own +0x4F8B30 (their loco part, else their model's group)
uint32_t loco_of_ped(uintptr_t ped)
{
    return ped && site_cached(S_PED_LOCO, g_ok_ped_loco) ? name_of_loco(ped_loco_guarded(g_base + S_PED_LOCO.rva, ped)) : 0;
}
uint32_t model_style_of_arch(uintptr_t arch)
{
    uint32_t v = 0;
    return arch > 0x10000 && rd(arch + OFF_MODEL_STYLE, v) ? v : 0;
}
// a model's archetype (walk animations) without a ped: its loco group [+0x1FC] -> the group's pick for variation 0 (the
// game's own +0x87B710 picks by each ped's variation word; most groups have one entry)
uint32_t loco_of_model_arch(uintptr_t arch)
{
    uint32_t g = 0;
    if (arch <= 0x10000 || !rd(arch + OFF_MODEL_LOCO_GROUP, g) || !g || !site_cached(S_GROUP_BY_HASH, g_ok_group) || !site_cached(S_GROUP_PICK, g_ok_pick))
        return 0;
    const uintptr_t grp = by_hash_guarded(g_base + S_GROUP_BY_HASH.rva, g);
    return grp ? group_pick_guarded(g_base + S_GROUP_PICK.rva, grp, 0) : 0;
}
uint32_t default_motion_of(uint32_t loco)  // an archetype's DefaultMotionTypeName (for the log)
{
    uint32_t v = 0;
    const uintptr_t la = loco_by_hash(loco);
    return la && rd(la + LA_DEFAULT_MOTION, v) ? v : 0;
}
bool loco_knows(uint32_t loco, uint32_t motion)  // that archetype maps the motion type name (else the native does nothing)
{
    uintptr_t table = 0;
    const uintptr_t la = loco_by_hash(loco);
    return la && motion && rd(la + LA_MOTION_TABLE, table) && table && site_cached(S_MOTION_MAP, g_ok_map) &&
           map_guarded(g_base + S_MOTION_MAP.rva, table, motion) != 0;
}
struct Read {
    uint32_t style = 0;          // the walk they walk with (the game's own resolver)
    uint32_t scripted = 0;       // of which set on them by a script (0 none)
    uint32_t model_default = 0;  // their model's own
    uint32_t motion = 0;         // a motion type a script asked for on them (0 none)
    uint32_t loco = 0;           // their loco archetype: the walk animations (0 not readable)
    bool live = false;           // read from a person in the world (else their model's data)
};
Read read_ped(uintptr_t ped)
{
    Read r;
    r.live = true;
    uintptr_t arch = 0;
    if (rd(ped + 0x20, arch))
        r.model_default = model_style_of_arch(arch);
    const uint32_t f = field_of(ped);
    r.scripted = f == UNREAD ? 0 : f;
    uint32_t out = 0;
    if (site_cached(S_RESOLVE, g_ok_resolve) && resolve_guarded(g_base + S_RESOLVE.rva, &out, ped))
        r.style = out;
    else
        r.style = r.scripted ? r.scripted : r.model_default;  // the game's order without the per-ped data
    r.loco = loco_of_ped(ped);
    r.motion = desired_of(ped);
    return r;
}
int g_ok_arch = -1;
uintptr_t model_arch(uint64_t model)  // the model's archetype by hash (no ped needed; proven in game 12-15 by T-WS4)
{
    return model && site_cached(S_ARCHETYPE_FROM_HASH, g_ok_arch) ? arch_guarded(g_base + S_ARCHETYPE_FROM_HASH.rva, model) : 0;
}
uint32_t model_style(uint64_t model) { return model_style_of_arch(model_arch(model)); }  // their model's own speed set
std::unordered_map<uint64_t, uint32_t> g_model_loco;  // a person's model -> their model's loco set (walk animations; 0 none)
uint32_t loco_of_model(uint64_t model)  // their model's loco set, read once a session
{
    const auto it = g_model_loco.find(model);
    if (it != g_model_loco.end())
        return it->second;
    return g_model_loco[model] = loco_of_model_arch(model_arch(model));
}
Read read_model(uint64_t model)  // a person of the list: one of them in the world if there is, else their model's data
{
    for (auto& pg : peds_of_model(model, {}))
        if (pg.first)
            return read_ped(pg.first);
    Read r;
    const uintptr_t a = model_arch(model);
    r.model_default = r.style = model_style_of_arch(a);
    r.loco = loco_of_model_arch(a);
    return r;
}
// the game's walking styles (the speed-data table's names, in its order); empty when the table cannot be read
std::vector<uint32_t> g_styles;
double g_styles_at = -1e9;
const std::vector<uint32_t>& styles()
{
    if (g_now - g_styles_at < 10.0)
        return g_styles;
    g_styles_at = g_now;
    std::vector<uint32_t> out;
    uintptr_t t = 0;
    uint16_t n = 0;
    if (site_cached(S_TABLE_READER, g_ok_table) && rd(g_base + RVA_TABLE, t) && rd(g_base + RVA_TABLE_N, n) && t && n && n <= 4096)
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t h = 0;
            if (!rd(t + size_t(i) * TABLE_ENTRY, h))
                break;
            if (h)
                out.push_back(h);
        }
    if (out != g_styles) {
        std::string list;
        for (size_t i = 0; i < out.size() && i < 64; ++i)
            list += (i ? " " : "") + hex8(out[i]);
        logf("walk style: the game's data has %zu walking styles (speed sets): %s%s", out.size(), list.c_str(), out.size() > 64 ? " ..." : "");
    }
    g_styles = std::move(out);
    return g_styles;
}
bool in_table(uint32_t h)
{
    const auto& s = styles();
    return s.empty() || std::find(s.begin(), s.end(), h) != s.end();  // (not readable: not held against it)
}

// ---- on the played one: at the game's own events only
struct Live {
    uintptr_t ped = 0;
    uint32_t who = 0, load = 0;
    bool seen = false;
    bool open = false, cut = false, dead = false, fight = false;
    uint32_t base = UNREAD;  // the field as the game had it on this body before ours (put back by Own)
    uint32_t style = 0;      // what we wrote (0 none)
    uint32_t motion = 0;     // the motion type we asked for (0 none)
    uint32_t motion_want = 0;
    double motion_at = -1;   // its asset asked for at (a bounded wait, 5 s)
    bool held = false;       // taken off for a fight
    double resume_after = 0;
    double quiet = 0.85;     // walk_hold: how long it has to be quiet before ours goes on again
    double back_at = -1e9;   // ... when ours went on again after the last fight
    double active_at = -1e9; // ... the last tick with an attack, aiming or cover
    bool seat = false;       // ... said once per fight: it waits until they are up
    uint32_t left = 0;       // a third style found in the field (a mission's): left alone until the next event
    // walk_motion=1: their archetype at the loco part's +0x150 (the game's own update switches the body to it)
    uint32_t loco = 0;            // what we wrote (0 none)
    uint32_t loco_base = UNREAD;  // the archetype the body wanted before ours (put back by Own and fights)
    double loco_at = -1;          // written at: the game's switch is looked for until 2 s after (a bounded wait)
    uint32_t loco_left = 0;       // a third archetype found there (a mission's): left alone until the next pick
    uint32_t motion_after = 0;    // their scripted motion type: asked for once their archetype is in use
    bool loco_unread = false;     // said once: the loco part cannot be reached
    Pick put;                     // the pick these are of
} g_live;
bool ask(uint64_t h, vise::NativeHandle ped)
{
    vise::NativeCall nc{};
    nc.push_handle(ped);
    return call(h, nc) && nc.return_bool();
}
bool ask0(uint64_t h)
{
    vise::NativeCall nc{};
    return call(h, nc) && nc.return_bool();
}
bool armed(vise::NativeHandle ped)  // a weapon in hand (bodyswap.inc's bs_armed: flags 7)
{
    vise::NativeCall nc{};
    nc.push_handle(ped);
    nc.push_i32(7);
    return call(nat::IS_PED_ARMED, nc) && nc.return_bool();
}
void set_style(vise::NativeHandle ped, uint32_t s)
{
    vise::NativeCall nc{};
    nc.push_handle(ped);
    nc.push_u32(s);
    call(nat::SET_PED_WALK_STYLE, nc);
}
void clear_style(vise::NativeHandle ped)
{
    vise::NativeCall nc{};
    nc.push_handle(ped);
    call(nat::CLEAR_PED_WALK_STYLE, nc);
}
const char* his_her(uint32_t who) { return who == PERSCHAR_JASON ? "his" : "her"; }
void motion_off(vise::NativeHandle ped, const char* why)
{
    if (!g_live.motion && !g_live.motion_want)
        return;
    vise::NativeCall nc{};
    nc.push_handle(ped);
    call(nat::CLEAR_DESIRED_LOCO_MOTION_TYPE, nc);
    logf("walk style: motion type %08x off (%s)", g_live.motion ? g_live.motion : g_live.motion_want, why);
    g_live.motion = g_live.motion_want = 0;
    g_live.motion_at = -1;
}
// their scripted motion type, once their archetype is in use: asked for; on once its asset is in (5 s at most)
void motion_step(vise::NativeHandle ped)
{
    const uint32_t m = g_live.motion_want;
    if (!m || g_live.motion_at < 0)
        return;
    vise::NativeCall q{};
    q.push_u32(m);
    q.push_handle(ped);
    if (call(nat::HAS_MOTION_TYPE_ASSET_LOADED, q) && q.return_bool()) {
        vise::NativeCall nc{};
        nc.push_handle(ped);
        nc.push_u32(m);
        call(nat::SET_DESIRED_LOCO_MOTION_TYPE, nc);
        g_live.motion = m;
        g_live.motion_at = -1;
        logf("walk style: motion type %08x on %s (theirs, in their loco set %08x)", m, who_name(g_live.who).c_str(), g_live.loco);
    } else if (g_now - g_live.motion_at > 5.0) {
        logf("walk style: motion type %08x refused - its asset did not load in 5 s; their loco set stays", m);
        g_live.motion_want = 0;
        g_live.motion_at = -1;
    }
}
void motion_ask(vise::NativeHandle ped, uint32_t m)
{
    if (!m || m == g_live.motion)
        return;
    vise::NativeCall nc{};
    nc.push_u32(m);
    nc.push_handle(ped);
    call(nat::REQUEST_MOTION_TYPE_ASSET, nc);
    g_live.motion_want = m;
    g_live.motion_at = g_now;
    motion_step(ped);
}
// walk_motion=1, ours off: the archetype the body wanted before goes back (the game's own update switches back), else the
// game picks again from the model's group (+0x43F9, as at a model change)
void loco_off(uintptr_t p, const char* why)
{
    if (!g_live.loco)
        return;
    const uintptr_t loco = loco_part(p);
    uint32_t f = UNREAD;
    if (!loco || !rd(loco + LOCO_WANT, f))
        f = UNREAD;
    if (f == g_live.loco) {
        const bool back = g_live.loco_base != UNREAD && g_live.loco_base && g_live.loco_base != g_live.loco;
        const bool ok = back ? put_guarded(loco + LOCO_WANT, g_live.loco_base, 4) : put_guarded(loco + LOCO_REPICK, 1, 1);
        logf("walk style: %s's walk animations back to %s own (%s; loco set %08x -> %s)%s", who_name(g_live.who).c_str(), his_her(g_live.who), why,
             g_live.loco, back ? hex8(g_live.loco_base).c_str() : "the game picks again from the model", ok ? "" : " - the write failed");
    } else
        logf("walk style: %s - our loco set (%08x) is not wanted there any more (%s): nothing taken off (%s)", who_name(g_live.who).c_str(),
             g_live.loco, f == UNREAD ? "not readable" : hex8(f).c_str(), why);
    g_live.loco = 0;
    g_live.loco_at = -1;
    g_live.motion_after = 0;
}
// walk_motion=1, ours on: their archetype written where the game reads which one the body wants (GUESS T-WM2: their look)
void loco_on(uintptr_t p, const Pick& k, const char* why, bool force)
{
    const uintptr_t loco = loco_part(p);
    uint32_t f = UNREAD;
    if (!loco || !rd(loco + LOCO_WANT, f)) {
        if (!g_live.loco_unread)
            logf("walk style: %s's loco part cannot be read - the walk animations stay %s own (speed set only)", who_name(g_live.who).c_str(), his_her(g_live.who));
        g_live.loco_unread = true;
        return;
    }
    if (!loco_by_hash(k.loco)) {
        logf("walk style: refused - loco set %08x (%s) is not in the game's loco data: nothing written", k.loco, pick_text(k).c_str());
        return;
    }
    if (!g_live.loco && f == k.loco) {  // the body wants that set already (theirs is the game's own of this body): nothing to do
        logf("walk style: %s moves with loco set %08x already (%s) - nothing written (%s)", who_name(g_live.who).c_str(), f, pick_text(k).c_str(), why);
        return;
    }
    if (!g_live.loco)
        g_live.loco_base = f;  // nothing of ours on this body: what is wanted there is the game's own
    else if (!force && f != g_live.loco && f != g_live.loco_base && f != k.loco) {
        if (g_live.loco_left != f)
            logf("walk style: %s wants another loco set now (%08x, a mission's or a scene's) - left alone; %s goes back on at the next pick (%s)",
                 who_name(g_live.who).c_str(), f, pick_text(k).c_str(), why);
        g_live.loco_left = f;
        return;
    }
    if (!put_guarded(loco + LOCO_WANT, k.loco, 4)) {
        logf("walk style: refused - %s's loco part could not be written", who_name(g_live.who).c_str());
        return;
    }
    const uint32_t now = loco_in_use(loco);
    g_live.loco = k.loco, g_live.loco_left = 0, g_live.motion_after = k.motion;
    g_live.loco_at = now == k.loco ? -1 : g_now;
    logf("walk style: %s's walk animations -> loco set %08x (%s) (%s) [%s; was %08x, in use %08x] (GUESS T-WM2)", who_name(g_live.who).c_str(), k.loco,
         k.kind == 1 ? ("from " + k.name).c_str() : "named", pick_text(k).c_str(), why, f, now);
}
// after a write: the game's switch looked for (2 s at most; then said, and ours taken back off - nothing half-done)
void loco_step(vise::NativeHandle h, uintptr_t p)
{
    if (!g_live.loco)
        return;
    if (g_live.loco_at >= 0) {
        const uint32_t now = loco_in_use(loco_part(p));
        if (now == g_live.loco) {
            g_live.loco_at = -1;
            logf("walk style: the game switched %s to loco set %08x (its default motion type %08x)", who_name(g_live.who).c_str(), g_live.loco,
                 default_motion_of(g_live.loco));
        } else if (g_now - g_live.loco_at > 2.0) {
            logf("walk style: refused - the game did not switch %s to loco set %08x in 2 s (in use %08x)", who_name(g_live.who).c_str(), g_live.loco, now);
            loco_off(p, "the switch did not come");
            return;
        } else
            return;
    }
    if (const uint32_t m = g_live.motion_after) {  // their scripted motion type: theirs only inside their own archetype
        g_live.motion_after = 0;
        if (loco_knows(g_live.loco, m))
            motion_ask(h, m);
        else
            logf("walk style: their motion type %08x is not one of loco set %08x's - left out", m, g_live.loco);
    }
}
// ours off the body (Own, a fight, walk_style=0): the game's own back - the field as it had it, or cleared
void style_off(vise::NativeHandle ped, uintptr_t p, const char* why)
{
    if (!g_live.style)
        return;
    const uint32_t f = field_of(p);
    if (f == UNREAD || f == g_live.style) {
        if (g_live.base != UNREAD && g_live.base)
            set_style(ped, g_live.base);
        else
            clear_style(ped);
        logf("walk style: %s -> own (%s; field %s, the game's own %s)", who_name(g_live.who).c_str(), why,
             f == UNREAD ? "not readable" : hex8(f).c_str(), g_live.base == UNREAD ? "not read" : g_live.base ? hex8(g_live.base).c_str() : "none");
    } else
        logf("walk style: %s - ours (%08x) is not on any more (field %08x): nothing taken off (%s)", who_name(g_live.who).c_str(), g_live.style, f, why);
    g_live.style = 0;
}
void take_off(vise::NativeHandle ped, uintptr_t p, const char* why)
{
    style_off(ped, p, why);
    motion_off(ped, why);
    loco_off(p, why);
}
bool has_any(const Pick& k) { return k.style || (g_cfg.walk_motion && k.loco); }  // something of it goes on
// ours on the body. The field as the game has it before ours is its own (put back by Own). force: the owner's pick (a third
// style a mission put on after ours is left alone only at the game's events, never against a pick)
void put_on(vise::NativeHandle ped, uintptr_t p, const Pick& k, const char* why, bool force)
{
    if (!has_any(k))
        return;
    const uint32_t f = field_of(p);
    if (!g_live.style)
        g_live.base = f;  // nothing of ours on this body: what is there is the game's own
    if (k.style) {
        if (!force && f != UNREAD && f && f != g_live.style && f != k.style && f != g_live.base) {
            if (g_live.left != f)
                logf("walk style: %s has another walking style now (%08x, a mission's or a scene's) - left alone; %s goes back on at the "
                     "next change (%s)", who_name(g_live.who).c_str(), f, pick_text(k).c_str(), why);
            g_live.left = f;
        } else {
            set_style(ped, k.style);
            g_live.style = k.style;
            g_live.left = 0;
            const uint32_t back = field_of(p);
            logf("walk style: %s -> %08x (%s) (%s) [%s; field reads %s]", who_name(g_live.who).c_str(), k.style,
                 k.kind == 1 ? ("from " + k.name).c_str() : "named", pick_text(k).c_str(), why, back == UNREAD ? "not readable" : hex8(back).c_str());
        }
    }
    if (g_cfg.walk_motion && k.loco)
        loco_on(p, k, why, force);
}
// GUESS (T-WS6): aiming, shooting, melee, going into cover; with their archetype on (it holds the upper body and the
// weapon gaits) also a weapon in hand and strafing (T-WM3)
bool fighting(vise::NativeHandle ped, bool arms)
{
    return ask(nat::IS_PED_AIMING, ped) || ask(nat::IS_PED_SHOOTING, ped) || ask(nat::IS_PED_IN_MELEE_COMBAT, ped) ||
           ask(nat::IS_PED_GOING_INTO_COVER, ped) || (arms && (armed(ped) || ask(nat::IS_PED_STRAFING, ped)));
}
// Observe the mapped actions (keyboard, controller or remapped). Never
// manufacture a press, consume an input or change the player's move set.
bool attack_input()
{
    return bs_ctl(cc_input_hash("input_melee_attack")) || bs_ctl(cc_input_hash("input_attack")) ||
           (g_cfg.walk_style_fight && bs_ctl(cc_input_hash("input_aim")));
}
// A core reload can leave the last pick on the player. Only recover the
// paired override when both fields match the saved pick and the actual
// player's model has a different, registered gait. On release ask the
// game to pick its own variation, never assume a particular player hash.
bool inherited(uintptr_t p, const Pick& k)
{
    if (!g_cfg.walk_motion || !k.loco || !k.style || field_of(p) != k.style || !story_model(g_who_played, p))
        return false;
    const auto loco = loco_part(p);
    uintptr_t arch = 0;
    uint32_t want = 0;
    if (!loco || !rd(loco + LOCO_WANT, want) || want != k.loco || loco_in_use(loco) != want ||
        !rd(p + 0x20, arch))
        return false;
    const auto own = loco_of_model_arch(arch);
    return own && own != want && loco_by_hash(own) && loco_by_hash(want);
}
// Each gameplay tick, including when a custom model mirrors the player.
void tick()
{
    const bool on = g_cfg.walk_style;
    if (in_load())
        return;  // the load's end is an event (g_load_over_gen)
    const uint32_t who = g_who_played;
    if ((who != PERSCHAR_LUCIA && who != PERSCHAR_JASON) || g_cc_who != who)
        return;  // nobody of ours, or the pick loaded is another character's (cc_who_sync swaps it)
    const uintptr_t p = real_player_ptr();
    if (!p)
        return;
    Pick want = on ? pick() : Pick{};
    if (g_cfg.walk_motion && want.kind == 1 && !want.loco && want.model)
        want.loco = loco_of_model(want.model);  // a round-1 pick (its line has no loco set): their model's (GUESS T-WM4)
    const bool any = has_any(want);
    const bool ours = g_live.style || g_live.motion || g_live.motion_want || g_live.loco;
    if (!ours && !any) {  // own walk and nothing of ours on: no native at all
        if (p != g_live.ped)
            g_live.base = UNREAD, g_live.left = 0, g_live.held = false, g_live.fight = false, g_live.loco_base = UNREAD, g_live.loco_left = 0;
        g_live.ped = p, g_live.who = who, g_live.load = g_load_over_gen, g_live.open = g_cc.open, g_live.seen = true;
        g_live.put = want;
        return;
    }
    const vise::NativeHandle h = real_player_ped();
    if (!h.valid())
        return;
    const char* why = nullptr;
    if (!g_live.seen || p != g_live.ped) {
        why = g_live.seen ? "a new body: model change, death or a switch" : "the game started";
        g_live.base = UNREAD;  // read before ours goes on (put_on)
        g_live.style = 0, g_live.motion = 0, g_live.motion_want = 0, g_live.motion_at = -1, g_live.held = false, g_live.left = 0;
        g_live.loco = 0, g_live.loco_base = UNREAD, g_live.loco_at = -1, g_live.loco_left = 0, g_live.motion_after = 0, g_live.loco_unread = false;
        g_live.fight = false;
        g_live.resume_after = 0;
        if (!g_live.seen && inherited(p, want)) {
            g_live.style = want.style;
            g_live.base = 0;
            g_live.loco = want.loco;
            if (want.motion && desired_of(p) == want.motion)
                g_live.motion = want.motion;
            g_live.put = want;
            why = nullptr;
            logf("walk style: recovered matching walk after reload, %08x / %08x", want.style, want.loco);
        }
    } else if (who != g_live.who)
        why = "another character";
    else if (g_load_over_gen != g_live.load)
        why = "a load or black screen ended";
    else if (!(want == g_live.put))
        why = any ? "picked" : on ? "own walk picked" : "walk_style=0";
    const bool open = g_cc.open;
    if (!why && g_live.open && !open)
        why = "F5 closed";
    const bool cut = ask0(nat::IS_CUTSCENE_PLAYING);
    if (!why && g_live.cut && !cut)
        why = "a cutscene ended";
    const bool dead = ask(nat::IS_PED_DEAD_OR_DYING, h);
    if (!why && g_live.dead && !dead)
        why = "alive again";
    // A shove may never set IS_PED_IN_MELEE_COMBAT. Keep our walk off
    // between presses, even if the game's combat flag flickers for a frame.
    const bool pressed = any && !open && !cut && !dead && attack_input();
    const bool active = any && !open && (pressed || (g_cfg.walk_style_fight
        ? fighting(h, g_cfg.walk_motion && want.loco) : ask(nat::IS_PED_IN_MELEE_COMBAT, h)));
    if (active) {
        if (!g_live.fight)  // one fight after another: wait longer each time, up to 6.8 s
            g_live.quiet = g_cfg.walk_hold && g_now - g_live.back_at < 5 ? std::min(g_live.quiet * 2, 6.8) : 0.85;
        g_live.resume_after = g_now + g_live.quiet;
        g_live.active_at = g_now;
    } else if (g_cfg.walk_hold && g_live.fight && any && !cut && !dead &&
               // (attached to something: 30 s at most, so nothing that is always attached keeps ours off for good)
               (ask(nat::IS_PED_IN_ANY_VEHICLE, h) || (g_now - g_live.active_at < 30 && ask(nat::IS_ENTITY_ATTACHED, h)))) {
        g_live.resume_after = std::max(g_live.resume_after, g_now + 0.85);
        if (!g_live.seat)
            logf("walk style: %s sits at something - the picked walk stays off until they are up (modmee.ini walk_hold=0: back on after "
                 "each burst)", who_name(who).c_str());
        g_live.seat = true;
    }
    const bool fight = any && (active || (g_live.fight && (g_now < g_live.resume_after || open || cut || dead)));
    g_live.ped = p, g_live.who = who, g_live.load = g_load_over_gen, g_live.open = open, g_live.cut = cut, g_live.dead = dead, g_live.seen = true;
    if (fight != g_live.fight) {
        g_live.fight = fight;
        if (fight) {  // our walk off: aiming, shooting, melee and cover (and weapons in hand) are the game's own
            take_off(h, p, pressed ? "a fight began: player input" : "a fight began: player state");
            g_live.held = true;
            g_live.seat = false;
            g_live.put = want;
            return;
        }
        g_live.back_at = g_now;
        if (g_live.held && !why)
            why = "the fight ended";
        g_live.held = false;
    }
    if (g_live.fight) {
        g_live.put = want;
        return;
    }
    motion_step(h);
    loco_step(h, p);
    if (!why)
        return;
    const bool changed = !(want == g_live.put);
    g_live.put = want;
    if (!any) {
        take_off(h, p, why);
        return;
    }
    if (changed && g_live.motion && g_live.motion != want.motion)
        motion_off(h, "another pick");
    if (changed && !want.style && g_live.style)
        style_off(h, p, why);
    if (changed && g_live.loco && !(g_cfg.walk_motion && want.loco)) {
        motion_off(h, "another pick");
        loco_off(p, why);
    }
    put_on(h, p, want, why, changed);
}

// ---- F5: the rows and the presses (game thread)
std::unordered_map<uint64_t, uint32_t> g_model_style;  // a person's model -> their model's own style (0 none), this session
size_t g_model_scan = 0;
std::unordered_map<uint32_t, std::pair<int, int>> g_style_who;  // a style -> the first person of the list with it, how many
std::unordered_map<uint32_t, std::pair<int, int>> g_loco_who;   // a loco set -> the first person of the list with it, how many
std::vector<uint32_t> g_locos;                                  // the people's loco sets, in the list's order (the F5 rows)
size_t g_style_who_at = static_cast<size_t>(-1);                // the scan it was counted at
void scan_people()  // their models' own styles and loco sets, 400 a view until all are read; counted again only while that goes on
{
    const auto& hs = cc_people_hashes();
    for (int budget = 400; budget > 0 && g_model_scan < hs.size(); --budget, ++g_model_scan)
        if (const uint64_t m = hs[g_model_scan]; m && !g_model_style.count(m) && !model_child(m)) {
            const uintptr_t a = model_arch(m);
            g_model_style[m] = model_style_of_arch(a);
            g_model_loco[m] = loco_of_model_arch(a);
        }
    if (g_style_who_at == g_model_scan)
        return;
    g_style_who_at = g_model_scan;
    g_style_who.clear();
    g_loco_who.clear();
    g_locos.clear();
    for (size_t k = 0; k < hs.size() && k < g_people.size(); ++k) {
        const auto it = g_model_style.find(hs[k]);
        if (it != g_model_style.end() && it->second) {
            auto& e = g_style_who[it->second];
            if (e.second++ == 0)
                e.first = static_cast<int>(k);
        }
        const auto il = g_model_loco.find(hs[k]);
        if (il != g_model_loco.end() && il->second) {
            auto& e = g_loco_who[il->second];
            if (e.second++ == 0) {
                e.first = static_cast<int>(k);
                g_locos.push_back(il->second);
            }
        }
    }
    if (g_model_scan >= hs.size()) {
        std::string list;
        for (size_t i = 0; i < g_locos.size() && i < 64; ++i)
            list += (i ? " " : "") + hex8(g_locos[i]) + "x" + std::to_string(g_loco_who[g_locos[i]].second);
        logf("walk style: the people of the list walk with %zu loco sets (walk animations, x how many): %s%s", g_locos.size(), list.c_str(),
             g_locos.size() > 64 ? " ..." : "");
    }
}
std::string like_label(const std::unordered_map<uint32_t, std::pair<int, int>>& who, uint32_t h, const std::string& none)
{
    const auto it = who.find(h);
    if (it == who.end() || it->second.first < 0 || static_cast<size_t>(it->second.first) >= g_people.size())
        return none;
    const int more = it->second.second - 1;
    return "Like " + g_people[it->second.first].second + (more > 0 ? " (and " + std::to_string(more) + " more)" : std::string());
}
// a style of the game's data, named by who of the list walks with it: "Like Alicia (and 3 more)"
std::string style_label(uint32_t h, size_t i) { return like_label(g_style_who, h, "Walking style " + std::to_string(i + 1)); }
// a loco set (the walk animations), named by who of the list moves with it
std::string loco_label(uint32_t h, size_t i) { return like_label(g_loco_who, h, "Walk " + std::to_string(i + 1)); }
bool here()  // the group is for Lucia and Jason, not a person of the world
{
    return !g_pe.on && (g_cc_who == PERSCHAR_LUCIA || g_cc_who == PERSCHAR_JASON);
}
std::string now_text()  // for the Copy page's Walk mode: "her own" or "Alicia's"
{
    const std::string his = g_cc_who == PERSCHAR_JASON ? "his" : "her";
    pick();
    if (g_pick.kind == 1)
        return g_pick.name + "'s";
    if (g_pick.kind == 2)
        return "the game's " + g_pick.name;
    return his + " own";
}
void rows(CcView& v)
{
    if (!here())
        return;
    const std::string who = who_name(g_cc_who);
    cc_row(v, 2, "Walking style");
    cc_row(v, 4, "Walk, run and jump like someone else. Fighting, aiming and weapons stay yours.");
    if (!g_cfg.walk_style)
        cc_row(v, 4, "Off in modmee.ini (walk_style=0): the game's own walk.");
    const bool own = pick().kind == 0;
    cc_row(v, 6, who + "'s own walk", A_OWN, 0, own ? "on now" : "back to " + std::string(g_cc_who == PERSCHAR_JASON ? "his" : "her") + " own", own);
    cc_row(v, 6, "The nearest person's walk", A_NEAREST, 0, "stand within 4 m of them");
    cc_row(v, 3, g_cc.search, A_SEARCH, 0, "Search people, e.g. bartender");
    const std::string q = cc_lower(g_cc.search);
    const auto& st = styles();
    scan_people();
    // the game's distinct walks: the people's loco sets (their walk animations), each named by who moves with it; the speed
    // sets (round 1) only when no loco set can be read
    const bool by_loco = !g_locos.empty();
    std::vector<std::pair<size_t, std::string>> named;
    const size_t n = by_loco ? g_locos.size() : st.size();
    for (size_t i = 0; i < n; ++i) {
        std::string label = by_loco ? loco_label(g_locos[i], i) : style_label(st[i], i);
        if (q.empty() || cc_lower(label).find(q) != std::string::npos)
            named.emplace_back(i, std::move(label));
    }
    if (!named.empty()) {
        cc_row(v, 2, (by_loco ? "The game's walks (" : "The game's walking styles (") + std::to_string(named.size()) + ")");
        if (by_loco && !g_cfg.walk_motion)
            cc_row(v, 4, "Their speed only for now: walk_motion=1 in modmee.ini (test) brings their walk animations.");
        for (const auto& [i, label] : named) {
            const uint32_t h = by_loco ? g_locos[i] : st[i];
            const bool on = g_pick.kind != 0 && (by_loco ? g_pick.loco == h : g_pick.style == h);
            cc_row(v, 6, label, A_DATA, static_cast<int>(i), on ? "on now" : hex8(h), on);
        }
    }
    const auto ppl = cc_face_people();
    const auto& hs = cc_people_hashes();
    cc_row(v, 2, std::to_string(ppl.size()) + (ppl.size() == 1 ? " person" : " people"));
    for (int i : ppl) {
        const uint64_t m = static_cast<size_t>(i) < hs.size() ? hs[i] : 0;
        const bool on = g_pick.kind == 1 && m && g_pick.model == m;
        cc_row(v, 6, g_people[i].second, A_PERSON, i, on ? "walk on now" : "their walk", on);
    }
    if (ppl.empty())
        cc_row(v, 4, "Nobody fits. Clear the search box or choose 'Everyone', 'Any age' and 'Any skin' on the People page.");
}
// a person's walk (a row of the list or the nearest one): what goes on, or why not ("" = ok)
std::string pick_of(int act, int arg, Pick& out)
{
    if (act == A_NEAREST) {
        const auto me = real_player_ped();
        uintptr_t p = 0;
        vise::NativeHandle person{};
        uint64_t model = 0;
        float distance = 0;
        const auto skip = g_near_skip;
        const auto skip_model = g_near_skip_model;
        g_near_skip = {cc_doll_ptr()};
        g_near_skip_model = CC_DOLL_JASON;
        const bool found = me.valid() && nearest_person(me, p, person, model, distance);
        g_near_skip = skip;
        g_near_skip_model = skip_model;
        if (!found || !p)
            return "Move within 4 m of a person first.";
        if (model_child(model))
            return "This person cannot be copied (adults only). Nothing changed.";
        const Read r = read_ped(p);
        const int i = fc_person_index(model);
        out.kind = 1, out.model = model, out.name = i >= 0 ? g_people[i].second : "the nearest person";
        out.style = r.style, out.motion = r.motion, out.loco = r.loco;
        logf("walk style: read from %s (%.1f m, in the world): walks with %08x (scripted %08x, their model's %08x), loco set %08x (default "
             "motion type %08x), scripted motion type %08x",
             out.name.c_str(), distance, r.style, r.scripted, r.model_default, r.loco, default_motion_of(r.loco), r.motion);
    } else if (act == A_PERSON) {
        if (arg < 0 || static_cast<size_t>(arg) >= g_people.size())
            return "Choose a person first.";
        const uint64_t m = vise::game::model_hash64(g_people[arg].first.c_str());
        if (!m || model_child(m))
            return g_people[arg].second + " cannot be copied (adults only). Nothing changed.";
        const Read r = read_model(m);
        out.kind = 1, out.model = m, out.name = g_people[arg].second;
        out.style = r.style, out.motion = r.motion, out.loco = r.loco;
        logf("walk style: read from %s (%s): walks with %08x (scripted %08x, their model's %08x), loco set %08x (default motion type %08x), "
             "scripted motion type %08x", out.name.c_str(), r.live ? "one of them in the world" : "their model's data, nobody of them near", r.style,
             r.scripted, r.model_default, r.loco, default_motion_of(r.loco), r.motion);
    } else if (act == A_DATA && !g_locos.empty()) {  // one of the game's walks (a loco set) with the speed set of its first person
        if (arg < 0 || static_cast<size_t>(arg) >= g_locos.size())
            return "That walk is not in the list any more.";
        const uint32_t h = g_locos[arg];
        const auto it = g_loco_who.find(h);
        const auto& hs = cc_people_hashes();
        if (it != g_loco_who.end() && it->second.first >= 0 && static_cast<size_t>(it->second.first) < hs.size())
            if (const auto sm = g_model_style.find(hs[it->second.first]); sm != g_model_style.end())
                out.style = sm->second;
        out.kind = 2, out.loco = h, out.name = "walk " + std::to_string(arg + 1) + " (" + hex8(h) + ")";
    } else if (act == A_DATA) {
        const auto& st = styles();
        if (arg < 0 || static_cast<size_t>(arg) >= st.size())
            return "That walking style is not in the game's data any more.";
        out.kind = 2, out.style = st[arg], out.name = "walking style " + std::to_string(arg + 1) + " (" + hex8(st[arg]) + ")";
    }
    if (!out.loco)
        out.motion = 0;  // (a scripted motion type is theirs only inside their own loco set)
    if (!out.style && !(g_cfg.walk_motion && out.loco)) {
        logf("walk style: refused - %s has no walking style of their own in the game's data", out.name.c_str());
        return out.name + " walks as the game's default: no walking style of their own to copy. Nothing changed.";
    }
    if (out.style && !in_table(out.style))
        logf("walk style: %08x of %s is not in the game's speed data - it goes on anyway (the game then uses its default)", out.style, out.name.c_str());
    return {};  // (their loco set and motion type stay in the pick; they go on with walk_motion=1 only)
}
// a new pick: one Undo step named for it, saved with the character
void choose(const Pick& k, bool own_step, const std::string& what)
{
    if (k == pick()) {
        g_cc_note = k.kind ? who_name(g_cc_who) + " walks like that already." : who_name(g_cc_who) + " has " +
                                                                                    (g_cc_who == PERSCHAR_JASON ? "his" : "her") + " own walk already.";
        return;
    }
    if (own_step) {
        g_cc_undo_key = 0;
        if (cc_mark(-77))
            g_cc_undo.back().what = what;
    }
    set_pick(k);
    cc_touch();
    const std::string who = who_name(g_cc_who);
    logf("walk style: %s picked %s (%s, loco set %s)", who.c_str(), pick_text(k).c_str(), k.kind ? hex8(k.style).c_str() : "the game's own",
         k.loco ? hex8(k.loco).c_str() : "none");
    g_cc_note = k.kind ? who + " walks like " + (k.kind == 1 ? k.name : "that") + " now: walking, running and jumping. Fighting, aiming and weapons stay " +
                             who + "'s. It goes on when F5 closes."
                       : who + "'s own walk again.";
    if (!g_cfg.walk_style)
        g_cc_note += " (walk_style=0 in modmee.ini: nothing goes on until it is 1.)";
    else if (k.kind && !g_cfg.walk_motion && k.loco)
        g_cc_note += " (Their speed only: walk_motion=1 in modmee.ini (test) brings their walk animations.)";
}
void press(const CcRow& r, int)
{
    if (!here()) {
        g_cc_note = "A walking style goes onto Lucia and Jason only.";
        return;
    }
    if (r.act == A_OWN) {
        choose(Pick{}, true, who_name(g_cc_who) + "'s own walk back");
        return;
    }
    Pick k;
    if (const std::string why = pick_of(r.act, r.arg, k); !why.empty()) {
        g_cc_note = why;
        return;
    }
    choose(k, true, k.kind == 1 ? k.name + "'s walk" : "the game's " + k.name);
}
}  // namespace walk

// ---- hooks (declared in creator.inc and copy_modes.inc)
void walk_tick() { walk::tick(); }
void walk_visual_tick(uint32_t lead, uintptr_t source)
{
    if (source && !in_load() && !g_cc.open && lead == g_who_played && source == real_player_ptr())
        walk_tick();
}
void walk_rows(CcView& v) { walk::rows(v); }
bool walk_press(const CcRow& r, int chip)
{
    if (r.act < walk::A_OWN || r.act > walk::A_DATA)
        return false;
    walk::press(r, chip);
    return true;
}
// the Copy page's Walk chip (and Everything: their walk too, in the look's own Undo step when one is coming)
void walk_copy_person(const CcRow& r, bool with_look)
{
    if (!walk::here())
        return;
    walk::Pick k;
    const std::string why = walk::pick_of(r.act == A_NEAREST ? walk::A_NEAREST : walk::A_PERSON, r.arg, k);
    if (!why.empty()) {
        if (with_look)
            logf("walk style: Everything - %s", why.c_str());  // the look still comes; their walk does not
        else
            g_cc_note = why;
        return;
    }
    const bool look_step = with_look && g_lc.prior;  // the look's step (taken before this) gives the walk back too
    walk::choose(k, !look_step, k.name + "'s walk");
}
void walk_own_press() { walk::choose(walk::Pick{}, true, walk::who_name(g_cc_who) + "'s own walk back"); }
std::string walk_now_text() { return walk::now_text(); }
std::string walk_take_text(uint64_t m)
{
    const walk::Pick& k = walk::pick();
    return m && k.kind == 1 && k.model == m ? "walk on now" : "walk, run and jump like them";
}
