// The copied head goes on the played one when it comes in late (#80). modmee.ini copied_head=1; 0: as in 0.41.2.
//
// At a load and at a switch of character the game dresses them before the owner of the copied head is in memory (the
// game lends a person's head only while their model is), so their outfit is put together with their own head. Nothing
// looked again after that: the wardrobe keeper leaves the game's clothes alone, and the gate keeps the outfit with the
// copied head for the game's NEXT dress. A player's log: 76 s with Lucia's own head on the copied body, until the saved
// character was put on again by hand - F5 said "head: Mandy's" all the while.
//
// So once the head is in memory, the played body is looked at after each dress, load, switch or change of the set. Is
// the copied head missing, it is laid over exactly what is worn (every garment, the hair and all layers stay) and goes
// on through the gate's own queue, which drops it when the game dresses them meanwhile. Never in a cutscene, a load, a
// save, a shower or bed, or with the editor open. At most 3 put-ons for one body, load and set; the count starts anew
// only when the head has held for 30 s. The adults-only check of the copied face is the one of wd_face_ready.
namespace copied_head {
struct Moment {
    uintptr_t actor = 0;
    uint32_t who = 0, load = 0, set = 0, dresses = 0;
    bool same_body(const Moment& o) const { return actor == o.actor && who == o.who && load == o.load && set == o.set; }
    bool operator==(const Moment& o) const { return same_body(o) && dresses == o.dresses; }
};
struct State {
    Moment at;
    bool done = false, stopped = false;
    int puts = 0, looks = 0;
    double next = 0, on_at = 0;  // on_at: since when the head is seen on them (0: it was missing at the last look)
};
State g_state;
const char* who_name(uint32_t who) { return who == PERSCHAR_JASON ? "Jason" : "Lucia"; }
// The body can take it now: everything the gate asks before it puts an outfit of ours on, and nothing else on its way.
bool may(uint32_t who, uintptr_t actor)
{
    return actor && g_wear.face.on() && wheel_allowed(who) && !g_load_screen && !g_cc.open && !g_subj.on &&
           !shower_active(who) && !g_wd_keep.st && !coll_valid(g_pending) && g_gt_pend < 0 &&
           gt_who_of(actor) == who && who_fresh() &&
           // else the wardrobe keeper puts the set on itself, the copied head with it
           !game_style_due(who) && (game_layers(who) || g_wd_yield.holds(actor, who, g_load_over_gen));
}
void tick()
{
    if (!g_cfg.copied_head) return;
    const uint32_t who = g_who_played;
    const auto actor = real_player_ptr();
    if (!may(who, actor)) return;
    State& s = g_state;
    const Moment now{actor, who, g_load_over_gen, g_wd_gen, g_story_dresses.load()};
    if (!(now == s.at)) {
        if (!now.same_body(s.at)) s.puts = 0, s.stopped = false, s.on_at = 0;
        s.at = now;
        s.done = false;
        s.looks = 0;
        s.next = g_now + 0.35;
    }
    if (s.done || g_now < s.next) return;
    const auto& face = g_wear.face;
    if (!wd_face_ready(face)) return;  // still coming into memory (wd_hold_set asks for it), or a whole look is on
    s.next = g_now + 1.5;
    if (++s.looks > 6) {
        s.done = true;
        return;
    }
    const auto me = real_player_ped();
    if (!me.valid() || !exists(me) || bs_is_body(me)) return;
    bool complete = false;
    const auto worn = capture(me, &complete);
    if (!complete || worn.empty()) return;
    if (modmee::face_present(face, worn, &story_body::place)) {
        if (!s.on_at) {
            s.on_at = g_now;
            if (s.puts && !s.stopped) logf("copied head: %s's head is on %s", face.name.c_str(), who_name(who));
        }
        s.done = true;
        return;
    }
    if (s.on_at && g_now - s.on_at > 30.0) s.puts = 0, s.stopped = false;  // it had held: a new loss, not a fight
    s.on_at = 0;
    if (s.puts >= 3) {
        if (!s.stopped)
            logf("copied head: %s's head does not stay on %s after %d put-ons - left until the next load, switch or change of the set",
                 face.name.c_str(), who_name(who), s.puts);
        s.stopped = s.done = true;
        return;
    }
    const auto want = wd_face_on(worn, face);
    // A body the story checks do not take (hollow, a mission's own) is the body repair's: looked at again after it.
    if (want == worn || want.size() > GT_MAX || !story_ok(who, want)) return;
    std::string why;
    int i = gt_out_find(want);
    if (i < 0) i = gt_out_make(want, &why);
    if (i < 0 || !modmee::face_present(face, g_gt_outs[static_cast<size_t>(i)].want, &story_body::place)) {
        logf("copied head: the game does not give %s's head for %s now%s%s", face.name.c_str(), who_name(who),
             why.empty() ? "" : " - ", why.c_str());
        ++s.puts;  // a refusal counts: no more than three requests
        return;
    }
    g_gt_outs[static_cast<size_t>(i)].used = g_now;
    g_gt_outs[static_cast<size_t>(i)].who = who;
    gt_queue_story(i, actor, who);
    ++s.puts;
    logf("copied head: %s was dressed before %s's head was in memory - laid over the %zu pieces worn (put-on %d of 3)",
         who_name(who), face.name.c_str(), worn.size(), s.puts);
}
}  // namespace copied_head
