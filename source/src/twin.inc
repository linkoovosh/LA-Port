// ------------------------------------------------------------------------------------------------
// twin.inc - SMOOTH (c), owner 12-11 13:55 + 14:28: the editor's twin copy (ini: edit_twin=1; 0 = the one copy alone).
//
// Today a put-on shows on the body in the picture: the game takes the old pieces off, builds the new look piece by
// piece and lets hair and cloth swing in. With edit_twin=1 a second body of the same model stands unseen in the very
// same place and wears what the copy wore when it was last calm (pieces, the body controls the editor holds, size,
// face bones). The moment a put-on is asked of the game for the copy, the twin is shown and the copy hidden - in one
// tick, from one script thread; the copy changes out of sight; once it is calm (nothing on its way, its body ready,
// twin_settle seconds with no put-on: hair and cloth at rest) the copy is shown and the twin hidden, again in one
// tick. Then the twin is dressed like the copy, unseen, and waits for the next change. So the picture holds the last
// finished state until the next one is finished: two buffers, one swap.
//
// Rules kept: nothing is re-applied on a timer (the twin is written only after the copy changed, and only where it
// differs); the played character is never touched, hidden or shown here (only the editor's own two bodies); nothing
// runs while the editor is closed (story outfits are none of this file's business). edit_twin=0 (the default): no
// twin is made and every hook below returns at its first line.
//
// Script threads: the game keeps a hide per asking script thread, and a show takes back only the hide of its own
// thread (see cur_script_key). Two threads run the copy's game script. Every show and hide of the two bodies is filed
// from ONE of them - the twin's own (it is made in the one that runs the mod most) - and while the twin stands the
// editor's work on the copy runs in that thread only (tw_other_thread; plugin.cpp), so a put-on always comes from the
// thread that can cover it. If that thread stops running the mod (tw_home_silent) the editor goes on in the other one with
// no twin; a hide of the copy left under the silent thread is taken back with the game's own routine.
//
// edit_twin=2 (tw_still_*): no second body at all - the still view cover (viewcover.h) holds the editor's view from a
// put-on for the copy until the copy is calm. The same two moments, a still picture in place of the living twin.
//
// Limits of this step (HANDOVER-iss5.md, SMOOTH c): the two bodies play the game's idle animation each at its own
// phase (a small change of pose at each swap); face MESH sliders and cloth shapes are not copied (face bones are); a
// copy made again for a look of the other sex ends the twin (the next copy gets a new one).
// ------------------------------------------------------------------------------------------------
constexpr uint64_t TW_VISIBLE = 0x37B27ED0E86B4B03ULL;  // SET_ENTITY_VISIBLE (a body made by the mod arrives unseen)
struct Twin {
    enum St { Off, Ask, Wait, Setup, Ready } st = Off;
    SpawnTask task;
    vise::NativeHandle h{}, of{};  // the twin; the editor's copy it stands for
    uintptr_t owner = 0, ptr = 0;
    uint32_t key = 0;              // its script thread: every show and hide of the two bodies is filed from it
    uint64_t model = 0;
    double at = 0, ptr_next = 0, home_at = -1e9, since = 0;
    int away_n = 0;  // ticks of the other script thread since the twin's own last ran the mod
    float own = 1.f;               // the size of a fresh body of the model
    // what it wears and is shaped like
    bool synced = false, dirty = true, bad = false;
    int sync = 0;                  // 0 nothing on its way, 1 its pieces are asked of the game, 2 put on: read back next
    double sync_at = 0, sync_from = 0, wait_from = -1;
    int sync_tries = 0;
    unsigned gen = 0, sync_gen = 0;  // put-ons the copy got; the count the pieces on their way were read at
    uint32_t coll = 0xFFFFFFFF;
    std::pair<uint64_t, uint64_t> req{};
    std::vector<Item> want;
    double body_next = 0;
    CtlHold hold;
    float face[FS_N] = {};
    bool face_on = false;
    // the cover
    bool cover = false, held = false;
    double cover_at = 0, put_at = -1e9, held_at = 0;
    int puts = 0;                  // put-ons under this cover
    // this twin's counts
    int covers = 0, missed = 0, capped = 0, syncs = 0;
    double longest = 0, covered = 0;
    std::string missed_why;
} g_tw;
// the script threads the copy's game script runs the mod in (counted while no twin stands)
struct TwThreads {
    uint32_t key[4] = {};
    int n[4] = {};
    double from = -1;
    vise::NativeHandle of{};
} g_tw_thr;
std::vector<std::pair<SpawnTask, uint64_t>> g_tw_stray;  // a twin let go of while it was still being made: waited for, then deleted
double g_tw_retry_at = 0;
int g_tw_fails = 0;

bool tw_home_here()
{
    const Twin& t = g_tw;
    return t.owner && t.key && in_owner_script(t.owner) && cur_script_key(nullptr) == t.key;
}
void tw_env()
{
    static std::string last;
    const Twin& t = g_tw;
    std::string v;
    if (t.h.valid() && (t.st == Twin::Setup || t.st == Twin::Ready)) {
        char b[96];
        snprintf(b, sizeof b, "%llx %llx %llx %llx;", static_cast<unsigned long long>(t.h.lo), static_cast<unsigned long long>(t.h.hi),
                 static_cast<unsigned long long>(t.owner), static_cast<unsigned long long>(t.model));
        v = b;
    }
    if (v == last)
        return;
    last = v;
    SetEnvironmentVariableA("MODMEE_TWIN_LIVE", v.empty() ? nullptr : v.c_str());
}
// the copy's pieces as a list that can be put on another body (a whole look: with the pieces a read leaves out)
std::vector<Item> tw_read(vise::NativeHandle h, uint32_t who)
{
    std::vector<Item> w = capture(h);
    if (who == PERSCHAR_JASON && !w.empty())
        ol_refill(w);
    return w;
}
bool tw_same(const std::vector<Item>& a, const std::vector<Item>& b, int* diff = nullptr)
{
    int n = 0;
    for (const Item& i : a)
        n += std::find(b.begin(), b.end(), i) == b.end();
    for (const Item& i : b)
        n += std::find(a.begin(), a.end(), i) == a.end();
    if (diff)
        *diff = n;
    return n == 0;
}
// the body controls the editor holds on the copy (and its size, and the face bones) onto the twin, where they differ
int tw_body_sync(const CcDoll& d)
{
    Twin& t = g_tw;
    if (!t.ptr || !d.ptr)
        return 0;
    int n = 0;
    if (const uintptr_t st = store_of(t.ptr); st && !g_subj.cross && !g_subj.held.empty()) {
        std::unordered_map<uint32_t, float> have;
        for (const Dof& x : dofs_of(st))
            if (x.has)
                have[x.id] = x.value;
        for (const auto& [id, v] : g_subj.held) {
            if (std::find(g_subj.let.begin(), g_subj.let.end(), id) != g_subj.let.end())
                continue;
            const auto it = have.find(id);
            const bool has = it != have.end();
            n += ctl_put(t.hold, st, id, v, has, has ? it->second : 0.f, false, 40, 30.0, "twin", t.ptr, t.model) == 1;
        }
    }
    // the size: what this mod holds on the copy (else what its own matrix shows)
    float w = 0, pm[16];
    bool sized = held_size(d.ptr, w, 1.5);
    if (!sized && safe_read(d.ptr + 0x40, pm, sizeof pm) && std::isfinite(pm[7]) && std::fabs(pm[7]) < 0.3f)
        w = pm[7], sized = true;
    if (sized) {
        held_note(t.ptr, w);
        if (safe_read(t.ptr + 0x40, pm, sizeof pm) && std::isfinite(pm[7]) && std::fabs(pm[7] - w) > 0.002f)
            n += frame_set(t.ptr, w);
    }
    // the face bones as the editor has them now
    t.face_on = !g_subj.cross && d.who == g_cc_who;
    if (t.face_on)
        memcpy(t.face, g_fs_v, sizeof t.face);
    return n;
}
// each tick of the twin's thread: the holds that must be asked for again and again to stay (no writes of their own)
void tw_keep(const CcDoll& d)
{
    Twin& t = g_tw;
    if (!t.ptr)
        return;
    float w = 0;
    if (held_size(t.ptr, w, 30.0)) {
        held_note(t.ptr, w);  // (the hip lift reads the held size)
        float pm[16];
        if (safe_read(t.ptr + 0x40, pm, sizeof pm) && std::isfinite(pm[7]) && std::fabs(pm[7] - w) > 0.002f)
            frame_set(t.ptr, w);  // the game copied its own size back: ours again (as for every sized body)
        if (g_cfg.stand && 1.f + w > t.own + 0.002f)
            hl_want(t.ptr, t.own, t.h);  // straight legs at that size, like the copy
    }
    if (t.face_on)
        fs_x_want(t.ptr, d.who, t.face);
}
// a hide of the copy filed under the twin's thread, taken back from another thread with the game's own routine
void tw_copy_unhide_far(uintptr_t copy_ptr)
{
    const Twin& t = g_tw;
    const uintptr_t part = copy_ptr ? vis_part(copy_ptr) : 0;
    int n = 0;
    if (part)
        for (const auto& e : vis_entries(part, 3, 3))
            if (e.reason == VIS_REASON_SCRIPT && e.id == t.key && vis_take(part, 3, e.id, e.reason))
                ++n;
    logf("twin: the copy's hide is taken back from another script thread (%d entry of thread %u taken out of the game's list)", n, t.key);
}
bool tw_cover_on(const char* why)
{
    Twin& t = g_tw;
    if (t.cover)
        return true;
    if (t.st != Twin::Ready || g_tb.on)  // (the card pictures have their own curtain, and may be taken of the copy)
        return false;
    const char* no = nullptr;
    if (t.bad)
        no = "the twin could not be dressed like the copy";
    else if (!t.synced || t.sync != 0)
        no = "the twin does not wear the copy's last look yet";
    else if (!tw_home_here())
        no = "asked from another script thread";
    else if (!exists(t.h) || !exists(t.of))
        no = "one of the two bodies is gone";
    if (no) {
        ++t.missed;
        if (t.missed_why != no)
            t.missed_why = no, logf("twin: no cover for this change (%s; %s) - it shows on the copy as with edit_twin=0", why, no);
        return false;
    }
    tw_body_sync(g_doll);  // (a slider moved in the last quarter second)
    ent_call(TW_VISIBLE, t.h, 1);
    ent_call(TW_VISIBLE, t.of, 0);
    t.cover = true, t.cover_at = g_now, t.puts = 0;
    ++t.covers;
    logf("twin: cover on (%s) - the twin shows the look before, the copy changes unseen", why);
    return true;
}
// in the twin's own thread. show_copy false: the copy is on its way out (it is not shown again).
// away: from another thread of the copy's game script (prog) or from another script - the hide of the copy that
// stands under the twin's thread is taken out of the game's list; natives only inside the copy's game script.
void tw_cover_off(const char* why, bool show_copy = true, bool away = false, bool prog = true)
{
    Twin& t = g_tw;
    if (!t.cover)
        return;
    if (!away) {
        if (show_copy && exists(t.of))
            ent_call(TW_VISIBLE, t.of, 1);
        if (exists(t.h))
            ent_call(TW_VISIBLE, t.h, 0);
    } else {
        if (show_copy && exists(t.of)) {
            if (prog)
                ent_call(TW_VISIBLE, t.of, 1);
            tw_copy_unhide_far(ped_ptr_by_handle(t.of));
        }
        if (prog && exists(t.h))
            ent_call(TW_VISIBLE, t.h, 0);
    }
    const double took = g_now - t.cover_at;
    t.longest = (std::max)(t.longest, took), t.covered += took;
    t.cover = false, t.synced = false, t.dirty = true, t.sync_from = g_now, t.wait_from = -1;
    logf("twin: cover off after %.2f s (%s; %d put-on(s) under it)%s", took, why, t.puts, show_copy ? " - the copy is shown as it is now" : "");
}
void tw_sync_drop()
{
    Twin& t = g_tw;
    if (coll_valid(t.coll))
        coll_release(t.coll);
    t.coll = 0xFFFFFFFF, t.sync = 0;
}
// the twin is let go of: deleted from inside its own script thread by the editor's orphan loop (creator.inc cc_orphan_tick)
void tw_end(const char* why)
{
    Twin& t = g_tw;
    if (t.st == Twin::Off)
        return;
    const bool home = tw_home_here(), prog = in_owner_script(t.owner);
    const bool live = same_h(t.of, g_doll.h) && g_doll.st == CcDoll::On;  // still the editor's copy: in sight again
    if (t.cover)
        tw_cover_off(why, live, !home, prog);
    tw_sync_drop();
    if (t.st == Twin::Wait && t.task.active)
        g_tw_stray.emplace_back(t.task, t.model);
    if (t.h.valid() && (t.st == Twin::Setup || t.st == Twin::Ready)) {
        if (home && exists(t.h))
            ent_call(TW_VISIBLE, t.h, 0);
        cc_orphan_add(t.h, t.owner, t.model, 0.0, true, t.ptr);
        if (t.ptr) {
            hl_drop(t.ptr);
            doll_forget(t.ptr);
        }
        logf("twin: let go of (%s) - %d covers (%.1f s in all, the longest %.2f s, %d ended by the time limit), %d changes not covered%s%s, dressed %d times",
             why, t.covers, t.covered, t.longest, t.capped, t.missed, t.missed ? ": " : "", t.missed ? t.missed_why.c_str() : "", t.syncs);
    }
    g_tw_ptr = 0, g_tw_h = {};
    t = Twin{};
    g_tw_thr = TwThreads{};
    tw_env();
}
// plugin.cpp apply_request / coll_force_apply: a put-on is asked of the game for this body right now
// the copy has taken what was asked of it: nothing put on for twin_settle, nothing on its way, the body values written
bool tw_copy_calm(const CcDoll& d)
{
    return g_now - g_tw.put_at >= g_cfg.twin_settle && !wd_copy_asking() && d.mir == 0 && !d.veiled && !su_look_busy(false) && !coll_valid(g_pending) &&
           (g_subj.cross || subj_body_ready());
}
// ---- edit_twin=2: no second body. The still view cover (viewcover.h, thumbs.inc - the one a person's look and Surprise
// already use) holds the editor's view from a put-on for the copy until the copy is calm: the same two moments as the
// twin's cover, with a still picture in place of a living twin. For the A/B/C in game.
struct TwStill {
    bool on = false;
    double at = 0;
} g_tw_still;
void tw_still_put(vise::NativeHandle ped)
{
    const CcDoll& d = g_doll;
    if (!g_cc.open || !g_subj.on || g_pe.on || d.st != CcDoll::On || !same_h(d.h, ped) || d.mir != 0 || d.veiled || g_tb.on)
        return;  // (the copy's first dressing at the open, a look's veil and the card pictures have their own curtains)
    g_tw.put_at = g_now;
    static double no_until = 0;
    if (g_now < no_until)
        return;
    vc_hold("try-on", g_cfg.twin_cap);  // (held already: one more put-on under the same still, its cap counted from now)
    if (!vc_held())
        no_until = g_now + 1.0;  // view_cover=0 or no cover to be had: as with edit_twin=0 (asked again a second later at the earliest)
    else if (!g_tw_still.on)
        g_tw_still.on = true, g_tw_still.at = g_now;
}
void tw_still_tick()  // tw_tick
{
    TwStill& s = g_tw_still;
    if (!s.on)
        return;
    if (!vc_held() || !g_cc.open) {  // let go by its cap, by input on the view, by the close or by another caller
        s.on = false;
        return;
    }
    if (!g_subj.on || !g_subj.tick || (g_cfg.edit_twin == 2 && !tw_copy_calm(g_doll)))
        return;
    s.on = false;
    if (!su_covering())  // (a Surprise keeps the still until its own change is on)
        vc_release("the copy is calm");
}
void tw_before_apply(vise::NativeHandle ped)
{
    Twin& t = g_tw;
    if (g_cfg.edit_twin == 2)
        tw_still_put(ped);
    if (t.st != Twin::Ready || !same_h(t.of, ped))
        return;
    t.put_at = g_now, t.dirty = true;
    ++t.gen, ++t.puts;
    if (!t.cover && !tw_cover_on("a put-on for the copy"))
        t.synced = false;  // it showed on the copy: the twin is a look behind
}
// wear_ui.inc WdPut::poll: a put-on for the copy waits (1 s at most) while the twin is still being dressed like the
// copy, so the change after a quick one is covered too
bool tw_wait(vise::NativeHandle h)
{
    Twin& t = g_tw;
    if (g_cfg.edit_twin == 2) {
        tw_still_put(h);  // the still goes up while the game is still loading the pieces: before the first of them shows
        return false;
    }
    if (t.st != Twin::Ready || t.cover || t.bad || g_tb.on || !same_h(t.of, h) || (t.synced && t.sync == 0))
        return false;
    if (t.wait_from < 0)
        t.wait_from = g_now;
    // ... and up to 3 s while the twin's own put-on is in the game's hands: two bodies are not built at the same time
    // (the lead for the game deaths of 12-11 is skin layers changed on several bodies at once)
    return g_now - t.wait_from <= (t.sync != 0 ? 3.0 : 1.0);
}
// plugin.cpp, the editor's tick in the copy's game script: true in the script thread that is not the twin's while
// the twin stands (the tick is left out there, like the ticks of other scripts)
// the twin's own thread has stopped running the mod: 0.3 s AND four ticks of the other thread without one of its own
// (a single long frame is not that), or 2 s whatever the count
bool tw_home_silent()
{
    const Twin& t = g_tw;
    return (g_now - t.home_at > 0.3 && t.away_n >= 4) || g_now - t.home_at > 2.0;
}
bool tw_other_thread()
{
    Twin& t = g_tw;
    if (t.st != Twin::Ready || !t.key)
        return false;
    if (cur_script_key(nullptr) == t.key) {
        t.home_at = g_now, t.away_n = 0;
        return false;
    }
    ++t.away_n;
    return !tw_home_silent();  // (its thread stopped running the mod: the editor goes on here, tw_tick ends the twin)
}
// creator.inc su_cover: a sequence of changes (Surprise me) under one cover, from its start to tw_hold(false)
void tw_hold(bool on, const char* why)
{
    Twin& t = g_tw;
    if (t.st != Twin::Ready) {
        t.held = false;
        return;
    }
    if (on) {
        if (!t.held)
            t.held = true, t.held_at = g_now;
        tw_cover_on(why);
    } else
        t.held = false;
}
bool tw_covering() { return g_tw.cover; }
// the twin's pieces: asked of the game when the copy has changed and is calm, read back after they went on
void tw_sync_tick(const CcDoll& d)
{
    Twin& t = g_tw;
    if (t.sync == 0) {
        if (!t.dirty || g_now - t.put_at < g_cfg.twin_settle || d.mir != 0 || d.veiled || g_tb.on)
            return;
        std::vector<Item> want = tw_read(t.of, d.who);
        if (want.size() < 3)
            return;
        t.sync_gen = t.gen;
        int diff = 0;
        if (tw_same(tw_read(t.h, d.who), want, &diff)) {
            if (!t.synced)
                logf("twin: wears the copy's %zu pieces %.2f s after the copy was calm", want.size(), g_now - t.sync_from);
            t.dirty = false, t.synced = true, t.bad = false, t.sync_tries = 0, t.wait_from = -1;
            return;
        }
        if (t.sync_tries >= 3) {  // put on three times and still not the same list: the twin stays out of it until the copy changes
            t.dirty = false, t.bad = true, t.sync_tries = 0;
            logf("twin: after three put-ons it still differs from the copy in %d pieces - no cover until the copy changes again", diff);
            return;
        }
        t.want = std::move(want);
        t.coll = coll_new();
        int refused = 0;
        std::string ref;
        if (coll_valid(t.coll))
            insert_items(t.coll, t.want, &refused, &ref);
        if (!coll_valid(t.coll) || refused > 0 || !internal_request(t.coll)) {
            logf("twin: the game refused %d of the copy's %zu pieces for the twin (%s) - no cover until the copy changes again", refused, t.want.size(), ref.c_str());
            tw_sync_drop();
            t.dirty = false, t.bad = true;
            return;
        }
        t.req = coll_request_id(t.coll);
        t.sync = 1, t.sync_at = g_now;
        return;
    }
    if (t.sync == 1) {
        if (request_loaded(t.req)) {
            const bool ok = stream_apply(t.h,t.coll,t.req);
            tw_sync_drop();
            ++t.sync_tries, ++t.syncs;
            if (ok)
                t.sync = 2, t.sync_at = g_now;
            else
                logf("twin: the game did not put the copy's pieces on the twin (try %d)", t.sync_tries);
        } else if (g_now - t.sync_at > 6.0) {
            logf("twin: the copy's pieces did not load for the twin in 6 s - no cover until the copy changes again");
            tw_sync_drop();
            t.dirty = false, t.bad = true;
        }
        return;
    }
    if (g_now - t.sync_at < 0.3)  // put on: its pieces show first (and its hair comes to rest, unseen)
        return;
    t.sync = 0;  // read back at the top, next tick: the same -> it stands ready; not -> asked again
    if (t.gen != t.sync_gen)
        t.dirty = true;  // the copy changed meanwhile
}
// every tick, after the editor's copy (creator.inc cc_tick)
void tw_tick()
{
    Twin& t = g_tw;
    const CcDoll& d = g_doll;
    static bool started = false;
    if (!started) {  // a twin an earlier load of the mod left standing: deleted from its own script by the orphan loop
        started = true;
        char v[160] = {};
        const DWORD n = GetEnvironmentVariableA("MODMEE_TWIN_LIVE", v, sizeof v);
        unsigned long long lo = 0, hi = 0, ow = 0, mo = 0;
        if (n > 0 && n < sizeof v && sscanf(v, "%llx %llx %llx %llx;", &lo, &hi, &ow, &mo) == 4) {
            vise::NativeHandle h{};
            h.lo = lo, h.hi = hi;
            cc_orphan_add(h, static_cast<uintptr_t>(ow), mo, 0.0, false);
            logf("twin: a twin copy an earlier load of the mod made may still stand - it is deleted from inside its own game script");
        }
        SetEnvironmentVariableA("MODMEE_TWIN_LIVE", nullptr);
    }
    for (size_t i = 0; i < g_tw_stray.size();) {  // made after it was let go of: straight to the orphan loop
        vise::NativeHandle h{};
        const int r = spawn_poll(g_tw_stray[i].first, h, 15.0);
        if (r == 0) {
            ++i;
            continue;
        }
        if (r > 0 && exists(h))
            cc_orphan_add(h, g_tw_stray[i].first.prog, g_tw_stray[i].second, 0.0, true, ped_ptr_by_handle(h));
        g_tw_stray.erase(g_tw_stray.begin() + static_cast<std::ptrdiff_t>(i));
    }
    if (static int said = -1; said != g_cfg.edit_twin) {
        const bool was = said > 0;
        said = g_cfg.edit_twin;
        if (said || was || g_tw.st != Twin::Off)
            logf("twin: edit_twin=%d (twin_settle %.2f s, twin_cap %.1f s)%s", said, g_cfg.twin_settle, g_cfg.twin_cap,
                 said == 1 ? " - the editor's copy gets an unseen twin that shows the look before while the copy changes" :
                 said == 2 ? " - no twin: the still view cover holds the view from a put-on for the copy until the copy is calm" : " - the one copy alone");
    }
    tw_still_tick();
    const bool keep = g_cfg.edit_twin == 1 && g_cc.open && g_subj.on && !g_pe.on && d.st == CcDoll::On && d.h.valid() && d.ptr && d.up == 0 && !d.model && d.want &&
                      d.want_who == d.who && (d.who == PERSCHAR_JASON || d.who == PERSCHAR_LUCIA);
    if (t.st != Twin::Off) {
        const char* why = g_cfg.edit_twin != 1 ? "edit_twin is not 1" : !g_cc.open ? "the editor closed" : !keep ? "the copy left or is another one's" :
                          !same_h(t.of, d.h) || t.model != d.made_of() ? "the copy was made again" : nullptr;
        if (!why && t.st == Twin::Ready && in_owner_script(t.owner) && !tw_home_here() && tw_home_silent()) {
            why = "its script thread stopped running the mod";
            g_tw_retry_at = g_now + 5.0;
        }
        if (why) {
            tw_end(why);
            return;
        }
    }
    if (!keep || !g_subj.tick || !in_owner_script(d.owner))
        return;
    const uint32_t here = cur_script_key(nullptr);
    if (t.st == Twin::Off) {
        // which of the script threads of the copy's game script runs the mod most: counted for a second, the twin is made there
        TwThreads& T = g_tw_thr;
        if (!same_h(T.of, d.h))
            T = TwThreads{}, T.of = d.h, T.from = g_now;
        for (int i = 0; i < 4; ++i)
            if (T.key[i] == here || !T.n[i]) {
                T.key[i] = here, ++T.n[i];
                break;
            }
        if (g_now - T.from < 1.0 || g_now < g_tw_retry_at || g_tw_fails >= 3 || d.veiled || d.mir != 0 || g_tb.on || su_look_busy(false) || wd_copy_asking() ||
            !(g_subj.cross || subj_body_ready()))
            return;
        int best = 0;
        for (int i = 1; i < 4; ++i)
            if (T.n[i] > T.n[best])
                best = i;
        if (!T.key[best]) {
            g_tw_fails = 3;
            logf("twin: the game's script thread cannot be told here (id 0) - no twin copy this session (edit_twin has no effect)");
            return;
        }
        if (here != T.key[best])
            return;
        vise::Vec3 pos = coords_of(d.h);
        if (pos.x == 0 && pos.y == 0 && pos.z == 0)
            return;
        pos.z -= 1.f;  // a copy is set down a metre above the place asked for
        const std::string no = spawn_ped(d.made_of(), pos, 0.f, t.task);
        if (!no.empty())
            return;
        t.st = Twin::Wait, t.of = d.h, t.model = d.made_of(), t.at = g_now, t.since = g_now;
        logf("twin: asked for the twin copy (model %016llx) in script thread %u, which ran %d of the %d ticks of the copy's game script in the last %.1f s",
             static_cast<unsigned long long>(t.model), here, T.n[best], T.n[0] + T.n[1] + T.n[2] + T.n[3], g_now - T.from);
        return;
    }
    if (t.st == Twin::Wait) {
        vise::NativeHandle h{};
        const int r = spawn_poll(t.task, h, 15.0);
        if (r == 0)
            return;
        if (r < 0 || !exists(h)) {
            ++g_tw_fails;
            g_tw_retry_at = g_now + 5.0;
            logf("twin: the twin copy was refused or timed out (answer %d; %d of 3 tries this session)", r, g_tw_fails);
            t = Twin{};
            return;
        }
        t.h = h, t.owner = t.task.prog, t.key = t.task.key, t.st = Twin::Setup, t.at = g_now;
        t.ptr = ped_ptr_by_handle(h);
        if (t.ptr)
            g_editor_peds[t.ptr] = 0;  // the editor's own: never a person of the world
        g_tw_ptr = t.ptr, g_tw_h = t.h;
        tw_env();
        return;
    }
    if (!tw_home_here())
        return;
    if (!exists(t.h)) {
        logf("twin: the twin copy disappeared");
        if (t.cover && exists(t.of))
            ent_call(TW_VISIBLE, t.of, 1);
        tw_sync_drop();
        if (t.ptr)
            doll_forget(t.ptr);
        g_tw_ptr = 0, g_tw_h = {};
        t = Twin{};
        g_tw_retry_at = g_now + 5.0;
        tw_env();
        return;
    }
    if (g_now >= t.ptr_next) {
        t.ptr_next = g_now + 0.25;
        t.ptr = ped_ptr_by_handle(t.h);
        if (t.ptr)
            g_editor_peds[t.ptr] = 0;
        g_tw_ptr = t.ptr;
    }
    if (t.st == Twin::Setup) {
        ent_call(nat::FREEZE_ENTITY_POSITION, t.h, 1);
        ent_call(nat::SET_ENTITY_INVINCIBLE, t.h, 1);
        ent_call(nat::SET_ENTITY_COMPLETELY_DISABLE_COL, t.h, 0, 1);
        // it stays unseen, as it arrived. Used only when it stands where the copy stands and faces the same way.
        const vise::Vec3 a = coords_of(t.h), b = coords_of(d.h);
        float fa = 0, fb = 0, pm[16];
        const bool faced = t.ptr && tb_facing(t.ptr, fa) && tb_facing(d.ptr, fb);
        const float off = faced ? std::fabs(std::remainder(fa - fb, 6.2831853f)) * 57.29578f : 999.f;
        const float dist = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
        if (t.ptr && safe_read(t.ptr + 0x40, pm, sizeof pm) && std::isfinite(pm[7]) && std::fabs(pm[7]) < 0.3f)
            t.own = 1.f + pm[7];
        if (!t.ptr || dist > 0.03f || off > 2.f) {
            if (g_now - t.at < 1.0)
                return;  // (it may still be settling onto the ground)
            ++g_tw_fails;
            g_tw_retry_at = g_now + 5.0;
            logf("twin: the twin copy stands %.3f m from the copy and faces %.1f deg off - NOT used (%d of 3 tries this session)", dist, off, g_tw_fails);
            tw_end("it does not stand in the copy's place");
            return;
        }
        t.st = Twin::Ready, t.home_at = g_now, t.dirty = true, t.synced = false, t.sync_from = g_now, t.put_at = g_now - g_cfg.twin_settle;
        logf("twin: the twin copy stands in the copy's place after %.2f s (%.3f m off, facing %.1f deg off; script thread %u, game script %p) - unseen until a change",
             g_now - t.since, dist, off, t.key, reinterpret_cast<void*>(t.owner));
        return;
    }
    // Ready, in its own thread
    tw_keep(d);
    if (t.cover) {
        const double cap = t.held ? (std::max)(g_cfg.twin_cap, 8.0) : g_cfg.twin_cap, on = g_now - t.cover_at;
        const bool calm = !t.held && tw_copy_calm(d);
        if (g_tb.on)
            tw_cover_off("the card pictures begin");
        else if (calm)
            tw_cover_off(t.puts ? "the copy is calm" : "nothing was put on");
        else if (on >= cap) {
            ++t.capped;
            t.held = false;
            tw_cover_off("the time limit");
        }
        return;
    }
    if (g_now >= t.body_next) {
        t.body_next = g_now + 0.25;
        tw_body_sync(d);
    }
    tw_sync_tick(d);
}
