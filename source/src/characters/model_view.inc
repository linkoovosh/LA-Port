// Visual-only mode. The original player keeps control, inventory and vehicle seats.
namespace visual {
struct View {
    H player{},copy{};
    uintptr_t source=0,model=0,owner=0;
    uint32_t ownerKey=0,load=0,lead=0;
    bool hidden=false,linked=false,triedLinkedShow=false;
    unsigned moves=0;uint64_t lastMove=0,worstGap=0;
    int inventory=-1;
    uint64_t start=0,seen=0,refresh=0,audit=0,poseAt=0,hideAt=0;
    unsigned frames=0;
    uint64_t revealUntil=0;
    H held{},priorHidden{};
    uint64_t propAt=0;
    unsigned propShows=0;
} view;
bool live(){return view.model!=0;}
int inventoryOf(H h){
    vise::NativeCall nc{};nc.push_handle(h);
    return call(0x5C09919CEC2DCB5DULL,nc)?nc.return_i32():-1;
}
int seat(H me){
    if(bs_q(bsn::IS_PED_IN_ANY_VEHICLE,me)!=1)return 0;
    vise::NativeCall n{};n.push_handle(me);
    if(!call(bsn::GET_VEHICLE_PED_IS_USING,n))return -1;
    auto v=n.return_handle();
    if(!v.valid()||!exists(v))return -1;
    vise::NativeCall s{};s.push_handle(v);s.push_i32(-1);
    if(!call(bsn::GET_PED_IN_VEHICLE_SEAT,s))return -1;
    return bs_same(s.return_handle(),me)?1:2;
}
bool original(const View& v){
    return v.source && v.player.valid() && exists(v.player) && gt_ped_live(v.source) &&
           bs_same(entity_guid(v.source),v.player)&&story_model(v.lead,v.source);
}
bool ours(const View& v){
    return v.model && v.source!=v.model && v.copy.valid() && !bs_same(real_player_ped(),v.copy) &&
           real_player_ptr()!=v.model && exists(v.copy) && gt_ped_live(v.model) &&
           bs_same(entity_guid(v.model),v.copy) && entity_model(v.copy)==CC_DOLL_MODEL;
}
// The preview's script owns a single visibility request. Alpha = 0 did
// not remove the player's rendered clothing. Leave alpha entirely alone.
constexpr uint8_t hiddenBit=1u<<3;
bool visibility(H h,bool visible){
    vise::NativeCall n{};n.push_handle(h);n.push_bool(visible);
    return call(bsn::SET_ENTITY_VISIBLE,n);
}
// A visibility change on the parent can hide an existing attached draw object.
// Only restore the current visual. Never spawn a duplicate or change loadout.
H heldObject(const View& v){
    if(bs_q(bsn::IS_PED_IN_ANY_VEHICLE,v.player)!=0||!bs_armed(v.player))return {};
    vise::NativeCall q{};q.push_handle(v.player);q.push_i32(0);
    if(!call(0x650F4A03C4C6F56CULL,q))return {};
    auto prop=q.return_handle();
    if(!prop.valid()||bs_same(prop,v.copy)||bs_same(prop,v.player)||!exists(prop)||
       bs_q(0x5C8A0210F5D85AB9ULL,prop)!=1)return {};
    vise::NativeCall parent{};parent.push_handle(prop);parent.push_handle(v.player);
    return call(0x6B68FAC1EAB5C3ADULL,parent)&&parent.return_bool()?prop:H{};
}
void showHeld(View& v,uint64_t now){
    if(!v.hidden||now<v.propAt||!gameFront())return;
    v.propAt=now+125;
    auto prop=heldObject(v);
    if(!prop.valid()){v.held={};v.propShows=0;return;}
    if(!v.held.valid()||!bs_same(prop,v.held)){
        v.held=prop;v.propShows=0;
        logf("MODEL held object attached visible=%d",bs_q(bsn::IS_ENTITY_VISIBLE,prop));
    }
    if((v.priorHidden.valid()&&bs_same(v.priorHidden,prop))||v.propShows>=2||
       bs_q(bsn::IS_ENTITY_VISIBLE,prop)!=0||bs_q(bsn::IS_ENTITY_VISIBLE,v.player)!=0||
       bs_q(bsn::IS_ENTITY_VISIBLE,v.copy)!=1||!g_editor_peds.count(v.model)||
       !(bs_lists_of(v.player,v.ownerKey)&hiddenBit)||!bs_same(prop,heldObject(v)))return;
    ++v.propShows;
    const bool sent=visibility(prop,true);
    logf("MODEL held object reveal=%d visible=%d",int(sent),bs_q(bsn::IS_ENTITY_VISIBLE,prop));
}
void restore(const View& v){
    if(!v.hidden||!original(v))return;
    if(bs_in_maker(v.owner,v.ownerKey))visibility(v.player,true);
    // F5 can arrive in a different script. Release only our own hide,
    // never collision, freeze, invincibility or another script's request.
    if(bs_lists_of(v.player,v.ownerKey)&hiddenBit)
        bs_untake(v.player,v.ownerKey,uint8_t(~hiddenBit));
    logf("MODEL return player visible=%d alpha=%d hold=%d",bs_q(bsn::IS_ENTITY_VISIBLE,v.player),
         story_alpha(v.player),int(bs_lists_of(v.player,v.ownerKey)&hiddenBit));
}
bool attached(const View& v){
    vise::NativeCall n{};n.push_handle(v.copy);n.push_handle(v.player);
    return call(0x6B68FAC1EAB5C3ADULL,n)&&n.return_bool();
}
void detach(const View& v){
    vise::NativeCall n{};n.push_handle(v.copy);n.push_bool(false);n.push_bool(false);
    call(0x4071352C9B321629ULL,n);
    ent_call(nat::FREEZE_ENTITY_POSITION,v.copy,1);
}
bool linkCopy(const View& v){
    // Child only. Entity root (-1), no bone transform, no collision.
    // Zero offsets in the VISE 14-cell layout. The game composes the root
    // with the parent's movement every frame, including during car entry.
    ent_call(nat::FREEZE_ENTITY_POSITION,v.copy,0);
    vise::NativeCall n{};n.push_handle(v.copy);n.push_handle(v.player);
    n.push_i32(-1);n.push_vec3(vise::Vec3{});n.push_vec3(vise::Vec3{});
    n.push_bool(false);n.push_bool(false);n.push_bool(false);n.push_bool(true);n.push_i32(2);
    if(call(0x54F86920946442C7ULL,n)&&attached(v))return true;
    detach(v);
    return false;
}
void leave(const char* why){
    if(!live())return;
    model_pose::stop();
    reset_model_mesh();
    outfits::clear();
    auto v=view;view={};
    if(!g_load_black && !g_load_screen){
        restore(v);
        if(ours(v)){
            if(v.linked&&bs_in_maker(v.owner,v.ownerKey))detach(v);
            bs_vis(v.copy,false);
            H h=v.copy;
            if(!bs_in_maker(v.owner,v.ownerKey)||!delete_ped_checked(h)){
                if(g_bs_orphans.size()<32)g_bs_orphans.push_back({v.copy,v.owner,g_now,v.ownerKey,0,false});
            }
        }
    }
    g_editor_peds.erase(v.model);
    if(marked==v.model)marked=0;
    g_bs.quiet_until=g_now+2.;
    logf("MODEL end reason=%s pose=%u rejects=%u",why,model_pose::count.load(),model_pose::faults.load());
}
bool moveCopy(const View& v){
    // Initial placement, or fallback if the engine declines the link.
    auto p=coords_of(v.player);
    if(!std::isfinite(p.x+p.y+p.z)||(!p.x&&!p.y))return false;
    vise::NativeCall read{};read.push_handle(v.player);read.push_i32(2);
    if(!call(0x3CD34B701F635079ULL,read))return false;
    auto rot=read.return_vec3();
    if(!std::isfinite(rot.x+rot.y+rot.z))return false;
    vise::NativeCall at{},turn{};
    at.push_handle(v.copy);at.push_vec3(p);at.push_bool(false);at.push_bool(false);at.push_bool(false);
    turn.push_handle(v.copy);turn.push_vec3(rot);turn.push_i32(2);turn.push_bool(false);
    return call(bsn::SET_ENTITY_COORDS_NO_OFFSET,at)&&call(0x0121BBE16337CEB2ULL,turn);
}
bool begin(H me,H copy,uintptr_t actor,uintptr_t prog,uint32_t key){
    if(live()||bs_same(me,copy)||story_alpha(me)!=255||bs_q(bsn::IS_ENTITY_VISIBLE,me)!=1||
       !site_ok(S_SKEL_UPDATE)||!site_ok(S_BONE_ID_TO_IDX))return false;
    auto now=GetTickCount64();
    View v;v.lead=g_who_played;v.player=me;v.copy=copy;v.source=real_player_ptr();v.model=actor;
    v.owner=prog;v.ownerKey=key;v.load=g_load_over_gen;
    v.inventory=inventoryOf(me);v.start=v.seen=v.poseAt=now;
    if(!original(v)||!ours(v)||!bs_in_maker(prog,key))return false;
    model_pose::stop();model_pose::interpolated=0;model_pose::captures=0;model_pose::repeats=0;model_pose::fallbacks=0;
    model_pose::count=0;model_pose::faults=0;
    if(!st_hook_install().empty()){
        model_pose::stop();logf("MODEL pose unavailable");return false;
    }
    // Some frames do not have the full animation map yet. The visual actor
    // is still under our control. Keep the player visible until valid poses arrive.
    if(!model_pose::sample(v.source,v.model))logf("MODEL waiting for rig");
    st_hook_attach();
    bs_col(copy,false);
    if(!moveCopy(v)){
        model_pose::stop();logf("MODEL position unavailable");return false;
    }
    v.linked=linkCopy(v);
    logf("MODEL root linked=%d",int(v.linked));
    view=v;
    // The preview releases its temporary mark when the character module
    // reports delivery. Transfer that mark now, and retire it only in leave().
    if(marked==actor)marked=0;
    g_editor_peds[actor]=0;
    bs_maker_note(prog,key);
    logf("MODEL begin player=%llx visual=%llx kit=%08x inventory=%d owner=%u",v.source,v.model,importedKit,v.inventory,key);
    return true;
}
bool tick(bool managed=false){
    if(!live())return false;
    View& v=view;
    auto now=GetTickCount64();
    if(g_load_black||g_load_screen){
        model_pose::stop();
        return true;
    }
    const bool key=!managed&&gameFront()&&cc_key(g_cfg.editor_vk,g_story_key,false);
    if(key||in_load()||v.load!=g_load_over_gen||g_bs.st!=BodySwap::Off||g_cc.open||g_subj.on||
       !bs_same(real_player_ped(),v.player)||real_player_ptr()!=v.source||!original(v)||!ours(v)||
       bs_native_switching()||bs_ask(bsn::IS_CUTSCENE_PLAYING)||bs_q(bsn::IS_ENTITY_DEAD,v.player)!=0){
        const auto lead=v.lead;
        leave(key?"F5":"player or scene changed");
        if(key&&!in_load())g_story_open={g_now+2.,g_load_over_gen,lead,g_cfg.editor_vk};
        return true;
    }
    g_bs.quiet_until=g_now+2.;
    // Pause menu and focus changes can suspend animation callbacks.
    // Give the resumed model a normal window to produce new frames.
    if(now-v.seen>4000){v.poseAt=now;v.seen=now;}
    if(!gameFront() && v.hidden)v.poseAt=now;
    if(!bs_in_maker(v.owner,v.ownerKey)){
        if(now-v.seen>3000)leave("visual script stopped");
        return true;
    }
    v.seen=now;
    if(now<v.refresh)return true;
    v.refresh=now+5;
    unsigned hits=model_pose::count.load();
    if(hits!=v.frames){v.poseAt=now;v.frames=hits;}
    if(!v.linked){
        if(!moveCopy(v)){leave("position unavailable");return true;}
        if(v.lastMove && now-v.lastMove>v.worstGap)v.worstGap=now-v.lastMove;
        v.lastMove=now;++v.moves;
    }
    if(!model_pose::sample(v.source,v.model)||now-v.poseAt>2000){
        if(now-v.poseAt>2000)leave("pose timed out");
        return true;
    }
    if(!v.hidden && hits>=2){
        if(!original(v)||story_alpha(v.player)!=255||bs_q(bsn::IS_ENTITY_VISIBLE,v.player)!=1||
           !v.ownerKey||!vis_part(v.source)||(bs_lists_of(v.player,v.ownerKey)&hiddenBit)){
            leave("visibility unavailable");return true;
        }
        const H prior=heldObject(v);
        if(prior.valid()&&bs_q(bsn::IS_ENTITY_VISIBLE,prior)!=1)v.priorHidden=prior;
        v.hidden=true;v.hideAt=now;
        if(!visibility(v.player,false)){leave("hide unavailable");return true;}
        v.audit=now;
    }
    if(!outfits::tick(now)){leave("model outfit changed");return true;}
    if(now>=v.audit){
        v.audit=now+700;
        const auto worn=capture(v.copy);
        const bool dressed=outfits::matches(worn);
        int inv=inventoryOf(v.player),a=story_alpha(v.player),driver=seat(v.player);
        int vis=bs_q(bsn::IS_ENTITY_VISIBLE,v.player),shown=bs_q(bsn::IS_ENTITY_VISIBLE,v.copy);
        const auto p=coords_of(v.player),q=coords_of(v.copy);
        float drift=std::abs(q.x-p.x)+std::abs(q.y-p.y)+std::abs(q.z-p.z);
        const bool paired=v.linked&&attached(v);
        logf("MODEL player=%llx pose=%u misses=%u alpha=%d invSame=%d seat=%d drift=%.3f count=%zu kit=%08x visible=%d copy=%d link=%d src=%u repeat=%u fallback=%u roots=%u maxGapMs=%llu blended=%u",v.source,hits,
             model_pose::faults.load(),a,v.inventory!=-1&&v.inventory==inv,driver,drift,worn.size(),worn.empty()?0:worn[0].h,
             vis,shown,int(paired),model_pose::captures.load(),model_pose::repeats.load(),model_pose::fallbacks.load(),v.moves,(unsigned long long)v.worstGap,model_pose::interpolated.load());
        v.moves=0;v.worstGap=0;
        // In some builds hiding the parent also hides the child. Give the
        // owned child one chance to stay attached for render-rate movement.
        if(paired && !v.triedLinkedShow && shown==0 && vis==0 && v.hidden &&
           drift<=1.5f && g_editor_peds.count(v.model) && dressed && ours(v)){
            v.triedLinkedShow=true;
            bs_vis(v.copy,true);
            v.audit=now+48;
            logf("MODEL requested visibility while linked");
            return true;
        }
        if(v.linked&&(!paired||shown==0||drift>1.5f)){
            detach(v);v.linked=false;
            if(!moveCopy(v)){leave("position unavailable");return true;}
            // Some hosts propagate the hidden parent to the attached copy.
            // Request visibility once on our detached, verified model only.
            if(shown==0 && v.hidden && vis==0 && g_editor_peds.count(v.model) &&
               dressed &&
               !attached(v) && ours(v)) {
                bs_vis(v.copy,true);
                v.revealUntil=now+320;
                logf("MODEL requested visibility after detach");
            }
            logf("MODEL root fallback");
            shown=bs_q(bsn::IS_ENTITY_VISIBLE,v.copy);
            const auto at=coords_of(v.copy);
            drift=std::abs(at.x-p.x)+std::abs(at.y-p.y)+std::abs(at.z-p.z);
        }
        const bool settling=shown==0 && v.revealUntil && now<v.revealUntil;
        if(!g_editor_peds.count(v.model)||!dressed||
           !std::isfinite(drift)||drift>1.5f||(!settling && shown!=1)||
           (v.hidden&&now-v.hideAt>650&&vis!=0)){
            leave("model check failed");return true;
        }
        if(settling)v.audit=now+25;
        else v.revealUntil=0;
    }
    showHeld(v,now);
    return true;
}
}
