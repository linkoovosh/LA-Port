"""Replay real wheel request shapes through the production gate, without a game.

Run python3 tests/wheel.py. Use the real shop catalogue and category lookup.
Simulate loaded slots, native callbacks, streaming and apply results.
Never ship user outfits or game log files.
"""
from pathlib import Path
import subprocess
import tempfile

from slider_yield import shape_head, shape_code

src = Path(__file__).resolve().parents[1] / "source/src"
gate = (src/"dressgate.inc").read_text()
repair = (src/"story_repair.inc").read_text()
wear = (src/"wear.inc").read_text()
def section(text, first, after):
    start = text.index(first)
    return text[start:text.index(after, start)]

head = (Path(__file__).parent / "story_visibility.cpp").read_text().split("namespace vise")[0]
head = head.replace("uint32_t wd_slot(uint32_t) { return 0; }", "uint32_t wd_slot(uint32_t);")
code = head + shape_head + r"""
#include <cstring>
#include <unordered_map>
#include <unordered_set>
std::unordered_map<uint32_t,uint32_t> g_wd_slot;
bool g_wd_slots_done=true, g_wd_unavailable=false;
uint32_t g_wd_slot_at=4096;
""" + section(wear, "bool g_wd_refresh =", "void wd_slots_tick(") + r"""
#include "wardrobe.inc"
std::unordered_map<uint32_t,int> g_wd_slot_kind;
std::vector<std::vector<uint32_t>> g_wd_kind_slots(std::size(wd::CATS));
int wd_kind_by_page(uint32_t){return -1;}
""" + section(wear,"const wd::Piece* wd_find(","// the name of each catalog") + section(
    wear,"uint32_t wd_slot(","// the catalog piece a worn"
) + section(wear,"void wd_more_places(","void wd_places_build(") + section(
    wear,"std::unordered_set<uint32_t> g_wd_mask_ids;", "// A hair style"
) + r"""
void slots(){
    g_wd_slot_kind={{0x284f1925,22},{0x7505ef42,19},{0xaa762282,20},{0x768bc00a,13},
                    {0xa997270c,6}};
    wd_more_places();
    g_wd_slot={{0x49d8ccb5,0x284f1925},{0xc69879c5,0x7505ef42},{0xc514d9f1,0x768bc00a},
               {0xee3464f3,0xa997270c},{0xfe000001,0xf8bb65be},{0xfe000002,0xa0d27180},
               {0xfe000003,0x9ee0c21a},{0xfe000004,0xeabe0032},{0xfe000005,0xcb9390d3}};
}
#include "wheel.inc"
constexpr size_t GT_MAX=255;
struct { bool enabled=true,body_meshes=true,dress_gate=true,f5_session_yield=true,f5_body_calm=true,slider_return=true; }g_cfg;
enum class Stage {Ready}; Stage g_stage=Stage::Ready;
enum class OlState {Apply,On};
struct {uint32_t who=PERSCHAR_JASON; List items; bool kill=false; OlState st=OlState::On;}g_ol;
List g_src_items;
bool ol_on(){return true;}
bool ol_busy(){return false;}
bool un_manual_on(){return false;}
bool orig_due_for(uint32_t){return false;}
bool full_pending(uint32_t){return false;}
struct {bool on=false,open=false;}g_cc,g_pe;
bool g_bs_on,g_game_cut,g_load_now,g_load_screen,g_gt_test,g_story_manual,
     g_own_back_real,g_ol_back_real,g_ol_backing_real,g_story_editor_hide,g_bs_sv,g_bs_sq;
uint32_t g_who_played,g_cc_who,g_load_over_gen=8,g_wd_gen=9;
double g_now=8;
std::atomic<uint32_t> g_gt_seen_seq{0},g_story_dresses{1},g_outfit_epoch{10};
uintptr_t played=11;
uintptr_t real_player_ptr(){return played;}
""" + section(gate,"struct ShowerOutfit {","unsigned activity_layers(") + r"""
bool shower_active(uint32_t who){return g_shower.active(who,real_player_ptr(),g_load_over_gen,g_now);}
bool fc_story_ok(uint32_t,const List&){return false;}  // Copy face (face_copy_ui.inc): no copied face in this test
constexpr uint64_t g_lucia_model=101, CC_DOLL_JASON=102;
uintptr_t player_ptr(){return real_player_ptr();}
uint64_t sk_model_of(uintptr_t){return g_who_played==PERSCHAR_JASON?CC_DOLL_JASON:g_lucia_model;}
""" + section(repair,"bool story_saving()", "std::vector<Item> story_restore(") + section(gate,"const char* gt_why_not(","bool ol_recovery_wait(") + r"""
wheel::Snapshot g_wheel;
""" + section(gate,"bool wheel_current(","// The played one's set") + r"""
struct WearSet {std::map<int,List> kinds,was;} g_gt_eff, saved;
const WearSet& gt_base_set(uint32_t){return saved;}
""" + section(gate,"const WearSet& gt_main_set(","// A kind picked") + r"""
int g_gt_cur=-1, g_gt_pend=-1, g_gt_done=0, g_gt_me_put=0;
uint32_t g_gt_pend_gen=0;
double g_gt_pend_at=0;
bool g_load_had_screen=false;
""" + section(gate,"struct StoryPending {","uint32_t g_gt_pend_gen") + section(gate,"struct MissedDress {","SRWLOCK g_gt_miss_mx") + r"""
struct GtRegs{uintptr_t rcx=11;int given=-1;uint64_t rdx=0;};
""" + section(gate,"struct OriginalCheck {","void gt_hand(GtRegs* r, const uint8_t* look12)") + section(
    gate,"struct GtGame {","// Pin the actual complete outfit") + r"""
GtOut outfit(const List& items,uint8_t id=0){
    GtOut o;o.look[0]=id;o.want=items;return o;
}
int fit,ready_through=0;
int gt_out_find(const List& w){
    for(int i=0;i<int(g_gt_outs.size());++i) if(g_gt_outs[i].want==w) return i;
    return -1;
}
int gt_out_make(const List& w,void*,uint32_t*){
    int index=int(g_gt_outs.size());g_gt_outs.push_back(outfit(w,uint8_t(index)));return index;
}
void miss_callback();
bool miss_on_fit=false;
int gt_fits_raw(const uint8_t* look,uint64_t,uint64_t*){
    if(miss_on_fit){
        miss_on_fit=false;
        miss_callback();
    }
    return look[0]<=ready_through?1:fit;
}
void gt_hand(GtRegs* r,const uint8_t* look){r->given=look[0];}
std::string gt_diff(const List&,const List&){return {};}
void gt_say(const char*,...){}
""" + section(gate,"bool wheel_allowed(","void wheel_sample(") + section(gate,"bool wheel_answer(",'#include "salon.inc"') + r"""
struct Ped {bool valid()const{return true;}};
Ped real_player_ped(){return {};}
uint32_t gt_who_of(uintptr_t){return g_who_played;}
// A wheel request must never use the fade exception for scripted outfits.
List capture(Ped){assert(false);return {};}
bool who_fresh(){return true;}
bool game_layers(uint32_t){return false;}
bool gt_same_clothes(const List&,const List&){return false;}
List gt_want(uint32_t,const List&){return {};}
bool accept=true;
int attempts=0,expected_id=1;
bool apply_request(Ped,std::pair<uint64_t,uint64_t> id){
    assert(real_player_ptr()==11);
    ++attempts;assert(id.first==uint64_t(expected_id) && id.second==0);return accept;
}
void tick(){
""" + section(gate,"    if (g_gt_pend>=0 && g_story_pending.wheel","    // copies of the played character: gone") + r"""
}
// Replay the busy gate one callback at a time. Capture the outfit handed
// off to non-wheel processing without simulating that separate repair path.
std::atomic<uint32_t> g_gt_me_missed{0},g_gt_tick_no{0};
uint32_t g_gt_miss_old=0;
int g_gt_miss_mx;
void AcquireSRWLockExclusive(int*){}
void ReleaseSRWLockExclusive(int*){}
List callback,pass_through;
bool gt_read_raw(const uint8_t*,Item* raw,uint32_t* n){
    assert(callback.size()<=GT_MAX);
    *n=callback.size();
    std::copy(callback.begin(),callback.end(),raw);
    return *n!=0;
}
""" + section(gate,"Item g_gt_miss_items[GT_MAX];","std::atomic<uint32_t> g_gt_seen_seq") + section(
    gate,"void gt_miss_note(","// Only the script tick creates collections.") + section(
    gate,"void gt_missed_me()","    g_wheel_picked=false;") + r"""
    pass_through=game;
}
void salon_keep(){}  // salon.inc: tests/salon_picks.py
void dispatch(){
""" + section(gate,"    if (uint32_t m = g_gt_me_missed.load();","    wheel_sample();") + r"""
    tick(); // No new equipped sample is due between these callbacks.
}
void miss_callback(){
    gt_miss_note(played,nullptr,++g_story_dresses);
    g_gt_me_missed.store(g_gt_tick_no.load()+1);
}
int deferred=0,ready_checks=0;
void supersede(uint32_t who,const List& active,const List& raw,const uint32_t (&ids)[3]){
    auto miss=[](const List& items){callback=items;miss_callback();};
    auto enter=[](){++g_gt_tick_no;g_now+=.01;};
    enum Next {Undo,Variant,Gear,Wardrobe,Unreadable,Replacement,Ready,ReadyUndo,ReadyVariant};
    for(int k=0;k<3;++k)for(auto next:{Undo,Variant,Gear,Wardrobe,Unreadable,Replacement,
                                       Ready,ReadyUndo,ReadyVariant}){
        auto initial=active,undo=raw,newer=raw,expected=active;
        const Item item{ids[k],123},change{next==Gear?ids[(k+1)%3]:ids[k],456};
        initial.insert(initial.end()-1,item);
        undo.push_back(item);
        newer.push_back(change);
        expected.push_back(change);
        g_wheel={who,8,9,10,11,initial};
        g_gt_outs={outfit(initial)};g_gt_cur=0;g_gt_pend=-1;
        g_wheel_picked=false;g_wheel_picks.clear();pass_through.clear();
        fit=-1;attempts=0;expected_id=next==Undo?0:2;
        GtRegs r;
        ++g_story_dresses;
        assert(wheel_answer(&r,who,raw,0) && r.given==0 && g_gt_pend==1);
        enter();
        const auto old=g_gt_miss_old;
        if(next==Ready || next==ReadyUndo || next==ReadyVariant){
            // The removal finishes loading. A newer callback can arrive
            // after the initial pending check but before the apply.
            expected_id=next==Ready?1:next==ReadyUndo?0:2;
            callback=next==ReadyUndo?undo:newer;
            miss_on_fit=next!=Ready;
            fit=1;
            dispatch();
            assert(!miss_on_fit && g_gt_pend==-1 && attempts==(next==Ready));
            assert(bool(g_gt_me_missed)==(next!=Ready));
            enter();dispatch();
            assert(!g_gt_me_missed && !g_gt_miss_n && g_gt_miss_old==old);
            assert(attempts==1 && g_gt_cur==expected_id && g_gt_pend==-1);
            const auto& want=next==Ready?active:next==ReadyUndo?initial:expected;
            assert(g_gt_outs.at(g_gt_cur).want==want && pass_through.empty());
            assert(g_wheel_picked && g_wheel_picks==wheel::select(want,true));
            ++ready_checks;
            continue;
        }
        miss(undo);
        dispatch();
        assert(g_gt_me_missed && !attempts && g_gt_pend==-1);
        if(next==Variant){ // gate reopened between ticks
            ++g_story_dresses;
            GtRegs direct;
            assert(wheel_answer(&direct,who,newer,0) && direct.given==0 && g_gt_pend==2);
        }
        if(next==Replacement){played=12;g_gt_cur=-1;}
        enter();
        if(next==Gear || next==Wardrobe || next==Unreadable){
            // Another miss before this tick drains the first note.
            if(next==Wardrobe){newer=raw;newer[0].v=789;}
            if(next==Unreadable)newer.clear();
            miss(newer);
            dispatch();
            assert(g_gt_me_missed && !attempts && g_gt_pend==-1);
            enter();
        }
        dispatch();
        assert(!g_gt_me_missed && !g_gt_miss_n);
        const bool stale=next==Variant || next==Unreadable || next==Replacement;
        assert(g_gt_miss_old==old+stale);
        if(next==Wardrobe)assert(pass_through==newer);
        else assert(pass_through.empty());
        const bool streaming=next==Variant || next==Gear;
        assert(g_gt_pend==(streaming?2:-1) && attempts==(next==Undo));
        fit=1;enter();dispatch();
        assert(g_gt_pend==-1 && attempts==(streaming || next==Undo));
        if(streaming || next==Undo){
            const auto& want=streaming?expected:initial;
            assert(g_gt_cur==expected_id && g_gt_outs.at(g_gt_cur).want==want);
            assert(g_wheel_picked && g_wheel_picks==wheel::select(want,true));
        }else assert(!g_wheel_picked && g_gt_outs.size()==2);
        played=11;
        ++deferred;
    }
    g_story_dresses=1;expected_id=1;
}
""" + shape_code + r"""
// Reuse the same actor and drive the pending outfit tick and the shape hold
// together. The game can reset controls until the second request lands.
int streams=0,held=0,early_writes=0,wrong_look=0,excess=0;
void streamed(uint32_t who,const List& active,const List& raw,const uint32_t (&ids)[3]){
    using story_body::inspect; using story_body::selected;
    for(int slot=0;slot<3;++slot){
        const uint32_t id=1000+streams++;
        const Map edits{{id,who==PERSCHAR_JASON?0.82f:0.67f},{id+1000,0.45f}};
        const Map neighbour{{id,0.3f},{id+1000,0.11f}};
        g_cc_over=body[11]=edits;
        body[12]=neighbour;
        g_wheel={who,8,9,10,11,active};
        g_gt_outs={outfit(active)};g_gt_cur=0;g_gt_pend=-1;
        g_wheel_picked=false;g_wheel_picks.clear();
        fit=-1;attempts=0;expected_id=2;
        auto request=raw,expected=active;
        auto pick=[&](int i){
            request.push_back({ids[i],story_body::base});
            expected.push_back(request.back());
            ++g_story_dresses;
            GtRegs r;
            assert(wheel_answer(&r,who,request,0) && r.given==0);
            assert(g_gt_outs.at(r.given).want==active && !g_wheel_picked);
        };
        auto frame=[&](bool reset){
            g_now+=0.1;
            tick();
            if(reset)body[11][id]=0.2f;
            do_shape(11);
            assert(body[12]==neighbour && g_cc_over==edits);
        };
        pick(slot);
        frame(true);frame(true);
        assert(g_gt_pend==1 && writes[id]==1);
        pick((slot+1)%3);
        // The final application arrives well after the callback's retry window.
        for(int i=0;i<36;++i)frame(true);
        assert(!attempts && g_gt_pend==2 && g_gt_cur==0 && !g_wheel_picked);
        fit=1;frame(true);
        assert(attempts==1 && g_gt_pend==-1 && g_gt_cur==2);
        const auto& applied=g_gt_outs.at(g_gt_cur).want;
        if(applied!=expected || !selected(inspect(applied),applied,g_src_items,true,who) ||
           !g_wheel_picked || g_wheel_picks!=wheel::select(expected,true))++wrong_look;
        for(int i=0;i<4;++i)frame(true);
        if(writes[id]!=1)++early_writes;
        for(int i=0;i<30;++i)frame(false);
        if(body[11]==edits)++held;
        if(writes[id]>2 || writes[id+1000])++excess;
    }
    expected_id=1;g_story_dresses=1;fit=1;
}
int early=0,leaked=0,finished=0,refused=0,interrupted=0;
void pending(uint32_t who,const List& active,const List& incoming,uint32_t h){
    // Start with a saved item, or a different variant chosen on the wheel.
    const int k=wd_kind_of(h);
    const Item item{h,story_body::base},previous{h,123};
    saved.kinds[k]={item};
    enum Outcome {Ready,Timeout,Missing,Refusal,Superseded,InvalidToken};
    for(bool prior:{false,true}) for(bool missed:{false,true}){
        for(auto outcome:{Ready,Timeout,Missing,Refusal,Superseded,InvalidToken}){
            auto worn=active;worn.push_back(prior?previous:item);
            g_wheel={who,8,9,10,11,worn};
            g_wheel_picked=prior;g_wheel_picks=prior?List{previous}:List{};
            g_gt_outs={outfit(worn)};g_gt_pend=-1;
            fit=missed?1:-1;attempts=0;
            const auto before=gt_main_set(who).kinds;
            GtRegs r;
            MissedDress miss{11,who,g_gt_seen_seq.load(),1,10};
            assert(wheel_answer(missed?nullptr:&r,who,incoming,0,missed?&miss:nullptr));
            assert(g_gt_pend==1 && g_story_pending.wheel);
            const bool held=gt_main_set(who).kinds==before;
            fit=1;accept=true;
            switch(outcome){
                case Ready: break;
                case Timeout: fit=-1;g_now+=5.1;break;
                case Missing: fit=0;break;
                case Refusal: accept=false;break;
                case Superseded: ++g_story_dresses;break;
                case InvalidToken: fit=-2;break;
            }
            tick();
            if(outcome==Superseded)--g_story_dresses;
            assert(g_gt_pend==-1 && attempts==(outcome==Ready || outcome==Refusal));
            const auto after=gt_main_set(who).kinds;
            if(!held)++early;
            if(outcome==Ready)assert(after.at(k)==wheel::select(incoming,true));
            else {
                ++refused;
                if(after!=before)++leaked;
            }
            assert(saved.kinds.at(k)==List{item});
            ++finished;
        }
    }
    // The activity can start between an accepted request and its ready tick.
    enum Interruption {Cutscene,Bed,Wardrobe,Loading};
    for(auto reason:{Cutscene,Bed,Wardrobe,Loading}){
        auto worn=active;worn.push_back(item);
        g_wheel={who,8,9,10,11,worn};
        g_gt_outs={outfit(worn)};g_gt_pend=-1;
        g_wheel_picked=false;fit=-1;attempts=0;
        GtRegs r;
        assert(wheel_answer(&r,who,incoming,0) && g_gt_pend==1);
        if(reason==Cutscene)g_game_cut=true;
        if(reason==Bed)g_shower.observe(who,11,8,g_now,who==PERSCHAR_JASON?
                                       ShowerOutfit::jason_bed:ShowerOutfit::lucia_bed);
        if(reason==Wardrobe)++g_wd_gen;
        if(reason==Loading)++g_load_over_gen;
        fit=1;tick();
        g_game_cut=false;g_shower={};g_wd_gen=9;g_load_over_gen=8;
        tick();
        assert(!attempts && g_gt_pend==-1 && gt_main_set(who).kinds==saved.kinds);
        ++interrupted;
    }
    saved={};accept=true;
}
// Two callbacks can arrive before the next equipped read. Keep the original
// sample fixed and let the game stream only the newly requested collection.
int reversals=0,ignored=0,changes=0,rolled_back=0,ordinary=0;
int ordered=0,reordered=0,missed_undo=0,failed_undo=0,late_variants=0;
void rapid(uint32_t who,const List& active,const List& raw,const uint32_t (&ids)[3]){
    auto row=[&](List items,int mask){
        for(int k=0;k<3;++k)if(mask&(1<<k))items.push_back({ids[k],story_body::base});
        return items;
    };
    if(story_body::own(who,story_body::inspect(raw))){
        // Neither stale work nor a collection with another outfit may turn an
        // unchanged native wardrobe request into a wheel reversal.
        auto previous=row(active,1);
        g_wheel={who,8,9,10,11,active};
        g_gt_outs={outfit(active),outfit(previous,1)};
        g_gt_outs[1].who=who;
        g_gt_cur=0;g_gt_pend=-1;g_wheel_picked=false;fit=1;
        auto unchanged=[&]{
            GtRegs r;
            assert(!wheel_answer(&r,who,raw,0) && r.given==-1);
            ++ordinary;
        };
        unchanged();
        gt_queue_story(1,11,who);++g_story_dresses;
        unchanged(); // scripted request
        g_story_pending.wheel=true;++g_story_dresses;
        unchanged(); // older than the previous callback
        g_gt_pend=-1;g_gt_cur=1;g_wheel_picked=true;
        g_wheel_picks=wheel::select(previous,true);
        g_gt_outs[1].want[0].v=123;
        unchanged(); // same item, different head
        g_gt_outs[1].want=previous;g_gt_outs[1].who=0;
        unchanged(); // no matching actor
    }
    enum First {Immediate,Loaded,Waiting};
    // Equipped reads can place gear between clothing pieces. Undo a removal
    // before the next sample, with only previously loaded outfits available.
    enum Return {Direct,Missed,NewVariant};
    for(auto h:ids)for(auto mode:{Immediate,Loaded,Waiting})for(auto undo:{Direct,Missed,NewVariant}){
        const Item gear{h,123};
        auto initial=active,restore=raw;
        initial.insert(initial.end()-1,gear);
        restore.push_back(gear);
        g_wheel={who,8,9,10,11,initial};
        g_gt_outs={outfit(initial)};g_gt_cur=0;g_gt_pend=-1;
        g_wheel_picked=false;g_wheel_picks.clear();
        g_story_dresses=1;ready_through=0;expected_id=1;
        GtRegs r;
        fit=mode==Immediate?1:-1;
        assert(wheel_answer(&r,who,raw,0));
        if(mode==Loaded){fit=1;tick();}
        assert(g_gt_cur==(mode==Waiting?0:1));
        ++g_story_dresses;attempts=0;r.given=-1;
        ready_through=mode==Waiting?0:1;fit=-1;
        if(undo!=Direct){
            // The reversal missed the lock during this tick. Its serial is
            // visible now, but gt_missed_me consumes the note next tick.
            MissedDress note{11,who,g_gt_seen_seq.load(),g_story_dresses.load(),10};
            tick();
            assert(!attempts && g_gt_pend==-1);
            GtRegs neighbour{12};
            assert(!wheel_answer(&neighbour,who,restore,0) && neighbour.given==-1 && g_gt_pend==-1);
            if(mode==Waiting && story_body::own(who,story_body::inspect(raw))){
                // A direct wardrobe request cannot use a missed callback's evidence.
                assert(!wheel_answer(&r,who,restore,0) && r.given==-1);
                if(undo==NewVariant){
                    tick(); // even the correct note is too late for a reversal now
                    assert(!wheel_answer(nullptr,who,restore,0,&note));
                }
            }
            if(undo==NewVariant)restore.back().v=456;
            const bool queued=wheel_answer(nullptr,who,restore,0,&note);
            expected_id=undo==Missed?0:2;
            if(undo==NewVariant){
                auto changed=active;
                changed.push_back(restore.back());
                g_now+=3.6;tick();
                assert(queued && !attempts && g_gt_pend==2 && g_gt_outs.at(2).want==changed);
                fit=1;tick();
                assert(attempts==1 && g_gt_cur==2 && g_wheel_picks==List{restore.back()});
                ++late_variants;
            }else{
                tick();
                g_now+=5.1;tick();
                ++missed_undo;
                if(!queued || attempts!=1 || g_gt_cur!=0 || g_gt_pend!=-1 ||
                   g_gt_outs.size()!=2 || g_gt_outs.at(0).want!=initial ||
                   !g_wheel_picked || g_wheel_picks!=List{gear})++failed_undo;
            }
            continue;
        }
        const bool answered=wheel_answer(&r,who,restore,0);
        g_now+=5.1;tick();
        ++ordered;
        if(!answered || r.given!=0 || g_gt_cur!=0 || g_gt_pend!=-1 || attempts ||
           g_gt_outs.size()!=2 || !g_wheel_picked || g_wheel_picks!=List{gear})++reordered;
    }
    for(int mask=0;mask<8;++mask)for(int slot=0;slot<3;++slot){
        const int first=mask^(1<<slot);
        const auto initial=row(active,mask);
        for(auto mode:{Immediate,Loaded,Waiting})for(bool undo:{true,false}){
            g_wheel={who,8,9,10,11,initial};
            g_gt_outs={outfit(initial)};g_gt_cur=0;g_gt_pend=-1;
            g_wheel_picked=false;g_wheel_picks.clear();
            g_story_dresses=1;ready_through=0;expected_id=1;
            GtRegs r;
            fit=mode==Immediate?1:-1;
            assert(wheel_answer(&r,who,row(raw,first),0));
            if(mode==Loaded){fit=1;tick();}
            assert(g_gt_cur==(mode==Waiting?0:1));
            ++g_story_dresses;attempts=0;r.given=-1;
            if(undo){
                ++reversals;
                const bool handled=wheel_answer(&r,who,row(raw,mask),0);
                fit=1;tick();
                if(!handled || r.given!=0 || g_gt_pend!=-1 || attempts ||
                   g_gt_cur!=0 || g_gt_outs.at(0).want!=initial ||
                   !g_wheel_picked || g_wheel_picks!=wheel::select(initial,true))++ignored;
            }else{
                const int second=first^(1<<((slot+1)%3));
                ready_through=mode==Waiting?0:1;fit=-1;expected_id=2;
                assert(wheel_answer(&r,who,row(raw,second),0) && g_gt_pend==2);
                ++changes;
                if(r.given!=ready_through || g_gt_outs.at(r.given).want!=
                   (mode==Waiting?initial:row(active,first))) ++rolled_back;
                fit=1;tick();
                assert(attempts==1 && g_gt_cur==2 && g_gt_outs.at(2).want==row(active,second));
            }
        }
    }
    ready_through=0;expected_id=1;g_story_dresses=1;fit=1;
}
void catalogue(){
    using namespace story_body;
    const List worn{{0xcfc08679,base},{0x3cd54088,base},{0x0eafad52,base},
                    {0x250779e3,base},{0x29f12aa7,base},{0x49d8ccb5,base}};
    const List clothes{worn[3],worn[4],worn[5]};
    int checked=0,failures=0;
    auto check=[&](uint32_t h){
        List in=clothes,on=worn;
        in.push_back({h,base});on.push_back({h,base});
        auto variant=in,changed=on;
        variant.back().v=changed.back().v=123;
        ++checked;
        if(wheel::compose(worn,in)!=on || wheel::compose(on,variant)!=changed ||
           wheel::compose(changed,clothes)!=worn) ++failures;
    };
    for(const auto& p:wd::PIECES){
        if((17<=p.cat && p.cat<=21) || (26<=p.cat && p.cat<=28))check(p.h);
        else if(p.cat<=30){
            List in=clothes;
            in.push_back({p.h,123});
            assert(wheel::compose(worn,in).empty());
        }
    }
    for(uint32_t h=0xfe000001;h<=0xfe000005;++h)check(h);
    fprintf(stderr,"%d/%d shop and unlisted gear items missed add, style or remove\n",failures,checked);
    assert(!failures && checked>=923);
}
void replay(){
    using namespace story_body;
    const Item shirt{0x250779e3,base},pants{0x29f12aa7,base},chain{0x49d8ccb5,base};
    const List male{{0xcfc08679,base},{0x3cd54088,base},{0x0eafad52,base}};
    const List female{{0x9ab7ebb0,base},{0x6675a3a8,base},{0x06bed6f8,base}};
    const uint32_t groups[][3]={{0x0b33daf3,0x7c0f552b,0xc69879c5},  // hat, glasses, mask
        {0x2a434c52,0x916416e4,0x51a1206f},  // armour, parachute bag, gloves
        {0xfe000002,0xfe000001,0xfe000005},  // unlisted backpack, armour, belt attachment
        {0x63eebfa8,0x0b33daf3,0xc69879c5},  // armour, hat, mask
        {0x7c0f552b,0x916416e4,0x2a434c52},  // glasses, parachute bag, armour
        {0x4e50a4a8,0x14cfc80d,0x2b6ba4b2}}; // parachute bag, helmet, headphones
    int scenarios=0, guards=0, dropped=0, checked=0;
    for(const auto& ids:groups) for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA}) for(const auto& donor:{male,female}) {
        g_who_played=g_cc_who=who;
        g_ol.items=g_src_items=donor;
        List active=donor;
        active.insert(active.end(),{shirt,pants,chain});
        assert(story_ok(who,active));
        for(int kind=0;kind<3;kind++){
            List raw{pants,chain,shirt};
            auto add=[&](const auto& parts){for(auto p:parts)
                if(kind!=2||!essential(p.place))raw.push_back({p.h,p.variant});};
            if((who==PERSCHAR_JASON)==(kind==0)) add(jason); else add(lucia);
            // A stale full outfit arrives for a single new piece. Count all
            // missed actions before exercising the streaming and undo paths.
            for(auto h:ids){
                auto in=raw;in.push_back({h,base});
                g_wheel={who,8,9,10,11,active};g_wheel_picked=false;
                g_gt_outs={outfit(active)};g_gt_pend=-1;fit=1;
                GtRegs r;++checked;
                if(!wheel_answer(&r,who,in,0) || r.given!=1)++dropped;
            }
            if(dropped)continue;
            streamed(who,active,raw,ids);
            rapid(who,active,raw,ids);
            supersede(who,active,raw,ids);
            for(int mask=0;mask<8;++mask) for(int slot=0;slot<3;++slot) for(int style=0;style<2;++style){
                if(style && !(mask&(1<<slot)))continue;
                auto worn=active,request=raw,expected=active;
                for(int k=0;k<3;++k){
                    const bool on=mask&(1<<k);
                    if(on)worn.push_back({ids[k],base});
                    if(k==slot ? (!on||style) : on){
                        Item x{ids[k],k==slot && style ? 0x1e2f0834u : base};
                        expected.push_back(x);request.push_back(x);
                    }
                }
                for(int mode:{1,-1,2}){
                    fit=mode==2?1:mode;
                    g_wheel={who,8,9,10,11,worn};
                    g_gt_outs={outfit(worn)};g_gt_pend=-1;
                    g_wheel_picked=false;g_wheel_picks.clear();
                    GtRegs r;
                    MissedDress miss{11,who,g_gt_seen_seq.load(),1,10};
                    if(mode==2)assert(wheel_answer(nullptr,who,request,0,&miss));
                    else assert(wheel_answer(&r,who,request,0));
                    const int result=mode==1?r.given:g_gt_pend;
                    assert(result==1 && g_gt_outs.at(result).want==expected);
                    if(mode==-1)assert(r.given==0 && g_gt_outs[0].want==worn);
                    if(mode!=1){
                        assert(g_story_pending.wheel && g_story_pending.current(11,who,8,9,1,false));
                        fit=1;attempts=0;tick();
                        assert(attempts==1 && g_gt_cur==1 && g_gt_pend==-1);
                    }
                    assert(g_wheel_picked && g_wheel_picks==wheel::select(expected,true));
                    const auto& effective=gt_main_set(who).kinds;
                    for(auto h:ids){
                        const auto k=wd_kind_of(h);
                        assert((effective.count(k) && contains(effective.at(k),h))==contains(expected,h));
                    }
                    assert(story_ok(who,expected) && !foreign_anatomy(who,expected));
                    ++scenarios;
                }
            }
        }
        if(dropped)continue;
        List incoming{pants,chain,shirt,{ids[0],456},{who==PERSCHAR_JASON?0x9a20772du:0x1ffa54dcu,base}};
        pending(who,active,incoming,ids[0]);
        g_wheel={who,8,9,10,11,active};
        auto blocked=[&](uintptr_t actor=11){
            GtRegs r{actor};g_gt_pend=-1;g_gt_outs={outfit(active)};
            assert(!wheel_answer(&r,who,incoming,0) && r.given==-1 && g_gt_pend==-1);
            ++guards;
        };
        for(bool* flag:{&g_game_cut,&g_load_now,&g_load_screen,&g_cc.open,&g_pe.on,&g_subj.on,
             &g_bs_on,&g_bs_sv,&g_bs_sq,&g_story_manual,&g_own_back_real,&g_story_editor_hide}){
            *flag=true;blocked();*flag=false;
        }
        blocked(12);
        for(auto slot:{ShowerOutfit::key,who==PERSCHAR_JASON?ShowerOutfit::jason_bed:ShowerOutfit::lucia_bed}){
            g_shower.observe(who,11,8,g_now,slot);blocked();g_shower={};
        }
        incoming[0].v=123;blocked();incoming[0].v=base;
        incoming.push_back({0x7998a2d4,base});blocked();incoming.pop_back();
        incoming.push_back({zt::CHILD_ITEMS[0],base});blocked();incoming.pop_back();
        ++g_load_over_gen;blocked();--g_load_over_gen;
        ++g_wd_gen;blocked();--g_wd_gen;
        ++g_outfit_epoch;blocked();--g_outfit_epoch;
        MissedDress old{11,who,0,0,10};
        assert(!wheel_answer(nullptr,who,incoming,0,&old));
    }
    fprintf(stderr,"%d/%d stale accessory changes dropped\n",dropped,checked);
    assert(!dropped);
    fprintf(stderr,"%d/%d saved slider pairs held, %d early retries, %d wrong looks, no bystander changes\n",
            held,streams,early_writes,wrong_look);
    assert(held==streams && streams==216 && !early_writes && !excess && !wrong_look);
    const Item other{0xf31883a7,base},belt{0xfe000005,base};
    // A belt shares Other with non-wheel pieces. Preserve those and the
    // saved jewellery when applying or removing a belt.
    saved.kinds[30]={other,belt};saved.was[30]={other,belt};saved.kinds[22]={chain};
    g_wheel={g_who_played,8,9,10,11,male};
    wheel_applied({other,chain});
    const auto& view=gt_main_set(g_who_played);
    assert(view.kinds.at(30)==List{other} && view.was.at(30)==List{other} && view.kinds.at(22)==List{chain});
    wheel_applied({other,chain,belt});
    assert(gt_main_set(g_who_played).kinds.at(30)==saved.kinds.at(30));
    const Item glasses{0xf7c0504c,base};
    assert(!wheel::accessory(glasses));
    wd_refresh_equipped({glasses});assert(g_wd_refresh && g_wd_slot_at==0);
    g_wd_slot[glasses.h]=0xaa762282;g_wd_refresh=false;
    assert(wheel::accessory(glasses));
    wd_refresh_equipped({glasses});assert(!g_wd_refresh);
    fprintf(stderr,"%d/%d selections changed before apply, %d/%d failed or cancelled changes persisted\n",
            early,finished,leaked,refused);
    assert(!early && !leaked);
    fprintf(stderr,"%d/%d rapid reversals missed, %d/%d extra changes reverted the first pick while loading\n",
            ignored,reversals,rolled_back,changes);
    assert(!ignored && !rolled_back);
    fprintf(stderr,"%d/%d interleaved gear reversals missed the cached outfit\n",reordered,ordered);
    assert(!reordered && ordered==648);
    fprintf(stderr,"%d/%d missed callbacks failed to restore gear, %d late variants applied\n",
            failed_undo,missed_undo,late_variants);
    assert(!failed_undo && missed_undo==648 && late_variants==648);
    assert(ready_checks==648);
    printf("PASS %d wheel readiness checks including late undo and variant callbacks\n",ready_checks);
    assert(deferred==1296);
    printf("PASS %d deferred wheel callbacks including superseding requests and actor changes\n",deferred);
    printf("PASS %d unchanged wardrobe requests left to the game\n",ordinary);
    printf("PASS %d queued changes interrupted by cutscene, sleep, wardrobe edit or load\n",interrupted);
    printf("PASS %d wheel requests across both protagonists and both donor bodies, %d blocked transitions, late slots\n",scenarios,guards);
}
int main(){
    GtGame sample{};
    sample.actor=50; sample.load=2; sample.at=9; sample.from_game=true;
    assert(sample.current(50,2,0) && !sample.current(51,2,0));
    assert(!sample.current(50,3,10) && !sample.current(50,4,8));
    assert(sample.current(50,3,8));
    sample.from_game=false;
    assert(!sample.current(50,3,8));
    puts("PASS only a game dress received during a fade can cross one generation");
    slots();
    replay();
    catalogue();
    using namespace story_body;
    const List source{{0xc98dae8b,base},{0x8c352341,base},{0x6326fdcb,base}};
    const Item shirt{0x250779e3,0x4d27f6a9},pants{0x29f12aa7,base},chain{0x49d8ccb5,base};
    List before=source;
    before.insert(before.end(),{shirt,pants,chain});
    int count=0;
    for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA}){
        wheel::Snapshot snap{who,8,9,10,11,before};
        assert(snap.matches(who,11,8,9,10));
        assert(!snap.matches(who,12,8,9,10) && !snap.matches(who,11,7,9,10));
        assert(!snap.matches(who,11,8,8,10) && !snap.matches(who,11,8,9,11));
        assert(!snap.matches(who==PERSCHAR_LUCIA?PERSCHAR_JASON:PERSCHAR_LUCIA,11,8,9,10));
        List game{pants,shirt,chain};
        for(auto p:jason) if(who==PERSCHAR_LUCIA || !essential(p.place)) game.push_back({p.h,p.variant});
        if(who==PERSCHAR_JASON) game.push_back({0x9a20772d,base});
        assert(inspect(game).mixed(who));
        for(auto h:{0xe7cf39d5u,0xc69879c5u,0x7c0f552bu}){
            game.push_back({h,base});
            auto on=wheel::compose(before,game);
            assert(on.size()==before.size()+1 && on.back()==game.back());
            assert(selected(inspect(on),on,source,true,who) && !foreign_anatomy(who,on));
            game.back().v=0x12345678;
            auto change=wheel::compose(on,game);
            assert(change.size()==on.size() && change.back()==game.back());
            game.pop_back();
            assert(wheel::compose(change,game)==before);
            count+=3;
        }
        game[1].v=base;
        assert(wheel::compose(before,game).empty());
        game[1]=shirt;
        game.push_back({zt::CHILD_ITEMS[0],base});
        assert(wheel::compose(before,game).empty());
        assert(wheel::compose(source,source).empty());
    }
    const Item shoes{0xabfccb87,0x1e2f0834}, hat{0x0b33daf3,base};
    List switched{{0xc514d9f1,base},{0xee3464f3,base},{0xea01734b,base}};
    auto request=switched;
    switched.insert(switched.end(),source.begin(),source.end());
    request.insert(request.end(),{{0x9a20772d,base},shoes,hat});
    assert(wheel::compose(switched,request).empty());
    auto cap=wheel::compose(switched,request,true);
    assert(cap.size()==switched.size()+1 && contains(cap,hat.h) && !contains(cap,shoes.h));
    assert(selected(inspect(cap),cap,source,true,PERSCHAR_JASON));
    request[0].v=42;
    assert(wheel::compose(switched,request,true).empty());
    request[0].v=base;
    switched.push_back({shoes.h,base});
    assert(wheel::compose(switched,request,true).empty());
    printf("PASS %d hat/mask/glasses changes, actor, load, set, reset and clothing guards\n",count);
}
"""
def run(program, name="wheel"):
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / name
        subprocess.run(["clang++","-std=c++20","-O1","-fsanitize=address,undefined",
                        "-I",src,"-x","c++","-","-o",exe],input=program,text=True,check=True)
        subprocess.run([exe],check=True)
if __name__ == "__main__":
    run(code)
