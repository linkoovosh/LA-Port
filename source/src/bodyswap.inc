// ------------------------------------------------------------------------------------------------
// bodyswap.inc - the body of the person whose look is on, when that person is of the other sex ("body_swap" in the ini;
// its default is in Config, plugin.cpp).
// A woman's look on Jason's body (or a man's on Lucia's) cannot fit: nails, lashes, hair and clothes are made for their
// own skeleton (a woman's nails float off a man's fingers). So the game hands the controls to a person of the look's
// own model, made by the mod and dressed in that person's look: PLAYER::_CHANGE_PLAYER_TO_PED, the game's own switch
// to another ped, as the model changer of VISE's trainer does (PLAYER::SET_PLAYER_MODEL does nothing in 1.0.2.1).
// The story character's own body is never deleted: it stays where the swap was made - hidden, held still, without
// collision, unhurt - and gets the controls back on the spot (moved to where the body is) whenever the game needs the
// story character: a cutscene, a loading or black screen, the editor (F5), a switch of the game's, an arrest.
// A death is taken by the story character himself (the game's own death). If the game hands the controls to anyone
// else by itself, the story body is made normal at once. The swap is made again once the game has been free for 2 s.
// The body plays with the story character's health and gives it back. His weapons stay on his own body (the body has
// none): reaching for one on foot (aim, the weapon wheel) gives him the controls, and no swap is made with a weapon in hand.
// The body is only touched from the game script that made it: natives on a script's ped need that script, and a hide
// is kept per asking script (only that script's show takes it back, creator.inc). The state is kept in the process
// environment too, so a newer core build loaded while the game runs finds the body and brings the story body back.
// ------------------------------------------------------------------------------------------------
namespace bsn {
constexpr uint64_t CHANGE_PLAYER_TO_PED = 0x0AB768C90340657CULL;        // (u32 0, Ped, b keep tasks, b, b) -> b
constexpr uint64_t CHARACTER_SWAP_ACTIVE = 0xDDDB538E4C474272ULL;       // _GET_PLAYER_CHARACTER_SWAP_ACTIVE () -> b
constexpr uint64_t IS_PLAYER_SWITCH_IN_PROGRESS = 0xAD6886E212DF34E0ULL;  // () -> b
constexpr uint64_t IS_CUTSCENE_PLAYING = 0x5729033625EDA6F2ULL;         // () -> b
constexpr uint64_t IS_SAVE_IN_PROGRESS = 0xF5B05E48C919637EULL;         // MISC::_IS_SAVE_IN_PROGRESS () -> b
constexpr uint64_t IS_AUTOSAVE_QUEUED = 0x0F62045B14D3B3B1ULL;          // MISC::_IS_AUTOSAVE_QUEUED () -> b
constexpr uint64_t IS_PED_DEAD_OR_DYING = 0x7736AFC7CCE82124ULL;        // (Ped, b) -> b
constexpr uint64_t IS_ENTITY_DEAD = 0x18AFB44582A4E077ULL;              // (Ent) -> b
constexpr uint64_t IS_PED_ON_FOOT = 0x4C80A64DFE011982ULL;              // (Ped) -> b
constexpr uint64_t IS_PED_IN_ANY_VEHICLE = 0xE2DA35F466854298ULL;       // (Ped) -> b
constexpr uint64_t IS_PED_RAGDOLL = 0xA7E3A4AAB81B1688ULL;              // (Ped) -> b
constexpr uint64_t IS_PED_FALLING = 0x0E3B205C046D5EFDULL;              // (Ped) -> b
constexpr uint64_t IS_PED_SWIMMING = 0xED6A4B3D621CD89CULL;             // (Ped) -> b
constexpr uint64_t IS_PED_JUMPING = 0xFF5F4068312543A6ULL;              // (Ped) -> b
constexpr uint64_t IS_PED_CLIMBING = 0xB74019DCAC1734B0ULL;             // (Ped) -> b
constexpr uint64_t IS_PLAYER_BEING_ARRESTED = 0x9C3A7C8B37E7C516ULL;    // (i32 player, b) -> b
constexpr uint64_t GET_ENTITY_SPEED = 0x5ACC207E04945AEFULL;            // (Ent) -> f32
constexpr uint64_t GET_VEHICLE_PED_IS_USING = 0xE5D157829F6B52FEULL;    // (Ped) -> Vehicle
constexpr uint64_t GET_PED_IN_VEHICLE_SEAT = 0x8F49AC9944BF22DDULL;     // (Vehicle, i32 seat) -> Ped (VISE trainer)
constexpr uint64_t TASK_WARP_PED_INTO_VEHICLE = 0xEE3A097B6582F6EBULL;  // (Ped, Vehicle, i32 seat) (VISE trainer)
constexpr uint64_t SET_ENTITY_HEALTH = 0x742054EA53D89812ULL;           // (Ent, i32, Ped instigator, b, b) (VISE trainer)
constexpr uint64_t GET_ENTITY_CAN_BE_DAMAGED = 0x0D0FFA028A20618CULL;   // (Ent) -> b
constexpr uint64_t SET_ENTITY_CAN_BE_DAMAGED = 0x46F179E0F2F92ADDULL;   // (Ent, b)
constexpr uint64_t SET_ENTITY_COLLISION = 0xF6BAC47309907DF6ULL;        // (Ent, b, b, b): off 0,0,0 / on 1,1,0 (VISE trainer)
constexpr uint64_t SET_ENTITY_VISIBLE = 0x37B27ED0E86B4B03ULL;          // (Ent, b): kept per asking script
constexpr uint64_t RESET_ENTITY_ALPHA = 0xB88626548BB4610BULL;          // (Ent)
constexpr uint64_t SET_ENTITY_COORDS_NO_OFFSET = 0x53E25C7ADC65CCAEULL;  // (Ent, Vec3, b, b, b)
constexpr uint64_t SET_ENTITY_HEADING = 0xBA3B9AE430D463F9ULL;          // (Ent, f32 degrees)
constexpr uint64_t GET_ENTITY_HEADING = 0x91D0AAF83DCF226AULL;          // (Ent) -> f32 radians
constexpr uint64_t QUERY_PERSCHAR_FROM_HASH = 0xCFF4391AEED220A9ULL;    // PERSCHAR::_QUERY_PERSCHAR_INDEX_FROM_HASH (u32) -> PersChar
constexpr uint64_t GET_PERSCHAR_PED_INDEX = 0x9351E011CE38F58EULL;      // PERSCHAR::_GET_PERSCHAR_PED_INDEX (PersChar) -> Ped
constexpr uintptr_t RVA_SWITCH_BUSY = 0x0A9515A0;                       // g_bPlayerSwitchInProgress (a byte)
constexpr uint64_t GET_ENTITY_HEALTH = 0x158C3F087DC97878ULL;           // (Ent) -> i32
constexpr uint64_t GET_ENTITY_MAX_HEALTH = 0x92E8F3C3EA28A89FULL;       // (Ent, b) -> i32
constexpr uint64_t GET_BEST_PED_WEAPON = 0x7477751D7B7C1671ULL;         // (Ped, b, b) -> Hash
constexpr uint64_t IS_PED_ARMED = 0xF5C1568E3496F097ULL;                // (Ped, i32 flags 7) -> b: a weapon in hand
constexpr uint64_t SET_ENTITY_MAX_HEALTH = 0x7A68274AE9918309ULL;       // (Ent, i32)
constexpr uint64_t IS_CONTROL_PRESSED = 0x6A8DA5B50C5DE432ULL;          // (i32 control, Hash action) -> b
constexpr uint64_t IS_AIM_CAM_ACTIVE = 0x46F61F889670BA90ULL;           // () -> b
constexpr uint32_t INPUT_AIM = 0xF84FA74Fu;                             // joaat("input_aim")
constexpr uint32_t INPUT_OPEN_WHEEL_MENU = 0xAC4BD4F1u;                 // joaat("input_open_wheel_menu"): the weapon wheel
// The game's own switch between its two story characters: the action its scripts read, and the three of the game's
// input list (joaat of the names in lower case, as for the two above).
constexpr uint32_t INPUT_SHOW_SWITCH_CHARACTER = 0xF72F6DE8u;           // joaat("input_show_switch_character")
constexpr uint32_t INPUT_SWITCH_CHARACTER = 0x970EED9Eu;                // joaat("input_switch_character")
constexpr uint32_t INPUT_SWITCH_CHARACTER_ALT = 0x4CB3BBDFu;            // joaat("input_switch_character_alt")
constexpr uint32_t INPUT_CHARACTER_WHEEL = 0x972F8D1Eu;                 // joaat("input_character_wheel")
constexpr uint64_t CLEAR_PED_TASKS_IMMEDIATELY = 0x834CDF67555CB075ULL;  // (Ped)
constexpr uint64_t IS_ENTITY_VISIBLE = 0x805BFB3500369134ULL;           // (Ent) -> b
}  // namespace bsn

struct BodySwap {
    enum St { Off, Load, Spawn, Dress, Settle, On, Back, BackSettle, BackSeat } st = Off;
    uint64_t model = 0;          // the body's model: the person whose look is on
    uint32_t who = 0;            // the story character it stands in for
    vise::NativeHandle story{};  // the story character's own body: kept, hidden, still; never deleted
    vise::NativeHandle body{};   // the mod's person of the look's model (made by the owner script)
    uintptr_t owner = 0;         // the game script that made the body: the body is only touched from it
    uint32_t owner_key = 0;      // and the script THREAD it was made in (r301: two threads run one program - 135 and 193 in
                                 // game 12-11 - and only the making thread can delete it; 0: not readable)
    SpawnTask task;
    vise::Vec3 at{};             // where the story body stood when the body was asked for
    float head = 0;              // and its heading (radians)
    double t0 = 0, next = 0, quiet_until = 0, owner_seen = 0, safe_since = -1, dressed_at = 0, on_at = 0;
    uint32_t coll = 0xFFFFFFFF;
    std::pair<uint64_t, uint64_t> id{};
    bool prepped = false, dress_tried = false, dressed = false;
    bool hidden = false;         // our hide stands on the story body
    bool touched = false;        // the story body was held (still, no collision, unhurt) by the swap: made normal again after
    uint8_t pre_lists = 0;       // the game's request lists (0..5) that held an entry of the holding script already before the hold
    uint32_t col_key = 0;        // going back into a vehicle from another script: the hold's collision entry, taken back once he sits
    bool moved = false;          // Back: the story body was moved to where the body is (once a try)
    int could_hurt = -1;         // GET_ENTITY_CAN_BE_DAMAGED of the story body before the swap held it (-1 not read): put back as it was
    uint32_t hide_key = 0;       // the script id it was filed under
    bool reopen = false;         // the editor was asked for: it opens once the story body has the controls again
    bool kill = false;           // the body died: the story character takes the death
    vise::NativeHandle veh{};    // Back: the vehicle the body sat in, and the seat
    int seat = -2;
    int importStartHp = -1;  // Observed after transfer, for imported characters only.
    int body_hp = -1, body_max = -1;  // Back: the body's health when the controls went back (its share goes to the story body)
    std::string why;             // why the controls go back
    int tries = 0, refusals = 0;
    std::string last;            // the last reason nothing was done (status)
} g_bs;
bool importedBody=false;
uint32_t importedKit=0;
int g_bs_rt = -1;
uint64_t g_bs_test = 0;
bool g_bs_back_ask = false;    // "body back"
int g_bs_load = 0;             // this tick: 0 no load, 1 the screen fades out, 2 black or the loading screen (nothing is touched)
struct BsOrphan {              // a body of ours left behind: deleted once its own script runs the mod again
    vise::NativeHandle h{};
    uintptr_t owner = 0;
    double since = 0;
    uint32_t key = 0;          // the script thread it was made in (0: not known - any thread that made a body tries)
    int tries = 0;             // deletes asked that did not take
    bool swept = false;        // a hidden body of a swap model left by an older build, found by a test build
};
// The script threads that made a body this run (program + thread id): the only places a delete of a body is asked
// from (DELETE_PED from a script with no hold on the ped read a null pointer, 12-06; it does nothing from another
// thread of the making program - the leak of 12-11: every hand-back left its body hidden at the spot).
std::vector<std::pair<uintptr_t, uint32_t>> g_bs_makers;
int g_bs_bodies_gone = 0, g_bs_bodies_left = 0;  // bodies deleted / given up on this run (status)
std::vector<BsOrphan> g_bs_orphans;
std::vector<SpawnTask> g_bs_tasks;  // spawns still running when their swap was dropped: their ped is left behind when it comes

bool bs_same(vise::NativeHandle a, vise::NativeHandle b) { return a.valid() && b.valid() && a.lo == b.lo && a.hi == b.hi; }
float bs_heading(vise::NativeHandle h)  // radians
{
    vise::NativeCall nc{};
    nc.push_handle(h);
    const float v = call(bsn::GET_ENTITY_HEADING, nc) ? nc.return_f32() : 0.f;
    return std::isfinite(v) ? v : 0.f;
}
bool bs_is_body(const vise::NativeHandle& h)
{
    if (bs_same(h, g_bs.body))
        return true;
    for (const auto& o : g_bs_orphans)
        if (bs_same(h, o.h))
            return true;
    return false;
}
// The running script thread is the one that made the body (or, key 0, one that made a body this run).
bool bs_in_maker(uintptr_t owner, uint32_t key)
{
    if (!owner) {  // (owner not known: a body found later - any thread of a script that made a body this run asks;
                   // 12-11: 4 of the 8 old bodies still stood after 9400 deletes from thread 135 - another thread had made them)
        int slot = -1;
        const uintptr_t prog = current_program(slot);
        for (const auto& m : g_bs_makers)
            if (prog && m.first == prog)
                return true;
        return false;
    }
    if (!in_owner_script(owner))
        return false;
    const uint32_t now = cur_script_key();
    if (key)
        return now == key;
    for (const auto& m : g_bs_makers)
        if (m.first == owner && m.second == now)
            return true;
    return false;
}
void bs_maker_note(uintptr_t owner, uint32_t key)
{
    if (owner && key && std::find(g_bs_makers.begin(), g_bs_makers.end(), std::make_pair(owner, key)) == g_bs_makers.end() && g_bs_makers.size() < 16)
        g_bs_makers.emplace_back(owner, key);
}
bool bs_is_body_ptr(uintptr_t ped)  // memory reads only (the dress gate)
{
    if (!g_bs.body.valid() && g_bs_orphans.empty())
        return false;
    return bs_is_body(entity_guid(ped));
}
int bs_q(uint64_t hash, vise::NativeHandle h, int extra = -1)  // 1 yes, 0 no, -1 the call failed
{
    vise::NativeCall nc{};
    nc.push_handle(h);
    if (extra >= 0)
        nc.push_bool(extra != 0);
    return call(hash, nc) ? (nc.return_bool() ? 1 : 0) : -1;
}
bool bs_ask(uint64_t hash)
{
    vise::NativeCall nc{};
    return call(hash, nc) && nc.return_bool();
}
// The switch camera and the game's own protagonist handoff, independent
// of the optional image-specific busy byte.
bool bs_native_switching()
{
    return bs_ask(bsn::CHARACTER_SWAP_ACTIVE) || bs_ask(bsn::IS_PLAYER_SWITCH_IN_PROGRESS);
}
// The game switches who is played now (its switch camera, the swap flag or its own busy byte; unreadable = busy).
// Script thread only. sculpt.inc: no face-mesh writes meanwhile.
bool bs_game_switching()
{
    uint8_t busy = 1;
    return bs_native_switching() || !safe_read(g_base + bsn::RVA_SWITCH_BUSY, &busy, 1) || busy;
}
void bs_vis(vise::NativeHandle h, bool on)
{
    ent_call(bsn::SET_ENTITY_VISIBLE, h, on ? 1 : 0);
    if (on) {
        vise::NativeCall nc{};
        nc.push_handle(h);
        call(bsn::RESET_ENTITY_ALPHA, nc);
    }
}
void bs_col(vise::NativeHandle h, bool on)
{
    vise::NativeCall nc{};
    nc.push_handle(h);
    nc.push_bool(on), nc.push_bool(on), nc.push_bool(false);
    call(bsn::SET_ENTITY_COLLISION, nc);
}
// The story body's "can be hurt" as it was: the game's invincible flag off and its can-be-damaged as read before the
// swap (12-09 test: SET_ENTITY_INVINCIBLE off alone left Jason unhurtable - can-be-hurt 0, every earlier check 1).
int bs_hurt_get(vise::NativeHandle h) { return bs_q(bsn::GET_ENTITY_CAN_BE_DAMAGED, h); }
void bs_hurt_put(vise::NativeHandle h, int could)
{
    ent_call(nat::SET_ENTITY_INVINCIBLE, h, 0);
    if (could >= 0)
        ent_call(bsn::SET_ENTITY_CAN_BE_DAMAGED, h, could);
}
// While the story body is not played the game gives it things to do of its own (12-09: after the controls came back
// Lucia walked off down the street by herself, and once sat down in the car she had stood next to). Whatever it was
// given is dropped when the controls go back, so they are the player's at once.
void bs_clear_tasks(vise::NativeHandle h)
{
    if (!h.valid() || !exists(h))
        return;
    vise::NativeCall nc{};
    nc.push_handle(h);
    call(bsn::CLEAR_PED_TASKS_IMMEDIATELY, nc);
}
bool bs_change_to(vise::NativeHandle ped)
{
    vise::NativeCall nc{};
    nc.push_u32(0);
    nc.push_handle(ped);
    nc.push_bool(false), nc.push_bool(false), nc.push_bool(false);
    return call(bsn::CHANGE_PLAYER_TO_PED, nc) && nc.return_bool();
}
// Health: the body plays with the story character's health and gives it back (12-09 test: the body had 100 of 100,
// Jason 167 of 170).
int bs_hp(vise::NativeHandle h, bool max)
{
    vise::NativeCall nc{};
    nc.push_handle(h);
    if (max)
        nc.push_bool(false);
    return call(max ? bsn::GET_ENTITY_MAX_HEALTH : bsn::GET_ENTITY_HEALTH, nc) ? nc.return_i32() : -1;
}
void bs_hp_set(vise::NativeHandle h, int hp)
{
    vise::NativeCall nc{};
    nc.push_handle(h);
    nc.push_i32(hp);
    nc.push_handle({});
    nc.push_bool(false), nc.push_bool(false);
    call(bsn::SET_ENTITY_HEALTH, nc);
}
void bs_hp_max_set(vise::NativeHandle h, int mx)
{
    vise::NativeCall nc{};
    nc.push_handle(h);
    nc.push_i32(mx);
    call(bsn::SET_ENTITY_MAX_HEALTH, nc);
}
// A control of the player's (group 0) held now.
bool bs_ctl(uint32_t action)
{
    vise::NativeCall nc{};
    nc.push_i32(0);
    nc.push_u32(action);
    return call(bsn::IS_CONTROL_PRESSED, nc) && nc.return_bool();
}
// The game's switch to the other story character is reached for: one of its actions goes from let go to held. The
// game only switches from a story character's own body (12-10, the log: on the other body its switch never started),
// so the controls go back first and the game's switch takes it from there. An edge, never the level: an action that
// read held all the time for a reason of the game's own would otherwise send the controls back after every swap.
// Looked at on every tick while the other body is played.
bool bs_switch_edge()
{
    static bool was = true;  // (the first look is no edge)
    const bool now = bs_ctl(bsn::INPUT_SHOW_SWITCH_CHARACTER) || bs_ctl(bsn::INPUT_SWITCH_CHARACTER) || bs_ctl(bsn::INPUT_SWITCH_CHARACTER_ALT) ||
                     bs_ctl(bsn::INPUT_CHARACTER_WHEEL);
    const bool edge = now && !was;
    was = now;
    return edge;
}
// A weapon in hand (the weapons stay with the story character's own body: the body has none).
bool bs_armed(vise::NativeHandle h)
{
    vise::NativeCall nc{};
    nc.push_handle(h);
    nc.push_i32(7);
    return call(bsn::IS_PED_ARMED, nc) && nc.return_bool();
}
const char* bs_name(uint32_t who) { return who == PERSCHAR_JASON ? "Jason" : who == PERSCHAR_LUCIA ? "Lucia" : "the story character"; }
bool bs_enabled() { return g_bs_rt >= 0 ? g_bs_rt == 1 : g_cfg.body_swap; }
bool bs_body_ours_now() { return g_bs.st == BodySwap::On && g_bs.owner && in_owner_script(g_bs.owner); }

// The model of the body the played one should be on now (0: their own). Only a whole look of a person of the other sex
// (the people list knows them, an adult: the look went through the adults-only check before it went on).
uint64_t bs_want(uint32_t who)
{
    if (!bs_enabled())
        return 0;
    if (g_bs_test)
        return model_child(g_bs_test) ? 0 : g_bs_test;
    uint64_t m = 0;
    int own = 0;
    if (who == PERSCHAR_JASON) {
        own = 2;
        if (ol_on() && g_ol.who == who)
            m = g_ol.model;
    } else if (who == PERSCHAR_LUCIA) {
        own = 1;
        if (g_cfg.enabled && g_stage == Stage::Ready && !g_src_items.empty())
            m = g_cfg.src_model ? g_cfg.src_model : DEFAULT_SOURCE_MODEL;
    }
    if (!m || model_child(m))
        return 0;
    const int s = wd_sex_of_model(m);
    return s && s != own ? m : 0;
}
// Why the game is not free for a swap now ("" free). start: also what the swap itself needs (on foot, standing).
const char* bs_unsafe(vise::NativeHandle me, bool start)
{
    if (g_load_now)
        return "a loading or black screen";
    if (bs_ask(bsn::IS_CUTSCENE_PLAYING))
        return "a cutscene";
    uint8_t busy = 1;
    if (bs_ask(bsn::CHARACTER_SWAP_ACTIVE) || bs_ask(bsn::IS_PLAYER_SWITCH_IN_PROGRESS) || !safe_read(g_base + bsn::RVA_SWITCH_BUSY, &busy, 1) || busy)
        return "a switch of the game's";
    if (g_cc.open || g_subj.on || g_doll.st != CcDoll::Off)
        return "the editor";
    {
        vise::NativeCall nc{};
        nc.push_i32(0);
        nc.push_bool(true);
        if (call(bsn::IS_PLAYER_BEING_ARRESTED, nc) && nc.return_bool())
            return "an arrest";
    }
    if (!start)
        return "";
    // A save is not a reason to go back: the game's saves start without being queued first (12-09: the controls only
    // went back 0.5 s into one), and a save made on the other body loaded as the story character with his own model,
    // outfit, weapons and health. No swap is started while one runs.
    if (bs_ask(bsn::IS_SAVE_IN_PROGRESS) || bs_ask(bsn::IS_AUTOSAVE_QUEUED))
        return "the game saves";
    if (!me.valid() || bs_q(bsn::IS_PED_DEAD_OR_DYING, me, 1) != 0 || bs_q(bsn::IS_ENTITY_DEAD, me) != 0)
        return "not alive";
    if (bs_q(bsn::IS_PED_ON_FOOT, me) != 1 || bs_q(bsn::IS_PED_IN_ANY_VEHICLE, me) != 0)
        return "not on foot";
    if (bs_q(bsn::IS_PED_RAGDOLL, me) != 0 || bs_q(bsn::IS_PED_FALLING, me) != 0 || bs_q(bsn::IS_PED_SWIMMING, me) != 0 ||
        bs_q(bsn::IS_PED_JUMPING, me) != 0 || bs_q(bsn::IS_PED_CLIMBING, me) != 0)
        return "moving about (falling, swimming, jumping, climbing)";
    {
        vise::NativeCall nc{};
        nc.push_handle(me);
        const float v = call(bsn::GET_ENTITY_SPEED, nc) ? nc.return_f32() : 99.f;
        if (!std::isfinite(v) || v > 1.5f)
            return "on the move";
    }
    if (bs_armed(me))
        return "a weapon in hand";
    if (bs_ask(bsn::IS_AIM_CAM_ACTIVE) || bs_ctl(bsn::INPUT_AIM) || bs_ctl(bsn::INPUT_OPEN_WHEEL_MENU))
        return "aiming or the weapon wheel";
    if (ol_busy())
        return "a look still going on";
    return "";
}

// The process environment keeps the state across core builds loaded while the game runs.
void bs_env_put()
{
    const BodySwap& B = g_bs;
    char v[256];
    snprintf(v, sizeof v, "%d %llx %llx %llx %llx %llx %x %x %d %llx %d %x", static_cast<int>(B.st), (unsigned long long)B.story.lo, (unsigned long long)B.story.hi,
             (unsigned long long)B.body.lo, (unsigned long long)B.body.hi, (unsigned long long)B.owner, B.who, B.hide_key, B.hidden ? 1 : 0, (unsigned long long)B.model,
             B.could_hurt, B.owner_key);
    SetEnvironmentVariableA("MODMEE_BODY", v);
}
void bs_env_clear() { SetEnvironmentVariableA("MODMEE_BODY", nullptr); }

// The story body made normal again (from any script: a hide filed under the owner script is taken back with the game's
// own routine when that script is not the one running now).
// The game files a script's settings on a person (its hide, holding it still, its collision, ...) as requests under
// the asking script's id, in the lists of the person's request part (vis_entries): a setting made back from another
// script does not take them back (12-09: Lucia stayed frozen after the controls came back from another script - lists
// 0..2 still held the hold's entries, only the hide in list 3 had been taken back). The bits: the lists holding an
// entry of script 'key'.
uint8_t bs_lists_of(vise::NativeHandle h, uint32_t key)
{
    uint8_t m = 0;
    if (const uintptr_t p = ped_ptr_by_handle(h))
        if (const uintptr_t part = vis_part(p))
            for (const auto& e : vis_entries(part, 0, 5))
                if (e.reason == VIS_REASON_SCRIPT && e.id == key)
                    m |= static_cast<uint8_t>(1u << e.list);
    return m;
}
// What script 'key' still has filed on the person, taken back with the game's own routine (lists in 'keep' left alone);
// returns how many. The lists (12-09, tested on the played one): 0 held still, 1 cannot be hurt, 2 collision, 3 hidden.
constexpr uint8_t BS_LIST_COLLISION = 1u << 2;
int bs_untake(vise::NativeHandle h, uint32_t key, uint8_t keep)
{
    int n = 0;
    if (const uintptr_t p = ped_ptr_by_handle(h))
        if (const uintptr_t part = vis_part(p))
            for (const auto& e : vis_entries(part, 0, 5))
                if (e.reason == VIS_REASON_SCRIPT && e.id == key && !(keep >> e.list & 1) && vis_take(part, e.list, e.id, e.reason))
                    ++n;
    return n;
}
void bs_story_normal(const char* why, bool col = true)
{
    BodySwap& B = g_bs;
    if (!B.touched || !B.story.valid() || !exists(B.story))
        return;  // never touched by the swap: whatever the game has set on him stays
    B.touched = false;
    if (col)  // (going back into a vehicle: once he sits in it, never inside its body with collision)
        bs_col(B.story, true);
    ent_call(nat::FREEZE_ENTITY_POSITION, B.story, 0);
    bs_hurt_put(B.story, B.could_hurt < 0 ? 1 : B.could_hurt);
    g_hurt_back = {B.story, B.could_hurt < 0 ? 1 : B.could_hurt, g_now};  // for the editor that opens right after (cc_guard)
    const int now = bs_hurt_get(B.story);
    if (now != (B.could_hurt < 0 ? 1 : B.could_hurt))
        logf("body: %s can be hurt=%d after the swap, %d before - NOT as before", bs_name(B.who), now, B.could_hurt);
    const bool same = cur_script_key() == B.hide_key;  // the game files and takes back by the script's id
    if (B.hidden && same)
        bs_vis(B.story, true);
    B.hidden = false;
    if (!same) {  // the hold was filed under a script that does not run here: what it filed is taken back from the lists
        const uint8_t keep = static_cast<uint8_t>(B.pre_lists | (col ? 0 : BS_LIST_COLLISION));  // into a vehicle: collision once he sits
        if (!col && !(B.pre_lists & BS_LIST_COLLISION))
            B.col_key = B.hide_key;
        const int n = bs_untake(B.story, B.hide_key, keep);
        logf("body: %s's hold was taken back from the game's lists (%d entries of script %u%s; that script was not running: %s)", bs_name(B.who), n, B.hide_key,
             B.pre_lists ? ", lists it had filed before the hold left alone" : "", why);
    }
}
// Our body: deleted in its own script, or left for it (hidden, still, no collision) when that script is not running now.
void bs_body_drop()
{
    BodySwap& B = g_bs;
    if (!B.body.valid())
        return;
    if (exists(B.body)) {
        bs_vis(B.body, false);
        bs_col(B.body, false);
        ent_call(nat::FREEZE_ENTITY_POSITION, B.body, 1);
        vise::NativeHandle h = B.body;
        const bool maker = B.owner && in_owner_script(B.owner) && (!B.owner_key || cur_script_key() == B.owner_key);
        if (maker && g_bs_load < 2 && delete_ped_checked(h)) {
            ++g_bs_bodies_gone;
            logf("body: the body is deleted (script thread %u, the one that made it)", B.owner_key);
        } else {
            logf("body: the body is left for %s (made in script thread %u, this is %u) - deleted from there", maker ? "another try: the delete did not take" : "the script thread that made it",
                 B.owner_key, cur_script_key());
            if (g_bs_orphans.size() < 32)
                g_bs_orphans.push_back({B.body, B.owner, g_now, B.owner_key, maker ? 1 : 0, false});
        }
    }
    B.body = {};
}
void bs_off(double quiet, const char* why)
{
    BodySwap& B = g_bs;
    if (coll_valid(B.coll))
        coll_release(B.coll);
    if (B.model)
        model_unneeded(B.model);
    const bool reopen = B.reopen;
    const uint32_t who = B.who;
    const int refusals = B.refusals;
    if(importedBody){importedBody=false;logf("PLAY21 return to story. %s",why);}
    B = BodySwap{};
    B.quiet_until = g_now + quiet;
    B.refusals = refusals;
    B.reopen = reopen;
    B.who = who;
    B.last = why;
    g_bs_on = false;
    bs_env_clear();
}
// The game gave the controls to someone else by itself (its own switch, a loaded save, a respawn).
void bs_lost(vise::NativeHandle me, const char* why)
{
    BodySwap& B = g_bs;
    const bool his = bs_same(me, B.story);
    logf("body: the controls are on %s now (%s, %.1f s after the swap) - his own body made normal, ours dropped", his ? "the story body again" : "someone else",
         why, g_now - B.on_at);
    bs_story_normal(why);
    bs_body_drop();
    if (his && g_now - B.on_at < 30.0 && ++B.refusals >= 2)
        logf("body: the game took the controls back by itself twice - no more swaps this run (\"body on\" tries again)"), g_bs_rt = 0;
    bs_off(30.0, why);
}
void bs_back(const char* why, bool kill = false)
{
    BodySwap& B = g_bs;
    if (B.st != BodySwap::On)
        return;
    B.st = BodySwap::Back;
    B.why = why;
    B.kill = kill;
    B.t0 = g_now;
    B.tries = 0, B.moved = false;
    logf("body: the controls go back to %s's own body - %s", bs_name(B.who), why);
}
// A swap being prepared is dropped (the editor, the look gone, the game busy).
void bs_cancel(const char* why)
{
    BodySwap& B = g_bs;
    if (B.st == BodySwap::Off)
        return;
    logf("body: the swap being prepared is dropped - %s", why);
    if (B.task.active && !B.body.valid()) {  // a spawn still running: its ped is deleted when it arrives (its own script)
        vise::NativeHandle h;
        const int r = spawn_poll(B.task, h, 8.0);
        if (r == 1 && h.valid())
            B.body = h;
        else if (r == 0 && g_bs_tasks.size() < 8)
            g_bs_tasks.push_back(B.task);
    }
    bs_body_drop();
    bs_off(3.0, why);
}
// The editor asked to open (creator.inc cc_toggle): true = not yet - the controls go back to the story body first and
// the editor opens then.
bool bs_editor_wait()
{
    BodySwap& B = g_bs;
    if (B.st == BodySwap::Off)
        return false;
    if (B.st == BodySwap::Load || B.st == BodySwap::Spawn || B.st == BodySwap::Dress) {
        bs_cancel("the editor");
        return false;
    }
    B.reopen = true;
    if (B.st == BodySwap::On)
        bs_back("the editor");
    g_cc_note = "The character's own body takes over first; the editor opens in a moment.";
    return true;
}

// Once after a start: a body left by an earlier core build of this game run.
void bs_env_adopt()
{
    char v[256] = {};
    if (!GetEnvironmentVariableA("MODMEE_BODY", v, sizeof v))
        return;
    bs_env_clear();
    int st = 0, hidden = 0, could = -1;
    unsigned long long a = 0, b = 0, c = 0, d = 0, o = 0, m = 0;
    unsigned who = 0, key = 0, okey = 0;
    if (sscanf(v, "%d %llx %llx %llx %llx %llx %x %x %d %llx %d %x", &st, &a, &b, &c, &d, &o, &who, &key, &hidden, &m, &could, &okey) < 10)
        return;
    BodySwap& B = g_bs;
    B.story = {a, b}, B.body = {c, d}, B.owner = static_cast<uintptr_t>(o), B.who = who, B.hide_key = key, B.hidden = hidden != 0, B.model = m;
    B.touched = B.hidden;  // he is hidden and held together
    B.could_hurt = could;
    B.owner_key = okey;
    bs_maker_note(B.owner, B.owner_key);
    const auto me = real_player_ped();
    if (st >= BodySwap::Settle && bs_same(me, B.body) && exists(B.story)) {
        B.st = BodySwap::On, B.on_at = g_now, B.owner_seen = g_now;
        g_bs_on = true;
        bs_env_put();
        logf("body: an earlier core build left the controls on %s's other body (model %016llx) - taken over; they go back now", bs_name(B.who),
             (unsigned long long)m);
        bs_back("a new core build");  // the look machine starts afresh: the story body first, the swap again after
        return;
    }
    logf("body: an earlier core build left a body (state %d) - the story body is made normal, ours is dropped", st);
    if (st == BodySwap::BackSeat && exists(B.story))
        bs_col(B.story, true);  // he was being seated in a vehicle: his collision
    bs_story_normal("a new core build");
    bs_body_drop();
    bs_off(5.0, "a new core build");
}

// The game's save flags as last seen: every change is logged (how often the game saves, with or without the swap).
int g_bs_sv = -1, g_bs_sq = -1;
modmee::SaveWindow g_save_window;
void bs_save_watch()
{
    const int sv = bs_ask(bsn::IS_SAVE_IN_PROGRESS) ? 1 : 0, sq = bs_ask(bsn::IS_AUTOSAVE_QUEUED) ? 1 : 0;
    if (sv == g_bs_sv && sq == g_bs_sq)
        return;
    if (g_bs_sv >= 0)
        logf("body: the game's save flags - a save runs %d, an autosave is queued %d (%s)", sv, sq, g_bs_on ? "on the other body" : "on the story body");
    if(sv && !g_bs_sv) g_save_window.started(GetTickCount64());
    g_bs_sv = sv, g_bs_sq = sq;
}
// Health and weapons of a person, read only (status).
std::string bs_ped_info(vise::NativeHandle h)
{
    if (!h.valid() || !exists(h))
        return "-";
    vise::NativeCall a{}, m{}, w{}, r{};
    a.push_handle(h);
    m.push_handle(h), m.push_bool(false);
    w.push_handle(h), w.push_bool(false), w.push_bool(true);
    r.push_handle(h), r.push_i32(7);
    const int hp = call(bsn::GET_ENTITY_HEALTH, a) ? a.return_i32() : -1;
    const int mx = call(bsn::GET_ENTITY_MAX_HEALTH, m) ? m.return_i32() : -1;
    const uint32_t best = call(bsn::GET_BEST_PED_WEAPON, w) ? static_cast<uint32_t>(w.return_u64()) : 0u;
    const int armed = call(bsn::IS_PED_ARMED, r) ? (r.return_bool() ? 1 : 0) : -1;
    char b[160];
    snprintf(b, sizeof b, "health %d of %d, best weapon %08x, armed %d", hp, mx, best, armed);
    return b;
}

// Every tick (dressgate's lock held). True: the played one is on the other body now - the parts of the mod that work on
// the played character hold still this tick.
bool bs_tick(int load)
{
    BodySwap& B = g_bs;
    g_bs_load = load;
    if (load >= 2)
        return B.st >= BodySwap::Settle;  // black or the loading screen: nothing is touched (a fade's start was the moment)
    if (static bool adopted = false; !adopted) {
        adopted = true;
        bs_env_adopt();
    }
    bs_save_watch();
    // bodies left behind: deleted in the script thread that made them (checked: the game deletes a ped only for its
    // own script and does nothing for another thread of the same program - the leak of 12-11)
    for (size_t i = 0; i < g_bs_orphans.size();) {
        BsOrphan& o = g_bs_orphans[i];
        if (!exists(o.h)) {
            if (o.tries)
                logf("body: a body left behind is gone (%s)", "not by this delete");
            g_bs_orphans.erase(g_bs_orphans.begin() + static_cast<long>(i));
            continue;
        }
        if (bs_same(real_player_ped(), o.h)) {
            ++i;
            continue;
        }
        if (!load && bs_in_maker(o.owner, o.key)) {
            vise::NativeHandle h = o.h;
            if (delete_ped_checked(h)) {
                ++g_bs_bodies_gone;
                logf("body: a body left behind is deleted in its own script thread %u (%s, after %d earlier tries, %.1f s)", cur_script_key(), o.swept ? "swept" : "a swap's",
                     o.tries, g_now - o.since);
                g_bs_orphans.erase(g_bs_orphans.begin() + static_cast<long>(i));
                continue;
            }
            if (++o.tries == 1 || o.tries % 200 == 0)
                logf("body: a body left behind still stands after %d deletes from script thread %u (made in %u)", o.tries, cur_script_key(), o.key);
        }
        if (g_now - o.since > 600) {
            ++g_bs_bodies_left;
            logf("body: a body left behind could not be deleted in 600 s (%d deletes asked) - left where it is (hidden, still)", o.tries);
            g_bs_orphans.erase(g_bs_orphans.begin() + static_cast<long>(i));
            continue;
        }
        ++i;
    }
    for (size_t i = 0; i < g_bs_tasks.size();) {  // spawns of dropped swaps: their ped goes with the bodies left behind
        vise::NativeHandle h;
        const int r = spawn_poll(g_bs_tasks[i], h, 10.0);
        if (r == 0) {
            ++i;
            continue;
        }
        if (r == 1 && h.valid() && g_bs_orphans.size() < 32) {
            bs_maker_note(g_bs_tasks[i].prog, g_bs_tasks[i].key);
            g_bs_orphans.push_back({h, g_bs_tasks[i].prog, g_now, g_bs_tasks[i].key, 0, false});
        }
        g_bs_tasks.erase(g_bs_tasks.begin() + static_cast<long>(i));
    }
    const bool here = B.owner && in_owner_script(B.owner);
    if (here)
        B.owner_seen = g_now;
    const auto me = real_player_ped();
    switch (B.st) {
    case BodySwap::Off: {
        if (B.reopen) {  // the controls went back for the editor: it opens now
            B.reopen = false;
            if (!g_cc.open)
                cc_toggle();
        }
        g_bs_back_ask = false;
        if (g_now < B.next)
            return false;
        B.next = g_now + 0.5;
        const uint32_t who = g_who_played;
        const uint64_t m = bs_want(who);
        if (!m || g_now < B.quiet_until || !me.valid() || load) {
            B.safe_since = -1;
            return false;
        }
        if (const uint64_t pm = entity_model(me); pm != 0xFBF1DAE41545B75Dull && pm != 0x6B13B6B43F959856ull && pm != g_lucia_model) {
            B.safe_since = -1;
            B.last = "the played body is not the story character's own";
            return false;
        }
        const char* u = bs_unsafe(me, true);
        if (*u) {
            B.safe_since = -1;
            B.last = u;
            return false;
        }
        if (B.safe_since < 0)
            B.safe_since = g_now;
        if (g_now - B.safe_since < 2.0)
            return false;
        const int refusals = B.refusals;
        B = BodySwap{};
        B.refusals = refusals;
        B.st = BodySwap::Load;
        B.model = m, B.who = who, B.story = me, B.t0 = g_now;
        request_model(m);
        logf("body: %s wears the look of a person of the other sex (model %016llx) - the game hands the controls to a body of that person", bs_name(who),
             (unsigned long long)m);
        return false;
    }
    case BodySwap::Load:
    case BodySwap::Spawn:
    case BodySwap::Dress: {
        // the played one changed, the look changed, or the game is busy: dropped
        if (!bs_same(me, B.story)) {
            bs_cancel("the played character changed");
            return false;
        }
        if (bs_want(B.who) != B.model) {
            bs_cancel("the look changed");
            return false;
        }
        if (const char* u = bs_unsafe(me, true); *u) {
            bs_cancel(u);
            return false;
        }
        if (B.st == BodySwap::Load) {
            if (model_loaded(B.model)) {
                B.st = BodySwap::Spawn, B.t0 = g_now;
            } else if (g_now - B.t0 > 10.0) {
                logf("body: the model %016llx did not load in 10 s - not now", (unsigned long long)B.model);
                bs_off(60.0, "the model did not load");
            }
            return false;
        }
        if (B.st == BodySwap::Spawn) {
            if (!B.task.active && !B.body.valid()) {
                if (!prog_frequent() && g_now - B.t0 < 3.0)
                    return false;  // asked from a script that runs the mod often: everything on the body happens there
                B.at = coords_of(me);
                B.head = bs_heading(me);
                // the spawn takes the feet's height: a person's position is about 1 m above them (12-09 test: asked at
                // his 6.0, she stood at 6.97 and the story body went to 7.0 on the way back)
                const vise::Vec3 feet{B.at.x, B.at.y, B.at.z - 1.0f};
                const std::string why = spawn_ped(B.model, feet, B.head, B.task);
                if (!why.empty()) {
                    if (g_now - B.t0 > 8.0) {
                        logf("body: the body could not be asked for - %s", why.c_str());
                        bs_off(60.0, "the body could not be made");
                    }
                    return false;
                }
                B.owner = B.task.prog;
                B.owner_key = B.task.key;
                B.owner_seen = g_now;
                return false;
            }
            vise::NativeHandle h;
            const int r = spawn_poll(B.task, h, 8.0);
            if (r == 0)
                return false;
            if (r < 0 || !h.valid()) {
                logf("body: the game did not make the body (model %016llx)", (unsigned long long)B.model);
                bs_off(60.0, "the game did not make the body");
                return false;
            }
            B.body = h;
            bs_maker_note(B.owner, B.owner_key);
            B.st = BodySwap::Dress, B.t0 = g_now;
            bs_env_put();
            return false;
        }
        // Dress: only in the body's own script
        if (!here) {
            if (g_now - B.owner_seen > 5.0)
                bs_cancel("the body's script stopped running the mod");
            return false;
        }
        if (!B.prepped) {
            B.prepped = true;
            bs_vis(B.body, false);
            ent_call(nat::FREEZE_ENTITY_POSITION, B.body, 1);
            bs_col(B.body, false);
            ent_call(nat::SET_ENTITY_INVINCIBLE, B.body, 1);
            return false;
        }
        if (!B.dressed) {
            if (!B.dress_tried) {  // the person's look as read before (their record); without one, their own as the game made them
                B.dress_tried = true;
                PersonRead pr;
                std::string why;
                if (person_load(B.model, pr, &why) && pr.items.size() >= 3) {
                    const uint32_t c = coll_new();
                    if (coll_valid(c)) {
                        int bad = 0;
                        wd_sex_sync();  // the wardrobe set for this body: laid over the person's look (wd_on_main)
                        auto dress = wd_on_main(pr.items, B.who);
                        insert_items(c, dress, &bad, nullptr);
                        if (bad < static_cast<int>(pr.items.size()) && internal_request(c))
                            B.coll = c, B.id = coll_request_id(c);
                        else
                            coll_release(c);
                    }
                }
                if (!coll_valid(B.coll))
                    B.dressed = true, B.dressed_at = g_now;
                return false;
            }
            if (request_loaded(B.id)) {
                const bool ok = stream_apply(B.body,B.coll,B.id);
                coll_release(B.coll);
                B.coll = 0xFFFFFFFF;
                B.dressed = true, B.dressed_at = g_now;
                logf("body: the body wears the person's look as read before=%d", ok);
            } else if (g_now - B.t0 > 6.0) {
                coll_release(B.coll);
                B.coll = 0xFFFFFFFF;
                B.dressed = true, B.dressed_at = g_now;
                logf("body: the person's look did not load in 6 s - the body keeps their own as the game made it");
            }
            return false;
        }
        if (g_now - B.dressed_at < 0.5)
            return false;  // the outfit shows first
        const auto c = coords_of(me);
        const float dx = c.x - B.at.x, dy = c.y - B.at.y, dz = c.z - B.at.z;
        if (dx * dx + dy * dy + dz * dz > 1.0f) {
            bs_cancel("the character moved away from where the body stands");
            return false;
        }
        B.could_hurt = bs_hurt_get(me);  // read while he is still the played one: the hand-over may change it on the body he leaves
        if (!bs_change_to(B.body)) {
            logf("body: the game refused to hand the controls to the body (model %016llx) - not again for 2 minutes", (unsigned long long)B.model);
            bs_body_drop();
            bs_off(120.0, "the game refused the swap");
            return false;
        }
        B.st = BodySwap::Settle, B.t0 = g_now;
        bs_env_put();
        logf("body: the game hands the controls to the body - waiting for it to take them");
        return true;
    }
    case BodySwap::Settle: {
        if (bs_same(me, B.body)) {
            if (!here) {
                if (g_now - B.owner_seen > (importedBody?8.0:3.0)) {  // cannot touch the body: back at once
                    bs_change_to(B.story);
                    logf("body: the body's script stopped running the mod right after the swap - the controls go back");
                    bs_body_drop();
                    bs_off(120.0, "the body's script stopped");
                    return false;
                }
                return true;
            }
            // his own body: hidden (filed under this script), still, no collision, unhurt; ours made a normal one
            const int hp = bs_hp(B.story, false), mx = bs_hp(B.story, true);
            const int could_after = bs_hurt_get(B.story);
            if (B.could_hurt < 0)
                B.could_hurt = could_after;
            logf("body: %s can be hurt=%d before the hand-over, %d after it (%d is put back)", bs_name(B.who), B.could_hurt, could_after, B.could_hurt);
            B.hide_key = cur_script_key();
            B.pre_lists = bs_lists_of(B.story, B.hide_key);
            bs_vis(B.story, false);
            B.hidden = true, B.touched = true;
            ent_call(nat::FREEZE_ENTITY_POSITION, B.story, 1);
            bs_col(B.story, false);
            ent_call(nat::SET_ENTITY_INVINCIBLE, B.story, 1);
            bs_vis(B.body, true);
            ent_call(nat::FREEZE_ENTITY_POSITION, B.body, 0);
            bs_col(B.body, true);
            ent_call(nat::SET_ENTITY_INVINCIBLE, B.body, 0);
            if (mx > 0 && hp > 0) {  // his health on the body
                bs_hp_max_set(B.body, mx);
                bs_hp_set(B.body, std::min(hp, mx));
                const int actual = bs_hp(B.body, false);
                if (importedBody)
                    B.importStartHp = actual;
                logf("body: his health %d of %d goes with him: the body has %d of %d now", hp, mx, actual, bs_hp(B.body, true));
            }
            B.st = BodySwap::On, B.on_at = g_now;
            g_bs_on = true;
            bs_env_put();
            logf("body: %s plays on the body of model %016llx now (%.2f s to take the controls; his own body hidden and held where it stood, script id %u)",
                 bs_name(B.who), (unsigned long long)B.model, g_now - B.t0, B.hide_key);
            return true;
        }
        if (g_now - B.t0 > 4.0) {
            logf("body: the controls did not move to the body in 4 s - left with %s", bs_name(B.who));
            if (bs_same(me, B.story))
                bs_story_normal("the swap did not settle");
            bs_body_drop();
            bs_off(120.0, "the swap did not settle");
            return false;
        }
        return true;
    }
    case BodySwap::On: {
        if (!me.valid())
            return true;
        if (!bs_same(me, B.body)) {
            bs_lost(me, "the game's own doing");
            return false;
        }
        if (!exists(B.story)) {  // his own body is gone: the game's own one for the character, if it has one
            vise::NativeCall q{};
            q.push_u32(B.who);
            if (call(bsn::QUERY_PERSCHAR_FROM_HASH, q)) {
                const vise::NativeHandle pc = q.return_handle();
                vise::NativeCall g{};
                g.push_handle(pc);
                if (pc.valid() && call(bsn::GET_PERSCHAR_PED_INDEX, g)) {
                    const auto h = g.return_handle();
                    if (h.valid() && !bs_same(h, B.body) && exists(h)) {
                        logf("body: %s's own body was replaced by the game - the new one is kept as his", bs_name(B.who));
                        B.story = h, B.hidden = false;
                        bs_env_put();
                    }
                }
            }
        }
        if (load) {  // (1 here: black or the loading screen return above)
            bs_back("the screen fades out");
            return true;
        }
        if (bs_q(bsn::IS_PED_DEAD_OR_DYING, B.body, 1) == 1 || bs_q(bsn::IS_ENTITY_DEAD, B.body) == 1) {
            bs_back("the body died: the story character takes the death", true);
            return true;
        }
        if (g_bs_back_ask) {
            g_bs_back_ask = false;
            bs_back("asked (\"body back\")");
            return true;
        }
        // the weapons stay with his own body (the body has none): reaching for one on foot gives him the controls
        if (bs_q(bsn::IS_PED_ON_FOOT, B.body) == 1 && (bs_ctl(bsn::INPUT_AIM) || bs_ctl(bsn::INPUT_OPEN_WHEEL_MENU))) {
            bs_back("a weapon was reached for (aim or the weapon wheel) - his weapons are on his own body");
            return true;
        }
        // the game's own switch to the other story character starts from his own body only
        if (bs_switch_edge()) {
            bs_back("the character switch was reached for - the game switches from his own body");
            return true;
        }
        if (!importedBody && (!bs_enabled() || (g_bs_test && g_bs_test != B.model) || (!g_bs_test && bs_want(B.who) != B.model))) {
            bs_back("the look changed or the swap was switched off");
            return true;
        }
        if(importedBody){
            static double verifyAt=0;
            if(g_now>=verifyAt){
                verifyAt=g_now+.6;
                const auto pieces=capture(me);
                bool good=bs_same(me,B.body)&&!bs_same(me,B.story)&&entity_model(me)==CC_DOLL_MODEL&&
                     pieces.size()==1&&pieces[0].h==importedKit&&pieces[0].v==WD_BASE;
                logf("PLAY21 controlled=%d actor=%llx story=%llx count=%zu kit=%08x visible=%d",good,real_player_ptr(),ped_ptr_by_handle(B.story),pieces.size(),pieces.empty()?0:pieces[0].h,bs_q(bsn::IS_ENTITY_VISIBLE,me));
                if(!good){bs_back("Imported outfit changed");return true;}
            }
        }
        if (const char* u = bs_unsafe(me, false); *u) {
            bs_back(u);
            return true;
        }
        return true;
    }
    case BodySwap::Back: {
        if (!bs_same(me, B.body)) {
            bs_lost(me, "the game's own doing, while going back");
            return false;
        }
        if (!here) {
            if (g_now - B.owner_seen > 3.0 && B.tries == 0) {  // its script stopped: back from here, the body left for later
                B.tries = 1;
                logf("body: the body's script has not run the mod for 3 s - the controls go back from another script");
                if (exists(B.story) && bs_change_to(B.story)) {
                    B.st = BodySwap::BackSettle, B.t0 = g_now;
                    bs_env_put();
                }
            }
            return true;
        }
        if (!exists(B.story)) {
            if (g_now - B.t0 > 5.0 && B.tries == 0) {
                B.tries = 1;
                logf("body: %s's own body is not in the world any more - the controls stay on the body (load a save to be him again)", bs_name(B.who));
            }
            return true;
        }
        // where the body is: his own body goes there (it is not the player now: a plain move of a held person), once a try
        if (B.moved) {
            if (bs_change_to(B.story)) {
                B.st = BodySwap::BackSettle, B.t0 = g_now;
                bs_env_put();
            } else if (++B.tries % 40 == 0) {
                logf("body: the game did not hand the controls back yet (try %d) - his body is placed again", B.tries);
                B.moved = false;
            }
            return true;
        }
        B.moved = true;
        if (bs_q(bsn::IS_PED_IN_ANY_VEHICLE, B.story) == 1)
            logf("body: %s's own body got into a vehicle by itself while it was not played - it is taken out", bs_name(B.who));
        bs_clear_tasks(B.story);  // not the player now: what the game gave it to do is dropped before it is moved
        B.body_hp = bs_hp(B.body, false), B.body_max = bs_hp(B.body, true);
        const auto pos = coords_of(B.body);
        const float head = bs_heading(B.body);
        B.veh = {}, B.seat = -2;
        if (bs_q(bsn::IS_PED_IN_ANY_VEHICLE, B.body) == 1) {
            vise::NativeCall nv{};
            nv.push_handle(B.body);
            if (call(bsn::GET_VEHICLE_PED_IS_USING, nv)) {
                const auto v = nv.return_handle();
                if (v.valid() && exists(v)) {
                    for (int s = -1; s <= 7 && B.seat == -2; ++s) {
                        vise::NativeCall ns{};
                        ns.push_handle(v);
                        ns.push_i32(s);
                        if (call(bsn::GET_PED_IN_VEHICLE_SEAT, ns) && bs_same(ns.return_handle(), B.body))
                            B.seat = s;
                    }
                    if (B.seat != -2)
                        B.veh = v;
                }
            }
        }
        if (std::isfinite(pos.x) && std::isfinite(pos.y) && std::isfinite(pos.z) && (pos.x != 0 || pos.y != 0)) {
            vise::NativeCall nm{};
            nm.push_handle(B.story);
            nm.push_vec3(pos);
            nm.push_bool(false), nm.push_bool(false), nm.push_bool(false);
            call(bsn::SET_ENTITY_COORDS_NO_OFFSET, nm);
            vise::NativeCall nh{};
            nh.push_handle(B.story);
            nh.push_f32(head * 57.29578f);
            call(bsn::SET_ENTITY_HEADING, nh);
        }
        if (!bs_change_to(B.story)) {
            if (++B.tries == 1)
                logf("body: the game did not hand the controls back at once - again");
            return true;
        }
        B.st = BodySwap::BackSettle, B.t0 = g_now;
        bs_env_put();
        return true;
    }
    case BodySwap::BackSettle: {
        if (bs_same(me, B.story)) {
            if (!here && g_now - B.owner_seen < 3.0)
                return true;  // its show is filed under the owner script: from there
            bs_clear_tasks(B.story);  // and anything the switch itself left on it: the controls are the player's at once
            const int hp_kill = B.kill ? 1 : 0;
            const auto veh = B.veh;
            const int seat = B.seat;
            const bool in_veh = veh.valid() && exists(veh);
            bs_story_normal(B.why.c_str(), !in_veh);
            if (!hp_kill && B.body_hp > 0 && B.body_max > 0) {
                const int mx = bs_hp(B.story, true);
                const int was = bs_hp(B.story, false);
                if (mx > 0) {
                    const int v = bs_return_hp(was, mx, B.body_hp, B.body_max, importedBody ? B.importStartHp : -1);
                    if (!importedBody || (v != was && was > 0 && B.importStartHp > 0))
                        bs_hp_set(B.story, v);
                    logf("body: the body's health %d of %d goes back with him: %d -> %d of %d", B.body_hp, B.body_max, was, bs_hp(B.story, false), mx);
                }
            }
            bs_body_drop();
            if (in_veh) {
                vise::NativeCall nw{};
                nw.push_handle(B.story);
                nw.push_handle(veh);
                nw.push_i32(seat);
                call(bsn::TASK_WARP_PED_INTO_VEHICLE, nw);
            }
            if (hp_kill) {
                vise::NativeCall nk{};
                nk.push_handle(B.story);
                nk.push_i32(0);
                nk.push_handle({});
                nk.push_bool(false), nk.push_bool(false);
                call(bsn::SET_ENTITY_HEALTH, nk);
            }
            logf("body: %s has the controls on his own body again (%s; %.2f s)%s%s", bs_name(B.who), B.why.c_str(), g_now - B.t0, veh.valid() ? " - put back in the vehicle's seat" : "",
                 hp_kill ? " - he takes the death" : "");
            // a while before the next swap: 30 s after a death or "body back", 5 s after reaching for a weapon, 8 s after
            // reaching for the game's character switch (time to choose; while the game switches, no swap is made anyway)
            const double quiet = B.kill || B.why.find("asked") != std::string::npos ? 30.0
                                 : B.why.find("weapon") != std::string::npos        ? 5.0
                                 : B.why.find("character switch") != std::string::npos ? 8.0
                                                                                        : 0.0;
            if (in_veh) {  // his collision once he sits (or after 2 s)
                B.st = BodySwap::BackSeat, B.t0 = g_now, B.quiet_until = quiet;
                g_bs_on = false;
                bs_env_put();
                return false;
            }
            bs_off(quiet, B.why.c_str());
            return false;
        }
        if (g_now - B.t0 > 4.0) {
            logf("body: the controls did not move back in 4 s - asked again");
            B.st = BodySwap::Back, B.tries = 0, B.moved = false;
        }
        return true;
    }
    case BodySwap::BackSeat: {
        if (bs_q(bsn::IS_PED_IN_ANY_VEHICLE, B.story) == 1 || g_now - B.t0 > 2.0 || !exists(B.story)) {
            if (exists(B.story)) {
                bs_col(B.story, true);
                if (B.col_key)  // the hold's collision entry was filed under a script that does not run here
                    bs_untake(B.story, B.col_key, static_cast<uint8_t>(~BS_LIST_COLLISION));
            }
            logf("body: %s sits in the vehicle again=%d - his collision is back", bs_name(B.who), bs_q(bsn::IS_PED_IN_ANY_VEHICLE, B.story) == 1 ? 1 : 0);
            const double quiet = B.quiet_until;  // (held the wait to use here)
            bs_off(quiet, B.why.c_str());
        }
        return false;
    }
    }
    return false;
}
std::string bs_status()
{
    const BodySwap& B = g_bs;
    static const char* names[] = {"off", "loading the model", "making the body", "dressing the body", "handing over", "on", "going back", "handing back", "seating him again"};
    char b[400];
    snprintf(b, sizeof b, "body swap %s (%s); state %s, model %016llx, story body %s, owner script %p%s; last: %s", bs_enabled() ? "on" : "off",
             g_bs_rt >= 0 ? "this run" : "ini body_swap", names[B.st], (unsigned long long)B.model, B.story.valid() ? (B.hidden ? "hidden" : "kept") : "-",
             reinterpret_cast<void*>(B.owner), g_bs_test ? " (test model)" : "", B.last.empty() ? "-" : B.last.c_str());
    std::string s = b;
    const auto me = real_player_ped();
    s += "; the played one: " + bs_ped_info(me);
    if (B.story.valid() && !bs_same(B.story, me))
        s += "; the story body: " + bs_ped_info(B.story);
    snprintf(b, sizeof b, "; save flags: a save runs %d, an autosave is queued %d; bodies deleted %d, waiting %zu, given up %d; script threads that made one %zu", g_bs_sv,
             g_bs_sq, g_bs_bodies_gone, g_bs_orphans.size(), g_bs_bodies_left, g_bs_makers.size());
    return s + b;
}
