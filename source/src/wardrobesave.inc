// A deliberate F5 action, never run at startup, on hover or on an autosave.
// Only the ten player-defined outfits enumerated by the wardrobe and the
// appearance director. Story, activity, hidden and active records are excluded.
namespace gtaward {
using Items=std::vector<Item>;
constexpr uint32_t keys[]={
    0x563e915a,0x6d89bedc,0x880274e1,0x9c0b9d3b,0x9dc7a0b3,
    0xb8a05664,0xca6379ea,0xe251a9c6,0xfd375f91,0xfefd631d
};
constexpr uint32_t title=0xcbe62f7c, absent=0xffffffff;
struct Slot {
    uint32_t handle=absent,label=0,number=0;
    Items items;
    bool empty()const{return !label&&!number&&items.empty();}
    bool operator==(const Slot& s) const {
        return handle==s.handle && label==s.label && number==s.number && wd_exact_same(items,s.items);
    }
};
struct Book {
    uint32_t who=0,load=0,gen=0,active=0,other=0;
    uintptr_t real=0,copy=0;
    std::array<Slot,std::size(keys)> slots;
    uint32_t activeHandle=absent;
    Items activeItems, clothes;
    // Collections can be enumerated in different orders. Preserve the order
    // of the confirmed list for staging, and compare every ID and variant.
    bool sameOwner(const Book& b) const {
        return who==b.who && load==b.load && gen==b.gen && active==b.active && other==b.other &&
               real==b.real && copy==b.copy && activeHandle==b.activeHandle &&
               wd_exact_same(activeItems,b.activeItems) && wd_exact_same(clothes,b.clothes);
    }
    bool operator==(const Book& b) const { return sameOwner(b) && slots==b.slots; }
};
struct Destination {
    int slot=-1;
    uint32_t number=0;
    bool duplicate=false;
};
Destination pick(const Book& b){
    Destination p;
    std::array<bool,std::size(keys)+1> used{};
    for(int i=0;i<int(std::size(keys));++i){
        const auto& s=b.slots[i];
        if(s.label==title && s.number<used.size())used[s.number]=true;
        if(!s.items.empty()&&wd_exact_same(s.items,b.clothes))p.duplicate=true;
        if(keys[i]==b.active||keys[i]==b.other||!s.empty())continue;
        bool alias=false;
        for(int k=0;k<int(std::size(keys));++k)
            if(k!=i&&s.handle!=absent&&b.slots[k].handle==s.handle)alias=true;
        if(!alias && p.slot<0)p.slot=i;
    }
    while(p.number<used.size()&&used[p.number])++p.number;
    return p;
}
struct Pending {
    double at=0;
    int id=0;
    Book proposed;
} pending;
bool uncertain=false;
int serial=0;
void cancel(){if(pending.id)pending={};}
bool safeSlot(const Book& b,int slot){
    return slot>=0&&slot<int(std::size(keys))&&keys[slot]!=b.active&&keys[slot]!=b.other&&b.slots[slot].empty();
}
bool unchanged(const Book& a,const Book& b,int slot){
    if(!a.sameOwner(b))return false;
    for(int i=0;i<int(std::size(keys));++i)
        if(i!=slot&&a.slots[i]!=b.slots[i])return false;
    return true;
}
bool editorOwner(){
    return g_cc.open && g_cc.page==P_OUTFITS && !g_cc.cmp && !g_pe.on &&
        (g_cc_who==PERSCHAR_JASON || g_cc_who==PERSCHAR_LUCIA) && g_cc_who==g_who_played &&
        !g_wear_cross && !g_subj.cross && !g_npc_browse && !importedBody && !importSwitch.busy();
}
void row(CcView& v){
    if(!editorOwner()){cancel();return;}
    if(uncertain){cc_row(v,4,"Check your GTA wardrobe. Another save is blocked after an unverified write.");return;}
    if(pending.id && (g_now<pending.at||g_now-pending.at>=6 || pending.proposed.copy!=g_doll.ptr ||
       pending.proposed.gen!=g_wd_gen||pending.proposed.who!=g_cc_who||pending.proposed.load!=g_load_over_gen))cancel();
    const std::string who=g_cc_who==PERSCHAR_JASON?"Jason":"Lucia";
    cc_row(v,2,"GTA WARDROBE");
    if(!pending.id){
        cc_row(v,0,"Save to GTA wardrobe",Check,0,who+" / Check free slot");
        cc_row(v,4,"Add the current clothes and accessories to a free slot. Existing outfits stay untouched.");
    }else{
        cc_row(v,0,"Confirm GTA wardrobe save",Confirm,pending.id,who+" / slot "+std::to_string(1+pick(pending.proposed).slot)+" / "+std::to_string(pending.proposed.clothes.size())+" items");
        cc_row(v,4,"Confirm within 6 seconds. Changing the outfit cancels. Custom dyes and body edits stay in Modmee.");
    }
}
// The game owns every slot handle. Read errors cannot be treated as empty.
bool read32(uint64_t fn,uint32_t who,uint32_t key,uint32_t& result){
    vise::NativeCall nc{};
    nc.push_u32(who);nc.push_u32(key);
    if(!call(fn,nc))return false;
    result=static_cast<uint32_t>(nc.return_u64());
    return true;
}
bool slotRead(uint32_t who,uint32_t key,Slot& s){
    if(!read32(0x0e21c2761d0fb0ebULL,who,key,s.handle)||
       !read32(0xd8fb6fbc27a4da76ULL,who,key,s.label)||
       !read32(0x0acc0aa2a49b0abfULL,who,key,s.number))return false;
    if(s.handle==absent)return true;
    if(!coll_valid(s.handle))return false;
    bool ok=false;
    s.items=coll_items(s.handle,&ok);
    return ok;
}
bool refuseSave(const std::string& why){
    g_cc_note=why;
    logf("GTA wardrobe check: %s",why.c_str());
    return false;
}
bool safeContext(){
    if(!editorOwner() || !wd_played_copy(g_doll) || g_subj.who!=g_cc_who ||
       g_doll.st!=CcDoll::On || !g_doll.want || g_doll.want_who!=g_cc_who ||
       g_doll.mir || g_doll.veiled || !subj_body_ready())
        return refuseSave("Open F5 on the played story character and wait for the copy to appear.");
    const int expected=g_cc_who==PERSCHAR_JASON?2:1;
    if(wd_body_sex()!=expected || wd_clothing_body()!=expected || orig_due_for(g_cc_who))
        return refuseSave("Restore the story character's own body before saving a GTA outfit.");
    if(g_wd_outer.count || garment_visual::active() || g_solo_preview)
        return refuseSave("Choose Classic clothing fit to save just the in-game pieces.");
    if(g_bs_on || g_load_now || g_load_screen || g_game_cut || g_gt_test || g_story_manual ||
       g_hl_transition || bs_game_switching() || ol_busy() || full_pending(g_cc_who) || shower_active(g_cc_who))
        return refuseSave("Finish the scene, activity or character change first.");
    if(!g_wd_slots_done || !wd_kits_ready() || !g_pool_ok || g_wd_kind_slots.empty())
        return refuseSave("Wardrobe catalogue unavailable. Wait for it to finish loading.");
    if(su_tryon_on() || g_wd_bake_saved || g_wd_fitting.current() || wd_copy_asking() ||
       wd_awaiting_read() || g_wd_copy_gen!=g_wd_gen)
        return refuseSave("Keep or cancel the preview and wait for dressing to finish.");
    const auto me=real_player_ped();
    const auto ptr=real_player_ptr();
    if(!ptr || ptr==g_doll.ptr || !me.valid() || !exists(me) || !exists(g_doll.h) ||
       bs_same(me,g_doll.h) || played_character()!=g_cc_who || !story_model(g_cc_who,ptr))
        return refuseSave("Could not verify the player and F5 copy. Reopen F5 on the played character.");
    vise::NativeCall saving{},queued{};
    if(!call(bsn::IS_SAVE_IN_PROGRESS,saving) || !call(bsn::IS_AUTOSAVE_QUEUED,queued))
        return refuseSave("Could not check GTA save status. Try again in story mode.");
    if(story_saving() || saving.return_bool() || queued.return_bool())
        return refuseSave("Wait for GTA to finish saving, then check again.");
    return true;
}
bool collect(Book& b){
    if(!safeContext())return false;
    b.who=g_cc_who;b.gen=g_wd_gen;b.load=g_load_over_gen;b.real=real_player_ptr();b.copy=g_doll.ptr;
    const auto visible=capture(g_doll.h);
    if(visible.empty() || visible.size()>=GT_MAX || wd_previous_preview(g_doll,visible) ||
       g_wd_copy_settled.who!=b.who || !wd_exact_same(g_wd_copy_settled.items,visible) ||
       !wd_set_same(g_wd_copy_settled.set,wd_cur()))
        return refuseSave("F5 outfit has not settled. Wait on Outfits, then check again.");
    OrigCollection scratch;
    if(!coll_valid(scratch.id))return refuseSave("GTA could not allocate a temporary outfit. Try again later.");
    vise::NativeCall nc{};
    nc.push_handle(g_doll.h);nc.push_u32(scratch.id);
    if(!call(0x01905ce10f8f2159ULL,nc)||!nc.return_bool())
        return refuseSave("Could not read the F5 base outfit. Reopen F5.");
    bool complete=false;
    auto base=coll_items(scratch.id,&complete);
    if(!complete || base.empty() || !gt_same_clothes(base,visible))
        return refuseSave("Base and visible clothes differ. Finish dressing or try a stock outfit.");
    std::unordered_set<uint32_t> seen;
    for(Item i:base){
        if(!gt_preview_piece(i))continue;
        const auto* p=wd_piece_of_item(i.h);
        if(!i.h || !p || p->cat>30 || !wd_fits(*p,wd_body_sex()) || !wd_usable(*p) ||
           !seen.insert(i.h).second || wd_places(p->h).empty() || in(zt::CHILD_ITEMS,i.h) ||
           story_body::essential(story_body::place(i.h))){
            logf("GTA wardrobe: refused piece %08x",i.h);
            return refuseSave("Unsupported or duplicate piece. Use fitted catalogue clothes. See modmee.log for the item.");
        }
        b.clothes.push_back(i);
    }
    if(b.clothes.empty() || !gt_same_clothes(visible,b.clothes))
        return refuseSave("No matching clothes to save. Choose catalogue clothing first.");
    if(!read32(0x191bf9a5317725a0ULL,b.who,0,b.active)||!b.active||b.active==absent||
       !read32(0x191bf9a5317725a0ULL,b.who,1,b.other))
        return refuseSave("Cannot identify active GTA outfits. Equip a story outfit first.");
    if(!read32(0x0e21c2761d0fb0ebULL,b.who,b.active,b.activeHandle)||!coll_valid(b.activeHandle))
        return refuseSave("Active GTA collection unavailable. Equip a story outfit first.");
    bool readable=false;
    b.activeItems=coll_items(b.activeHandle,&readable);
    if(b.activeItems.empty()||!readable)
        return refuseSave("Cannot verify the active outfit. Wait for story clothing to load.");
    for(size_t i=0;i<std::size(keys);++i){
        if(!slotRead(b.who,keys[i],b.slots[i]))
            return refuseSave("GTA slot "+std::to_string(i+1)+" unreadable. Check the in-game wardrobe.");
        if(b.slots[i].handle==b.activeHandle && keys[i]!=b.active)
            return refuseSave("GTA slot shares the active collection. Change outfits first.");
    }
    if(!safeContext())return false;
    if(b.real!=real_player_ptr() || b.copy!=g_doll.ptr || b.active!=orig_active_key(b.who) ||
       b.load!=g_load_over_gen || b.gen!=g_wd_gen || b.who!=g_cc_who)
        return refuseSave("Player or outfit changed. Check the free slot again.");
    return true;
}
bool nativeWrite(uint64_t fn,uint32_t who,uint32_t a,uint32_t b,bool requireBool){
    vise::NativeCall nc{};nc.push_u32(who);nc.push_u32(a);nc.push_u32(b);
    return call(fn,nc)&&(!requireBool||nc.return_bool());
}
void press(int act,int id){
    if(uncertain || !editorOwner()){cancel();return;}
    const bool confirming=act==Confirm;
    if(!confirming&&act!=Check)return;
    if(confirming){
        const auto delta=g_now-pending.at;
        if(!id || id!=pending.id || delta<0 || delta>=6){
            cancel();g_cc_note="Confirmation expired or changed. Check the slot again.";return;
        }
        if(delta<0.4){g_cc_note="Wait a moment, then confirm once.";return;}
    }
    Book b;
    if(!collect(b)){cancel();return;}
    const auto dest=pick(b);
    if(dest.duplicate){cancel();g_cc_note="Already in the GTA wardrobe.";return;}
    if(!safeSlot(b,dest.slot)){cancel();g_cc_note="No confirmed free GTA wardrobe slot. Nothing replaced.";return;}
    if(!confirming){
        serial=serial>=1000000000?1:serial+1;
        pending={g_now,serial,b};
        g_cc_note="Ready to add "+std::to_string(b.clothes.size())+" pieces to a free GTA outfit slot. Press Confirm to save.";
        return;
    }
    const bool same=pending.proposed==b;
    if(same)b.clothes=pending.proposed.clothes;
    cancel();
    if(!same){g_cc_note="Outfit, character or wardrobe changed. Save cancelled.";return;}
    OrigCollection stage;
    Book last;
    if(!stage.build(b.clothes)){g_cc_note="GTA refused the staged clothes. Try another outfit.";return;}
    if(!collect(last) || !safeContext())return;
    if(last!=b){g_cc_note="GTA outfit changed. Check the slot again.";return;}
    const auto key=keys[dest.slot];
    // One copy only. Never change the current outfit, active hashes, ownership,
    // appearance slot, an existing outfit, or a save file. Never retry a write.
    // Re-read the destination alone immediately before committing.
    Slot finalSlot;
    if(!slotRead(b.who,key,finalSlot)||finalSlot!=last.slots[dest.slot]||!finalSlot.empty()){
        g_cc_note="GTA slot changed. Nothing written.";return;
    }
    if(!safeContext())return;
    uint32_t secondary=0;
    if(b.real!=real_player_ptr() || b.copy!=g_doll.ptr || b.who!=g_cc_who ||
       b.load!=g_load_over_gen || b.gen!=g_wd_gen || orig_active_key(b.who)!=b.active ||
       !read32(0x191bf9a5317725a0ULL,b.who,1,secondary) || secondary!=b.other ||
       !wd_exact_same(capture(g_doll.h),g_wd_copy_settled.items)){
        g_cc_note="Player or clothes changed. Check the slot again.";return;
    }
    uncertain=true;
    uint32_t written=absent;
    const auto check=[&](uint32_t label,uint32_t number){
        Book post;
        if(!collect(post)||!unchanged(b,post,dest.slot))return false;
        const auto& s=post.slots[dest.slot];
        for(size_t i=0;i<post.slots.size();++i)
            if(int(i)!=dest.slot && post.slots[i].handle==s.handle)return false;
        if(written==absent)written=s.handle;
        return written!=absent&&s.handle==written&&s.label==label&&s.number==number&&wd_exact_same(s.items,b.clothes);
    };
    bool ok=nativeWrite(0xfe3b247c095de5e5ULL,b.who,stage.id,key,true) && check(0,0) &&
            nativeWrite(0x5dea1f1a979de4fbULL,b.who,key,dest.number,false)&&check(0,dest.number)&&
            nativeWrite(0xf33e27c8d1f03dc0ULL,b.who,key,title,false)&&check(title,dest.number);
    uncertain=!ok;
    logf("GTA wardrobe: owner %08x target %08x pieces %zu readback %d, active slot unchanged required",b.who,key,b.clothes.size(),int(ok));
    g_cc_note=ok?"Outfit read back from GTA. Check the wardrobe before your next normal save.":
                 "GTA wardrobe write not verified. Check the slot. No automatic retry.";
}
} // namespace gtaward
