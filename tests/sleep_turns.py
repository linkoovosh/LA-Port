"""Going to bed and waking up with a chosen hair or body (report #46): the game's outfit and ours must not take turns.

Five players' logs: while the bed's outfit slot is active, the game asked for its own outfit about 0.1 s after ours went
on, ours went on again 0.02 s later, and so on for up to 104 seconds. The bed's slot holds two pieces. Its script asks
for them again as soon as one is missing and builds the request from what is worn, so a chosen hair never satisfied it.
This test plays that script against the source's own code: the slot, the gate's answer for the played character, and the
tick that puts ours on. Run python3 tests/sleep_turns.py.
"""
import wheel

gate, section = wheel.gate, wheel.section

code = wheel.head + r"""
#include <cstring>
#include <functional>
#include "core/redress.hpp"
constexpr size_t GT_MAX=255;
uint32_t wd_slot(uint32_t){return 0;}
// The shop catalogue's kinds, for the pieces used here.
constexpr uint32_t SLEEPWEAR=0x5a5a0001,COAT=0x5a5a0002,BOOTS=0x5a5a0003,DRESS=0x5a5a0004;
constexpr uint32_t CHOSEN=0xc3705dc9,STOCK=0x02b84ee7,CUT=0x5a5a0005,LOOK_HEAD=0x7283cce7;
int wd_kind_of(uint32_t h){
    switch(h){case SLEEPWEAR:return 11;case COAT:return 10;case DRESS:return 12;case BOOTS:return 15;
              case CHOSEN:case STOCK:case CUT:case 0x6324c736:return 31;}
    return -1;
}
bool wd_full_body(int){return false;}
bool ol_clothing(uint32_t h){return is_wearable(h);}
struct{bool sleep_look=true,shape=true;}g_cfg;
struct{bool on=false,open=false;}g_cc,g_pe,g_subj;
bool g_bs_on,g_gt_test,g_game_cut,g_load_screen,g_gt_on=true,g_shape_ok=true;
uint32_t g_who_played,g_cc_who,g_load_over_gen=3,g_wd_gen=4;
double g_now=10;
uintptr_t played=11;
uintptr_t real_player_ptr(){return played;}
uint32_t gt_who_of(uintptr_t){return g_who_played;}
bool story_model(uint32_t,uintptr_t p){return p!=0;}
bool who_fresh(){return true;}
bool ol_on(){return false;}
bool ol_copy_delete(const char*){return true;}
void ol_load(uint32_t){}
struct{bool loaded=true;uint32_t who=PERSCHAR_JASON;std::vector<int> dofs;}g_ol;
uintptr_t g_shape_hold=0;std::vector<int>* g_shape_base=nullptr;
const char* hold="";  // what keeps the gate out: a save, a loading screen
const char* gt_why_not(uint32_t,bool=false){return hold;}
struct Regs{uintptr_t rcx=11;const uint8_t* given=nullptr;};
using GtRegs=Regs;
struct GtOut{uint8_t look[12]={};List want;double used=0;uint32_t who=0;};
std::vector<GtOut> g_gt_outs;
int g_gt_cur=-1,g_gt_pend=-1;
uint32_t g_gt_done=0,g_gt_left=0;
std::atomic<uint32_t> g_gt_seen_seq{0},g_story_dresses{1};
struct GtCopy{int cur=-1;int done=0;}a_copy;
GtCopy* gt_copy_of(uintptr_t,bool){return &a_copy;}
int gt_out_find(const List& w){for(size_t i=0;i<g_gt_outs.size();++i)if(g_gt_outs[i].want==w)return int(i);return -1;}
int gt_out_make(const List& w,void*){
    GtOut o;o.want=w;const uint32_t id=uint32_t(1000+g_gt_outs.size());memcpy(o.look,&id,4);g_gt_outs.push_back(o);return int(g_gt_outs.size())-1;
}
const GtOut* ours(const uint8_t* look){for(auto& o:g_gt_outs)if(!memcmp(o.look,look,12))return &o;return nullptr;}
int gt_fits_raw(const uint8_t* look,uint64_t,uint64_t*){return ours(look)?1:0;}
bool gt_read_raw(const uint8_t* look,Item* raw,uint32_t* n){auto* o=ours(look);if(!o)return false;std::copy(o->want.begin(),o->want.end(),raw);*n=uint32_t(o->want.size());return true;}
redress::Echo g_gt_echo;
void gt_hand(GtRegs* r,const uint8_t* look){r->given=look;g_gt_echo.put(r->rcx,look,g_now);}
int lines=0;std::string last_line;
void gt_say(const char*,...){}
void logf(const char* f,...){last_line=f;if(strstr(f,"keeps the game's outfit"))++lines;}
struct Ped{bool valid()const{return true;}};
Ped real_player_ped(){return {};}
bool exists(Ped){return true;}
List worn;  // what is really on the character
List capture(Ped){return worn;}
struct Street{List pieces;};
std::map<uint32_t,Street> g_gt_game;
List chosen;  // the played one's look: the chosen hair, the chosen body
List gt_compose(uint32_t,const List&){return chosen;}
List slot_items;
std::vector<Item> orig_stored(uint32_t,uint32_t){return slot_items;}
uint32_t body_head=0;
bool story_ok(uint32_t who,const List& l){  // whole, and nothing of the other protagonist's
    const auto s=story_body::inspect(l);
    return !s.mixed(who) && s.f.h && s.h.h==body_head && s.u.h && s.l.h;
}
""" + section(gate, "struct ShowerOutfit {", "// May the gate change what the game puts on the played one now?") + section(
    gate, "struct ActivityPlan {", "bool gt_copy_activity(") + section(
    gate, "bool activity_answer(", "// game_layers() is also false") + r"""
int applied=0;
std::vector<std::pair<double,std::function<void()>>> later;  // the game's second call for what was just put on
bool second_call=false;
void dress(uint32_t who,const uint8_t* id,const List& items);
bool apply_request(Ped,std::pair<uint64_t,uint64_t> req){
    uint8_t look[12];memcpy(look,&req.first,8);memcpy(look+8,&req.second,4);
    const auto* o=ours(look);assert(o);
    ++applied;worn=o->want;
    g_gt_echo.put(played,look,g_now);
    if(second_call){auto copy=*o;later.push_back({g_now+0.03,[copy]{dress(g_who_played,copy.look,copy.want);}});}
    return true;
}
std::vector<Item> orig_stored(uint32_t who, uint32_t key);
""" + section(gate, "void activity_tick(uint32_t who, uintptr_t actor, uint32_t id)", "void choose_after_sleep(") + r"""
bool given=false;
bool gate_answer(GtRegs* r,uint32_t who,uint64_t token,const List& game){
""" + section(gate, "    if (shower_active(who)) {\n        g_gt_cur = g_gt_pend = -1;", "    gt_note_game(who, game,").replace("return;", "return true;") + r"""
    return false;
}
// The game dresses the played one: the same steps as gt_cb and gt_body for an active bed or shower slot.
void dress(uint32_t who,const uint8_t* id,const List& items){
    if(g_gt_echo.is(played,id,g_now)){worn=items;return;}
    g_gt_echo.clear(played);
    g_story_dresses.fetch_add(1);
    GtRegs r;
    gate_answer(&r,who,0,items);
    given=r.given!=nullptr;
    worn=given?ours(r.given)->want:items;
}
int passed=0;
void check(bool ok,const char* what){
    if(!ok){printf("FAIL %s\n",what);std::exit(1);}
    ++passed;
}
List body(uint32_t who,uint32_t head,uint32_t hair){
    List l;
    const auto put=[&](const auto& parts){for(auto& p:parts)if(p.place!=story_body::hair)l.push_back({p.place==story_body::head?head:p.h,p.variant});};
    if(who==PERSCHAR_LUCIA)put(story_body::lucia);else put(story_body::jason);
    if(hair)l.push_back({hair,story_body::base});
    return l;
}
uint32_t hair_of(const List& l){uint32_t h=0;for(auto& i:l)if(wd_kind_of(i.h)==31)h=i.h;return h;}
struct Bed{
    uint32_t who,slot,own_head,look_head;
    bool changing=false;       // every request differs a little
    bool headless=false;       // the game's outfit has no head
    double poll=0.1,asked=-1;
    int requests=0,flips=0;uint32_t shown=0,serial=0;
    void start(uint32_t w,uint32_t head){
        *this={};who=w;own_head=w==PERSCHAR_LUCIA?0x144e6ee3:0x1ffa54dc;look_head=head?head:own_head;
        slot=w==PERSCHAR_LUCIA?ShowerOutfit::lucia_bed:ShowerOutfit::jason_bed;
        g_who_played=g_cc_who=who;g_activity={};g_shower={};g_gt_outs.clear();g_gt_echo.clear(played);later.clear();
        g_gt_cur=g_gt_pend=-1;applied=lines=0;hold="";second_call=false;g_now+=100;body_head=look_head;
        chosen=body(who,look_head,CHOSEN);chosen.push_back({COAT,1});
        g_gt_game[who].pieces=body(who,own_head,STOCK);
        slot_items={{SLEEPWEAR,7},{STOCK,story_body::base}};
        // the first request comes from the street outfit, with the character's own head
        auto first=body(who,own_head,STOCK);first.push_back({SLEEPWEAR,7});
        worn=chosen;frame();ask(first);
    }
    void ask(const List& l){
        uint8_t id[12]={};const uint32_t n=++serial;memcpy(id+4,&n,4);
        ++requests;asked=g_now;dress(who,id,l);
    }
    List wants(){  // its two pieces over what is worn: one hair, one set of clothes
        List l;
        for(auto& i:worn){
            const int k=wd_kind_of(i.h);
            if(k==31||(k>=0&&k<=30))continue;
            if(headless&&story_body::place(i.h)==story_body::head)continue;
            l.push_back(i);
        }
        for(auto& i:slot_items)l.push_back(i);
        if(changing)l.back().v=1+serial;
        return l;
    }
    void frame(){
        g_now+=1.0/60;
        for(size_t n=0;n<later.size();)if(later[n].first<=g_now){auto f=later[n].second;later.erase(later.begin()+n);f();}else ++n;
        g_shower.observe(who,played,g_load_over_gen,g_now,slot);
        if(asked>=0&&g_now-asked>=poll-1e-9){
            for(auto& i:slot_items)if(!contains(worn,i.h)){ask(wants());break;}
        }
        const uint32_t before=hair_of(worn);
        if(shown&&before!=shown)++flips;
        shown=before;
        activity_tick(who,played,slot);
        const uint32_t after=hair_of(worn);
        if(after!=shown)++flips;
        shown=after;
    }
    void run(double seconds){for(int n=int(seconds*60);n>0;--n)frame();}
};
int main(){
    for(uint32_t who:{PERSCHAR_LUCIA,PERSCHAR_JASON})
    for(uint32_t head:{0u,LOOK_HEAD})
    for(bool twice:{false,true}){
        Bed b;
        g_cfg.sleep_look=false;b.start(who,head);second_call=twice;b.run(30);
        check(b.flips>200&&applied>100,"sleep_look=0: the two outfits take turns, as in the players' logs");
        g_cfg.sleep_look=true;b.start(who,head);second_call=twice;b.run(30);
        printf("     %08x head %08x: %d changes of the hair in 30 s, %d put-ons of ours\n",who,b.look_head,b.flips,applied);
        check(b.flips<=6&&applied<=4,"a few changes at the start, then quiet");
        check(hair_of(worn)==CHOSEN&&contains(worn,b.look_head)&&contains(worn,SLEEPWEAR),"the chosen hair and body stay on, in the game's sleepwear");
        const int flips=b.flips;b.run(60);
        check(b.flips==flips,"and nothing changes for another minute");
        // Another scripted outfit of the same scene settles the same way.
        b.ask(b.wants());b.run(5);
        check(hair_of(worn)==CHOSEN&&b.flips-flips<=6,"another request of the scene settles as well");

        // A new haircut or clothes with more layers are never answered with the bed's outfit in the game's own call.
        auto l=worn;for(auto& i:l)if(i.h==CHOSEN)i.h=CUT;
        b.ask(l);check(!given,"a new haircut goes on as the game asked");
        l=body(who,b.own_head,STOCK);l.push_back({COAT,1});l.push_back({BOOTS,1});
        b.ask(l);check(!given,"a street outfit goes on as the game asked");
        // The very same clothes as the bed's request, but with boots: more than the bed's outfit has.
        g_activity.over=l;b.ask(l);check(!given,"even when it was the last one ours went over");

        // While a save or a loading screen holds the gate, nothing is given or put on.
        b.start(who,head);b.run(5);const int put=applied;hold="a save is in progress or queued";
        b.ask(b.wants());check(!given,"a save: the game's outfit is left as it is");b.poll=1e9;b.run(1);check(applied==put,"a save: nothing is put on");
        hold="";

        // The game asks for something slightly different every time: its outfit stays after eight turns.
        b.start(who,head);b.changing=true;b.run(30);
        check(lines==1&&b.flips<=24,"a request that always differs: eight turns, one line, then the game's outfit stays");
        check(contains(worn,b.look_head)&&contains(worn,SLEEPWEAR)&&story_ok(who,worn),"the outfit left on is whole and has the chosen head");
        // Never when that outfit has no head.
        b.start(who,head);b.changing=b.headless=true;b.run(10);
        check(lines==0&&applied>40,"an outfit without a head is never the one left on");
        b.start(who,head);b.headless=true;b.run(10);
        check(contains(worn,b.look_head)&&hair_of(worn)==CHOSEN&&b.flips<=6,"the same one without a head each time: ours in the game's own call");
    }
    // A copy of the character is answered as before: only a request with the story head.
    Bed b;b.start(PERSCHAR_LUCIA,LOOK_HEAD);b.run(5);
    GtRegs r;r.rcx=500;
    check(!g_activity.over.empty(),"there is a request ours went on over");
    check(!activity_answer(&r,PERSCHAR_LUCIA,0,true,g_activity.over)&&!r.given,"a copy that already has the chosen head is left as before");
    auto l=g_activity.outfit;for(auto& i:l)if(i.h==LOOK_HEAD)i.h=0x144e6ee3;
    check(activity_answer(&r,PERSCHAR_LUCIA,0,true,l)&&r.given,"a copy with the story head gets ours, as before");
    printf("PASS bed and shower turns: %d checks\n",passed);
}
"""

if __name__ == "__main__":
    wheel.run(code, "sleep_turns")
