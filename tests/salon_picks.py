"""The barber, beauty, nail and tattoo shops with a look on (#125, with #68, #50, #100 and #8).

A player's log, Lucia in the whole look of another person: the shop dressed its copy of her in the 30 pieces she wore,
then in the same 30 plus four of make-up, three times; then she got those 34 herself: bought. Up to 0.41.2 the gate gave
the 30 back each time. A new cut did show and was on her after she paid, until the game saved six seconds later and the
look's own hair came back; twice.

This replays those requests, in that order and with those piece numbers, through the gate's own work on a copy, on the
played character and in its tick. The person's look is a made-up one. Run python3 tests/salon_picks.py.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
barber = (root/'tests/barber_swaps.py').read_text()
exec(barber[:barber.index('int main(){')] + '"""')
gate = (src/'dressgate.inc').read_text()
rule = src/'salon.inc'
if 'start_dress' not in code:
    code = code.replace('bool dress_v2=false,', 'bool start_dress=true,dress_v2=false,', 1)
    code = code.replace('#include <cstring>\n', '#include <cstring>\n#include "core/redress.hpp"\n', 1)
if 'salon_picks' not in code:
    code = code.replace('bool dress_v2=false,', 'bool dress_v2=false,salon_picks=true,', 1)
code = code.replace('#include <cstring>\n', '#include <cstring>\n#include <array>\n#include <atomic>\n#include <memory>\n#include <set>\n', 1)
code = code.replace('enum State {Hold,On}', 'enum State {Off,Hold,On}', 1)
code += r"""
namespace hairwear {  // fitted hair samples: none in this test
constexpr uint32_t choppy=0;
bool available(uint32_t,const WearSet&){return false;}
bool mixed_cut(uint32_t,const WearSet&,const Row&,const Item&){return false;}
}
namespace vise { struct NativeHandle{uint64_t lo=0,hi=0;bool valid()const{return lo!=0;}}; }
struct GtRegs{uint64_t r9=0,r8=1,rdx=0,rcx=11;};
uint64_t g_base=1;
bool talk=false;
void gt_say(const char* f,...){if(!talk)return;va_list a;va_start(a,f);vprintf(f,a);va_end(a);puts("");}
""" + section('dressgate.inc', 'std::vector<Item> companion_clothes(', '// Keep the selected face/body. Every garment') + r"""
std::atomic<uint32_t> g_story_dresses{0},g_gt_seen_seq{0},g_outfit_epoch{1};
bool g_load_had_screen=false;
""" + section('dressgate.inc', 'struct GtGame {', 'std::map<uint32_t, GtGame> g_gt_game;') + r"""
std::map<uint32_t, GtGame> g_gt_game;
Row g_wd_seen;
struct GtOut {uint8_t look[16]={};Row want;double used=0;uint32_t who=0;};
std::vector<GtOut> g_gt_outs;
int g_gt_cur=-1,g_gt_pend=-1;
double g_gt_pend_at=0;
""" + section('dressgate.inc', 'struct StoryPending {', 'std::atomic<uint32_t> g_gt_other_amid') + section(
    'dressgate.inc', 'struct GtCopy {', 'std::atomic<uintptr_t> g_gt_copy_missed') + section(
    'dressgate.inc', 'GtCopy* gt_copy_of(', 'CompanionChoice g_companion;') + section(
    'dressgate.inc', 'inline bool gt_outer_top(', 'bool shower_active(uint32_t who);\nnamespace garment') .replace(
    'bool is_old(uint32_t h);', 'bool is_old(uint32_t){return false;}\nbool is_custom_look(uint32_t h,uint32_t){return wd_kind_of(h)>=31;}\nuint32_t look_sub(uint32_t){return 0;}') + section(
    'dressgate.inc', 'void gt_note_pick(', "// The game's own outfit seen for the first time") + section(
    'dressgate.inc', 'struct OriginalCheck {', 'void gt_hand(GtRegs* r, const uint8_t* look12)') + r"""
uint32_t g_gt_failed=0,g_gt_left=0,g_gt_done=0;
Row g_gt_test_last;
std::map<uint64_t,Row> collections;  // the game's outfits and ours, by their number
uint64_t number(const uint8_t* look){uint64_t n;memcpy(&n,look,8);return n;}
bool gt_read_raw(const uint8_t* look,Item* raw,uint32_t* n){
    const auto it=collections.find(number(look));
    if(it==collections.end())return false;
    std::copy(it->second.begin(),it->second.end(),raw);
    *n=it->second.size();return *n!=0;
}
std::set<uint32_t> refused,loading_files;  // pieces the game does not take at all; pieces whose files are not in
int gt_out_find(const Row& w){for(size_t i=0;i<g_gt_outs.size();++i)if(g_gt_outs[i].want==w)return int(i);return -1;}
int gt_out_make(const Row& w,std::string* why){
    for(const auto& i:w)if(refused.count(i.h)){if(why)*why="a piece is not taken";return -1;}
    GtOut o;const uint64_t id=0x0u+7000+g_gt_outs.size();memcpy(o.look,&id,8);o.want=w;
    collections[id]=w;g_gt_outs.push_back(o);return int(g_gt_outs.size())-1;
}
int gt_fits_raw(const uint8_t* look,uint64_t,uint64_t*){
    const auto it=collections.find(number(look));
    if(it==collections.end())return 0;
    for(const auto& i:it->second)if(loading_files.count(i.h))return -1;
    return 1;
}
int gt_out_of_look(const uint8_t* look){const auto n=number(look);return n>=7000 && n<7000+g_gt_outs.size()?int(n-7000):-1;}
alignas(16) uint8_t handed[16];
void gt_hand(GtRegs* r,const uint8_t* look){memcpy(handed,look,12);r->rdx=reinterpret_cast<uint64_t>(handed);}
std::string gt_diff(const Row&,const Row&){return {};}
std::string gt_hex(const uint8_t*,size_t){return {};}
void gt_kick_looks(double){}
int gt_body_hold(uint32_t,int,uint64_t){return -1;}
bool wheel_answer(GtRegs*,uint32_t,const Row&,uint64_t){return false;}
bool activity_answer(GtRegs*,uint32_t,uint64_t,bool,const Row&){return false;}
unsigned activity_layers(const Row&){return 3;}
struct Shower{void anticipate(uint32_t,uintptr_t,uint32_t,double){}void observe(uint32_t,uintptr_t,uint32_t,double,uint32_t){}} g_shower;
namespace iris_live{void seen(uint32_t,const Row&){}}
struct WdExact{Row items;double at=0;} g_wd_exact;
bool wd_exact_live(uint32_t){return false;}
bool gt_ped_live(uintptr_t){return true;}
bool gt_copy_skip(uintptr_t){return false;}
Row gt_recover_display(uint32_t,const Row&){return {};}
const char* gt_why_not(uint32_t who,bool=false){  // the reasons of the source this test can reach
    if(g_load_screen)return "a loading screen";
    if(story_saving())return "a save is in progress or queued";
    if(g_cc.open||g_subj.on)return "the editor is open";
    if(who!=PERSCHAR_JASON && who!=PERSCHAR_LUCIA)return "not Lucia or Jason";
    return "";
}
""" + ("redress::Steps g_gt_steps;\nuint32_t g_gt_steps_left=0;\n" if "g_gt_steps" in gate else "") + r"""int touched=0;
void cc_touch(){++touched;}
void gt_note_game(uint32_t who,Row pieces,bool from_game){
    if((who==PERSCHAR_LUCIA||who==PERSCHAR_JASON) && who==g_who_played && story_body::own(who,story_body::inspect(pieces)))
        g_native_style.observe(real_player_ptr(),g_load_over_gen,pieces,who);
    auto& g=g_gt_game[who];g.actor=real_player_ptr();g.load=g_load_over_gen;g.pieces=std::move(pieces);g.from_game=from_game;g.at=g_now;
}
""" + (rule.read_text() if rule.exists() else 'void salon_keep(){}\n') + section(
    'dressgate.inc', 'void gt_body(GtRegs* r, const uint8_t* look, uintptr_t caller, uint64_t token)\n{', 'void gt_body_safe(') + section(
    'dressgate.inc', 'void gt_copy_body(GtRegs* r, const uint8_t* look, uintptr_t caller, uint64_t token, uintptr_t ped)\n{', 'void gt_copy_body_safe(') + r"""
// A request that comes while the mod's tick runs is not answered; the tick puts it right.
struct Ped{uintptr_t ptr=0;bool valid()const{return ptr!=0;}};
Ped real_player_ped(){return {player};}
Row on_body;                          // what the played one shows
std::map<uintptr_t,Row> on_copy;      // ... and each copy
Row capture(Ped p){return p.ptr==player?on_body:on_copy[p.ptr];}
struct SRWLOCK{};
void AcquireSRWLockExclusive(SRWLOCK*){}
void ReleaseSRWLockExclusive(SRWLOCK*){}
SRWLOCK g_gt_miss_mx;
Item g_gt_miss_items[GT_MAX];
uint32_t g_gt_miss_n=0,g_gt_miss_old=0,g_gt_me_put=0;
double g_gt_own_at=0;
""" + section('dressgate.inc', 'struct MissedDress {', 'SRWLOCK g_gt_miss_mx') + r"""
MissedDress g_missed;
bool wheel_answer(GtRegs*,uint32_t,const Row&,uint64_t,const MissedDress*){return false;}
""" + section('dressgate.inc', 'void gt_missed_me()\n{', '// The look machines ask before they dress the played one') + r"""
void recheck(size_t i){
    const uint32_t who=g_who_played;const char* name="";const char* why_not=gt_why_not(who);
    auto& cp=g_gt_copies[i];
    auto capture=[&](vise::NativeHandle){return on_copy[cp.ptr];};
    cp.pend=-1;cp.repair_row.clear();cp.await_catalog=true;
""" + section('dressgate.inc', '            if (cp.await_catalog && !g_wd_kind_slots.empty()', '            if (cp.pend >= 0 && !story_ok(') + r"""
}
// ---- the game's side ----
int fails=0,checks=0;
std::string stage;
void check(const char* what,bool ok){++checks;if(!ok){++fails;printf("FAIL %s: %s\n",stage.c_str(),what);}}
constexpr uintptr_t shop=0x19e4ecd, maker=0x6e853a;
uint64_t next_look=100;
uint32_t who;
bool lucia(){return who==PERSCHAR_LUCIA;}
Row game_calls(uintptr_t ped,const Row& items,uintptr_t caller,bool played){
    alignas(16) uint8_t mem[16]{};
    const uint64_t id=next_look++;
    memcpy(mem,&id,8);collections[id]=items;
    GtRegs r;r.rcx=ped;r.rdx=reinterpret_cast<uint64_t>(mem);
    ++g_story_dresses;
    if(played)gt_body(&r,mem,caller,1);else gt_copy_body(&r,mem,caller,1,ped);
    return collections.at(number(reinterpret_cast<const uint8_t*>(r.rdx)));
}
void on_tick(){  // the mod's tick: the choice becomes a pick; then outfits whose files came in go on
    salon_keep();
    if(g_gt_pend>=0){
        if(!g_story_pending.current(real_player_ptr(),who,g_load_over_gen,g_wd_gen,g_story_dresses.load(),false))g_gt_pend=-1;
        else if(gt_fits_raw(g_gt_outs[size_t(g_gt_pend)].look,1,nullptr)==1){on_body=g_gt_outs[size_t(g_gt_pend)].want;g_gt_cur=g_gt_pend;g_gt_pend=-1;}
    }
    for(auto& c:g_gt_copies)if(c.pend>=0 && gt_fits_raw(g_gt_outs[size_t(c.pend)].look,1,nullptr)==1){
        on_copy[c.ptr]=g_gt_outs[size_t(c.pend)].want;c.cur=c.pend;c.pend=-1;
    }
}
Row preview(uintptr_t ped,const Row& items,uintptr_t caller=shop){
    g_now+=0.8;on_copy[ped]=game_calls(ped,items,caller,false);on_tick();return on_copy[ped];
}
Row dress(const Row& items){g_now+=0.5;on_body=game_calls(real_player_ptr(),items,shop,true);on_tick();return on_body;}
Row missed_preview(uintptr_t ped,const Row& items){  // the copy shows the game's list until the tick looks at it
    g_now+=0.8;on_copy[ped]=items;gt_copy_of(ped,true)->seen=g_now;
    for(size_t i=0;i<g_gt_copies.size();++i)if(g_gt_copies[i].ptr==ped)recheck(i);
    on_tick();return on_copy[ped];
}
Row missed_dress(const Row& items){
    g_now+=0.5;on_body=items;++g_story_dresses;
    std::copy(items.begin(),items.end(),g_gt_miss_items);g_gt_miss_n=items.size();
    g_missed={player,who,g_gt_seen_seq.load(),g_story_dresses.load(),g_outfit_epoch.load()};
    gt_missed_me();on_tick();return on_body;
}
Row plus(Row a,const Row& b){a.insert(a.end(),b.begin(),b.end());return a;}
Row without(Row a,std::initializer_list<uint32_t> out){
    std::erase_if(a,[&](Item i){return std::find(out.begin(),out.end(),i.h)!=out.end();});return a;
}
bool holds(const Row& row,const Row& all){for(const auto& i:all)if(std::count(row.begin(),row.end(),i)!=1)return false;return true;}
bool none(const Row& row,const Row& any){for(const auto& i:any)if(contains(row,i.h))return false;return true;}
bool same(Row a,Row b){
    auto less=[](Item x,Item y){return x.h==y.h?x.v<y.v:x.h<y.h;};
    std::sort(a.begin(),a.end(),less);std::sort(b.begin(),b.end(),less);return a==b;
}
// What the look's keeper wants on the body, over and over: it must never take the choice off again.
Row keeper(const Row& worn){return lucia()?want_from(worn):ol_want(worn);}
struct World{Row look,clothes,worn,own;uint32_t cut=0,dye=0,other_cut=0,third_cut=0;};
World begin(uint32_t person,bool v2){
    World w;who=person;sex=lucia()?1:2;
    g_wear={};g_salon_reset();
    g_who_played=g_cc_who=who;g_cfg.enabled=lucia();g_cfg.dress_v2=v2;g_cfg.skip.clear();g_cfg.remove.clear();
    g_dv2_admit=v2?dv2_admit_hook:nullptr;
    g_cfg.src_model=g_ol.model=g_full_model=lucia()?0x63073D1EE4A0783Aull:0x7BECE0542858499Bull;
    g_ol.who=PERSCHAR_JASON;
    g_game_cut=g_load_now=g_load_screen=saving=loading=activity=g_cc.open=g_subj.on=g_pe.on=false;
    refused.clear();loading_files.clear();collections.clear();g_gt_outs.clear();g_gt_copies.clear();on_copy.clear();
    g_gt_cur=g_gt_pend=-1;g_gt_game.clear();++g_load_over_gen;g_now+=1000;++g_wd_gen;
    slots.clear();
    const uint32_t places[]={0x378ad10c,0x3817131d,0x44925bfd,0xea24b45e,0x864b03ae,0x83bc550a};
    for(int i=0;i<6;++i){const uint32_t h=0xee000000u|(lucia()?0u:0x10u)|unsigned(i);w.look.push_back({h,WD_BASE});slots[h]=places[i];}
    w.cut=w.look[4].h;w.dye=w.look[5].h;
    // two more pieces of the person: skin and brows, as the look in the log had
    w.look.push_back({0xee000020,WD_BASE});slots[0xee000020]=0x7c50ad43;
    if(lucia())g_src_items=w.look;else g_ol.items=w.look;
    w.clothes=lucia()?Row{{0x18cd978d,WD_BASE},{0x29f12aa7,WD_BASE}}:Row{{0x250779e3,WD_BASE},{0x29f12aa7,WD_BASE}};
    w.worn=plus(w.look,w.clothes);
    for(const auto& p:story_body::lucia)if(lucia())w.own.push_back({p.h,p.variant});
    for(const auto& p:story_body::jason)if(!lucia())w.own.push_back({p.h,p.variant});
    w.other_cut=lucia()?0xc803c0b1u:0x02a9c05cu;w.third_cut=lucia()?0x0532d9d4u:0x1db87671u;
    for(auto h:{w.other_cut,w.third_cut})slots[h]=story_body::hair;
    on_body=dress(w.worn);
    return w;
}
"""
code = code.replace('g_salon_reset();', 'g_salon={};' if rule.exists() else '')
code += r"""
// The four pieces of make-up in the log. The first two lie on a person's own face; the game's list of places knows the
// others: the test gives the same.
const Item veil{0x2e50b2e8,WD_BASE},base_layer{0x5305781b,WD_BASE},lips{0xcd318bac,WD_BASE},eyes{0x21bbb052,WD_BASE},
           other_lips{0xd2078489,WD_BASE};
bool unlisted=false;  // the game's list of places does not say what the parts are
void make_up(){if(unlisted)return;slots[lips.h]=slots[other_lips.h]=0xd45cc3ce;slots[eyes.h]=0x637bc818;}
std::string tag(bool v2,const char* what){return std::string(lucia()?"Lucia":"Jason")+(v2?", dress_v2=1, ":", dress_v2=0, ")+what;}

void the_log(bool v2){
    auto w=begin(PERSCHAR_LUCIA,v2);
    stage=tag(v2,unlisted?"the log, parts of unknown kind":"the log");
    make_up();
    const uintptr_t copy=0x1256232800;
    const Row first=plus(w.worn,{veil,base_layer,lips,eyes}),second=plus(w.worn,{veil,base_layer,other_lips,eyes});
    saving=true;                                      // 18:02:49: a save runs while the shop makes its copy
    preview(copy,w.worn,maker);
    preview(copy,w.worn);
    saving=false;
    check("nothing chosen: the copy shows the look",same(preview(copy,w.worn),w.worn));
    auto shown=preview(copy,first);
    check("make-up shows on the copy",holds(shown,{lips,eyes}));
    check("... and the look and the clothes stay",holds(shown,w.worn) && story_ok(who,shown));
    check("... without the lead's own skin on another face",none(shown,{veil,base_layer}));
    shown=preview(copy,second);
    check("the next one in its place",holds(shown,{other_lips,eyes}) && none(shown,{lips}));
    shown=preview(copy,first);
    check("and back",holds(shown,{lips,eyes}) && none(shown,{other_lips}));
    check("looking alone buys nothing",g_wear.kinds.empty());
    dress(first);                                     // 18:03:22.826: paid
    check("bought make-up is on her",holds(on_body,{lips,eyes}) && holds(on_body,w.worn));
    check("... and a pick of F5",g_wear.has(36) && g_wear.kinds.at(36).size()==2 && wd_item_in(g_wear.kinds.at(36),lips.h));
    check("... which the character file keeps",touched>0);
    check("the look's keeper leaves it on",holds(keeper(on_body),{lips,eyes}));
    preview(copy,first);
    shown=preview(copy,on_body);                      // 18:03:25.259: the shop reads what she wears
    check("the copy of what she wears has it",holds(shown,{lips,eyes}));
    // 18:03:27 the hair: three cuts, whose files load for a moment, then the second one is paid
    const Row cut_a=plus(without(w.worn,{w.cut}),{{w.third_cut,WD_BASE}}),cut_b=plus(without(w.worn,{w.cut}),{{w.other_cut,WD_BASE}});
    loading_files={w.other_cut};
    shown=preview(copy,cut_b);
    check("a cut whose files load leaves the copy dressed",!shown.empty() && story_ok(who,shown));
    loading_files.clear();on_tick();
    check("... and goes on when they are in",holds(on_copy[copy],{{w.other_cut,WD_BASE},lips,eyes}) && !contains(on_copy[copy],w.cut));
    shown=preview(copy,cut_a);
    check("the next cut",contains(shown,w.third_cut) && !contains(shown,w.other_cut) && !contains(shown,w.cut));
    preview(copy,cut_b);
    loading_files={w.other_cut};
    dress(cut_b);                                     // 18:03:30.531: "native clothing now, selected body pending"
    loading_files.clear();on_tick();
    check("the new cut is on her",contains(on_body,w.other_cut) && !contains(on_body,w.cut));
    check("... with the make-up",holds(on_body,{lips,eyes}));
    const Row paid=on_body;
    saving=true;                                      // 18:03:36.575: the game saves
    check("while the game saves the look's keeper wants the same",same(keeper(on_body),paid));
    on_body=keeper(on_body);on_tick();                // 18:03:36.866: "dress(swap)"
    saving=false;
    check("after the save the cut is still on her",contains(on_body,w.other_cut) && !contains(on_body,w.cut));
    check("... and the make-up",holds(on_body,{lips,eyes}));
    ++g_load_over_gen;                                // a load: the game's stored outfit is her own again
    g_gt_copies.clear();on_tick();
    const Row home=plus(w.own,w.clothes);
    dress(home);
    check("after a load the look has the cut",contains(on_body,w.other_cut) && !contains(on_body,w.cut));
    check("... and the make-up",holds(on_body,{lips,eyes}) && story_ok(who,on_body));
}
void next_visit(uint32_t person,bool v2){  // F5's own pick first (#50), then the shop, then F5 again
    auto w=begin(person,v2);
    stage=tag(v2,"a pick of F5 and the shop");
    const uintptr_t copy=0x900000;
    g_wear.was[31]={{w.cut,WD_BASE}};g_wear.kinds[31]={{w.third_cut,WD_BASE}};++g_wd_gen;
    const Row mine=plus(without(w.worn,{w.cut}),{{w.third_cut,WD_BASE}});
    dress(mine);
    check("F5's cut is on",contains(on_body,w.third_cut));
    preview(copy,mine);
    const Row cut=plus(without(w.worn,{w.cut}),{{w.other_cut,WD_BASE}});
    auto shown=preview(copy,cut);
    check("the shop's cut shows over it",contains(shown,w.other_cut) && !contains(shown,w.third_cut) && !contains(shown,w.cut));
    check("the pick is still F5's",g_wear.kinds.at(31)==Row{{w.third_cut,WD_BASE}});
    preview(copy,mine);
    dress(mine);
    check("left without paying: F5's cut",contains(on_body,w.third_cut) && !contains(on_body,w.other_cut) &&
          g_wear.kinds.at(31)==Row{{w.third_cut,WD_BASE}});
    preview(copy,cut);dress(cut);
    check("paid: the shop's",contains(on_body,w.other_cut) && !contains(on_body,w.third_cut));
    check("... kept",g_wear.has(31) && g_wear.kinds.at(31)==Row{{w.other_cut,WD_BASE}});
    check("... and the way back to the look's own",g_wear.was.at(31)==Row{{w.cut,WD_BASE}});
    // a second copy, made later: another cut there
    const Row again=plus(without(w.worn,{w.cut}),{{w.third_cut,WD_BASE}});
    preview(copy+64,cut);
    shown=preview(copy+64,again);
    check("another cut later shows too",contains(shown,w.third_cut) && !contains(shown,w.other_cut));
    dress(again);
    check("... and stays",contains(on_body,w.third_cut) && g_wear.kinds.at(31)==Row{{w.third_cut,WD_BASE}});
    // F5's Reset of the hair: the look's own again
    g_wear.kinds.erase(31);g_wear.was.erase(31);++g_wd_gen;
    dress(w.worn);
    check("Reset in F5 gives the look's own hair",contains(on_body,w.cut));
}
void on_the_own_list(uint32_t person,bool v2){  // the game's stored outfit is the lead's own (16 pieces in the log after a save)
    auto w=begin(person,v2);
    stage=tag(v2,"the shop starts from the lead's own body");
    make_up();
    const uintptr_t copy=0x910000;
    const Row home=plus(w.own,w.clothes);
    dress(home);
    const Row before=on_body;
    check("the look is on",story_ok(who,before) && !story_body::own(who,story_body::inspect(before)));
    check("the copy shows it",same(preview(copy,home),before) || holds(preview(copy,home),w.clothes));
    auto shown=preview(copy,plus(home,{lips,eyes}));
    check("make-up over the look",holds(shown,{lips,eyes}) && holds(shown,w.look));
    check("no piece of the lead",none(shown,w.own));
    dress(plus(home,{lips,eyes}));
    check("bought",holds(on_body,{lips,eyes}) && holds(on_body,w.look) && none(on_body,w.own) && g_wear.has(36));
}
void while_the_mod_works(uint32_t person,bool v2){  // the same requests, in the middle of the mod's tick
    auto w=begin(person,v2);
    stage=tag(v2,"requests during the mod's tick");
    make_up();
    const uintptr_t copy=0x915000;
    const Row chosen=plus(w.worn,{lips,eyes}),other=plus(w.worn,{other_lips,eyes});
    missed_preview(copy,w.worn);
    check("missed: the choice shows",holds(missed_preview(copy,chosen),chosen));
    check("then one that is answered",holds(preview(copy,other),other) && none(on_copy[copy],{lips}));
    missed_dress(other);
    check("a missed purchase is on",holds(on_body,other) && none(on_body,{lips}));
    check("... and kept",g_wear.has(36) && wd_item_in(g_wear.kinds.at(36),other_lips.h));
    check("the look's keeper leaves it on",holds(keeper(on_body),{other_lips,eyes}));
    dress(w.worn);
    check("the game's next outfit has it too",holds(on_body,other));
}
void clothes_shop(uint32_t person,bool v2){  // another shirt is no choice of this kind
    auto w=begin(person,v2);
    stage=tag(v2,"the clothes shop");
    make_up();
    const uintptr_t copy=0x920000;
    const Item shirt{lucia()?0x250779e3u:0xdc09f658u,WD_BASE};
    const Row other=plus(without(w.worn,{w.clothes[0].h}),{shirt});
    preview(copy,w.worn);
    auto shown=preview(copy,other);
    check("the shirt shows",contains(shown,shirt.h) && !contains(shown,w.clothes[0].h) && holds(shown,w.look));
    dress(other);
    check("... and is on",contains(on_body,shirt.h) && holds(on_body,w.look));
    check("no pick of the wardrobe",g_wear.kinds.empty());
    // an outfit that brings its own make-up (a costume): clothes and make-up at once is an outfit, not a choice
    preview(copy,w.worn);
    shown=preview(copy,plus(other,{lips,eyes}));
    check("a costume's make-up is not a choice",none(shown,{lips,eyes}));
    dress(plus(other,{lips,eyes}));
    check("... nor kept",none(on_body,{lips,eyes}) && g_wear.kinds.empty());
}
void other_times(uint32_t person,bool v2){  // story, loads, F5, another character: as before
    auto w=begin(person,v2);
    stage=tag(v2,"not a shop");
    make_up();
    const uintptr_t copy=0x930000;
    const Row chosen=plus(w.worn,{lips,eyes});
    bool* const flags[]={&g_game_cut,&g_load_now,&g_load_screen,&g_bs_on,&g_wear_cross,&g_story_manual,&g_story_editor_hide,
                         &g_cc.open,&g_subj.on,&g_pe.on,&loading,&activity};
    for(auto* flag:flags){
        preview(copy,w.worn);
        *flag=true;
        preview(copy,chosen);dress(chosen);
        *flag=false;
        on_tick();
        check("nothing is kept",g_wear.kinds.empty());
        g_now+=1000;
    }
    // The scene's own copy got the make-up (bruises, blood, a party's lipstick). Dressed like that afterwards is no purchase.
    for(auto* flag:flags){
        preview(copy,w.worn);
        *flag=true;preview(copy,chosen);*flag=false;
        g_now+=5;dress(chosen);on_tick();
        check("what a scene puts on its copy is not bought",g_wear.kinds.empty());
        g_now+=1000;
    }
    // ... but a scene while they pay does not lose what was chosen before it
    preview(copy,w.worn);preview(copy,chosen);
    g_game_cut=true;preview(copy,chosen);g_game_cut=false;
    dress(chosen);on_tick();
    check("chosen before a scene, paid after it",g_wear.has(36) && holds(on_body,{lips,eyes}));
    w=begin(person,v2);make_up();
    preview(copy,w.worn);preview(copy,chosen);
    ++g_load_over_gen;dress(chosen);
    check("a choice from before a load is not a purchase",g_wear.kinds.empty() && none(on_body,{lips,eyes}));
    preview(copy,w.worn);preview(copy,chosen);
    g_now+=700;dress(chosen);
    check("nor one from ten minutes ago",g_wear.kinds.empty());
    dress(chosen);
    check("nor an outfit no copy has shown",g_wear.kinds.empty() && none(on_body,{lips,eyes}));
}
void refused_piece(uint32_t person,bool v2){  // the game does not take the choice on this body: as 0.41.2, never an empty body
    auto w=begin(person,v2);
    stage=tag(v2,"a piece the game refuses");
    make_up();
    const uintptr_t copy=0x940000;
    refused={lips.h};
    preview(copy,w.worn);
    auto shown=preview(copy,plus(w.worn,{lips,eyes}));
    check("the copy keeps the look",same(shown,w.worn));
    dress(plus(w.worn,{lips,eyes}));
    check("so does the character",same(on_body,w.worn) && g_wear.kinds.empty());
}
void shaved(bool v2){  // taking a beard off is a choice too
    auto w=begin(PERSCHAR_JASON,v2);
    stage=tag(v2,"a beard taken off");
    const Item beard{0xee000030,WD_BASE};
    slots[beard.h]=0x129c4311;
    g_ol.items.push_back(beard);
    const Row worn=plus(w.worn,{beard});
    dress(worn);
    const uintptr_t copy=0x950000;
    check("the look's beard shows",contains(preview(copy,worn),beard.h));
    auto shown=preview(copy,w.worn);
    check("shaved on the copy",!contains(shown,beard.h) && holds(shown,w.worn));
    dress(w.worn);
    check("shaved for good",!contains(on_body,beard.h) && g_wear.has(33) && g_wear.kinds.at(33).empty());
    check("the look's keeper leaves it off",!contains(keeper(on_body),beard.h));
}
void earrings(uint32_t person,bool v2){  // #100: a person's nose ring, and Reset in F5, which holds the lead's own earrings
    auto w=begin(person,v2);
    stage=tag(v2,"earrings");
    const Item ring{0xee000040,WD_BASE},loops{0xee000041,WD_BASE},studs{0xee000042,WD_BASE};
    slots[ring.h]=0x1b2ae76c;slots[loops.h]=slots[studs.h]=0x0f327cc6;
    (lucia()?g_src_items:g_ol.items).push_back(ring);
    const Row worn=plus(w.worn,{ring});
    const uintptr_t copy=0x955000;
    dress(worn);
    preview(copy,worn);
    auto shown=preview(copy,plus(worn,{studs}));
    check("chosen earrings show beside the look's nose ring",holds(shown,{studs,ring}));
    dress(plus(worn,{studs}));
    check("... and stay",holds(on_body,{studs,ring}) && holds(keeper(on_body),{studs,ring}) && g_wear.has(39));
    g_wear={};g_wear.was[39]={ring};g_wear.kinds[39]={loops};++g_wd_gen;g_gt_copies.clear();
    const Row reset=plus(w.worn,{loops});
    dress(reset);
    preview(copy+64,reset);
    shown=preview(copy+64,plus(w.worn,{studs}));
    check("others show in place of the ones Reset put on",holds(shown,{studs}) && none(shown,{loops}));
    dress(plus(w.worn,{studs}));
    check("... and stay too",holds(on_body,{studs}) && none(on_body,{loops}) && g_wear.kinds.at(39)==Row{studs});
}
void many(uint32_t person,bool v2){  // every cut of the catalogue: shown, bought, kept over a save, taken back
    auto w=begin(person,v2);
    stage=tag(v2,"every cut");
    const uintptr_t copy=0x960000;
    int n=0,seen=0,kept=0,saved=0;
    for(const auto& p:wd::PIECES){
        if(p.cat!=31 || !wd_fits(p,sex) || contains(w.look,p.h))continue;
        const Item cut{p.h,WD_BASE};
        slots[cut.h]=story_body::hair;
        const Row game=plus(without(w.worn,{w.cut}),{cut});
        ++n;
        preview(copy+n*64,w.worn);
        seen+=story_style::single(preview(copy+n*64,game),31)==cut;
        dress(game);
        kept+=story_style::single(on_body,31)==cut && g_wear.has(31);
        saving=true;on_body=keeper(on_body);on_tick();saving=false;
        saved+=story_style::single(on_body,31)==cut;
        g_wear={};++g_wd_gen;g_gt_copies.clear();
        dress(w.worn);
    }
    printf("  %s: %d cuts, %d shown, %d kept, %d still on after a save\n",stage.c_str(),n,seen,kept,saved);
    check("all of them",n>100 && seen==n && kept==n && saved==n);
}
#ifdef SALON
void switched_off(bool v2){  // salon_picks=0: 0.41.2, but the bought cut stays while the game saves
    auto w=begin(PERSCHAR_LUCIA,v2);
    stage=tag(v2,"salon_picks=0");
    make_up();
    g_cfg.salon_picks=false;
    const uintptr_t copy=0x970000;
    preview(copy,w.worn);
    check("make-up does not show",same(preview(copy,plus(w.worn,{lips,eyes})),w.worn));
    const Row cut=plus(without(w.worn,{w.cut}),{{w.other_cut,WD_BASE}});
    check("a cut does",contains(preview(copy,cut),w.other_cut));
    dress(cut);
    check("nothing becomes a pick",g_wear.kinds.empty() && contains(on_body,w.other_cut));
    g_cfg.salon_picks=true;
}
#endif
int main(int argc,char**){
    talk=argc>1;
    g_wd_kind_slots.resize(WD_N);
    for(bool v2:{false,true}){
        the_log(v2);
        unlisted=true;the_log(v2);unlisted=false;
        for(auto person:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
            next_visit(person,v2);on_the_own_list(person,v2);while_the_mod_works(person,v2);clothes_shop(person,v2);other_times(person,v2);refused_piece(person,v2);
            earrings(person,v2);many(person,v2);
        }
        shaved(v2);
#ifdef SALON
        switched_off(v2);
#endif
    }
    printf("%s: %d checks, %d failed\n",fails?"FAIL":"PASS",checks,fails);
    return fails?1:0;
}
"""
code = code.replace('#include <cstring>\n', '#include <cstring>\n#include <cstdarg>\n' + ('#define SALON 1\n' if rule.exists() else ''), 1)
with TemporaryDirectory() as folder:
    exe = Path(folder)/'salon'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', '-I', src,
                    '-x', 'c++', '-', '-o', exe], input=code, text=True, check=True)
    sys.exit(subprocess.run([exe, *sys.argv[1:]]).returncode)
