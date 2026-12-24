// Bed wardrobes stay in charge of every garment. When the game equips a
// hollow story body, restore only the absent anatomy on that exact actor.
// No stored wardrobe, player selection or visibility flags are changed.
namespace bed_body {
using Row = std::vector<Item>;
Row repair(uint32_t who,const Row& worn)
{
    if (!story_body::stripped(who,worn) || story_body::inspect(worn).mixed(who) ||
        worn.size()>255) return {};
    Row out=worn;
    for(const auto& i:worn) if(!i.h || in(zt::CHILD_ITEMS,i.h)) return {};
    auto restore=[&](const auto& parts) {
        for(const auto& p:parts) if(story_body::essential(p.place) && !contains(out,p.h))
            out.push_back({p.h,p.variant});
    };
    if(who==PERSCHAR_LUCIA) restore(story_body::lucia);
    else if(who==PERSCHAR_JASON) restore(story_body::jason);
    if(out.size()>255 || !story_body::own(who,story_body::inspect(out))) return {};
    return out;
}

struct Observation {
    uintptr_t actor=0,player=0;
    uint32_t slot=0,load=0,revision=0;
    uint64_t sequence=0,lo=0,hi=0;
    Row pieces;
    bool operator==(const Observation&) const = default;
};
struct Check {
    Observation before;
    WdPut put;
    double since=0;
    bool done=false,verify=false;
    void clear(){put.drop(); *this={};}
};
Check played,other;
void reset(){played.clear();other.clear();}
void inspect_actor(Check& c,uint32_t who,uintptr_t p,vise::NativeHandle h,bool main)
{
    if(!p || !h.valid() || !exists(h) || !gt_ped_live(p) || gt_who_of(p)!=who ||
       (p==real_player_ptr())!=main || (who==g_who_played)!=main ||
       g_editor_peds.count(p) || bs_is_body_ptr(p) || p==g_doll_leaving || p==g_tw_ptr ||
       p==cc_doll_ptr() || (!main && bs_same(h,cc_doll_any()))) {c.clear();return;}
    auto sequence=[&]() -> uint64_t {return main ? g_story_dresses.load() : g_other_dresses.last(p);};
    Observation live{p,real_player_ptr(),g_shower.slot,g_load_over_gen,g_wd_gen,sequence(),h.lo,h.hi,capture(h)};
    if(c.verify){
        c.verify=false;
        if(c.before.actor==p && c.before.lo==h.lo && c.before.hi==h.hi)
            logf("bed: %08x equipped readback exact=%d",who,int(orig_sorted(live.pieces)==orig_sorted(repair(who,c.before.pieces))));
    }
    auto want=repair(who,live.pieces);
    if(want.empty()){c.clear();return;}
    if(live!=c.before){
        c.clear(); c.before=std::move(live);c.since=g_now;
        return;
    }
    if(c.done || g_now-c.since<0.12)return;
    if(g_now-c.since>3){c.put.drop();c.done=true;return;}
    if(!c.put.st && !c.put.ask(want,nullptr)){c.done=true;return;}
    if(!request_loaded(c.put.req))return;
    if(orig_sorted(coll_items(c.put.coll))!=orig_sorted(want) || sequence()!=live.sequence ||
       !who_fresh() || live.player!=real_player_ptr() || gt_who_of(p)!=who ||
       !exists(h) || capture(h)!=live.pieces || story_saving() || sequence()!=live.sequence){
        c.put.drop();c.done=true;return;
    }
    c.done=true;
    c.verify=stream_apply(h,c.put.coll,c.put.req);
    c.put.drop();
    c.before.sequence=sequence();
    logf("bed: %08x %s added %zu missing body parts, applied=%d",who,main?"player":"companion",
         want.size()-live.pieces.size(),int(c.verify));
}
void tick()
{
    const auto who=g_who_played;
    if(!g_gt_on || !shower_active(who) || g_shower.slot==ShowerOutfit::key ||
       !ShowerOutfit::named(who,g_shower.slot) || g_activity.slot!=g_shower.slot ||
       g_activity.who!=who || g_activity.actor!=real_player_ptr() || g_activity.load!=g_load_over_gen ||
       g_load_screen || g_load_now || g_cc.open || g_subj.on || g_bs_on || g_pe.on ||
       g_story_editor_hide || g_story_manual || g_gt_test || !g_pool_ok || !g_req_ok ||
       g_wd_kind_slots.empty() || story_saving() || !who_fresh() ||
       !real_player_ptr() || g_cc_who!=who || bs_game_switching()){reset();return;}
    static double due=0;
    if(g_now<due)return;
    due=g_now+.15;
    const auto me=real_player_ped();
    inspect_actor(played,who,real_player_ptr(),me,true);
    const uint32_t partner=who==PERSCHAR_JASON ? PERSCHAR_LUCIA : PERSCHAR_JASON;
    auto matches=peds_of_model(partner==PERSCHAR_LUCIA?0x6B13B6B43F959856ull:CC_DOLL_JASON,me);
    // Do not guess which of two copies is the partner.
    if(matches.size()!=1){other.clear();return;}
    inspect_actor(other,partner,matches.front().first,matches.front().second,false);
}
}
