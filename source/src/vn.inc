// ------------------------------------------------------------------------------------------------
// vn.inc - getting along with ViceNet (AI people in the game world, github.com/trevaun23/ViceNET) when both mods run.
// ViceNet takes every person near the player for someone to talk to, to quieten or to send somewhere, and it listens
// for its keys whenever a window of the game is in front. Left alone, that meets this mod in a few places: its keys
// fire while a name is typed in the editor (N starts its microphone); the story character's own body, which stays
// hidden where a body swap was made, is a second person to it, and the played body is nobody it knows; the editor's
// stand-in is somebody to walk up to; and it can send away a person this mod is holding in place.
// ViceNet has an interface for other mods for exactly this (vicenet_ext.h in its source, MIT). Each call is a lease of
// 3 s that is simply made again while it should last, so nothing is left behind when this core is swapped or unloaded:
//   set_aside  people of this mod: not there at all for ViceNet (hidden bodies, stand-ins), or hands off
//   player_is  a swapped body is still the story character
//   hold       the editor is up: the keys are its own, and ViceNet says and asks nothing meanwhile
// Without ViceNet in the game, or with a ViceNet that has no such interface yet, nothing here does anything.
// ------------------------------------------------------------------------------------------------
namespace vn {
struct Ext {  // ViceNet's vicenet_ext_v1, laid out as in its header
    uint32_t size, version;
    void (*set_aside)(uint64_t cell0, uint64_t cell1, uint32_t mode);
    void (*player_is)(uint32_t character, const char* name);
    void (*hold)(const char* tag, uint32_t what);
};
constexpr uint32_t BUSY = 1, HIDDEN = 2;  // set_aside: hands off (still someone to talk to) / not there at all
constexpr uint32_t KEYS = 1, TALK = 2;    // hold: its keys do nothing / no new lines, voices or recordings
constexpr char TAG[] = "Modmee";
const Ext* g_ext = nullptr;
int g_found = 0;  // 0 not looked for yet, 1 no ViceNet in the game, 2 a ViceNet without the interface, 3 found
double g_look = 0, g_people = 0, g_held_at = 0;
uint32_t g_held = 0;

const Ext* ext()
{
    if (g_ext || g_now < g_look)
        return g_ext;
    g_look = g_now + 5.0;  // ViceNet may be loaded after this mod, and a core loaded later asks again
    int found = 1;
    if (const HMODULE m = GetModuleHandleW(L"ViceNet.asi")) {
        found = 2;
        using get_fn = const Ext* (*)();
        if (const auto get = reinterpret_cast<get_fn>(GetProcAddress(m, "vicenet_ext")))
            if (const Ext* e = get(); e && e->version >= 1 && e->size >= sizeof(Ext) && e->set_aside && e->player_is && e->hold) {
                g_ext = e;
                found = 3;
            }
    }
    if (found != g_found) {
        g_found = found;
        if (found == 3)
            logf("ViceNet runs in this game: the mod's own people are set aside for it, and its keys rest while the editor is open");
        else if (found == 2)
            logf("ViceNet runs in this game, but this build of it has no interface for other mods: its keys also work in the editor "
                 "(its push-to-talk key while a name is typed), and it may talk to the mod's own people");
    }
    return g_ext;
}

// Every tick, inside the dress gate's lock (the gate's copies are read).
void tick()
{
    const Ext* e = ext();
    if (!e)
        return;
    // the editor's own screen: its keys are its own, and ViceNet is quiet meanwhile
    uint32_t what = g_cc.open ? KEYS | TALK : 0;
    if (what && (what != g_held || g_now >= g_held_at + 1.0)) {
        e->hold(TAG, what);
        g_held_at = g_now;
    } else if (!what && g_held)
        e->hold(TAG, 0);  // let go at once
    g_held = what;

    if (g_now < g_people)
        return;
    g_people = g_now + 1.0;
    const auto aside = [e](const vise::NativeHandle& h, uint32_t mode) {
        if (h.valid())
            e->set_aside(h.lo, h.hi, mode);
    };
    // a body swap: the story character's own body stays where the swap was made (hidden, held still); the mod's body
    // is the played one, or waits for its turn; the player is still that story character
    if (const BodySwap& b = g_bs; b.st != BodySwap::Off) {
        if (b.hidden || b.touched)
            aside(b.story, HIDDEN);
        if (b.st == BodySwap::On)
            e->player_is(b.who, nullptr);
        else
            aside(b.body, HIDDEN);
    }
    aside(cc_doll_any(), HIDDEN);  // the editor's copy
    if (g_subj.on)
        aside(g_subj.h, HIDDEN);   // the stand-in the editor works on
    for (const GtCopy& c : g_gt_copies)
        aside(c.h, HIDDEN);        // the game's own copies of the played character (a shop's, a cutscene's)
    if (g_mped_ours)
        aside(g_mped, HIDDEN);     // the hidden copy a person's look is read from
}
}  // namespace vn
