// Each independently fitted garment has one verified, clothing-only copy.
namespace garment_visual {
using H=vise::NativeHandle;
namespace av=imported::visual;
enum Phase { Idle, Spawning, Dress, Confirm, Following };
struct Layer {
    Phase phase=Idle;
    SpawnTask spawn{};
    av::View view{};
    WdPut request{};
    Item item{},base{};
    uint64_t model=0;
    double until=0,audit=0,seen=0;
    double checkOwner=0;
    unsigned poses=0,observed=0,samples=0;
    double quiet=0;
    bool posing=false;
    int depth=0;
    uintptr_t fitStore=0;
    struct Control { float value=0; unsigned attempts=0; };
    Control controls[std::size(CC_NAMES)]{};
    int lastMatched=-1;
    double nextFit=0;
} layers[WdOuter::limit];
bool active(){
    for(auto& a:layers)if(a.phase!=Idle)return true;
    return false;
}

bool ours(const Layer& layer) {
    const auto& v=layer.view;
    return v.copy.valid() && v.model && v.model!=v.source && v.model!=real_player_ptr() &&
           v.model!=g_subj.ptr && !bs_same(v.copy,real_player_ped()) && !bs_same(v.copy,v.player) &&
           exists(v.copy) && ped_ptr_by_handle(v.copy)==v.model && bs_same(entity_guid(v.model),v.copy) &&
           entity_model(v.copy)==layer.model && g_editor_peds.count(v.model);
}
void releaseOne(int i,const char* why) {
    auto& a=layers[i];
    if(a.phase==Idle)return;
    const auto v=a.view;
    g_wd_outer.rows[i].shown=0;
    if(a.posing)model_pose::clothes[i].stop();
    if(a.spawn.active && g_bs_tasks.size()<8)g_bs_tasks.push_back(a.spawn);
    if(!g_load_black&&!g_load_screen && v.load==g_load_over_gen){
        if(a.request.st && stream_current(a.request.coll,a.request.req))a.request.drop();
        if(ours(a)){
            bs_vis(v.copy,false);
            H child=v.copy;
            bool gone=false;
            if(bs_in_maker(v.owner,v.ownerKey)){
                if(v.linked)av::detach(v);
                gone=delete_ped_checked(child);
            }
            if(!gone && g_bs_orphans.size()<32)
                g_bs_orphans.push_back({v.copy,v.owner,g_now,v.ownerKey,0,false});
        }
    }
    if(v.model)g_editor_peds.erase(v.model);
    logf("fabric: released %08x (%s)",a.item.h,why);
    a={};
}
void release(const char* why){
    for(int i=0;i<WdOuter::limit;i++)releaseOne(i,why);
}
void fail(int i,const char* why) {
    g_wd_outer.failed=true;
    g_wd_outer.rows[i].shown=0;
    g_cc_note="The game could not draw the extra garment. The original stays on.";
    logf("fabric: unavailable item=%08x (%s)",g_wd_outer.rows[i].extra.h,why);
    release(why);
}
bool intact(const av::View& v) {
    if(!v.source || !v.player.valid() || !exists(v.player) || ped_ptr_by_handle(v.player)!=v.source ||
       !bs_same(entity_guid(v.source),v.player))return false;
    if(g_cc.open)
        return g_subj.on && !g_pe.on && !g_subj.cross && g_subj.ptr==v.source &&
               g_doll.ptr==v.source && g_editor_peds.count(v.source) && bs_same(v.player,g_subj.h);
    return !g_subj.on && v.source==real_player_ptr() && bs_same(v.player,real_player_ped()) &&
           story_model(g_who_played,v.source);
}
bool onlyPiece(const Layer& layer){
    const auto worn=capture(layer.view.copy);
    return worn.size()==1 && worn.front().h==layer.item.h && !wd_state_change(worn.front(),layer.item);
}
// The helper's garment uses the helper's own morph streams and entity
// height. Match the visible wearer, including changes made inside F5.
// Called only after validating the owner, link and single-piece outfit.
void syncFit(Layer& a){
    const auto& v=a.view;
    if(g_bs_sv || g_bs_sq || g_cc_busy || v.model==v.source || !v.linked)return;
    float size=0;
    if(hl_size_of(v.source,size) && std::isfinite(size) &&
       size>=CC_MIN_SIZE-1.001f && size<=CC_MAX_SIZE-.999f)
        frame_set(v.model,size);
    if(!g_shape_ok || g_now<a.nextFit)return;
    a.nextFit=g_now+.20;
    const auto src=store_of(v.source),dst=store_of(v.model);
    if(!src || !dst || src==dst || (g_cc.open && dst==store_of(real_player_ptr())))return;
    const auto from=dofs_of(src),to=dofs_of(dst);
    if(from.empty() || to.empty() || store_of(v.model)!=dst || store_of(v.source)!=src)return;
    if(a.fitStore!=dst){
        a.fitStore=dst;
        for(auto& c:a.controls)c={};
        a.lastMatched=-1;
    }
    const auto find=[](const auto& list,uint32_t id)->const Dof*{
        for(const auto& d:list)if(d.id==id && d.has && std::isfinite(d.value))return &d;
        return nullptr;
    };
    int matched=0,writes=0,held=0;
    for(size_t k=0;k<std::size(CC_NAMES);++k){
        const auto id=CC_NAMES[k].id;
        const auto* s=find(from,id);
        const auto* d=find(to,id);
        if(!s || !d || s->value<CC_MIN_CTL || s->value>CC_MAX_CTL)continue;
        ++matched;
        auto& c=a.controls[k];
        if(std::abs(c.value-s->value)>.0001f)c={s->value,0};
        if(std::abs(s->value-d->value)<=.0001f)continue;
        // Avoid a write loop when the game owns a control.
        if(c.attempts>=3){++held;continue;}
        set_param(dst,id,s->value);
        ++c.attempts;++writes;
    }
    if(a.lastMatched!=matched || writes)
        logf("fabric: fit %08x target=%s size=%.3f body=%d updated=%d held=%d",a.item.h,
             g_cc.open?"preview":"player",1.f+size,matched,writes,held);
    a.lastMatched=matched;
    if(!writes && matched && !g_cc.open)a.nextFit=g_now+1.;
}
// Account for focus and save stalls BEFORE the editor decides whether a
// pending pick timed out. A long gap may contain no script ticks at all.
struct ActiveClock {
    double last=0;
    bool paused=false;
    void advance(){
        const double gap=last && g_now>last ? g_now-last : 0.;
        last=g_now;
        if(!g_wd_outer.count){paused=false;return;}
        const bool hold=g_bs_sq || g_bs_sv || !imported::gameFront();
        if(hold || paused || gap>.50){

            if(g_wd_outer.until>=g_now-gap)g_wd_outer.until+=gap;
            for(auto& a:layers)if(a.phase!=Idle){
                a.seen+=gap;a.until+=gap;
                if(a.spawn.active)a.spawn.started+=gap;
                if(a.request.st)a.request.at+=gap;
                a.audit=a.checkOwner=0;
                if(!hold)logf("fabric: rechecking %08x after interruption",a.item.h);
            }
        }
        // During a game pause the editor still receives script ticks.
        // Suspend the pose deadline only when BOTH animation streams
        // stopped. Cap recovery for broken bindings. Keep maker expiry.
        else for(int i=0;i<WdOuter::limit;i++){
            auto& a=layers[i];
            if(!a.posing)continue;
            const auto& pose=model_pose::clothes[i];
            const unsigned samples=pose.captures.load();
            if(samples!=a.samples || pose.count.load()!=a.poses)a.quiet=0;
            else if(a.quiet<120){
                a.quiet+=gap;
                a.until+=gap;
                if(g_wd_outer.until>=g_now-gap && i==0)g_wd_outer.until+=gap;
            }
            a.samples=samples;
        }
        paused=hold;
    }
} clock;
// A live pose says nothing about what the player is wearing. Read the
// player on an ordinary script turn, even when the copy's owner is away.
// Only a real, previously confirmed player layer can yield the outfit.
bool ownerChanged(){
    if(g_cc.open || clock.paused)return false;
    for(auto& a:layers){
        if(a.phase!=Following || g_now<a.checkOwner || !intact(a.view))continue;
        if(bs_q(bsn::IS_ENTITY_DEAD,a.view.player)!=0){
            release("owner unavailable");
            return true;
        }
        const auto worn=capture(a.view.player);
        for(auto& b:layers)if(b.phase==Following && b.view.source==a.view.source){
            b.checkOwner=g_now+.12;
            if(b.view.load!=g_load_over_gen || b.view.lead!=g_cc_who)continue;
            if(contains(worn,b.base.h) && !contains(worn,b.item.h))continue;
            // No kit data can also mean a stream transition. Hide the
            // helper then, but only latch an actual wardrobe read.
            if(!worn.empty() && g_wd_outer.includes(b.item.h)){
                g_wd_yield={b.view.source,b.view.lead,b.view.load};
                g_game_layers.observe(b.view.lead,b.view.source,b.view.load,true);
                logf("fabric: standing down until next clothing choice, native base=%08x extra=%08x",b.base.h,b.item.h);
            }
            release("owner outfit changed");
            return true;
        }
        break;
    }
    return false;
}
// A program can send a one-off task on the same tick as the click.
// Require repeated turns on a specific thread before it owns a new layer.
struct MakerHistory {
    struct Entry { uintptr_t program=0; uint32_t key=0; double last=0; int hits=0; };
    Entry recent[16]{};
    bool ready(uintptr_t program,uint32_t key){
        if(!program || !key)return false;
        auto* oldest=&recent[0];
        for(auto& entry:recent){
            if(entry.program==program && entry.key==key){
                const double elapsed=g_now-entry.last;
                if(elapsed<0 || elapsed>.25)entry.hits=0;
                else if(elapsed<.006)return entry.hits>=3;
                entry.last=g_now;
                if(entry.hits<3)++entry.hits;
                return entry.hits>=3;
            }
            if(entry.last<oldest->last)oldest=&entry;
        }
        *oldest={program,key,g_now,1};
        return false;
    }
} makers;
void tickOne(int i,bool& started){
    auto& a=layers[i];
    auto& x=g_wd_outer.rows[i];
    auto& pose=model_pose::clothes[i];
    if(i>=g_wd_outer.count){releaseOne(i,"layer removed");return;}
    auto& v=a.view;
    if(a.phase!=Idle && (a.item!=x.extra || a.base!=x.base || a.depth!=x.depth ||
       v.source!=(g_cc.open?g_subj.ptr:real_player_ptr()))){
        releaseOne(i,"preview or player handoff");
        return;
    }
    if(clock.paused)return;
    // Animation callbacks already mirror the pose. Between audits, do no
    // native calls or skeleton reads. Never infer ownership from a timer.
    if(a.phase==Following){
        x.shown=v.source;
        if(g_now<a.audit)return;
    }
    if(a.phase!=Idle && !intact(v)){releaseOne(i,"source changed");return;}
    if(a.phase==Idle){
        // The editor can only run on the stand-in's owning thread. The
        // busiest script may be a different one for the entire visit.
        // spawn_ped still requires a live task token on this exact thread.
        if(started || g_now<a.audit || g_bs_sv || g_bs_sq || !imported::gameFront() ||
           (g_cc.open ? !g_subj.tick : !prog_frequent()) ||
           g_bs_tasks.size()>=6 || g_bs_orphans.size()>=30 ||
           !makers.ready(g_last_prog,cur_script_key(nullptr)))return;
        a.audit=g_now+.1;
        v.source=g_cc.open?g_subj.ptr:real_player_ptr();
        v.player=g_cc.open?g_subj.h:real_player_ped();
        v.lead=g_cc_who;v.load=g_load_over_gen;
        if(!intact(v) || !imported::allowed() || bs_q(bsn::IS_ENTITY_DEAD,v.player)!=0)return;
        // One program can have several script threads. Bind the whole
        // stack to a single maker so a sibling never depends on a less
        // frequent thread. Skip old actors awaiting preview handoff.
        for(const auto& earlier:layers){
            if(earlier.phase!=Idle && earlier.view.source==v.source &&
               !bs_in_maker(earlier.view.owner,earlier.view.ownerKey))return;
        }
        const auto worn=capture(v.player);
        if(!contains(worn,x.base.h) || contains(worn,x.extra.h))return;
        a.model=v.lead==PERSCHAR_JASON?CC_DOLL_JASON:CC_DOLL_MODEL;
        if(!model_loaded(a.model)){request_model(a.model);return;}
        auto pos=coords_of(v.player);
        if(!std::isfinite(pos.x+pos.y+pos.z)||(!pos.x&&!pos.y))return;
        pos.z-=2.f;
        const auto why=spawn_ped(a.model,pos,0.f,a.spawn);
        if(!why.empty()){
            if(!a.poses++)logf("fabric: waiting %08x (%s)",x.extra.h,why.c_str());
            a.audit=g_now+.35;return;
        }
        started=true;a.depth=x.depth;a.item=x.extra;a.base=x.base;a.until=g_now+4.;a.seen=g_now;
        a.phase=Spawning;v.owner=a.spawn.prog;v.ownerKey=a.spawn.key;
        bs_maker_note(v.owner,v.ownerKey);
        logf("fabric: waiting for clothing copy item=%08x target=%s maker=%u",a.item.h,g_cc.open?"preview":"player",v.ownerKey);
        return;
    }
    if(g_now>a.until && a.phase!=Following){
        logf("fabric: timed out %08x phase=%d posing=%d frames=%u",a.item.h,int(a.phase),int(a.posing),pose.count.load()-a.poses);
        fail(i,"load timeout");return;
    }
    if(!bs_in_maker(v.owner,v.ownerKey)){
        // A different thread gets no copy writes. An advancing pose
        // counter for this link is evidence the render callback is live.
        // A lost link with neither script nor poses still expires.
        if(a.phase==Following && a.posing){
            const auto frames=pose.count.load();
            if(frames!=a.observed){
                a.observed=frames;
                a.seen=g_now;
            }
        }
        if(g_now-a.seen>3.)fail(i,"owner absent during active gameplay");
        return;
    }
    a.seen=g_now;
    if(a.phase==Spawning){
        H h{};
        const int r=spawn_poll(a.spawn,h,10.);
        if(!r)return;
        if(r<0 || !h.valid() || !exists(h) || bs_same(h,real_player_ped()) || bs_same(h,v.player) ||
           entity_model(h)!=a.model){fail(i,"unverified copy");return;}
        const auto dest=ped_ptr_by_handle(h);
        if(!dest || dest==v.source || dest==real_player_ptr() || dest==g_subj.ptr || dest==g_doll.ptr ||
           (g_editor_peds.count(dest) && g_editor_peds.at(dest)<=0) ||
           !bs_same(entity_guid(dest),h)){fail(i,"copy identity");return;}
        v.copy=h;v.model=dest;g_editor_peds[dest]=0;
        bs_vis(h,false);
        ent_call(nat::FREEZE_ENTITY_POSITION,h,1);
        ent_call(nat::SET_ENTITY_INVINCIBLE,h,1);
        ent_call(nat::SET_ENTITY_COMPLETELY_DISABLE_COL,h,0,1);
        bs_col(h,false);
        if(!a.request.ask({a.item},nullptr)){fail(i,"item request refused");return;}
        a.phase=Dress;
        return;
    }
    if(!ours(a)){fail(i,"copy changed");return;}
    if(a.phase==Dress){
        int result=a.request.poll(v.copy);
        if(!result)return;
        if(result<0){fail(i,"dress rejected");return;}
        a.phase=Confirm;a.audit=g_now+.08;
        return;
    }
    if(g_now>=a.audit){
        a.audit=g_now+.20;
        if(!onlyPiece(a)){
            if(a.phase==Following)fail(i,"unexpected copy wardrobe");
            return;
        }
        if(g_cc.open || a.phase!=Following){
            const auto worn=capture(v.player);
            if(!contains(worn,x.base.h)||contains(worn,x.extra.h)||
               bs_q(bsn::IS_ENTITY_DEAD,v.player)!=0){
                releaseOne(i,"owner outfit changed");return;
            }
        }
        if(!imported::allowed()){a.until=g_now+1.;return;}
        if(!a.posing){
            // A freshly loaded core has no local handle to the pose
            // callback until it resolves the shared animation service.
            if(!site_ok(S_SKEL_UPDATE)||!site_ok(S_BONE_ID_TO_IDX)||
               !st_hook_install().empty()){fail(i,"pose service unavailable");return;}
            if(!av::moveCopy(v)||!av::linkCopy(v)){fail(i,"attachment refused");return;}
            v.linked=true;
            st_hook_attach();
            a.poses=pose.count.load();
            a.posing=true;
        }
        if(!av::attached(v)){fail(i,"attachment lost");return;}
        // Let the model publish a verified pose before changing its shape.
        if(a.phase==Following)syncFit(a);
    }
    if(!a.posing)return;
    if(!pose.sample(v.source,v.model,x.outer,x.depth)){
        if(a.phase==Following && g_now>=a.until)fail(i,"pose unavailable");
        return;
    }
    const auto now=pose.count.load();
    if(now!=a.poses){
        a.observed=a.poses=now;a.until=g_now+1.;
        if(a.phase==Confirm && onlyPiece(a) && av::attached(v)){
            bs_vis(v.copy,true);
            if(bs_q(bsn::IS_ENTITY_VISIBLE,v.copy)!=1){fail(i,"copy stayed hidden");return;}
            a.phase=Following;x.shown=v.source;syncFit(a);
            if(g_cc.open){g_wd_copy_next=0;g_cc_note="Layer fitted.";}
            logf("fabric: attached %08x over %08x target=%s, one garment, live pose thread=%u",a.item.h,a.base.h,g_cc.open?"preview":"player",v.ownerKey);
        }
    }else if(a.phase==Following && g_now>=a.until)fail(i,"pose interrupted");
}
void tick(){
    auto& x=g_wd_outer;
    const bool selected=g_stack_clothes && x.who==g_cc_who && x.who==g_who_played &&
                        x.load==g_load_over_gen && !x.failed && x.selected(g_wear);
    const bool yielded=selected && g_wd_yield.holds(real_player_ptr(),x.who,x.load) &&
                       !(g_cc.open && (wardrobe_edited(x.who) || su_tryon_on()));
    if(!selected || yielded || g_pe.on || g_wear_cross || in_load() || g_bs_on || g_game_cut ||
       g_bs.st!=BodySwap::Off || g_cc.cmp || importSwitch.busy() || av::live() ||
       g_subj.on!=g_cc.open || g_npc_browse){
        release("owner, mode or selection changed");
        if(x.load!=g_load_over_gen || x.who!=g_cc_who)x={};
        return;
    }
    if(ownerChanged())return;
    bool started=false;
    for(int i=0;i<WdOuter::limit && !x.failed;i++)tickOne(i,started);
}
}
