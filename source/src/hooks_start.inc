// ------------------------------------------------------------------------------------------------
// hooks_start.inc - every code place the start needs goes in with one hold of the game's threads
//
// Each write into the game's code stops all its other threads for a moment (35 to 65 ms with some 200 threads, five runs of
// 23 December). Up to 0.42.2 the start held the game three times one after the other (the dress gate, both places of the hair
// collision; the game still loads then), and the first F5 twice more in one picture (the camera: 110 to 144 ms). Here the
// places are planned first and written together. A place that does not go in, or that is not what this build expects, is left
// to its own installer, which runs right after this and says why, as before.
// early_hooks=1 (GUESS, not played, so off by itself): the two places of the camera go in here too, but only for players who have
// changed something in F5 before (their character's file is there): whoever does not use F5 gets nothing for it. Until F5 or the
// phone asks for a view, the callback leaves every picture as it is; that is also the state after the first F5 closed. It saves the
// first F5 one hold of 2.8 ms. The game test of 23 December had no saved character, so what it played is the way of 0.
// hooks_together=0: nothing is done here.
// ------------------------------------------------------------------------------------------------
bool hooks_f5_used()
{
    std::error_code ec;
    return std::filesystem::exists(cc_char_file_of(PERSCHAR_LUCIA), ec) || std::filesystem::exists(cc_char_file_of(PERSCHAR_JASON), ec);
}
void hooks_at_start()
{
    static bool done = false;
    if (done || !g_base || !g_cfg.hooks_together)
        return;
    done = true;
    enum { Gate, Capsules, Pieces, View, Turn, Count };
    StWrite w[Count];
    if (g_cfg.dress_gate && g_gt_sites && !gt_hook_plan(w[Gate]).empty())
        w[Gate].n = 0;
    if (site_ok(S_HAIR_CAP) || hh_hook_find("MODMEE_HAIR_HOOK", S_HAIR_CAP)) {
        if (!hh_hook_plan(g_hh_hook, S_HAIR_CAP, HH_PATCH_LEN, "MODMEE_HAIR_HOOK", w[Capsules]).empty())
            w[Capsules].n = 0;
        if (!hh_hook_plan(g_hh_hook2, S_HAIR_SPH, HH_PATCH_LEN2, "MODMEE_HAIR_HOOK2", w[Pieces]).empty())
            w[Pieces].n = 0;
    }
    const bool view = g_cfg.early_hooks && hooks_f5_used();
    if (view) {
        if (!cv_hook_plan(w[View]).empty())
            w[View].n = 0;
        else if (!cv_hook2_plan(w[Turn]).empty())
            w[Turn].n = 0;
    }
    size_t wanted = 0;
    for (const StWrite& one : w)
        wanted += one.n != 0;
    if (!wanted)
        return;  // an earlier core of this game run has them all in
    st_patch_all(w, Count, 3);
    if (w[Gate].n && w[Gate].result > 0)
        gt_hook_done(w[Gate]);
    if (w[Capsules].n && w[Capsules].result > 0)
        hh_hook_done(g_hh_hook, w[Capsules]);
    if (w[Pieces].n && w[Pieces].result > 0)
        hh_hook_done(g_hh_hook2, w[Pieces]);
    if (w[View].n && w[View].result > 0)
        cv_hook_done(w[View]);
    if (w[Turn].n && w[Turn].result > 0)
        cv_hook2_done(w[Turn]);
    if (view)
        logf("editor view: made ready at the start (F5 was used before): %s", w[View].result > 0 && w[Turn].result > 0 ? "yes" : "not both places - when F5 opens, as before");
}
