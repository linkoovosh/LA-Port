// INVISLUCIA. Only the played story ped is a repair target. The gate signals changes even when
// it cannot read the incoming outfit. Do not call natives, touch scripts, or write files in the gate.
bool story_saving() { return g_bs_sv == 1 || g_bs_sq == 1; }
bool story_ok_plain(uint32_t who, const std::vector<Item>& items)
{
    auto s = story_body::inspect(items);
    const auto& preset = body_preset::active;
    if (preset.worn(who,items)) {
        if(body_preset::storySex(preset.id.body)){
            auto plain=items;
            body_preset::replace(plain,preset.base);
            // Recompute both identity flags on the original outfit. Only
            // a verified pair is normalized, never an arbitrary mixed rig.
            return plain!=items && story_ok_plain(who,plain);
        }
        // Only the two mesh slots can differ. Run the same native / donor
        // proof on the original pair, with the actual head and other pieces.
        s.u = preset.base.u;
        s.l = preset.base.l;
        if (!preset.id.look && story_body::own(who,s)) return true;
        if (preset.id.look && g_cfg.body_meshes) {
            if (who == PERSCHAR_LUCIA && g_cfg.enabled && g_stage == Stage::Ready)
                return story_body::selected(s,items,g_src_items,true,who);
            if (who == PERSCHAR_JASON && g_ol.who == who && (ol_on() || g_ol.st == OlState::Apply))
                return story_body::selected(s,items,g_ol.items,true,who);
        }
        return false;
    }
    if (story_body::own(who, s)) return true;
    if (who == PERSCHAR_LUCIA && g_cfg.enabled && g_stage == Stage::Ready)
        return story_body::selected(s, items, g_src_items, g_cfg.body_meshes, who);
    if (who == PERSCHAR_JASON && g_ol.who == who && (ol_on() || g_ol.st == OlState::Apply))
        return story_body::selected(s, items, g_ol.items, g_cfg.body_meshes, who);
    return false;
}
// hollow_fix (c): the selected look of the played one that story_ok_plain judges against (Lucia's active source, Jason's
// look while it is on or going on); null: none. story_body::hollow() never calls that look worn as chosen hollow.
const std::vector<Item>* story_look(uint32_t who)
{
    if (who == PERSCHAR_LUCIA && g_cfg.enabled && g_stage == Stage::Ready && !g_src_items.empty()) return &g_src_items;
    if (who == PERSCHAR_JASON && g_ol.who == who && (ol_on() || g_ol.st == OlState::Apply) && !g_ol.items.empty())
        return &g_ol.items;
    return nullptr;
}
bool fc_story_ok(uint32_t who, const std::vector<Item>& items);  // face_copy_ui.inc: judged as the body under a copied face
bool story_ok(uint32_t who, const std::vector<Item>& items) { return story_ok_plain(who, items) || fc_story_ok(who, items); }
bool story_model(uint32_t who, uintptr_t p)
{
    const uint64_t model = p ? sk_model_of(p) : 0;
    return model && ((who == PERSCHAR_LUCIA && (model == 0x6B13B6B43F959856ull || model == g_lucia_model)) ||
                     (who == PERSCHAR_JASON && model == CC_DOLL_JASON));
}
std::vector<Item> story_restore(uint32_t who, const std::vector<Item>& worn, const std::vector<Item>& app)
{
    auto restored=story_body::rebuild(who, worn, [&](uint32_t h) {
        const uint32_t slot = story_body::place(h);
        const int k = wd_kind_of(h);
        // A legitimate salon style can replace a default. A failed whole look's private hair cannot.
        if (slot == story_body::hair || slot == story_body::colour)
            return (who == PERSCHAR_LUCIA && h == 0xc3705dc9) ||
                   (wd_piece_of_item(h) && (k == 31 || k == 32) && !g_old.count(h) &&
                    !contains(g_src_items, h) && !contains(g_ol.items, h));
        if (is_wearable(h) || (k >= 0 && k <= 30)) return true;
        if (wd_piece_of_item(h) && k >= 35 && k <= 39 && !g_old.count(h)) return true;
        if (pg_cls(h) == 1) return true;
        for (const auto& p : story_body::lucia) if (slot == p.place) return false;
        for (const auto& p : story_body::jason) if (slot == p.place) return false;
        if (is_known_identity(h)) return false;
        // The engine can distinguish clothing outside the tables from a model's private appearance.
        // Prefer that split to "old" which remembers entire NPC outfits, including their clothing.
        if (app.size() >= 3 && !contains(app, h) && pg_cls(h) != 2) return true;
        if (g_old.count(h) || contains(g_src_items, h) || contains(g_ol.items, h)) return false;
        // Keep unclassified story/mission pieces unless identified as anatomy by the game.
        return !contains(app, h) && pg_cls(h) != 2;
    });
    if (!story_body::keep_shape(who,worn,restored))
        story_body::keep_shape(who,app,restored);
    return restored;
}
// Repair used to trigger another outfit change, which reset the retry counter. The game's
// answer brought the same person's body (bc717a02 / a1137023) back - an endless polled re-apply. Now the same body
// (head, upper, lower) repaired 3 times on one actor in one load with no verified repair between and less than 60 s apart
// stops it: one line, no more puts until the outfit, the load or a new Repair press changes it. A repair that verifies
// (a cutscene that strips her again later) starts the count again, so repeated legitimate repairs are never blocked.
struct StoryLoop {
    uint32_t who = 0, load = 0, h = 0, u = 0, l = 0;
    uintptr_t ptr = 0;
    int n = 0;
    double at = 0;
} g_story_loop;
constexpr int STORY_SAME_REPAIRS = 3;
// bodyback GUESS (T-BB10): the played one's outfit record can read EMPTY
// (equipped outfit 00000000, rig check slots 909 with every place 0, "a fresh copy of Lucia wears 0 pieces", the dress
// gate cannot read the game's outfit) while she still shows her clothes. After 10 s of empty reads with the outfit id 0
// and the ped visible in free roam, the game's stored outfit (stored appearance + wardrobe, orig_game_baseline) is put
// on once per actor and load - logged; never again in that load.
// The game adapter supplies a strict native read, including success flags.
bool (*g_story_empty_probe)(vise::NativeHandle)=nullptr;
struct StoryEmpty {
    uint32_t who = 0, load = 0;
    uintptr_t ptr = 0;
    double since = 0, next = 0;
    bool tried = false;
    vise::NativeHandle on{};
    uint32_t serial=0, wardrobe=0;
    WdPut put;
    void cancel() {
        if (put.st) put.drop();
        since=g_now;
    }
} g_story_empty;
bool story_saving();
void story_empty_tick(uint32_t who, uintptr_t ptr)
{
    auto& e = g_story_empty;
    if (e.who != who || e.load != g_load_over_gen || e.ptr != ptr) {
        e.put.drop();
        e = StoryEmpty{};
        e.who = who, e.load = g_load_over_gen, e.ptr = ptr, e.since = g_now;
    }
    const auto me = real_player_ped();
    if (!me.valid() || !exists(me)) {
        e.cancel();
        return;
    }
    const auto eligible=[&] {
        return who_fresh() && story_model(who,ptr) && !story_saving() && !bs_is_body(me) &&
            !*bs_unsafe(me,false) && bs_q(bsn::IS_ENTITY_DEAD,me)==0 &&
            !orig_due_for(who) && !coll_valid(g_pending) && !g_wd_keep.st && g_gt_pend<0 &&
            (who==PERSCHAR_LUCIA ? !g_cfg.enabled && !g_own_back_real && !g_was_enabled :
                !ol_busy() && !ol_on() && !g_ol_back_real && !g_ol_backing_real) &&
            bs_q(bsn::IS_ENTITY_VISIBLE,me)==1 &&
            (g_story_empty_probe ? g_story_empty_probe(me) : (equipped_outfit(me)==0 && capture(me).empty()));
    };
    if (e.put.st == 1) {
        // A delayed request must not overwrite natural recovery, a newly
        // selected outfit or a recycled actor, even at the same address.
        if (!bs_same(me,e.on) || !eligible() || e.serial!=g_story_dresses.load() || e.wardrobe!=g_wd_gen) {
            e.cancel();
            return;
        }
        if (const int r = e.put.poll(me))
            logf("body repair: %s's outfit record put back once %s", orig_name(who),
                 r > 0 ? "- applied" : "- FAILED; nothing more is asked in this load");
        return;
    }
    if (e.tried || g_now < e.next)
        return;
    e.next = g_now + 1.0;  // a read once a second (the outfit id first), never a write but the one below
    if (!bs_same(e.on,me) || e.serial!=g_story_dresses.load() || e.wardrobe!=g_wd_gen) {
        e.on=me;
        e.serial=g_story_dresses.load();
        e.wardrobe=g_wd_gen;
        e.since=g_now;
    }
    if (!eligible()) {
        e.since = g_now;
        return;
    }
    if (g_now - e.since < 10.0)
        return;
    e.tried = true;
    std::vector<Item> back = g_story_outfit_back ? g_story_outfit_back(who) : std::vector<Item>{};
    if (g_bp_own_back)
        g_bp_own_back(who, back, nullptr);
    std::string why;
    const bool asked = !back.empty() && e.put.ask(back, &why);
    logf("body repair: %s's outfit reads EMPTY for %.0f s (equipped outfit 00000000) while visible - %s", orig_name(who), g_now - e.since,
         asked ? "the game's stored outfit is put on once (GUESS T-BB10)"
               : back.empty() ? "the stored outfit is not readable either; nothing put on" : ("the game refused the stored outfit (" + why + ")").c_str());
}
void story_request(uint32_t who)
{
    if (!orig_slot(who) || g_pe.on || g_bs_on || g_cc_who != who || g_who_played != who ||
        (g_subj.on && g_subj.real_who != who) || !who_fresh() || !story_model(who, real_player_ptr()) ||
        (who == PERSCHAR_JASON && (ol_busy() || hv_on()))) {
        g_cc_note = "Repair needs the played story character. Finish the current change.";
        logf("body repair: %s", g_cc_note.c_str());
        return;
    }
    su_prev_back("repair body");
    lc_cancel();
    if (who == PERSCHAR_LUCIA) cc_head_off();
    if (cc_look_now() != -1) cc_pick_person(-1);
    g_orig_guard.request(who,g_load_over_gen);
    g_story_manual = who;
    g_story_loop = StoryLoop{};  // bodyback: a new press may try again
    g_wd_exact = WdExact{};
    g_gt_pend = -1;
    ++g_story_dresses;
    g_cc_note = "Body repair queued. Close the editor and wait in free roam before saving in a new slot.";
    logf("body repair: manual request for %s, waiting for the played character in free roam", orig_name(who));
}
struct StoryFix {
    uint32_t who = 0, load = 0, dresses = 0, set = 0, outfit = 0, handled = 0;
    uintptr_t ptr = 0;
    vise::NativeHandle on{};
    bool armed = false, verify = false, blocked = false;
    // Waiting for native recovery after a failed fallback. Keep the look
    // step yielding on a stripped body without resubmitting the request.
    bool returning = false;
    uint64_t source = 0, head = 0;
    double next = 0, check_head_until = 0, follow_up = 0;
    int attempts = 0;
    std::vector<Item> observed, appearance, fallback;
    WdPut put;
    void arm(double delay)
    {
        put.drop();
        returning = false;
        if (!verify) fallback.clear();
        armed = true;
        next = g_now + delay;
        observed.clear();
        appearance.clear();
    }
} g_story_fix;
// Check the actual collection after insertions, including partial refusals, immediately before apply.
// Stand-ins and swapped NPC bodies have their own rules. Never carry their exemption to a story ped.
bool story_collection_ok(vise::NativeHandle ped, uint32_t c)
{
    if (!bs_same(ped, real_player_ped()) || bs_is_body(ped))
        return true;
    const uint32_t who = g_who_played;
    if (who != PERSCHAR_LUCIA && who != PERSCHAR_JASON) return true;
    if (g_subj.on || !who_fresh() || !story_model(who, real_player_ptr())) return false;
    bool complete=false;
    const auto actual = coll_items(c,&complete);
    if (!complete) return false;
    // The selected donor is still valid for ordinary look requests. Only
    // the requested native body with every garment may complete a fallback.
    const auto& f = g_story_fix;
    if (f.put.st && c == f.put.coll && !f.fallback.empty() &&
        (who != f.who || !story_body::own(who, story_body::inspect(actual)) ||
         orig_sorted(actual) != orig_sorted(f.fallback))) return false;
    if (story_ok(who, actual)) {
        if (!g_gt_on) ++g_story_dresses;
        return true;
    }
    logf("body repair: blocked incomplete or stale outfit for %s (%zu pieces)", orig_name(who), actual.size());
    return false;
}
int story_alpha(vise::NativeHandle h)
{
    vise::NativeCall nc{};
    nc.push_handle(h);
    return call(0xB050D415E44AFE9DULL, nc) ? nc.return_i32() : -1;
}
std::vector<Item> story_appearance(vise::NativeHandle me)
{
    std::vector<Item> app;
    if (const auto c = coll_new(); coll_valid(c)) {
        if (coll_capture_appearance(c, me)) app = coll_items(c);
        coll_release(c);
    }
    return app;
}
void story_repair_tick()
{
    auto& f = g_story_fix;
    const uint32_t who = g_who_played;
    // No writes while the editor or the body swap owns a hide, or an outfit is in flight.
    if (g_subj.on || g_cc.open || g_pe.on || g_bs.st != BodySwap::Off || ch_hold() || g_story_editor_hide ||
        !orig_slot(who) || g_cc_who != who) {
        g_story_empty.cancel();
        if (!f.blocked) f.arm(1.0);
        f.blocked = true;
        return;
    }
    const auto ptr = real_player_ptr();
    if (ptr && g_bp_back_on && g_bp_back_on())
        story_empty_tick(who, ptr);  // bodyback GUESS T-BB10: an outfit record that stays empty while she shows clothes
    else g_story_empty.cancel();
    const auto seq = g_story_dresses.load();
    const uint64_t source = who == PERSCHAR_LUCIA ? g_cfg.src_model : g_ol.model;
    const uint64_t head = who == PERSCHAR_LUCIA ? g_cfg.head_model : 0;
    const bool repicked = f.armed && (f.returning || !f.fallback.empty()) &&
                          (source != f.source || head != f.head ||
                           (who == PERSCHAR_LUCIA ? !g_cfg.enabled : g_ol.who != who || !ol_on()));
    const bool changed = f.blocked || who != f.who || ptr != f.ptr || f.load != g_load_over_gen;
    if (changed || repicked || f.dresses != seq || f.set != g_wd_gen) {
        if (changed && g_story_manual && g_story_manual != who) {
            logf("body repair: manual request cancelled on character switch");
            g_story_manual = 0;
        }
        f.verify = false;
        f.arm(changed ? 1.5 : 0.65);
        // A mission can replace the body after its first apparently complete
        // read, without another dress event. Recheck once after settling.
        f.follow_up = g_now + 4.0;
        if (changed) f.check_head_until = g_now + 11.0;
        else if (who == PERSCHAR_JASON && ol_on())
            f.check_head_until = std::max(f.check_head_until, g_now + 3.0); // allow fresh renderer samples after a dress
        f.blocked = false;
        f.who = who, f.load = g_load_over_gen, f.ptr = ptr, f.dresses = seq, f.set = g_wd_gen;
        f.attempts = 0;
    }
    // With the gate disabled the equipped outfit ID is the available change event.
    if (!g_gt_on && ptr && (!f.armed || f.returning)) {
        const auto id = equipped_outfit(real_player_ped());
        if (id != f.outfit) {
            f.arm(0.65);
            if (who == PERSCHAR_JASON && ol_on()) f.check_head_until = g_now + 3.0;
        }
    }
    if (f.follow_up>0 && g_now>=f.follow_up) {
        f.follow_up=0;
        if (!f.armed && !f.returning && !f.verify && !f.put.st && !f.attempts && !g_story_manual)
            f.arm(0);
    }
    if (!f.armed || f.returning || g_now < f.next || !ptr) return;
    f.next = g_now + 0.25;
    const auto me = real_player_ped();
    const bool manual = g_story_manual == who;
    if (!me.valid() || !exists(me) || !who_fresh() || !story_model(who, ptr) || bs_is_body(me) ||
        *bs_unsafe(me, false) || bs_q(bsn::IS_ENTITY_DEAD, me) != 0 || story_saving() ||
        orig_due_for(who) || coll_valid(g_pending) || g_wd_keep.st == 1 || g_gt_pend >= 0 ||
        (who == PERSCHAR_LUCIA ? g_own_back_real || (!g_cfg.enabled && g_was_enabled) :
                                ol_busy() || g_ol_back_real || g_ol_backing_real)) {
        if (f.put.st || !f.observed.empty()) f.arm(0.75);
        return;
    }
    if (manual && cc_look_now() != -1) {
        logf("body repair: %s still has a whole look selected. Return to their own look and retry.", orig_name(who));
        g_story_manual = 0;
        f.armed = false;
        return;
    }
    if (!g_gt_on) f.outfit = equipped_outfit(me);
    const auto cur = capture(me);
    if (cur.empty()) {
        if (f.put.st) f.arm(0.75);
        return;  // streaming or failed read, never turn that into an empty outfit
    }
    const auto app = story_appearance(me);
    // A separate appearance record can legitimately supply a missing head.
    // It cannot prove the live actor wears a body when all three meshes are gone.
    // hollow_fix (c): also a hollow story/mission outfit whose stock remnants a whole look replaced (#54 stripped=0)
    const bool hollow = story_body::bodyless(who, cur, story_look(who));
    // A complete equipped look takes precedence over a stale appearance
    // record. Never let the latter replace the donor's anatomy in this check.
    const bool equippedLook = !manual && !hollow && (cc_look_now()!=-1 || body_preset::active.worn(who,cur)) &&
                              !story_body::own(who,story_body::inspect(cur)) && story_ok(who,cur);
    auto full = cur;
    if (!hollow && !equippedLook)
        for (const auto& i : app)
            if (!contains(full, i.h) && story_body::place(i.h)!=story_body::upper &&
                story_body::place(i.h)!=story_body::lower) full.push_back(i);
    const auto body = story_body::inspect(full);
    const bool native = story_body::own(who, body);
    const auto incoming = g_gt_game.find(who);
    const bool stripped = g_gt_on && incoming != g_gt_game.end() && incoming->second.stripped_on == ptr &&
                          incoming->second.gen != f.handled && !native;
    const int visible = bs_q(bsn::IS_ENTITY_VISIBLE, me), alpha = story_alpha(me);
    const bool hidden = visible == 0 || alpha == 0;
    if (native && !hidden) gt_prime_body(who, cur);
    if (f.verify) {
        const bool equipped = story_body::own(who, story_body::inspect(cur));
        logf("body repair: %s %s on played body, visible=%d alpha=%d head=%08x upper=%08x lower=%08x (%zu pieces)",
             orig_name(who), native && equipped && visible == 1 && alpha > 0 ? "verified" : "NOT verified", visible, alpha, body.h.h, body.u.h, body.l.h, cur.size());
        if (native && equipped && incoming != g_gt_game.end() && !story_ok(who, incoming->second.pieces))
            gt_note_game(who, cur, false);  // forget an invalid baseline only after a successful native readback
        if (native && equipped && visible==1 && alpha>0)
            g_story_loop = StoryLoop{};  // bodyback: a verified repair - the count starts again
        f.verify = false;
        f.armed = f.returning = !f.fallback.empty() && hollow;
        f.fallback.clear();
        g_story_manual = 0;
        return;
    }
    if (!manual && !stripped && !hidden && story_ok(who, full)) {
        if (native && incoming != g_gt_game.end() && incoming->second.stripped_on == ptr &&
            story_body::own(who, story_body::inspect(cur)))
            gt_note_game(who, cur, false);  // Reset or a real clothes change already put the stock outfit back
        f.put.drop();
        f.armed = false;
        return;
    }
    // The readback can omit a selected head while it is still rendered. This
    // check may only cancel an automatic repair. Never use it to accept an
    // incomplete collection for saving, applying, or an explicit repair.
    // A stripped incoming request alone says nothing about the live head.
    // Require both donor meshes on the equipped actor, even if a separate
    // appearance read supplies the selected head. Reject conflicting parts.
    if (!manual && visible == 1 && alpha > 0 && !body.f.h &&
        who == PERSCHAR_JASON && g_ol.who == who && ol_on() &&
        (body.h.h ? stripped && story_body::selected(body,full,g_ol.items,g_cfg.body_meshes,who)
                  : story_body::selected_parts(body,full,g_ol.items,g_cfg.body_meshes,who,true)) &&
        story_body::selected_parts(story_body::inspect(cur),cur,g_ol.items,g_cfg.body_meshes,who,true)) {
        if (fs_head_visible(ptr,who)) {
            if (stripped) f.handled = incoming->second.gen;
            f.put.drop();
            f.armed = false;
            logf("body repair: selected torso and legs with a visible head omitted from the outfit list. Kept the look.");
            return;
        }
        if (g_now < f.check_head_until) return;  // includes the 8 s post-switch wait
    }
    const auto sorted = orig_sorted(cur);
    const auto sorted_app = orig_sorted(app);
    if (!bs_same(me, f.on) || sorted != f.observed || sorted_app != f.appearance) {
        f.arm(0.55);
        f.on = me;
        f.observed = sorted;
        f.appearance = sorted_app;
        return;  // two identical reads on the very same body, variants included
    }
    if (hidden) {
        // Alpha and visibility affect the entire ped. Leave intentional cinematic hides alone.
        if (!bs_ask(0xB7CB1BED799F158EULL) || bs_ask(0xCE552407408387F8ULL)) return;
        if (visible == 0) cc_vis_untangle("body repair after re-dress");
        bs_vis(me, true);
        logf("body repair: %s visibility restored from visible=%d alpha=%d, now %d/%d",
             orig_name(who), visible, alpha, bs_q(bsn::IS_ENTITY_VISIBLE, me), story_alpha(me));
        if (!manual && !stripped && story_ok(who, full)) {
            f.armed = false;
            return;
        }
    }
    if (f.dresses != g_story_dresses.load()) return;
    // A stale, stripped base underneath a positively verified whole look
    // is not authority to turn off that look. Never learn it as an original.
    // Visibility was sampled before bs_vis and may be unknown. Neither
    // tells us whether the equipped head and body belong to this look.
    if (stripped && equippedLook) {
        f.handled=incoming->second.gen;
        f.put.drop();
        f.armed=false;
        logf("body repair: %s kept verified equipped look over incomplete game request",orig_name(who));
        return;
    }
    // Repair the equipped body directly. Only an explicit return to the
    // original should run the menu path that clears the saved selection.
    const bool preserve = !manual && (stripped || hollow) && cc_look_now() != -1;
    if (f.put.st == 1) {
        int result = f.put.poll(me);
        if (!result) return;
        if (result > 0) {
            f.dresses = g_story_dresses.load(); // own synchronous dress callback
            f.verify = true;
            f.next = g_now + 1.25;
            logf("body repair: %s outfit applied to played character. Checking the game's equipped pieces.", orig_name(who));
            return;
        }
        logf("body repair: %s outfit request failed or timed out", orig_name(who));
    } else {
        if (preserve) {
            f.source = source;
            f.head = head;
            if (stripped) f.handled = incoming->second.gen;
        }
        // bodyback: the same body repaired STORY_SAME_REPAIRS times on this actor in this load - stop (no polled re-applies)
        auto& loop = g_story_loop;
        if (loop.who != who || loop.load != g_load_over_gen || loop.ptr != ptr || loop.h != body.h.h || loop.u != body.u.h ||
            loop.l != body.l.h || g_now - loop.at > 60.0) {
            loop = StoryLoop{};
            loop.who = who, loop.load = g_load_over_gen, loop.ptr = ptr, loop.h = body.h.h, loop.u = body.u.h, loop.l = body.l.h;
        }
        loop.at = g_now;
        if (++loop.n > STORY_SAME_REPAIRS && g_bp_back_on && g_bp_back_on()) {
            if (loop.n == STORY_SAME_REPAIRS + 1)
                logf("body repair: %s - the same body (head=%08x upper=%08x lower=%08x) came back after %d repairs on this actor in this load; "
                     "stopped (no polled re-applies) until the outfit, the load or a new Repair press changes it", orig_name(who),
                     body.h.h, body.u.h, body.l.h, STORY_SAME_REPAIRS);
            f.put.drop();
            f.armed = false;
            g_story_manual = 0;
            return;
        }
        f.follow_up=0; // this repair has its own verification and retry policy
        auto want = story_restore(who, cur, app);
        if (g_bp_own_back) g_bp_own_back(who, want, "the body repair");  // bodyback: never a person's body in "own body"
        std::string why;
        logf("body repair: %s %s, head=%08x upper=%08x lower=%08x face=%08x. Restoring own body (%zu -> %zu pieces)",
             manual ? "manual" : "automatic", orig_name(who), body.h.h, body.u.h, body.l.h, body.f.h, cur.size(), want.size());
        if (!want.empty() && f.put.ask(want, &why)) {
            if (preserve) f.fallback = want;
            return;
        }
        logf("body repair: no partial outfit applied (%s)", want.empty() ? "unsafe or oversized outfit" : why.c_str());
    }
    if (preserve || !f.fallback.empty()) {
        f.fallback.clear();
        f.armed = f.returning = hollow;
        logf("body repair: native fallback failed, kept the selection. Retry in free roam.");
        return;
    }
    if (++f.attempts < 3) f.arm(1.0);
    else {
        f.armed = f.returning = false;
        g_story_manual = 0;
        logf("body repair: failed after three attempts for %s. Retry in free roam.", orig_name(who));
    }
}
