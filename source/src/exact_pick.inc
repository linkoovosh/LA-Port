// A person chosen in the world is an instance. Keep the previous look live
// until an adult, settled read from that same instance is ready to hand off.
struct LivePick {
    vise::NativeHandle donor{}, recipient{};
    uintptr_t ptr=0, actor=0;
    uint64_t model=0;
    uint32_t who=0, kit=0, load=0;
    bool editor=false, preview=false;
    double since=0, at=0, next=0;
    std::vector<Item> worn;
} g_live_pick;
void live_cancel() { g_live_pick = {}; }
void live_retry()
{
    live_cancel();
    g_cc_note = "Could not confirm that person. Stand beside them and try again.";
}
bool live_ready(uint32_t who)
{
    if (!who_fresh() || g_who_played!=who || g_pe.on || hv_on() || ol_busy() ||
        g_bc_want.load()!=-1 || g_src_force || g_stage!=Stage::Ready) return false;
    return who!=OL_JASON || (g_ol.who==who && !(g_ol.ours && g_ol.src.valid()));
}
void live_begin(bool jason, bool editor)
{
    live_cancel();
    if (jason) ol_stop_replay();
    LivePick r;
    r.who=jason ? OL_JASON : PERSCHAR_LUCIA;
    r.editor=editor;
    r.preview=g_subj.on;
    r.since=g_subj.since;
    r.actor=player_ptr();
    r.recipient=player_ped();
    r.load=g_load_over_gen;
    if (!live_ready(r.who) || (editor && g_cc_who!=r.who) || !r.actor ||
        !r.recipient.valid() || !exists(r.recipient)) return live_retry();
    float distance=0;
    g_near_skip={real_player_ptr(),cc_doll_ptr(),r.actor};
    g_near_skip_model=0xFBF1DAE41545B75Dull;
    const bool found=nearest_person(r.recipient,r.ptr,r.donor,r.model,distance);
    g_near_skip.clear();
    g_near_skip_model=0;
    if (!found || !r.ptr || !r.donor.valid() || ped_ptr_of(r.donor,r.model)!=r.ptr) return live_retry();
    r.worn=capture(r.donor);
    std::string why;
    if (!src_adult(r.worn,r.ptr,r.model,why)) {
        g_cc_note="Adults only. Stand beside an adult and try again.";
        return;
    }
    r.kit=equipped_outfit(r.donor);
    r.at=g_now;
    r.next=g_now+0.3;
    g_live_pick=std::move(r);
    g_cc_note="Checking the selected person.";
}
void live_tick()
{
    auto& r=g_live_pick;
    if (!r.donor.valid()) return;
    const auto me=player_ped();
    if (g_now-r.at>3 || g_now<r.at || !live_ready(r.who) || r.load!=g_load_over_gen ||
        r.preview!=g_subj.on || r.since!=g_subj.since || player_ptr()!=r.actor ||
        me.lo!=r.recipient.lo || me.hi!=r.recipient.hi || !exists(me) ||
        (r.editor && (!g_cc.open || g_cc_who!=r.who))) return live_retry();
    if (g_now<r.next) return;
    r.next=g_now+0.12;
    const auto same=[&]{return exists(r.donor) && ped_ptr_of(r.donor,r.model)==r.ptr &&
                               equipped_outfit(r.donor)==r.kit && capture(r.donor)==r.worn;};
    if (!same()) return live_retry();
    auto dofs=read_body(r.ptr);
    if (dofs.empty()) return;  // never reuse this model's earlier body controls
    uint32_t hold=coll_new();
    const auto stop=[&]{ol_drop(hold);live_retry();};
    if (!coll_valid(hold) || !coll_capture_appearance(hold,r.donor)) return stop();
    auto all=coll_items(hold);
    if (all.empty()) return stop();
    for (const auto& i:r.worn) {
        if (contains(all,i.h)) {
            if (std::find(all.begin(),all.end(),i)==all.end()) return stop();
        } else {
            if (!coll_insert(hold,i.h,i.v)) return stop();
            all.push_back(i);
        }
    }
    std::string why;
    const bool jason=r.who==OL_JASON;
    if (all.size()<3 || !src_adult(all,r.ptr,r.model,why)) return stop();
    auto pieces=jason ? ol_pieces(all,r.model) : all;
    if (pieces.size()<3) return stop();
    if (!jason) complete_look_legs(r.model,pieces);
    PersonRead read{r.model,src_stature(r.ptr),frame_of(r.ptr),all,dofs,true,r.kit};
    if (!same() || !internal_request(hold)) return stop();
    // No more donor or model-only reads from this point. A new pick or
    // editor transition before this line has changed no persisted state.
    const auto kit=r.kit;
    const bool editor=r.editor;
    live_cancel();
    if (editor) lc_arm(-2);
    if (jason) {
        ol_ask(1,read.model,"");
        auto& o=g_ol;
        if (o.st!=OlState::Find || o.model!=read.model) {lc_cancel();return stop();}
        o.pin_clothes(all);
        o.items=pieces;
        o.kit=kit;
        o.dofs=dofs;
        o.merged.clear();
        ol_drop(o.hold);
        o.hold=hold;
        o.hold_id=coll_request_id(hold);
        o.st=OlState::Hold;
    } else {
        full_target(PERSCHAR_LUCIA,read.model);
        g_bc_head_next=0;
        if (g_cfg.head_model) ini_set("head_model","0");
        if (!g_cfg.picked || !g_cfg.picked_seen) ini_set("picked","1");
        if (!g_cfg.enabled) ini_set("enabled","1");
        char hex[24];
        snprintf(hex,sizeof hex,"%08x",kit);
        ini_set("source_kit",hex);
        snprintf(hex,sizeof hex,"%016llx",(unsigned long long)read.model);
        ini_set("source_model",read.model==DEFAULT_SOURCE_MODEL ? "0" : hex);
        load_cfg(true);
        if (!g_cfg.enabled || g_cfg.head_model || g_cfg.src_model!=read.model) {lc_cancel();return stop();}
        source_reset();
        g_src_items=pieces;
        src_head_from(pieces);
        g_src_dofs=dofs;
        g_src_frame=read.frame;
        g_shape_tried=true;
        g_capture_done=g_cfg.capture_shape;
        g_hold=hold;
        // The model alone is not enough: the game gives this person's pieces only while the outfit they come from is in
        // memory. Asked for with it (source_kit above), as after a restart. (0.41.2 asked for the model only: once the
        // person had walked off her head and hair were refused, for up to 85 s at a time in a player's log.)
        wait_model_step();
        save_shape();
        look_save();
        g_stage=Stage::Ready;
        g_next=g_now;
    }
    if (editor && body_preset::saved.body) { body_preset::select({}); cc_touch(); }
    person_save(read);
    g_cc_note="Selected person read.";
}
