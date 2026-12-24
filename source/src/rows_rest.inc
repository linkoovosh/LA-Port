// rows_once: the rows of F5 are built when something changed (core/rows_pace.hpp has the rule). Included by creator.inc
// in front of cc_publish. tests/rows_once.py counts the builds.
modmee::RowsPace g_rows;
uint32_t cc_rows_builds() { return g_rows.builds; }
extern uint32_t g_tb_gen;    // thumbs.inc: one more with every new picture
bool tb_capture_blocked();
#ifdef MODMEE_LOCAL_GARMENTS
bool iu_waits();  // import_ui.inc
#endif
// What the rows show and what can change without a key, a click or an event of the panel. Anything not named here is on
// the screen at most RowsPace::EVERY later, so a name missing here is a little delay and never a wrong menu.
uint64_t cc_rows_sign()
{
    modmee::RowsSign s;
    s << g_cc.open << g_cc.page << g_cc.sel << g_cc.top << g_cc.search << g_cc.cmp << g_cc_note;
    s << g_cc_who << g_who_played << g_pe.on << g_pe.session << g_pe.dirty << g_pe.base_ok << g_npc_browse;
    s << (cc_is_wd(g_cc.page) ? g_wd_sel[cc_wd_index(g_cc.page)] : -1) << g_wd_gen << g_wear_cross;
    s << (g_sup.active() ? g_sup.page : 0) << g_sup.piece;  // (a row only rested on is no reason: nothing shows that before it is tried on)
    s << g_subj.on << g_subj.cross << g_sul.on << g_sul.step << g_ccam.view << variants::ui.page << g_tb_gen;
    s << g_ui3_more << g_ui3_slot_more << g_ui3_outfit_more;
    return s.value;
}
// a key the editor reads, or a button of the pad, is down now (cc_tick and finder.inc read these)
bool cc_rows_down(const CcPadHit& ph)
{
    static constexpr int KEYS[] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_ESCAPE, VK_DELETE, VK_PRIOR, VK_NEXT, VK_HOME,
                                   VK_TAB, VK_INSERT, VK_APPS, VK_F2, VK_F3, VK_F6, 'C', 'F', 'K', 'V'};
    if (g_now < g_ccfake.key_until || g_now < g_ccfake.pad_until || g_cpad.was != 0)
        return true;
    if (ph.up || ph.dn || ph.lf || ph.rt || ph.a || ph.a_down || ph.b || ph.lb || ph.rb || ph.r3 || ph.x || ph.y || ph.l3 || ph.view_down || ph.toggle)
        return true;
    for (const int k : KEYS)
        if (GetAsyncKeyState(k) & 0x8000)
            return true;
    return false;
}
// something is under way that counts the ticks, or reads the keys by itself
bool cc_rows_work()
{
#ifdef MODMEE_LOCAL_GARMENTS
    if (iu_waits())
        return true;
#endif
    return g_ccm.st || g_cc.cmp || g_slot_edit.n || finder_ui::box.active || g_su_reselect || g_ink_groups.focus || g_hc_keys.dirty ||
           g_cpad.a_at >= 0 || tb_busy() || !tb_capture_blocked() || g_ccui.view.import_id;
}
bool cc_rows_camera(const CcEv& e) { return e.type >= 20 && e.type <= 22; }  // turned with the mouse, or its wheel: no row changes
// The tick of an open menu that was asked for nothing: true - done, its rows stay as they are.
bool cc_rows_rest(const std::vector<CcEv>& evs, const CcPadHit& ph, bool front)
{
    if (!g_cfg.rows_once)
        return false;
    ++g_rows.ticks;
    const bool down = cc_rows_down(ph);
    // (F5 pressed in this very tick: its rows were built a moment ago, the keys are read in the next tick)
    const bool asked = down || (g_rows.held && g_rows.made != g_now) || cc_rows_work() ||
                       std::any_of(evs.begin(), evs.end(), [](const CcEv& e) { return !cc_rows_camera(e); });
    if (asked) {
        g_rows.held = down;
        return false;
    }
    su_load_tick();  // the curtain over a character who comes in lifts by its own clock
    if (!g_rows.rest(g_now, cc_rows_sign(), false, g_sup.sel >= 0 ? g_sup.rest + 0.3 : 0))
        return false;
    for (const CcEv& e : evs)
        if (e.matches_row(g_ccui.view)) {
            if (e.type == 20)
                cc_cam_turn(-e.f * 180.f, 0);
            else if (e.type == 21)
                cc_cam_turn(0, e.f * 90.f);
            else
                cc_cam_zoom(e.f);
        }
    if (front && ph.turn != 0)
        cc_cam_turn(-ph.turn * 140.f, 0);
    if (front && ph.zoom != 0)
        cc_cam_zoom(ph.zoom * 5.f);
    cc_auto_frame();
    cc_pick_hold_tick();
    return true;
}
