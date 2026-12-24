// Script thread resolves the two real actors. The pose callback only checks
// the published pool identity and slot map. It never calls a game native.
bool cf_current(const CfIdentity& k)
{
    uintptr_t pool=0;
    RawPool raw{};
    uint32_t state=0;
    return LeadScan::readPool(pool,raw) && pool==k.pool && raw.storage==k.storage &&
        raw.slots==k.slots && raw.stride==k.stride && k.index<raw.capacity &&
        rd(raw.slots+sizeof(state)*k.index,state) && state==k.state &&
        (state & raw.mask)==raw.mask && LeadScan::modelAt(k.actor)==k.model;
}
CfIdentity cf_key(uintptr_t p,vise::NativeHandle h,uint32_t who,bool story=true)
{
    CfIdentity k;
    RawPool raw{};
    if(!p || !h.valid() || !LeadScan::readPool(k.pool,raw) || p<raw.storage ||
        (p-raw.storage)%raw.stride || (p-raw.storage)/raw.stride>=raw.capacity) return {};
    k.actor=p;
    k.owner=who==PERSCHAR_JASON;
    k.load=g_load_over_gen;
    k.lo=h.lo;
    k.hi=h.hi;
    k.index=uint32_t((p-raw.storage)/raw.stride);
    k.storage=raw.storage;
    k.slots=raw.slots;
    k.stride=raw.stride;
    k.model=LeadScan::modelAt(p);
    k.current=cf_current;
    if(!rd(k.slots+sizeof(k.state)*k.index,k.state) || !cf_current(k) ||
       (story && !story_model(who,p)) || !bs_same(entity_guid(p),h) || !exists(h)) return {};
    return k;
}
CfIdentity cf_companion(uint32_t who,uintptr_t mine,vise::NativeHandle me)
{
    if(!g_lead_scan.ready || !g_cfg.shape || !g_gt_on || g_gt_test || g_gt_pend>=0 ||
       g_story_manual || g_story_editor_hide || shower_active(who) || wd_at_work()) return {};
    const auto model=who==PERSCHAR_JASON ? CC_DOLL_JASON : LeadScan::lucia;
    const auto actors=g_lead_scan.find(model,me);
    if(actors.size()!=1) return {};
    const auto [p,h]=actors.front();
    if(!p || p==mine || bs_same(me,h) || p==cc_doll_ptr() || p==g_doll_leaving ||
       p==g_tw_ptr || g_editor_peds.count(p) || wself_standin(p,h) || pg_listed(p) ||
       bs_is_body(h) || gt_who_of(p)!=who || !gt_ped_live(p)) return {};
    // A newly spawned duplicate may not yet be in the completed lead scan.
    // Count stock and alternate models together. Never guess between them.
    unsigned matches=0;
    bool found=false;
    visit_ped_pool([&](const RawPool&,size_t,uint32_t,uintptr_t actor,uint64_t m){
        if(m==model || (who==PERSCHAR_LUCIA && g_lucia_model && m==g_lucia_model)) {
            ++matches;
            if(actor==p && m==model) found=true;
        }
    });
    if(matches!=1 || !found) return {};
    return cf_key(p,h,who);
}
void cf_world_tick()
{
    if(g_bs_on || g_load_now || g_load_screen || g_hl_transition || g_game_cut ||
       g_pe.on || g_subj.cross || g_wear_cross || story_saving() || bs_game_switching()) {
        cf_pause();
        g_finish_allowed=false;
        g_cf_dirty=true;
        return;
    }
    if(g_subj.on || g_cc.open) {
        g_cf_tracks[1].enabled.store(false);
        g_cf_tracks[2].enabled.store(false);
        if(!g_subj.on || !g_subj.tick || !g_cc.open || !g_subj.ptr || g_subj.ptr!=cc_doll_ptr() ||
           g_subj.ptr==real_player_ptr()) {cf_pause();return;}
        if(!g_cf_tracks[0].enabled.load())g_cf_dirty=true;
        cf_tick();
        return;
    }
    if(!g_finish_allowed || !who_fresh() || player_ptr()!=real_player_ptr()) {
        cf_pause();g_finish_allowed=false;return;
    }
    const auto who=g_who_played==PERSCHAR_JASON ? PERSCHAR_LUCIA : PERSCHAR_JASON;
    const auto& mirror=cc_mirror(who);
    const bool needOther=mirror.proportions.scaled() || g_cf_tracks[1+(who==PERSCHAR_JASON)].live.load();
    if(!needOther && !cf_need() && !g_cf_tracks[1+(g_who_played==PERSCHAR_JASON)].live.load()) {
        cf_pause();
        return;
    }
    const auto me=real_player_ped();
    const auto mine=real_player_ptr();
    const auto player=cf_key(mine,me,g_who_played);
    if(!player.actor) { cf_pause();return; }
    CfIdentity other{};
    if(needOther && !mirror.retry && mirror.validFinish) other=cf_companion(who,mine,me);
    cf_frame(player,other,mirror.proportions,story_saving() || mine!=real_player_ptr() || !who_fresh());
}
// LinkoArts (fork): other players' bodies (edpeers.inc): the shape by the pose hook, wet skin and the walk by the game's
// own calls, said again twice a second for the wet skin (the game dries it) and once for the walk.
void ed_peers_tick()
{
    struct Told { vise::NativeHandle h; int wet = 0; uint32_t walk = 0; };
    static std::unordered_map<uintptr_t, Told> told;
    static double next = 0;
    static size_t said = 0;
    if (g_ed_peers.empty() && told.empty()) {
        for (auto& s : g_ed_shapes) if (s.t.live.load() || s.rear_of.load()) ed_shape_off(s);
        return;
    }
    if (g_load_now || g_load_screen) {
        for (auto& s : g_ed_shapes) ed_shape_off(s);
        told.clear();
        return;
    }
    size_t shaped = 0;
    for (const auto& e : g_ed_peers) {
        if (!e.shaped() || shaped >= std::size(g_ed_shapes) || !gt_ped_live(e.ped) || sk_model_of(e.ped) != e.model) continue;
        const auto key = cf_key(e.ped, entity_guid(e.ped), 0, false);
        if (key.actor) ed_shape_sync(g_ed_shapes[shaped++], key, e.shape, e.fit, e.rear);
    }
    for (size_t i = shaped; i < std::size(g_ed_shapes); ++i)
        if (g_ed_shapes[i].t.live.load() || g_ed_shapes[i].rear_of.load()) ed_shape_off(g_ed_shapes[i]);
    if (shaped != said) logf("other players: the shape of %zu bodies is theirs", said = shaped);
    if (g_now < next) return;
    next = g_now + 0.5;
    const auto native = [](uint64_t id, vise::NativeHandle h, const auto&... with) {
        vise::NativeCall nc{};
        nc.push_handle(h);
        (with(nc), ...);
        return call(id, nc);
    };
    for (auto it = told.begin(); it != told.end();) {
        const EdPeer* e = ed_peer(it->first);
        if (e && gt_ped_live(e->ped) && same_h(entity_guid(e->ped), it->second.h)) { ++it; continue; }
        if (gt_ped_live(it->first) && same_h(entity_guid(it->first), it->second.h)) {  // no longer named: the game's own
            if (it->second.wet) native(0x255BC181638DF889ULL, it->second.h);
            if (it->second.walk) walk::clear_style(it->second.h);
        }
        it = told.erase(it);
    }
    for (const auto& e : g_ed_peers) {
        const bool known = told.count(e.ped) != 0;
        if ((!e.wet && !e.walk && !known) || !gt_ped_live(e.ped) || sk_model_of(e.ped) != e.model) continue;
        const auto h = entity_guid(e.ped);
        if (!h.valid() || !exists(h)) continue;
        Told& t = told[e.ped];
        t.h = h;
        if (e.wet) native(0x8F175D3406300A44ULL, h, [&](vise::NativeCall& nc) { nc.push_f32(static_cast<float>(e.wet) / 100.f); });
        else if (t.wet) native(0x255BC181638DF889ULL, h);
        if (e.walk && e.walk != t.walk) walk::set_style(h, e.walk);
        else if (!e.walk && t.walk) walk::clear_style(h);
        if (t.wet != e.wet || t.walk != e.walk) logf("other players: wet %d, walk %08x on a body", e.wet, e.walk);
        t.wet = e.wet, t.walk = e.walk;
        if (!t.wet && !t.walk) told.erase(e.ped);
    }
}
