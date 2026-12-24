"""Replay wardrobe repairs and editor preview cancellation against a fake game."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

src=Path(__file__).resolve().parents[1]/'source/src'
def section(file,start,stop):
    text=(src/file).read_text()
    index=text.index(start)
    return text[index:text.index(stop,index) if stop is not None else None]+'\n'

code=r"""
#include <algorithm>
#include <cassert>
#include <sstream>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "core/layer_repair.hpp"
""" + section('plugin.cpp','struct Item {','bool g_pool_ok') + section(
    'wear.inc','#include "wardrobe.inc"','struct WdKit {') + section(
    'wear.inc','struct WdExtra {','// The game takes a put-on') + section(
    'wear.inc','constexpr int WD_XARG','// fits the body:') + r"""
namespace zt { constexpr uint32_t CHILD_ITEMS[]={0xffffffffu}; }
double g_now=0;
void logf(const char*,...){}
struct WdOff{bool said=false,owner_in=false;double until=0;};
std::map<uint32_t,WdOff> g_wd_extra_off;
bool wd_extra_usable(uint32_t){return true;}
bool wd_look_piece(uint32_t){return false;}
uint32_t wd_slot(uint32_t);
int wd_kind_of(uint32_t h){
    if(h==0xb7a8b93d || h==0xdd6dd556 || h==0xb84d5351)return 7;
    if(h==0x8be4b594)return 6;
    if(h==0x34fc6d17)return 13;
    if(h==0xafd953d3)return 22;
    if(h==0xfe65abc4)return 24;
    if(h==0xc69879c5 || h==0x5a1c0e77)return 19; // the synthetic masks share one slot
    const auto*p=wd_find(h);return p?p->cat:-1;
}
struct WdKit {std::vector<uint32_t> items;};
std::vector<WdKit> g_wd_kits;
std::vector<std::vector<uint32_t>> g_wd_kind_slots(1);
constexpr uint32_t cutSlot=101,colourSlot=102,tieSlot=103;
constexpr Item unknownCut{0x1234abce,WD_BASE},unknownTie{0x1234abcf,WD_BASE};
bool forcedOverlap=false;
std::vector<uint32_t> g_shared_place; // pieces given one extra common place
std::vector<uint32_t> wd_places(uint32_t h){
    if(std::find(g_shared_place.begin(),g_shared_place.end(),h)!=g_shared_place.end())return {h,0x5ea7ed00};
    if(forcedOverlap && wd_kind_of(h)==38)return {0x13090c0c};
    if(forcedOverlap && wd_kind_of(h)>=0 && wd_kind_of(h)<=5)return {h,0x12345678};
    if(g_wd_kind_slots.size()==WD_N){
        if(h==0xae3555cf)return {cutSlot,colourSlot}; // synthetic compound kit
        if(wd_kind_of(h)==31 || h==unknownCut.h)return {cutSlot};
        if(wd_kind_of(h)==32)return {colourSlot};
        if(h==unknownTie.h)return {tieSlot};
    }
    // The saved watch and this second watch use distinct places in the game.
    if(h==0x0aad7ffb || h==0xd6ee987e || h==0x4275e4af || h==0x887bdc26)return {0x192e2c0b};
    const int k=wd_kind_of(h);
    if(k==23)return {0x7fe84e9e};
    return {k>=22 && k<=25 ? unsigned(k):h};
}
bool wd_share_place(const std::vector<uint32_t>& a,const std::vector<uint32_t>& b){
    for(auto h:a)if(std::find(b.begin(),b.end(),h)!=b.end())return true;
    return false;
}
bool wd_fits_sex(uint8_t x,int s){return !x||!s||x+s==3;}
bool wd_fits(const wd::Piece&p,int sex){return wd_fits_sex(p.sex,sex);}
bool choppyAvailable=true;
bool wd_usable(const wd::Piece& p){return choppyAvailable || p.h!=0x5063c02au;}
""" + section('wear.inc','bool wd_in_kind(int k,','// a catalog piece the game takes') + r"""
bool contains(const std::vector<Item>& v,uint32_t h){
    return std::any_of(v.begin(),v.end(),[h](auto x){return x.h==h;});
}
#include "face_copy.inc"  // WearSet::face (Copy face); no face is copied in this test
std::vector<Item> wd_face_on(const std::vector<Item>& c,const facecopy::Face&){return c;}
std::vector<Item> wd_head_guard(const std::vector<Item>& c){return c;}
bool wd_face_place(uint32_t){return false;}  // Copy face: no face copied here
""" + section('wear.inc','struct WearSet {','WearSet g_wear;') + r"""
int wardrobe_test(){
    unsigned count=0, casual=0;
    for(const auto& p:wd::PIECES){
        const uint32_t h=p.h;
        const Item picked=wd_arg_item(int(&p-wd::PIECES));
        const bool open=p.cat==1 && p.sex==2 &&
            (!strcmp(wd::STR[p.name],"Hawaiian Shirt") || !strcmp(wd::STR[p.name],"Cuban Shirt"));
        const bool shirt=open || (p.cat==1 && !strcmp(wd::STR[p.name],"Worn Casual Shirt"));
        const uint32_t first=open?0x312b3086u:0x4d27f6a9u,second=open?0xd0e9dcbfu:0x823a5278u;
        casual+=open;
        assert(picked.h==h && picked.v==(p.style?p.style:WD_BASE));
        assert(wd_catalog_item(h,0x12345678).v==0x12345678);
        if(shirt)assert(picked.v==first);
        if(!shirt)continue;
        ++count;
        char line[96];
        snprintf(line,sizeof line,"wear 1 %08x:44e21c90",h);
        WearSet saved;
        assert(wd_read_line(line,saved));
        std::vector<Item> before={{0x6675a3a8,WD_BASE},{h,WD_BASE},{0x29f12aa7,WD_BASE}};
        auto good=before;good[1].v=first;
        auto other=before;other[1].v=second;
        auto live=before;
        assert(!wd_repair_present(live,{0x12345678,WD_BASE}) && live==before);
        assert(wd_repair_present(live,{h,WD_BASE}) && live==good);
        assert(!wd_repair_present(live,{h,WD_BASE}) && live==good);
        live=before;
        assert(wd_repair_present(live,{h,second}) && live==other);
        if(open){
            live=before;
            assert(wd_repair_present(live,{h,0x3e73c25eu}) && live[1].v==0x3e73c25eu);
            assert(wd_merge(live,saved)==live);
        }
        live=before;live.push_back(before[1]);
        assert(!wd_repair_present(live,{h,WD_BASE}) && live[1]==before[1]);
        assert(wd_merge(before,saved)==good);
        assert(!wd_same(before,good) && !wd_same(good,before));
        assert(wd_same(other,good) && wd_merge(other,saved)==other);
        assert(wd_merge(before,{})==before);
        assert(wd_merge(good,saved)==good);
        assert(wd_merge({},saved).at(0)==picked);
        saved.kinds[1][0].v=second;
        assert(wd_merge(before,saved)==other);
        saved.kinds[1][0].v=0;
        assert(wd_merge(before,saved)==good);
    }
    assert(count==25 && casual==19);
    // Burger Shot Staff AA woman 00, Surprise Me > Clothes, 16 Dec.
    WearSet reported;
    for(auto line:{"wear 1 0300020b:44e21c90","wear 10 4a035119:44e21c90","wear 15 c58c715f:44e21c90"})
        assert(wd_read_line(line,reported));
    std::vector<Item> live{{0x806b7d17,WD_BASE},{0x2d338191,WD_BASE},{0x0300020b,WD_BASE},
                           {0x4a035119,WD_BASE},{0xc58c715f,WD_BASE}};
    auto fixed=live;
    fixed[2].v=0x312b3086;
    assert(wd_merge(live,reported)==fixed && wd_merge(fixed,reported)==fixed);
    assert(!wd_satisfied(live,reported) && wd_satisfied(fixed,reported));
    printf("PASS 25 shirt colours, native states, keeper convergence, untouched outfits and %zu catalogue pieces\n",std::size(wd::PIECES));
    return 0;
}
"""
# Exercise the production transaction against a cancellable fake wardrobe.
code+=r"""
#include <atomic>
uint32_t g_who_played=11,g_cc_who=11,g_load_over_gen=0,g_wd_gen=1;
std::atomic<uint32_t> g_outfit_epoch{0},g_story_dresses{0};
uintptr_t actor=123;
uintptr_t real_player_ptr(){return actor;}
#include "layer_trace.inc"
struct Handle {int lo=1,hi=2;bool valid() const{return lo!=0;}};
Handle real_player_ped(){return {};}
WearSet g_wear;
const WearSet* wd_confirmed_for_save(const WearSet*);
struct {bool enabled=true;uint64_t src_model=0;unsigned source_kit=0;bool source_clothes=false,refused_outfit=true,f5_close_sure=true,look_stays=true;}g_cfg;
struct {bool open=false,cmp=false;int page=0;}g_cc;
struct {bool on=false,look=false,dirty=false;int look_apply=0,model=0;uint32_t who=0;WearSet wear;std::vector<Item> look_items;std::string label;void changed(){assert(false);}}g_pe;
struct {bool on=false,cross=false;uint32_t real_who=0;uintptr_t ptr=0;Handle h;}g_subj;
struct {bool pending=false;}g_cc_release;
bool g_load_now=false,g_load_screen=false,g_hl_transition=false,g_game_cut=false,g_bs_on=false;
bool g_pool_ok=true,g_req_ok=true;
bool freshLead=true;
bool who_fresh(){return freshLead;}
bool ol_busy(){return false;}
bool story_saving(){return false;}
bool ch_hold(){return false;}
bool coll_valid(uint32_t c){return c==0xf00d;}
enum class Stage{Ready};
Stage g_stage=Stage::Ready;
uint32_t g_pending=0,PERSCHAR_LUCIA=11;
using Outfit=std::vector<Item>;
Outfit worn,queue,g_wd_seen;
Outfit playerList; Outfit capture(Handle h,bool* ok=nullptr){if(ok)*ok=true;return h.lo==1&&!playerList.empty()?playerList:worn;}
namespace layer1021 {
bool enabled=false;
int calls=0;
int equip(Handle,uintptr_t,Item i,bool first){
    if(!enabled)return -1;
    ++calls;
    if(first)return 0;
    worn.push_back(i);return 1;
}
}
Outfit coll_items(uint32_t,bool* complete=nullptr){if(complete)*complete=true;return queue;}
unsigned applies=0;
void logf(const char*,...);
struct Put {
    int st=0; double at=0;uint32_t coll=0;
    std::pair<uint64_t,uint64_t> req{};
    void drop(){st=0;}
""" + section('wardrobe_backend_1021.inc','    bool expired() const','    // 1 on,') + r"""
    bool ask(const Outfit& w,std::string*){st=1;at=g_now;queue=w;++coll;return true;}
    int poll(Handle,const Outfit* expected=nullptr){assert(st==1);assert(!expected||*expected==queue);worn=queue;++applies;++g_story_dresses;drop();return 1;}
}g_wd_keep;
""" + section('orig.inc','std::vector<Item> orig_sorted(','std::string orig_list(')+r"""
int g_gt_pend=-1,g_story_manual=0,sex=1;
bool orig_due_for(uint32_t){return false;}
const char* bs_unsafe(Handle,bool){return "";}
bool bs_game_switching(){return false;}
bool complete=true;
bool story_ok(uint32_t,const Outfit&){return complete;}
int wd_hold_set(const WearSet&){return 2;}
int wd_main_sex(uint32_t){return sex;}
int wd_clothing_body(){return sex;}
struct Dress{double at=0; Outfit pieces; bool from_game=true;};
std::map<uint32_t,Dress> g_gt_game;
constexpr uint32_t PERSCHAR_JASON=12;
extern const WearSet* g_wd_bake_saved;
bool g_wear_cross=false,gate=false,keep=false;
bool mirrorNative=false;
uint64_t g_full_model=0;
uint32_t g_full_edit=0;
""" + section('creator.inc','std::map<int,std::vector<Item>> g_game_open_clothes,','struct CcOpeningOutfit {') + section('creator.inc','bool full_look_edited()','bool g_wd_changed_in_subj =') + '\nnamespace body_preset {void compose(uint32_t,std::vector<Item>&){}}\n' + r"""
bool game_layers(uint32_t who){
    // With no net change on the played body, the game owns clothing again.
    return keep || (mirrorNative && g_subj.on && g_subj.real_who==who && !wardrobe_edited(who));
}
bool gt_active(uint32_t){return gate;}
bool gt_choice_piece(uint32_t,uint32_t){return true;}
""" + section('dressgate.inc','inline bool gt_outer_top(', '// A piece the game itself chose') + r"""
#include "hairfit.inc"
#include "hairwear.inc"
std::string g_cc_note,g_cc_later_note;
std::atomic<uint64_t> g_panel_asked{0};uint64_t ticks=1000;uint64_t GetTickCount64(){return ticks;}  // cc_ev: when the X was pressed (tests/steady_panel.py)
void wd_kind_changed(int, const std::string&, bool);
bool g_wd_changed_in_subj=false;
#include "wardrobe_preview.hpp"
SuPrev g_sup;
SuPrev::Owner su_owner();
""" + section('creator.inc','bool su_hair_fit_available()\n{','// shop-ui: a reset waiting') + r"""
bool g_wheel_picked=false;
bool wheel_current(uint32_t){return true;}
bool activity=false;
bool shower_active(uint32_t){return activity;}
Outfit g_wheel_picks;
namespace wheel {
constexpr int kinds[]={17,18,19,20,21,26,27,28};
bool accessory(const Item&){return false;}
}
""" + section('dressgate.inc','bool gt_steps_aside(', 'bool shower_active(') + section(
    'dressgate.inc','WearSet g_gt_eff;', '// The game\'s own outfit seen for the first time') + r"""

// Use the editor's actual request, retry and close logic. Only the game
// decides whether it accepts a request and when the outfit becomes visible.
struct CcDoll {
    enum { On=1 }; int st=On,mir=0; Handle h; uintptr_t ptr=456; uint32_t who=0;
    bool crossed=false;bool look=false,look_put=false,mir_ok=false; Outfit look_items,mirror; double at=0,dressed_at=0;
    bool veiled=false;
} g_doll;
Outfit g_src_items;
uint32_t g_src_head=0;
std::unordered_set<uint32_t> g_wd_mask_ids;
bool exists(Handle){return true;}
bool full_pending(uint32_t){return false;}
int wd_hold_look(uint32_t){return 1;}
int hold_outfit(int,int){return 1;}
int npc_own_kit(){return 1;}
Outfit npc_own(){return worn;}
std::string wd_who(){return "Test";}
std::string wd_names(const std::vector<uint32_t>&){return {};}
struct TbBake {
    bool on=false,changed=false,pe=false,cross=false,subj_changed=false,pe_dirty=false;
    uint32_t owner=0;
    WearSet saved,ours;
} g_tb;
double g_tb_pause_at=0;
void tb_cam_back(const char*){}
bool dirty=false;
void cc_touch(){dirty=true;}
const WearSet* tb_file_set();
""" + section('creator.inc','bool su_tryon_on() {','// Keep suggestion rows') + section(
    'creator.inc','const WearSet& su_wear_for_file()\n{','// the kinds worn over') + section(
    'thumbs.inc','const WearSet* tb_file_set()','double g_tb_pause_at') + section(
    'thumbs.inc','bool tb_set_same(', '// TIMING (r301)') + r"""
WearSet& wd_cur(){return g_pe.on?g_pe.wear:g_wear;}
bool wd_bare_for(uint32_t){return false;}
bool wd_cross_look(uint32_t){return false;}
std::vector<uint32_t> wd_cross_left(bool,const Outfit&,const Outfit&,const WearSet&,const std::vector<uint32_t>&){return {};}
Outfit wd_main_base(uint32_t,const Outfit& cur){return cur;}
namespace vise {using NativeHandle=Handle;}
using Request=std::pair<uint64_t,uint64_t>;
void wd_follow_kept_shirt(int,bool); // wd_press is included after the copy tick here
// wardrobe_kept.inc (tests/kept_rows.py): a starred row of an earlier session is asked of the game first
int kept_asked=0;
bool kept_loaded=true;
bool wd_kept_wake(size_t at){
    auto& x=g_wd_extra[at];
    if(!x.back)return true;
    ++kept_asked;
    if(kept_loaded)x.back=false;
    return kept_loaded;
}
enum class Response { OK, Refuse, Fail, Timeout, Delayed };
Response response=Response::OK;
int requests=0,collections=0;
const Item mask{0xc69879c5,WD_BASE};
const Outfit trial={{33,7},mask,{11,9}};
uint32_t coll_new(){assert(!collections);++collections;return 0xf00d;}
void coll_release(uint32_t c){assert(coll_valid(c) && collections==1);--collections;}
void insert_items(uint32_t,const Outfit& items,int*,std::string*,std::vector<uint32_t>*){queue=items;}
void wd_extra_refused(uint32_t){}
bool internal_request(uint32_t){++requests;return response!=Response::Refuse;}
Request coll_request_id(uint32_t c){return {c,0};}
bool tw_wait(Handle){return false;}
bool request_loaded(Request){return response!=Response::Timeout;}
bool wd_preview_complete(const Outfit& a,const Outfit& b){return a==b;}
bool wd_prepare_close(uint32_t,Outfit&,Outfit&){return true;}
bool story_collection_ok(Handle,uint32_t){return true;}
bool apply_request(Handle,Request){
    if(response==Response::Fail)return false;
    ++applies;
    // The game can displace the cap and jewellery when it equips a mask.
    if(response!=Response::Delayed)worn=contains(queue,mask.h)?trial:queue;
    return true;
}
#include "stream_backend_1021.inc"
""" + section('wear_ui.inc','bool wd_exact_same(', 'bool wd_exact_live(') + section(
    'wear_ui.inc','std::vector<Item> wd_on_main(', '// A worn piece in one of the kinds') + section(
    'wear_ui.inc','#include "wardrobe_backend_1021.inc"','std::string wd_names(') + section(
    'wear_ui.inc','#include "wardrobe_delivery.hpp"', '// ---- Note 7i') + section(
    'wear_ui.inc','struct WdExact {','void orig_match_close(') + r"""
double g_wd_keep_kick=0;
bool g_own_back_real=false;
void orig_match_close(const WdExact&){}
""" + section('wear_ui.inc','bool wd_exact_live(', '// orig.inc\'s match line') + section(
    'dressgate.inc','bool shower_active(uint32_t who);','bool g_game_cut =') + section(
    'dressgate.inc','void finish_outfit(', '// Removing a look') + r'''
struct OwnerForTest {bool in=false;};
std::map<uint64_t,OwnerForTest> g_wd_owner;
namespace story_body {
    bool essential(uint32_t place){return place==999;}
    uint32_t place(uint32_t h){return h==0xdeadbeef?999:0;}
}
const wd::Piece* wd_piece_of_item(uint32_t h){return wd_find(h);}
#include "story_style.inc"
#include "garment.inc"
''' + section(
    'thumbs.inc','void tb_stop(const char* why)\n{','    g_cc_note = b.note;') + r"""
}
enum { A_WD_PIECE, A_WD_HAIR_FIT, A_WD_NONE, A_WD_OWN, A_WD_DEFAULT };
struct OrigKeep { Outfit deflt; } defaults;
const OrigKeep& orig_read(uint32_t){return defaults;}
void cr_default(int);
struct CcRow {int act,arg;bool on=false;};
struct CcView {int sel;std::vector<CcRow> rows;};
struct {double used=0,kb=0;}g_cpad;
bool g_su_preview=true,g_su_reselect=false;
bool simulateSlot=false;
uint32_t wd_slot(uint32_t x){return !simulateSlot?0:(x==0xedb94a31?0x3f50f104:x==0x2bccc7b5?0xe067789f:x==0xc2896a70||x==0x4c5414fe||x==0x1d93b99c?0xb7174333:x);}
""" + section('wear.inc','struct WdPage {','static_assert(std::size(WD_SHORT)') + section(
    'creator.inc','enum CcPage {','constexpr int A_WHO_CARD') + section(
    'creator.inc','bool cc_is_wd(int pg)','enum CcAct {') + section(
    'wear_ui.inc','std::string wd_lower(', '// the body in the editor') + section(
    'wear_ui.inc','uint32_t wd_worn_choice(', '// Offer an explicit try-on.') + section(
    'wear_ui.inc','void wd_changed(', '    case A_WD_JUMP:') + section(
    'wear_ui.inc','    case A_WD_HAIR_FIT:', '    case A_WD_RESET:') + r"""
    default:assert(false);
    }
}
#include "cat_reset.inc"
#include "garment_rgb.hpp"
namespace clothing_rgb { std::vector<Choice> choices; }
bool cc_ui3_on(){return false;}  // ui3 (12-19): the 0.40 layout and words (tests/tryon.py covers the ui3 words)
""" + section('creator.inc','std::vector<int> su_covers(int k);','// shop logic: trying on.') + section('creator.inc','std::vector<int> su_covers(int k)\n{', 'void su_prev_back(const char* why)\n{') + section(
    'thumbs.inc','void tb_on_press(int act)\n{','// Esc while the curtain') + section(
    'creator.inc','void su_prev_back(const char* why)\n{','// Enter / A or a click on a row') + section(
    'creator.inc','bool su_prev_press(const CcRow& r)\n{','// shop logic: a wardrobe page') + r"""

// A hover can finish before the copy's second wardrobe sample. Exercise the
// first mask on a clean copy, both as a try-on and as a temporary card photo.
void first_preview(){
    const Item cap{0xe7cf39d5,WD_BASE};
    int unsafe=0,missed=0,failedPhotos=0;
    g_subj.on=true;gate=keep=g_wear_cross=false;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;
        const Outfit base={{who,7},cap,{0xafd953d3,0x06ab1945}};
        auto tick=[&](double dt){g_now+=dt;wd_copy_tick(d);};
        for(bool photo:{false,true})for(bool picked:{false,true})for(int samples:{0,1}){
            wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
            worn=base;requests=0;response=Response::OK;
            if(picked)g_wear.kinds[17]={cap};
            if(samples)tick(0.01);
            assert(!requests);
            const WearSet saved=g_wear;
            g_wear={};g_wear.kinds[19]={mask};++g_wd_gen;
            if(photo){
                g_tb.on=g_tb.changed=true;g_tb.owner=who;
                g_tb.saved=saved;g_tb.ours=g_wear;g_wd_bake_saved=&g_tb.saved;
            }else{
                g_sup.phase=SuPrev::Phase::Preview;g_sup.owner=who;g_sup.saved=saved;
            }
            tick(0.31);tick(0.01);
            assert(worn==trial && requests==1 && !collections);
            assert(&su_wear_for_file()!=&g_wear && su_wear_for_file().kinds==saved.kinds);
            assert(g_wear.has(19));
            if(photo)tb_stop("closed");
            else{g_sup.finish();g_wear=saved;++g_wd_gen;wd_cancel_preview();}
            assert(!g_wd_bake_saved && g_wear.kinds==saved.kinds);
            const bool leaked=wd_close_list(d)!=base;
            tick(0.01);tick(0.01);tick(1.1);tick(1.1);
            const bool missedRestore=worn!=base || requests!=2 || wd_close_list(d)!=base;
            if(photo)failedPhotos+=leaked || missedRestore;
            else{unsafe+=leaked;missed+=missedRestore;}
            assert(!collections);
        }
        // Never associate a read with the previous actor, a different body,
        // an NPC draft, or a saved cap that is still missing from the copy.
        for(int mode=0;mode<4;++mode){
            wd_copy_reset();++g_wd_gen;worn=base;
            g_sup={SuPrev::Phase::Preview,mode==2,mode==0?who+1:who,mode==1,{}};
            g_pe.on=mode==2;wd_cur()={};wd_cur().kinds[19]={mask};
            if(mode==3){g_sup.saved.kinds[17]={cap};std::erase(worn,cap);}
            tick(0.31);
            assert(wd_copy_asking() && g_wd_copy_settled.items.empty());
            if(mode!=3)assert(&su_wear_for_file()==&g_wear);
            g_pe.on=false;g_sup={};
        }
        // The next copy replaces one with a mask ready to apply.
        wd_copy_reset();++g_wd_gen;g_wear={};++d.ptr;worn=base;tick(0.01);
        assert(!collections && worn==base && wd_close_list(d)==base);
        // A real change while the card is being made takes precedence.
        g_tb.on=g_tb.changed=true;g_tb.owner=who;g_tb.ours.kinds[19]={mask};
        g_wd_bake_saved=&g_tb.saved;g_wear.kinds[17]={cap};
        tb_stop("another choice");
        assert(!g_wd_cancel_gen && g_wear.has(17) && !g_wd_bake_saved);
    }
    printf("First preview: unsafe closes %d/8, missed restores %d/8, thumbnail failures %d/8\n",
           unsafe,missed,failedPhotos);
    fflush(stdout);
    assert(!unsafe && !missed && !failedPhotos);
}

// The saved outfit can need its own request when the editor opens. Hover a
// mask after the game applies it but before a later read settles the copy:
// right away, after one read, and while the readback still shows the old look.
void dressed_preview(){
    const Item cap{0xe7cf39d5,WD_BASE},other{0x5a1c0e77,WD_BASE};
    int unsafe=0,missed=0,kept=0,switched=0,photos=0;
    g_subj.on=true;gate=keep=g_wear_cross=false;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;
        const Outfit start={{who,7},{0xafd953d3,0x06ab1945}};
        auto tick=[&](double dt){g_now+=dt;wd_copy_tick(d);};
        for(int when=0;when<3;++when)for(int end=0;end<4;++end){
            wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
            g_wd_copy_skip.clear();g_wd_copy_skip_who=0; // each case is a fresh visit
            g_wear.kinds[17]={cap};worn=start;requests=0;response=Response::OK;
            tick(0.01);
            assert(requests==1 && wd_copy_asking());
            const Outfit dressed=queue;
            assert(contains(dressed,cap.h) && dressed!=start);
            if(when==2)response=Response::Delayed;
            tick(0.01);
            assert(!wd_copy_asking() && worn==(when==2?start:dressed));
            if(when==1)tick(0.61);
            assert(g_wd_copy_settled.items.empty() && requests==1);
            response=Response::OK;
            const WearSet saved=g_wear;
            g_sup.phase=SuPrev::Phase::Preview;g_sup.owner=who;g_sup.saved=saved;
            g_wear.kinds[19]={mask};++g_wd_gen;
            tick(0.05);tick(0.01);
            assert(requests==2 && worn==trial && !collections);
            auto cancel=[&](){g_sup.finish();g_wear=saved;++g_wd_gen;wd_cancel_preview();};
            auto settle=[&](){tick(0.01);tick(0.01);tick(1.1);tick(1.1);};
            if(end==0){
                cancel();
                unsafe+=wd_close_list(d)!=dressed;
                settle();
                missed+=worn!=dressed || requests!=3 || wd_close_list(d)!=dressed;
            }else if(end==1){
                // Closing gives the try-on back, then reads the list in the
                // same frame. Here a second hover is still loading as well.
                g_wear=saved;g_wear.kinds[19]={other};++g_wd_gen;tick(0.05);
                assert(requests==3 && wd_copy_asking() && worn==trial);
                cancel();
                unsafe+=wd_close_list(d)!=dressed;
                settle();
                missed+=worn!=dressed || requests!=4 || wd_close_list(d)!=dressed;
            }else if(end==2){
                // Enter keeps the hovered mask: it is the outfit now.
                g_sup.finish();
                const bool now=wd_close_list(d)==trial;
                settle();
                kept+=!now || worn!=trial || requests!=2 || wd_close_list(d)!=trial || g_wd_cancel_gen;
            }else{
                // Move to another mask once it shows, then cancel and close.
                g_wear=saved;g_wear.kinds[19]={other};++g_wd_gen;
                tick(0.05);tick(0.01);
                assert(requests==3 && contains(worn,other.h) && !contains(worn,mask.h));
                cancel();
                const bool bad=wd_close_list(d)!=dressed;
                settle();
                switched+=bad || worn!=dressed || requests!=4 || wd_close_list(d)!=dressed;
            }
            assert(!collections);
        }
        // The same three timings for a card picture instead of a hover, then
        // two requests that must not count: one the game did not apply, and
        // one for a set that was changed again before the hover.
        for(int mode=0;mode<5;++mode){
            wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
            g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
            g_wear.kinds[17]={cap};worn=start;requests=0;response=Response::OK;
            tick(0.01);
            const Outfit dressed=queue;
            response=mode==2?Response::Delayed:mode==3?Response::Fail:Response::OK;
            tick(0.01);
            if(mode==1)tick(0.61);
            response=Response::OK;
            if(mode==4){g_wear.kinds[17].clear();++g_wd_gen;}
            const WearSet saved=g_wear;
            g_wear.kinds[19]={mask};++g_wd_gen;
            if(mode<3){
                g_tb.on=g_tb.changed=true;g_tb.owner=who;
                g_tb.saved=saved;g_tb.ours=g_wear;g_wd_bake_saved=&g_tb.saved;
            }else{
                g_sup.phase=SuPrev::Phase::Preview;g_sup.owner=who;g_sup.saved=saved;
            }
            tick(0.05);
            if(mode>=3){
                assert(wd_copy_asking() && g_wd_copy_settled.items.empty());
                g_sup={};continue;
            }
            tick(0.01);
            assert(worn==trial && requests==2);
            tb_stop("picture taken");
            assert(!g_wd_bake_saved && g_wear.kinds==saved.kinds);
            bool bad=wd_close_list(d)!=dressed;
            tick(0.01);tick(0.01);tick(1.1);tick(1.1);
            photos+=bad || worn!=dressed || requests!=3 || wd_close_list(d)!=dressed;
            assert(!collections);
        }
    }
    printf("Dressed preview: unsafe closes %d/12, missed restores %d/12, keep failures %d/6, mask switch failures %d/6, thumbnail failures %d/6\n",
           unsafe,missed,kept,switched,photos);
    fflush(stdout);
    assert(!unsafe && !missed && !kept && !switched && !photos);
}

// A real change asks for its own outfit, then a mask is hovered before the
// game applies it (the request is replaced), right after, or while the
// readback is late. The copy had not settled yet, or settled under the set
// from before the change. Cancel, a second hover, keep and a new copy.
void pending_real(){
    const Item cap{0xe7cf39d5,WD_BASE},other{0x5a1c0e77,WD_BASE};
    int unsafe=0,missed=0,kept=0,copies=0,closes=0,ends=0;
    g_subj.on=true;gate=keep=g_wear_cross=false;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;
        const Outfit start={{who,7},{0xafd953d3,0x06ab1945}};
        auto tick=[&](double dt){g_now+=dt;wd_copy_tick(d);};
        auto pick=[&](bool prior){
            wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
            g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
            worn=start;requests=0;response=Response::OK;
            if(prior){tick(0.01);tick(1.01);assert(!requests && g_wd_copy_settled.items==start);}
            g_wear.kinds[17]={cap};++g_wd_gen;tick(0.01);
            assert(requests==1 && wd_copy_asking() && contains(queue,cap.h));
            return queue;
        };
        for(int prior=0;prior<2;++prior)for(int when=0;when<3;++when)for(int end=0;end<4;++end){
            const Outfit dressed=pick(prior);
            if(when==2)response=Response::Delayed;
            if(when)tick(0.01);  // 0: the hover comes before the poll
            response=Response::OK;
            const WearSet saved=g_wear;
            g_sup.phase=SuPrev::Phase::Preview;g_sup.owner=who;g_sup.saved=saved;
            g_wear.kinds[19]={mask};++g_wd_gen;
            tick(0.05);tick(0.01);
            assert(worn==trial && !collections);
            auto cancel=[&](){g_sup.finish();g_wear=saved;++g_wd_gen;wd_cancel_preview();};
            auto settle=[&](){tick(0.01);tick(0.01);tick(1.1);tick(1.1);};
            closes+=end<2;ends+=end==2;
            if(end<2){
                if(end){
                    g_wear=saved;g_wear.kinds[19]={other};++g_wd_gen;tick(0.05);
                    assert(wd_copy_asking() && worn==trial);
                }
                cancel();
                unsafe+=wd_close_list(d)!=dressed;
                settle();
                missed+=worn!=dressed || wd_close_list(d)!=dressed;
            }else if(end==2){
                g_sup.finish();
                const bool now=wd_close_list(d)==trial;
                settle();
                kept+=!now || worn!=trial || wd_close_list(d)!=trial || g_wd_cancel_gen;
            }else{
                cancel();
                wd_copy_reset();++g_wd_gen;++d.ptr;worn=start;
                settle();
                copies+=worn!=dressed || wd_close_list(d)!=dressed;
            }
            assert(!collections);
        }
        // A request replaced on another copy never counts for this one.
        pick(false);
        ++d.ptr;
        g_sup.phase=SuPrev::Phase::Preview;g_sup.owner=who;g_sup.saved=g_wear;
        g_wear.kinds[19]={mask};++g_wd_gen;tick(0.05);
        assert(wd_copy_asking() && g_wd_copy_settled.items.empty());
        g_sup={};
    }
    printf("Pending real change: unsafe closes %d/%d, missed restores %d/%d, keep failures %d/%d, new copy failures %d/%d\n",
           unsafe,closes,missed,closes,kept,ends,copies,ends);
    fflush(stdout);
    assert(!unsafe && !missed && !kept && !copies);
}

// The real editor ticks the copy every frame, then presses, then the try-on
// dwell, so a press always gets copy ticks before a 0.3 s hover can start.
// A change the copy already shows (None on glasses it does not wear) asks for
// nothing, and the copy's next read is up to 1 s away: hover a mask 0.35, 0.6
// or 0.9 s later. A cap taken off (its own request) is the control. Guards: a
// copy that changed since it settled, a refused change, another character.
void quiet_change(){
    const Item cap{0xe7cf39d5,WD_BASE},other{0x5a1c0e77,WD_BASE},jw{0xafd953d3,0x06ab1945};
    const double F=1/60.;
    int unsafe=0,missed=0,kept=0,closes=0,ends=0,guards=0;
    g_subj.on=true;gate=keep=g_wear_cross=false;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;
        const Outfit start={{who,7},jw};
        auto tick=[&](double dt){g_now+=dt;wd_copy_tick(d);};
        auto frames=[&](double s){for(double t=0;t<s-1e-9;t+=F)tick(F);};
        auto dress=[&](){
            wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;g_wd_bake_saved=nullptr;
            g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
            d.who=g_cc_who=g_who_played=g_subj.real_who=who;
            worn=start;requests=0;response=Response::OK;
            g_wear.kinds[17]={cap};++g_wd_gen;frames(0.05);
            assert(requests==1 && contains(worn,cap.h));
            frames(2.2);assert(g_wd_copy_settled.items==worn);
            return worn;
        };
        auto hover=[&](){
            const WearSet saved=g_wear;
            g_sup.phase=SuPrev::Phase::Preview;g_sup.owner=g_cc_who;g_sup.saved=saved;
            g_wear.kinds[19]={mask};++g_wd_gen;
            return saved;
        };
        for(int quiet=0;quiet<2;++quiet)for(int delay=0;delay<(quiet?3:1);++delay)for(int end=0;end<4;++end){
            const Outfit dressed=dress();
            const Outfit target=quiet?dressed:start;
            if(quiet)g_wear.kinds[20].clear();else g_wear.kinds[17].clear();
            ++g_wd_gen;
            frames(delay==0?0.35:delay==1?0.6:0.9);
            assert(requests==(quiet?1:2) && worn==target);
            const WearSet saved=hover();
            frames(0.1);
            assert(worn==trial && !collections);
            auto cancel=[&](){g_sup.finish();g_wear=saved;++g_wd_gen;wd_cancel_preview();};
            closes+=end!=2;ends+=end==2;
            if(end<2){
                if(end){g_wear=saved;g_wear.kinds[19]={other};++g_wd_gen;frames(0.1);assert(contains(worn,other.h));}
                cancel();
                unsafe+=wd_close_list(d)!=target;
                frames(2.5);
                missed+=worn!=target||wd_close_list(d)!=target;
            }else if(end==2){
                g_sup.finish();  // Enter keeps the hovered mask
                const bool now=wd_close_list(d)==trial;
                frames(2.5);
                kept+=!now||worn!=trial||wd_close_list(d)!=trial||g_wd_cancel_gen;
            }else{
                cancel();frames(F);  // closed right after the cancel
                unsafe+=wd_close_list(d)!=target;
                frames(2.5);
                missed+=worn!=target;
            }
            assert(!collections);
        }
        // None of these may treat the list the copy settled in as the outfit under the new set.
        for(int guard=0;guard<3;++guard){
            dress();
            if(guard==0)worn.push_back({0x79eeebd3,WD_BASE});  // the copy changed since it settled
            if(guard==1){response=Response::Refuse;g_wear.kinds[17].clear();}  // the copy did not take the change
            else g_wear.kinds[20].clear();
            if(guard==2)d.who=g_cc_who=g_who_played=g_subj.real_who=who==PERSCHAR_JASON?PERSCHAR_LUCIA:PERSCHAR_JASON;
            ++g_wd_gen;frames(0.35);
            response=Response::OK;
            const WearSet saved=hover();
            tick(F);
            assert(wd_copy_asking());
            guards+=g_wd_copy_settled.who==d.who && wd_set_same(g_wd_copy_settled.set,saved);
            g_sup={};g_wear={};++g_wd_gen;frames(2.5);
            assert(!collections);
        }
        d.who=who;
    }
    printf("Quiet change before a hover: unsafe closes %d/%d, missed restores %d/%d, keep failures %d/%d, guard failures %d/6\n",
           unsafe,closes,missed,closes,kept,ends,guards);
    fflush(stdout);
    assert(!unsafe && !missed && !kept && !guards);
}

void preview_restore(){
    const Item cap{0xe7cf39d5,WD_BASE};
    const Outfit base={{33,7},cap,{11,9},{0xafd953d3,0x06ab1945}};
    int unsafe=0,missed=0,exhausted=0,late=0;
    g_sup={};g_subj.on=true;gate=keep=g_wear_cross=false;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;
        auto tick=[&](double dt){g_now+=dt;wd_copy_tick(d);};
        auto start=[&](bool picked=false){
            wd_copy_reset();g_wear={};++g_wd_gen;worn=base;
            if(picked)g_wear.kinds[17]={cap};
            response=Response::OK;requests=0;
            tick(1.1);tick(1.1);
            assert(g_wd_copy_settled.items==base && !requests);
            g_sup.saved=g_wear;g_sup.phase=SuPrev::Phase::Preview;g_wear={};g_wear.kinds[19]={mask};++g_wd_gen;tick(0.01);
            assert(wd_copy_asking() && contains(queue,mask.h));
        };
        auto cancel=[&](){
            g_sup.finish();g_wear=g_sup.saved;++g_wd_gen;wd_cancel_preview();requests=0;
        };
        start();cancel();
        const auto before=applies;
        tick(0.01); // the old mask is ready on the same tick
        assert(applies==before && !requests && !collections && wd_close_list(d)==base);
        for(auto first:{Response::Refuse,Response::Fail,Response::Timeout,Response::Delayed}){
            start();tick(0.01);assert(worn==trial);
            cancel();response=first;tick(0.01);
            assert(requests==1 && queue==base);
            if(first!=Response::Refuse)tick(first==Response::Timeout?10.1:0.01);
            assert(!collections && worn==trial);
            unsafe+=wd_close_list(d)!=base;
            response=Response::OK;
            if(first==Response::Delayed){
                worn=base;tick(0.61);assert(requests==1);
            }else{
                tick(1.99);assert(requests==1);
                tick(0.02);tick(0.01);
                missed+=requests!=2 || worn!=base;
            }
            tick(1.1);tick(1.1);
            assert(!collections && requests<=2);
            if(worn==base)assert(!g_wd_cancel_gen && wd_close_list(d)==base);
        }
        start();tick(0.01);cancel();response=Response::Refuse;
        for(int i=0;i<6;++i)tick(2.1);
        exhausted+=requests!=3 || wd_close_list(d)!=base || g_wd_copy_settled.items!=base;
        // A newer choice supersedes even a restoration that is ready to apply.
        start();tick(0.01);cancel();tick(0.01);assert(wd_copy_asking());
        g_wear.kinds[19]={mask};++g_wd_gen;tick(0.01);
        assert(!collections && worn==trial && wd_close_list(d)==trial);
        // A late readback must not blacklist a picked cap as incompatible.
        start(true);tick(0.01);cancel();response=Response::Delayed;
        tick(0.01);tick(0.01);tick(0.61);
        bool preserved=!g_wd_copy_skip.has(cap.h) && wd_close_list(d)==base && queue==base;
        response=Response::OK;tick(0.01);tick(0.61);
        late+=!preserved || worn!=base || g_wd_cancel_gen || collections || requests!=2;
    }
    printf("Cancelled preview: unsafe closes %d/8, missed retries %d/6, failed retry limits or snapshots %d/2, late cap failures %d/2\n",
           unsafe,missed,exhausted,late);
    fflush(stdout);
    assert(!unsafe && !missed && !exhausted && !late);
}

// The saved style is the undercut even while its fitted mesh is on the copy.
// Hover a cap after the normal dwell, or take its thumbnail, before the next quiet read.
void hair_preview(){
    const Item cut{hairwear::undercut,WD_BASE},fit{hairwear::choppy,WD_BASE},cap{0xe7cf39d5,WD_BASE};
    int unsafe=0,missed=0,photos=0,kept=0,refused=0;
    g_subj.on=true;gate=keep=false;sex=1;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;
        g_wear_cross=who==PERSCHAR_JASON;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        enum Mode { AlreadyFitted, SwitchToFit, LateRead, QuietChange, Original };
        for(auto mode:{AlreadyFitted,SwitchToFit,LateRead,QuietChange,Original})for(int end=0;end<3;++end){
            wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
            g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
            g_wear.kinds[31]={cut};requests=0;response=Response::OK;
            const bool toggle=mode==SwitchToFit || mode==LateRead;
            hairwear::enabled(who)=!toggle && mode!=Original;
            worn={{who,7},mode==AlreadyFitted ? fit : cut};
            const Outfit target={{who,7},mode==Original ? cut : fit};
            if(toggle){
                frames(70);
                wd_hair_fit_press(0);
                if(mode==LateRead)response=Response::Delayed;  // accepted, old cut still read back
            }else if(mode==QuietChange){
                frames(140);  // dressed and settled, then None on an already absent item
                assert(g_wd_copy_settled.items==target);
                g_wear.kinds[20].clear();++g_wd_gen;
            }
            frames(21);
            assert(!collections && requests==(toggle || mode==QuietChange));
            assert(mode==LateRead ? worn.back()==cut : worn==target);
            response=Response::OK;
            const WearSet saved=g_wear;
            g_wear.kinds[17]={cap};++g_wd_gen;
            if(end==1){
                g_tb.on=g_tb.changed=true;g_tb.owner=who;g_tb.cross=g_wear_cross;
                g_tb.saved=saved;g_tb.ours=g_wear;g_wd_bake_saved=&g_tb.saved;
            }else g_sup={SuPrev::Phase::Preview,false,who,g_wear_cross,saved};
            frames(3);
            assert(contains(worn,cap.h) && !collections);
            assert(&su_wear_for_file()!=&g_wear && su_wear_for_file().kinds==saved.kinds);
            if(end==2){
                g_sup.finish();frames(140);  // Enter keeps the cap
                kept+=!contains(worn,cap.h) || !contains(worn,target.back().h);
                continue;
            }
            if(end==1)tb_stop("closed");
            else{g_sup.finish();g_wear=saved;++g_wd_gen;wd_cancel_preview();}
            assert(!g_wd_bake_saved && g_wear.kinds==saved.kinds);
            const bool bad=wd_close_list(d)!=target;
            frames(140);
            const bool stuck=worn!=target || wd_close_list(d)!=target;
            if(end==1)photos+=bad || stuck;
            else{unsafe+=bad;missed+=stuck;}
            assert(!collections && g_wear.kinds.at(31).front()==cut);
        }
        // A refused fit is not a settled outfit just because the raw undercut is present.
        hairwear::enabled(who)=true;
        wd_copy_reset();++g_wd_gen;g_wear={};g_wear.kinds[31]={cut};
        worn={{who,7},cut};response=Response::Refuse;requests=0;
        frames(21);assert(requests==1 && !collections);
        response=Response::OK;
        g_sup={SuPrev::Phase::Preview,false,who,g_wear_cross,g_wear};
        g_wear.kinds[17]={cap};++g_wd_gen;frames(3);
        assert(!collections && contains(worn,cap.h));
        refused+=!g_wd_copy_settled.items.empty();
        g_sup={};
    }
    g_wear_cross=false;
    printf("Hair fit and cap preview: wrong close %d/10, missed restore %d/10, thumbnail failures %d/10, keep failures %d/10, refused fit recorded %d/2\n",
           unsafe,missed,photos,kept,refused);
    fflush(stdout);
    assert(!unsafe && !missed && !photos && !kept && !refused);
}

// Clicking a fit control gives back a try-on before pressing the control, in one frame.
// The copy may still be wearing that cap when the fit changes or the editor closes.
void switch_during_preview(){
    const Item cut{hairwear::undercut,WD_BASE},fit{hairwear::choppy,WD_BASE};
    const Item cap{0xe7cf39d5,WD_BASE},other{0x938996b3,WD_BASE},chain{0xafd953d3,0x06ab1945};
    int immediate=0,close=0,restore=0,second=0,kept=0,guards=0;
    g_subj.on=true;gate=keep=false;sex=1;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;
        g_wear_cross=who==PERSCHAR_JASON;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        auto hover=[&](Item hat){
            g_sup={SuPrev::Phase::Preview,false,who,g_wear_cross,g_wear};
            g_wear.kinds[17]={hat};++g_wd_gen;frames(3);
            assert(!collections && contains(worn,hat.h));
        };
        for(bool fitted:{false,true}){
            const Outfit start={{who,7},fitted?fit:cut,chain};
            const Outfit target={{who,7},fitted?cut:fit,chain};
            auto cancel=[&](){
                wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
                g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
                hairwear::enabled(who)=fitted;g_wear.kinds[31]={cut};
                worn=start;requests=0;response=Response::OK;frames(21);
                hover(cap);
                su_prev_back("another row was pressed");
                assert(g_wd_cancel_gen==g_wd_gen && g_wd_copy_settled.items==start);
            };
            for(auto result:{Response::OK,Response::Refuse,Response::Delayed})for(int end=0;end<3;++end){
                cancel();
                wd_hair_fit_press(fitted?1:0);
                if(end==0 && result==Response::OK)
                    immediate+=!wd_same(wd_close_list(d),target);
                response=result;frames(21);response=Response::OK;
                if(end==0){
                    close+=!wd_same(wd_close_list(d),target);
                    frames(180);
                    restore+=!wd_same(worn,target) || g_wd_cancel_gen;
                }else{
                    hover(other);
                    if(end==1){
                        su_prev_back("the copy leaves");
                        const bool bad=!wd_same(wd_close_list(d),target);
                        frames(150);
                        second+=bad || !wd_same(worn,target);
                    }else{
                        g_sup.finish();frames(150);  // Enter on the second cap
                        auto expected=target;expected.push_back(other);
                        kept+=!wd_same(worn,expected) || !wd_same(wd_close_list(d),expected);
                    }
                }
                assert(!collections && g_wear.kinds.at(31).front()==cut);
            }
            for(int mode=0;mode<5;++mode){
                cancel();
                auto& s=g_wd_copy_settled;
                if(mode==0)++g_wd_gen;  // another choice
                if(mode==1)++s.who;
                if(mode==2)s.set.kinds[17]={other};
                if(mode==3)++s.items[1].v;
                if(mode==4)s.items.push_back(target[1]);
                wd_hair_fit_press(fitted?1:0);
                guards+=!s.items.empty() || g_wd_cancel_gen==g_wd_gen;
            }
        }
        hairwear::enabled(who)=true;
    }
    g_wear_cross=false;
    printf("Switch fit during preview: wrong immediate close %d/4, wrong close after 350 ms %d/12, missed restore %d/12, second cancel %d/12, keep %d/12, guards %d/20\n",
           immediate,close,restore,second,kept,guards);
    fflush(stdout);
    assert(!immediate && !close && !restore && !second && !kept && !guards);
}

// #136: a starred hairstyle that was put back from an earlier session, with the real try-on and the real press. Resting
// on its row (keys, pad, the first search result) asks the game nothing. A click asks once: it is on, or the note says
// that the game does not have it and nothing has changed.
void kept_hair(){
    const uint32_t h=0x85cf0f27u;
    const Item own{hairwear::undercut,WD_BASE},pick{h,WD_BASE},other{h,0x2e1280d4u};
    WdExtra x{h,WD_BASE,31,0,0,"Hairstyle 85CF0F27"};
    g_wd_extra.push_back(x);
    const int arg=WD_XARG+int(g_wd_extra.size())-1;
    CcView view{0,{{A_WD_HAIR_FIT,0},{A_WD_PIECE,arg}}};
    g_cc.open=true;g_cc.page=P_WD-4;g_subj.on=true;sex=1;
    const std::string refused="The game has not loaded this piece right now. Nothing changed. Try it again later.";
    int early=0,untrue=0,states=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool ui:{true,false})for(bool loaded:{false,true}){
        g_cc_who=g_who_played=g_subj.real_who=who;
        g_wd_extra.back().back=true;kept_loaded=loaded;kept_asked=0;
        g_wear={};g_sup={};g_tb={};g_wear.kinds[31]={own};g_cc_note="as before";
        view.sel=0;su_prev_tick(view);
        view.sel=1;su_prev_tick(view);
        if(ui){g_now+=.31;su_prev_tick(view);g_now+=1;su_prev_tick(view);}  // false: clicked at once
        early+=kept_asked || g_sup.active() || g_cc_note!="as before" || g_wear.kinds.at(31)!=Outfit{own};
        if(!su_prev_press(view.rows[1]))wd_press(A_WD_PIECE,arg,-1);
        const bool on=g_wear.kinds.at(31)==Outfit{pick};
        untrue+=loaded ? !on || g_cc_note==refused : on || g_cc_note!=refused || g_wear.kinds.at(31)!=Outfit{own};
        assert(kept_asked==1 || early);
    }
    // The same piece is worn in another state, and the game refuses this one: it stays as it is.
    const auto known=g_wd_states;
    g_wd_states[h]={pick.v,other.v};
    g_wd_extra.back().back=true;kept_loaded=false;
    g_wear={};g_sup={};g_wear.kinds[31]={other};g_cc_note.clear();
    wd_press(A_WD_PIECE,arg,-1);
    states+=g_wear.kinds.at(31)!=Outfit{other} || g_cc_note!=refused;
    kept_loaded=true;
    wd_press(A_WD_PIECE,arg,-1);
    assert(g_wear.kinds.at(31)==Outfit{pick} && g_cc_note!=refused);
    // The click on the row that is worn never says that the game does not have it.
    g_wd_extra.back().back=true;kept_loaded=false;g_cc_note.clear();
    wd_press(A_WD_PIECE,arg,-1);
    assert(g_wear.kinds.at(31)==Outfit{pick} && g_cc_note!=refused);
    printf("Starred row of an earlier session: asked without a click %d, untrue note %d of 8, other state lost %d\n",early,untrue,states);
    fflush(stdout);
    assert(!early && !untrue && !states);
    g_wd_states=known;
    g_wd_extra.pop_back();
    kept_loaded=true;g_wear={};g_sup={};
}

// The copy starts in the other cut. Hover a cap or take its picture while
// the requested fit is still loading, has failed, or has a late readback.
void pending_cap(){
    const Item cut{hairwear::undercut,WD_BASE},fit{hairwear::choppy,WD_BASE};
    const Item cap{0xe7cf39d5,WD_BASE},chain{0xafd953d3,0x06ab1945};
    const auto* piece=wd_find(cap.h);
    assert(piece && piece->cat==17);
    const int row=int(piece-wd::PIECES);
    int close=0,missed=0,photos=0,stuck=0,kept=0,guards=0;
    const Item other{0x938996b3,WD_BASE};
    const auto* second=wd_find(other.h);
    assert(second && second->cat==17);
    CcView view{0,{{A_WD_HAIR_FIT,0},{A_WD_PIECE,row},{A_WD_PIECE,int(second-wd::PIECES)}}};
    int repeatClose=0,repeatMiss=0,repeatKeep=0,stale=0,lateClose=0,lateMiss=0,refusedClose=0,refusedMiss=0;
    int delayedClose=0,delayedMiss=0,delayedKeep=0,cancel=0,readGuards=0;
    int keptRetry=0,betweenClose=0,betweenMiss=0,betweenCancel=0,keptNow=0,keptLate=0,keptEnd=0,capGuards=0;
    int catchClose=0,catchMiss=0,catchKeep=0,catchCancel=0,catchGuards=0;
    g_cc.open=true;g_cc.page=P_WD-4;
    g_subj.on=true;gate=keep=false;sex=1;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;
        g_wear_cross=who==PERSCHAR_JASON;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        for(bool fitted:{false,true}){
            const Outfit start={{who,7},fitted?cut:fit,chain};
            auto hover=[&](int index,const Outfit* during=nullptr){
                view.sel=index;
                // Leave the initial request loading until the preview replaces it.
                for(int i=0;i<22;++i){
                    su_prev_tick(view);
                    if(during && i==9){
                        if(index==1)assert(!g_sup.active() && requests==1 && g_wd_copy_settled.items==start);
                        else assert(g_sup.piece==row && requests==2 && contains(worn,cap.h) && contains(worn,start[1].h));
                        worn=*during;  // 150 ms into the 300 ms dwell
                    }
                    if(g_sup.piece==view.rows[index].arg && response==Response::Timeout)response=Response::OK;
                    frames(1);
                }
                assert(g_sup.active() && g_sup.piece==view.rows[index].arg && !collections);
            };
            auto begin=[&](Response initial){
                wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
                g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
                hairwear::enabled(who)=fitted;g_wear.kinds[31]={cut};
                worn=start;requests=0;response=initial;
            };
            auto preview=[&](Response initial,bool photo,int guard=-1){
                begin(initial);
                if(guard==0)++worn[1].v;  // a different variant
                if(guard==1)g_wear.kinds[22].clear();  // the chain should come off too
                frames(photo?21:2);
                assert(requests==1 && wd_copy_asking()==(initial==Response::Timeout));
                if(guard==4)++d.ptr;  // the failed request was on another copy
                const WearSet saved=g_wear;
                if(response!=Response::Timeout || photo)response=Response::OK;
                if(photo){
                    wd_press(A_WD_PIECE,row,-1);++g_wd_gen;
                    g_tb.on=g_tb.changed=true;g_tb.owner=who;g_tb.cross=g_wear_cross;
                    g_tb.saved=saved;g_tb.ours=g_wear;g_wd_bake_saved=&g_tb.saved;
                    frames(3);
                }else hover(1);
                assert(requests==2 && !collections && contains(worn,cap.h));
                assert(contains(worn,fitted && !photo?fit.h:cut.h));  // thumbnails use the shop cut
                if(initial==Response::Refuse || initial==Response::Fail)
                    assert(g_wd_copy_settled.items.empty());  // never settle a declined fit
                return saved;
            };
            auto switchFit=[&](const WearSet& saved,Response result,int& badClose,int& badRestore){
                tb_on_press(A_WD_HAIR_FIT);
                assert(!su_prev_press(view.rows[0]));
                assert(!g_wd_bake_saved && wd_set_same(g_wear,saved));
                wd_press(A_WD_HAIR_FIT,0,fitted?1:0);
                const bool immediate=orig_sorted(wd_close_list(d))!=orig_sorted(start);
                response=result;frames(21);
                const bool after=orig_sorted(wd_close_list(d))!=orig_sorted(start);
                badClose+=immediate || after;
                response=Response::OK;frames(180);
                badRestore+=orig_sorted(worn)!=orig_sorted(start) || orig_sorted(wd_close_list(d))!=orig_sorted(start) || g_wd_cancel_gen;
                assert(!collections && wd_set_same(g_wear,saved) && hairwear::enabled(who)!=fitted);
            };
            for(auto initial:{Response::Timeout,Response::Refuse,Response::Fail,Response::Delayed}){
                preview(initial,false);
                assert(su_prev_press({A_WD_PIECE,row}));
                frames(180);
                const Outfit expected={{who,7},fitted?fit:cut,chain,cap};
                kept+=!wd_same(worn,expected) || !wd_same(wd_close_list(d),expected) || !g_wear.has(17) || g_wd_cancel_gen;
                for(bool photo:{false,true})for(auto result:{Response::OK,Response::Refuse,Response::Delayed}){
                    const auto saved=preview(initial,photo);
                    switchFit(saved,result,photo?photos:close,photo?stuck:missed);
                }
            }
            // The 300 ms dwell crosses the 0.6 s recheck, or starts after
            // another full sample. The accepted cut still reads as the old one.
            enum Read { Normal, NoTint, NoHair, Variant, Duplicate, NewCopy, NewSet, NewOwner, WrongRequest };
            const Item tint{0x1f0805bf,WD_BASE};
            const Outfit dressed={{who,7},fitted?fit:cut,chain};
            auto delayed=[&](int idle,Read read=Normal,const Outfit* during=nullptr){
                begin(Response::Delayed);
                if(read==NoTint)g_wear.kinds[32]={tint};
                frames(idle);
                assert(requests==1 && g_wd_copy_real.on && worn==start && wd_awaiting_read()==(idle==21));
                if(read==NoHair)worn.erase(worn.begin()+1);
                if(read==Variant)++worn[1].v;
                if(read==Duplicate)worn.push_back(worn[1]);
                if(read==NewCopy)++d.ptr;
                if(read==NewSet)g_wd_copy_real.set.was[20]={chain};
                if(read==NewOwner)++g_wd_copy_real.who;
                if(read==WrongRequest)
                    for(auto& item:g_wd_copy_last)if(item==dressed[1])++item.v;
                const auto saved=g_wear;
                response=Response::OK;
                hover(1,during);
                assert(requests==2 && contains(worn,cap.h) && g_wd_copy_skip.has(dressed[1].h));
                return saved;
            };
            for(int idle:{21,100}){
                for(auto result:{Response::OK,Response::Refuse,Response::Delayed})
                    switchFit(delayed(idle),result,delayedClose,delayedMiss);
                delayed(idle);
                assert(su_prev_press(view.rows[1]));
                frames(180);
                auto expected=dressed;expected.push_back(cap);
                delayedKeep+=orig_sorted(worn)!=orig_sorted(expected) || !g_wear.has(17) || g_wd_cancel_gen ||
                             orig_sorted(wd_close_list(d))!=orig_sorted(expected);
                for(Read read:{Normal,NoTint}){
                    const auto saved=delayed(idle,read);
                    if(read==NoTint)assert(g_wd_copy_skip.has(tint.h) && saved.has(32));
                    su_prev_back("closed");
                    const bool wrong=orig_sorted(wd_close_list(d))!=orig_sorted(dressed);
                    frames(180);
                    cancel+=wrong || orig_sorted(worn)!=orig_sorted(dressed) || g_wd_cancel_gen ||
                            !wd_set_same(saved,g_wear) || requests!=3 || collections;
                }
            }
            for(Read read:{NoHair,Variant,Duplicate,NewCopy,NewSet,NewOwner,WrongRequest}){
                delayed(21,read);
                readGuards+=contains(g_wd_copy_settled.items,dressed[1].h) || !g_wd_copy_real.other_fit.items.empty();
            }
            // After the old cut settles, the next capture may show the
            // requested cut, a different order, or both before the cap goes on.
            for(const auto& observed:{dressed,Outfit{start[0],chain,start[1]},Outfit{dressed[0],chain,dressed[1]}}){
                for(auto result:{Response::OK,Response::Refuse,Response::Delayed})
                    switchFit(delayed(100,Normal,&observed),result,catchClose,catchMiss);
                const auto saved=delayed(100,Normal,&observed);
                su_prev_back("closed");
                const bool wrong=orig_sorted(wd_close_list(d))!=orig_sorted(dressed);
                frames(21);
                const bool late=orig_sorted(wd_close_list(d))!=orig_sorted(dressed);
                frames(180);
                catchCancel+=wrong || late || orig_sorted(worn)!=orig_sorted(dressed) || g_wd_cancel_gen ||
                             !wd_set_same(saved,g_wear) || requests!=3 || collections;
                delayed(100,Normal,&observed);
                assert(su_prev_press(view.rows[1]));
                frames(180);
                auto expected=dressed;expected.push_back(cap);
                catchKeep+=orig_sorted(worn)!=orig_sorted(expected) || !g_wear.has(17) || g_wd_cancel_gen ||
                           orig_sorted(wd_close_list(d))!=orig_sorted(expected);
            }
            // The first cap appears before the requested hair does. The cut
            // catches up halfway through the dwell on the second cap.
            auto twoCaps=[&](Response secondResult,bool reorder){
                begin(Response::Delayed);
                frames(100);
                const auto saved=g_wear;
                hover(1);
                assert(requests==2 && worn==start && contains(queue,cap.h) && contains(queue,dressed[1].h));
                worn.push_back(cap);
                auto observed=dressed;
                observed.push_back(cap);
                if(reorder)std::reverse(observed.begin(),observed.end());
                response=secondResult;
                hover(2,&observed);
                assert(requests==3 && contains(worn,secondResult==Response::OK?other.h:cap.h));
                response=Response::OK;
                return saved;
            };
            for(auto result:{Response::OK,Response::Refuse,Response::Fail})for(bool reorder:{false,true}){
                for(auto restore:{Response::OK,Response::Refuse,Response::Delayed})
                    switchFit(twoCaps(result,reorder),restore,betweenClose,betweenMiss);
                const auto saved=twoCaps(result,reorder);
                su_prev_back("closed");
                bool wrong=orig_sorted(wd_close_list(d))!=orig_sorted(dressed);
                frames(21);
                wrong|=orig_sorted(wd_close_list(d))!=orig_sorted(dressed);
                frames(180);
                betweenCancel+=wrong || orig_sorted(worn)!=orig_sorted(dressed) || g_wd_cancel_gen ||
                               !wd_set_same(saved,g_wear) || requests!=4 || collections;

                twoCaps(result,reorder);
                tb_on_press(A_WD_PIECE);
                assert(su_prev_press(view.rows[2]) && g_wear.kinds.at(17)==Outfit{other});
                auto expected=dressed;expected.push_back(other);
                if(reorder)std::reverse(worn.begin(),worn.end());  // changed order again at close
                keptNow+=orig_sorted(wd_close_list(d))!=orig_sorted(expected);
                frames(21);
                keptLate+=orig_sorted(wd_close_list(d))!=orig_sorted(expected);
                frames(180);
                keptEnd+=orig_sorted(worn)!=orig_sorted(expected) || orig_sorted(wd_close_list(d))!=orig_sorted(expected) ||
                         g_wd_cancel_gen || collections;
            }
            // One more refusal after Enter must not settle the first preview
            // under the kept set. A successful retry releases the snapshot.
            twoCaps(Response::Refuse,true);
            assert(su_prev_press(view.rows[2]));
            const auto first=worn;
            response=Response::Refuse;frames(130);
            assert(requests==4 && worn==first);
            keptRetry+=!contains(wd_close_list(d),other.h) || wd_set_same(g_wd_copy_settled.set,g_wear);
            response=Response::OK;frames(130);
            assert(requests==5 && contains(worn,other.h));
            worn=first;
            keptRetry+=wd_close_list(d)!=first;
            for(int guard=0;guard<8;++guard){
                twoCaps(Response::Refuse,true);
                assert(su_prev_press(view.rows[2]));
                if(guard==0)++d.ptr;
                if(guard==1){++g_wd_gen;++g_wd_copy_gen;}  // another selection sampled
                if(guard==2)g_wear.was[20]={chain};
                if(guard==3)++d.who;
                if(guard==4)++worn[1].v;  // different chain variant
                if(guard==5)worn.pop_back();
                if(guard==6)worn[1]=worn[2];  // duplicate hair
                if(guard==7)++g_cc_who;
                capGuards+=wd_close_list(d)!=worn;
                d.who=g_cc_who=who;
            }
            auto guardRead=[&](Outfit observed,Read read=Normal){
                delayed(100,read,&observed);
                catchGuards+=g_wd_copy_settled.items!=start || !g_wd_copy_real.other_fit.items.empty();
            };
            for(Read read:{NewCopy,NewSet,NewOwner,WrongRequest})guardRead(dressed,read);
            auto changed=dressed;
            ++changed[2].v;
            guardRead(changed);
            guardRead({dressed[0],dressed[1]});  // chain dropped
            guardRead({chain,dressed[1],chain});  // same size, missing body
            guardRead({dressed[0],dressed[1],chain,chain});
            guardRead({dressed[0],dressed[1],dressed[1]});
            for(auto initial:{Response::Refuse,Response::Fail}){
                // Move straight to the next cap. The first stays on until the second goes on.
                auto again=[&](int guard=-1){
                    auto saved=preview(initial,false);
                    if(guard==0)++d.ptr;
                    if(guard==1)++g_wd_gen;
                    if(guard==2)g_sup.saved.was[20]={chain};
                    if(guard==3)++g_wd_copy_real.other_fit.who;
                    hover(2);
                    assert(contains(worn,other.h) && !contains(worn,cap.h) && g_wd_copy_settled.items.empty());
                    return saved;
                };
                again();
                tb_on_press(A_WD_PIECE);
                assert(su_prev_press(view.rows[2]));
                frames(180);
                const Outfit expected={{who,7},fitted?fit:cut,chain,other};
                repeatKeep+=!wd_same(worn,expected) || !wd_same(wd_close_list(d),expected) || g_wd_cancel_gen ||
                            !g_wear.has(17) || g_wear.kinds.at(17)!=Outfit{other};
                const auto base=preview(initial,false);
                response=Response::Refuse;hover(2);
                assert(contains(worn,cap.h) && !contains(worn,other.h));
                response=Response::OK;
                switchFit(base,response,refusedClose,refusedMiss);
                for(int guard=0;guard<4;++guard){
                    again(guard);
                    stale+=!g_wd_copy_real.other_fit.items.empty();
                    su_prev_back("another row was pressed");
                    wd_hair_fit_press(fitted?1:0);
                    assert(g_wd_copy_settled.items.empty());
                }
                for(auto result:{Response::OK,Response::Refuse,Response::Delayed}){
                    switchFit(again(),result,repeatClose,repeatMiss);
                    const auto saved=preview(initial,true);
                    tb_stop("all taken");
                    frames(1);  // copy runs between the last thumbnail and the fit press
                    switchFit(saved,result,lateClose,lateMiss);
                }
            }
            for(int guard=0;guard<6;++guard){
                preview(guard==4?Response::Fail:Response::Refuse,false,guard);
                if(guard==2)++g_wd_gen;  // a later preview
                su_prev_back("another row was pressed");
                if(guard==3)g_wear.kinds[20].clear();  // the set changed
                if(guard==5){
                    g_cc_who=who==PERSCHAR_JASON?PERSCHAR_LUCIA:PERSCHAR_JASON;
                    g_wear_cross=!g_wear_cross;
                    hairwear::enabled(g_cc_who)=fitted;
                }
                wd_hair_fit_press(fitted?1:0);
                guards+=!g_wd_copy_settled.items.empty() || g_wd_cancel_gen==g_wd_gen;
                if(guard==5){
                    hairwear::enabled(g_cc_who)=true;
                    g_cc_who=who;g_wear_cross=!g_wear_cross;
                }
            }
        }
        hairwear::enabled(who)=true;
    }
    g_wear_cross=false;
    printf("First cap and fit: wrong close %d/48, missed restore %d/48, thumbnail close %d/48, thumbnail restore %d/48, keep failures %d/16, guard failures %d/24\n",
           close,missed,photos,stuck,kept,guards);
    fflush(stdout);
    assert(!close && !missed && !photos && !stuck && !kept && !guards);
    g_cc.open=false;g_cc.page=0;
    printf("Second cap: wrong close %d/24, missed restore %d/24, keep failures %d/8, stale %d/32; photo gap close %d/24, restore %d/24\n",
           repeatClose,repeatMiss,repeatKeep,stale,lateClose,lateMiss);
    printf("Refused second cap: wrong close %d/8, missed restore %d/8\n",refusedClose,refusedMiss);
    printf("Delayed cut after recheck: wrong close %d/24, missed restore %d/24, keep failures %d/8, cancel failures %d/16, guards %d/28\n",
           delayedClose,delayedMiss,delayedKeep,cancel,readGuards);
    fflush(stdout);
    assert(!delayedClose && !delayedMiss && !delayedKeep && !cancel && !readGuards);
    printf("Read during dwell: wrong close %d/36, missed restore %d/36, keep failures %d/12, cancel failures %d/12, guards %d/36\n",
           catchClose,catchMiss,catchKeep,catchCancel,catchGuards);
    fflush(stdout);
    assert(!catchClose && !catchMiss && !catchKeep && !catchCancel && !catchGuards);
    printf("Cut between caps: wrong close %d/72, missed restore %d/72, cancel failures %d/24, keep failures now %d/24, after 350 ms %d/24, after retry %d/24, repeated refusal or release %d/8, guards %d/32\n",
           betweenClose,betweenMiss,betweenCancel,keptNow,keptLate,keptEnd,keptRetry,capGuards);
    fflush(stdout);
    assert(!betweenClose && !betweenMiss && !betweenCancel && !keptNow && !keptLate && !keptEnd && !keptRetry && !capGuards);
    assert(!refusedClose && !refusedMiss && !repeatClose && !repeatMiss && !repeatKeep && !stale && !lateClose && !lateMiss);
}

void floating_hair(){
    const Item cut{0x30d31103,WD_BASE}, fit{0x5063c02a,WD_BASE}, cap{0xe7cf39d5,WD_BASE};
    const Item tint{0x1234,WD_BASE};
    unsigned wrong=0, missed=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(sex=1;sex<=2;++sex)
    for(bool hat:{false,true})for(int mode=0;mode<3;++mode){
        g_cc_who=g_who_played=who;
        g_wear_cross=sex!=(who==PERSCHAR_JASON?2:1);
        gate=mode==1;keep=mode==2;
        g_wear={};assert(wd_read_line("wear 31 30d31103:44e21c90",g_wear));
        g_wear.kinds[32]={tint};
        worn={{33,7},cut,tint,{11,9}};
        if(hat)worn.push_back(cap);
        auto expected=worn;
        if(sex==1)expected[1]=fit;
        const auto saved=g_wear.kinds;
        const auto effective=gt_base_set(who);
        if(orig_sorted(wd_merge(worn,effective))!=orig_sorted(expected))++wrong;
        if(keep){
            garment::tick(false);
            auto before=applies;
            for(int j=0;j<20;++j){g_now+=1;garment::tick(true);}
            if(worn!=expected || applies!=before+(sex==1))++missed;
            garment::tick(false);
        }
        assert(g_wear.kinds==saved);
    }
    printf("Hair mismatches %u/24, reload failures %u/8\n",wrong,missed);
    fflush(stdout);
    assert(!wrong && !missed);
    g_cc_who=g_who_played=PERSCHAR_LUCIA;g_wear_cross=false;sex=1;keep=false;gate=true;
    g_wear={};g_wear.kinds[31]={cut};g_wear.kinds[32]={tint};g_wear.base[31]={};
    const auto saved=g_wear.kinds;
    auto current=[](){return gt_main_set(g_cc_who).kinds.at(31).at(0);};
    g_gt_game[g_cc_who].pieces={fit};
    assert(current()==fit);
    g_gt_game[g_cc_who].pieces={{0x1d013211,WD_BASE}};
    assert(!gt_main_set(g_cc_who).has(31)); // another barber choice wins
    g_gt_game.clear();
    assert(current()==fit && su_hair_fit_available());
    for(int i=0;i<40;++i){
        g_wheel_picked=true;
        g_wheel_picks=(i%2 ? Outfit{cap} : Outfit{});
        const WearSet effective=gt_main_set(g_cc_who);
        assert(effective.kinds.at(17)==g_wheel_picks);
        assert(effective.kinds.at(31).at(0)==fit && effective.kinds.at(32).at(0)==tint);
        const auto shown=wd_merge({{33,7},cut,tint},effective);
        assert(wd_satisfied(shown,effective) && wd_merge(shown,effective)==shown);
        assert(g_wear.kinds==saved);
    }
    g_wheel_picked=false;
    g_sup={SuPrev::Phase::Preview,false,g_cc_who,false,g_wear};g_wear.kinds[31]={fit};
    assert(su_hair_fit_available()); // no row shift from hovering another cut
    g_wear=g_sup.saved;g_sup={};
    g_wd_bake_saved=&g_wear;assert(current()==cut);g_wd_bake_saved=nullptr;
    g_wd_copy_settled.who=g_cc_who;
    g_wd_copy_skip.skip={cut.h,fit.h,cap.h};
    auto generation=g_wd_gen;
    // The last game sample may still be the fitted haircut when Original is pressed.
    g_gt_game[g_cc_who].pieces={fit};
    wd_hair_fit_press(1);
    assert(gt_main_set(g_cc_who).has(31));
    assert(current()==cut && g_wd_gen==generation+1 && !g_wd_copy_settled.who);
    assert(g_wd_copy_skip.skip==std::vector<uint32_t>{cap.h} && g_wd_changed_in_subj);
    wd_hair_fit_press(1);assert(g_wd_gen==generation+1);
    assert(hairwear::enabled(PERSCHAR_JASON) && g_wear.kinds==saved);
    wd_hair_fit_press(0);assert(current()==fit && g_wd_gen==generation+2);
    g_gt_game.clear();
    g_pe.on=true; wd_hair_fit_press(1);assert(current()==cut && !su_hair_fit_available());
    g_pe.on=false;assert(current()==fit && gt_main_set(PERSCHAR_JASON).kinds==saved);
    assert(g_wear.kinds==saved);
    FILE* file=tmpfile();assert(file);
    wd_write(file,g_wear);rewind(file);
    char line[256];WearSet reloaded;
    while(fgets(line,sizeof line,file))assert(wd_read_line(line,reloaded));
    fclose(file);
    assert(reloaded.kinds==saved && reloaded.base==g_wear.base);
    for(int mode=0;mode<15;++mode){
        garment::tick(false);
        worn={{33,7},cut,tint,{11,9}};
        g_wear.kinds=saved;
        switch(mode){
        case 0: worn[1]=fit;break;
        case 1: worn[1].v++;break;
        case 2: worn.push_back(cut);break;
        case 3: worn.push_back(fit);break;
        case 4: worn[1]={0x1d013211,WD_BASE};break;
        case 5: g_wear.kinds[31].front().v++;break;
        case 6: g_wear.kinds[31].push_back(fit);break;
        case 7: g_wear.kinds.erase(31);break;
        case 8: sex=0;break;
        case 9: g_wear_cross=true;break;
        case 10: choppyAvailable=false;break;
        case 11: complete=false;break;
        }
        g_now+=10; const auto before=applies;
        const auto original=worn;
        garment::tick(true);
        assert(garment::pending()==(mode>=12));
        if(mode==12)complete=false;
        if(mode==13)++g_wd_gen;
        if(mode==14)g_game_cut=true;
        garment::tick(true);
        assert(!garment::pending() && applies==before && worn==original);
        sex=1;g_wear_cross=g_game_cut=false;choppyAvailable=complete=true;
    }
    puts("PASS hair fit, 40 wheel changes, original switch, NPC isolation, barber and 15 reload guards");
}

// Simulate a copy that takes the shirt but drops the necklace. The extra
// request itself is the regression, whatever the game would do with it.
void necklace_after_close(){
    const auto who=PERSCHAR_LUCIA;
    const auto pick=[](int kind){
        for(const auto& p:wd::PIECES)
            if(p.cat==kind && wd_fits(p,1) && !wd_needs_state({p.h,WD_BASE}))
                return Item{p.h,WD_BASE};
        std::abort();
    };
    const Item shirt=pick(1),chain=pick(22),watch=pick(23);
    Outfit look={shirt,watch};
    for(uint32_t i=0;i<42;++i)look.push_back({1000+i,7});
    g_wear.kinds={{1,{shirt}},{22,{chain}},{23,{watch}}};
    CcDoll copy;copy.who=g_subj.real_who=who;
    g_subj.on=g_cc.open=true;
    worn=look;g_now=10;
    wd_copy_tick(copy);
    assert(wd_copy_asking() && queue.size()==45 && queue.back()==chain);
    wd_copy_tick(copy);
    assert(worn==queue);
    worn.pop_back();
    g_now+=1;wd_copy_tick(copy);
    assert(g_wd_copy_skip.has(chain.h) && !wd_copy_asking());
    auto& layers=g_game_layers;
    layers.observe(who,actor,g_load_over_gen);
    layers.commit(who,actor,g_load_over_gen);
    g_cc.open=false;
    wd_exact_note(who,wd_close_list(copy));
    g_subj.on=false;wd_copy_reset();
    std::reverse(worn.begin(),worn.end());
    assert(wd_exact_live(who) && wd_exact_same(worn,g_wd_exact.items));
    finish_outfit(who);
    assert(layers.keep(who,actor,g_load_over_gen));
    g_wd_exact={};  // the keeper releases the request after confirmation
    const auto before=applies;
    for(int i=0;i<3;++i){
        g_now+=3;garment::tick(true);
        assert(!garment::pending() && applies==before);
    }
    assert(wd_exact_same(worn,look) && g_wear.kinds.at(22)==Outfit{chain});
    auto missing=[](){return garment::missing(g_wear,worn,1).kinds;};
    std::erase(worn,watch);
    const auto add=missing();
    assert(add.size()==1 && add.at(23)==Outfit{watch});
    worn=look;
    ++g_wear.kinds.at(22).front().v;
    const auto variant=missing();
    assert(variant.count(22) && variant.at(22)==g_wear.kinds.at(22));
    g_wear.kinds.at(22)={chain};
    assert(missing().empty());
    const auto accepted=layers;
    layers.observe(who,actor,g_load_over_gen,true);
    assert(missing().count(22));
    layers=accepted;
    finish_outfit(who);  // later, non-exact acceptance on this same actor
    assert(missing().count(22));
    layers=accepted;
    ++g_wd_gen;
    assert(missing().count(22));
    --g_wd_gen;layers=accepted;
    ++worn.front().v;  // the game changed the shirt without a dress notification
    assert(missing().count(22));
    worn=look;
    assert(missing().count(22));  // no revival after the outfit changed
    garment::tick(false);layers={};g_wear={};g_wd_copy_skip.clear();
    g_wd_copy_skip_gen=g_wd_copy_skip_who=0;g_wd_copy_skip_set={};
    g_subj={};worn.clear();queue.clear();applies=requests=0;
    puts("PASS exact close, omitted necklace, missing watch and variant changes");
}

// A left bracelet and a watch occupy distinct places in the same category.
// Removing a kept replacement must also work before the copy finishes loading.
void remove_watch_with_bracelet(){
    const Item previous{0xc4b12183,WD_BASE}, watch{0x4fe62ba4,WD_BASE};
    const Item left{0x0aad7ffb,WD_BASE}, other{0x95955ccb,WD_BASE};
    const int arg=int(wd_find(watch.h)-wd::PIECES);
    assert(wd_arg_kind(arg)==23 && wd_kind_of(left.h)==23);
    assert(!wd_share_place(wd_places(left.h),wd_places(watch.h)));
    const Item cap{0xe7cf39d5,WD_BASE};
    const int hatArg=int(wd_find(cap.h)-wd::PIECES);
    assert(wd_arg_kind(hatArg)==17);
    auto first=[](int kind,int body){
        for(const auto& p:wd::PIECES)if(p.cat==kind && wd_fits(p,body))return int(&p-wd::PIECES);
        std::abort();
    };
    unsigned cases=0,staleCopy=0,staleClose=0,blocked=0;
    for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA})for(bool hadWatch:{false,true})
    for(bool bracelet:{false,true})for(bool hover:{false,true})
    for(int step:{-1,0,1,2,3,4})for(int dwell:{1,2,80})
    for(bool removeJacket:{false,true}){
        if(step<3 && (dwell!=1 || removeJacket))continue; // only the shirt cases have a preview
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;
        g_cc.page=P_WD-4;sex=who==PERSCHAR_JASON?2:1;
        // Feed the rack a selectable shirt and jacket for this body.
        const int shirt=first(1,sex);
        const Item jacket=wd_arg_item(first(4,sex)),hoodie=wd_arg_item(first(3,sex));
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        Outfit expected={{who,7},other,jacket};
        if(removeJacket)expected.push_back(hoodie);
        if(bracelet)expected.push_back(left);
        worn=expected;if(hadWatch)worn.push_back(previous);
        frames(80);
        if(hover){
            CcView view{};view.rows.push_back({A_WD_PIECE,arg});
            for(int i=0;i<25;++i){su_prev_tick(view);frames(1);}
            assert(g_sup.active() && su_prev_press(view.rows.front()));
        }else wd_press(A_WD_PIECE,arg,-1);
        frames(80);
        assert(contains(worn,watch.h) && !contains(worn,previous.h));
        wd_press(A_WD_PIECE,arg,-1);
        assert(!g_wear.has(23) || !contains(g_wear.kinds.at(23),watch.h));
        // Also try a different piece before the request, during loading,
        // and right after apply. The bracelet must stay, the watch must go.
        if(step>=3){
            if(removeJacket){
                // None is intentional. Only the hoodie should come back.
                wd_press(A_WD_NONE,4,-1);
                std::erase(expected,jacket);
            }
            // A shirt preview temporarily hides the jacket. Both keeping
            // and cancelling it must respect the pending watch removal.
            CcView view{};view.rows.push_back({A_WD_PIECE,shirt});
            su_prev_tick(view);g_now+=.33;su_prev_tick(view);
            assert(g_sup.active() && !g_sup.uncovered.empty());
            // Before apply, just after it, and after the next sample.
            frames(dwell);
            assert(contains(worn,removeJacket?hoodie.h:jacket.h)==(dwell==1));
            if(step==3)su_prev_back("cancel");
            else{
                assert(su_prev_press(view.rows.front()));
                expected.push_back(wd_arg_item(shirt));
            }
        }else if(step>=0){
            frames(step);
            wd_press(A_WD_PIECE,hatArg,-1);
            expected.push_back(cap);
        }
        for(int n:{0,1,1,80}){
            frames(n);
            staleClose+=!wd_exact_same(wd_close_list(d),expected);
        }
        staleCopy+=!wd_exact_same(worn,expected);
        const int count=requests;
        frames(160);assert(requests==count && !wd_copy_asking());
        if(bracelet && hadWatch){
            // Once the removal is observed, the game can equip the same
            // watch with a new state. No old removal may hide it again.
            const Item later{watch.h,0xb8ccc339};
            worn.push_back(later);
            auto fresh=worn;
            frames(80);
            blocked+=!wd_exact_same(worn,fresh) || !wd_exact_same(wd_close_list(d),fresh);
        }
        ++cases;
    }
    printf("Watch removal: wrong copy %u/%u, wrong close %u/%u\n",staleCopy,cases,staleClose,cases*4);
    printf("Later watch choices blocked %u/%u\n",blocked,cases/4);
    fflush(stdout);
    assert(!staleCopy && !staleClose && !blocked);
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_wd_changed_in_subj=false;
    applies=requests=0;
}

// A shirt try-on takes the jacket off. Clicking the watch cancels that
// try-on and removes the watch before the copy gets another wardrobe tick.
void wrist_after_shirt(){
    auto first=[](int kind){
        for(const auto& p:wd::PIECES)if(p.cat==kind && wd_fits(p,sex))return int(&p-wd::PIECES);
        std::abort();
    };
    enum Switch {Single, BeforeTick, Loading, Delayed, Applied};
    int cases=0,copy=0,close=0,guard=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool native:{false,true})
    for(bool paired:{false,true})for(bool reverse:{false,true})
    for(int dwell:{1,2,80})for(auto second:{Single,BeforeTick,Loading,Delayed,Applied})for(bool changed:{false,true}){
        if((second!=Single || changed) && dwell==1)continue;
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;
        g_cc.page=P_WD-4;sex=who==PERSCHAR_JASON?2:1;
        response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        Item watch{sex==1?0x4a5c93b6u:0xddaa75d6u,WD_BASE},other{sex==1?0x887bdc26u:0xd6ee987eu,WD_BASE};
        if(reverse)std::swap(watch,other);
        const int arg=int(wd_find(watch.h)-wd::PIECES),shirt=first(1);
        const Item jacket{wd_arg_item(first(4)).h,0x12345678};
        Outfit expected={{who,7},jacket,{0xabcd,5}};
        if(paired)expected.push_back(other);
        worn=expected;
        if(native)worn.push_back(watch);
        frames(80);
        if(!native){wd_press(A_WD_PIECE,arg,-1);frames(120);}
        assert(contains(worn,watch.h) && contains(worn,jacket.h));
        CcView view{};view.rows={{A_WD_PIECE,shirt}};
        su_prev_tick(view);g_now+=.33;su_prev_tick(view);frames(dwell);
        assert(g_sup.active() && !g_sup.uncovered.empty() && contains(worn,jacket.h)==(dwell==1));
        // Switch again, then click the watch before the next tick, while
        // loading, after acceptance with a stale read, or after the new shirt goes on.
        if(second!=Single){
            int next=-1;
            for(const auto& p:wd::PIECES)
                if(p.cat==1 && wd_fits(p,sex) && p.h!=wd_arg_item(shirt).h){next=int(&p-wd::PIECES);break;}
            assert(next>=0);
            view.rows={{A_WD_PIECE,next}};
            su_prev_tick(view);g_now+=.33;su_prev_tick(view);
            if(second==Delayed)response=Response::Delayed;
            frames(second==BeforeTick?0:second==Loading?1:second==Delayed?2:dwell);
            response=Response::OK;
            assert(wd_copy_asking()==(second==Loading));
            assert(g_sup.active() && contains(worn,wd_arg_item(second==Applied?next:shirt).h) && !contains(worn,jacket.h));
        }
        if(changed)++worn.front().v;  // a new body state must win
        else std::reverse(worn.begin(),worn.end());
        assert(!su_prev_press({A_WD_PIECE,arg}));
        wd_press(A_WD_PIECE,arg,-1);
        assert(wd_wrist_pending(d));
        if(changed){
            const auto out=wd_close_list(d);
            assert(!contains(out,jacket.h) && std::find(out.begin(),out.end(),worn.front())!=out.end());
            ++guard;
            continue;
        }
        for(int n:{0,1,1,120}){
            frames(n);
            close+=!wd_exact_same(wd_close_list(d),expected);
        }
        copy+=!wd_exact_same(worn,expected);
        assert(!g_wear.has(1) && !g_wear.has(4) && !wd_copy_asking());
        ++cases;
    }
    printf("Watch after shirt: wrong copy %d/%d, wrong close %d/%d, changed bodies protected %d\n",copy,cases,close,cases*4,guard);
    fflush(stdout);assert(!copy && !close && guard==160 && cases==176);
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_wd_changed_in_subj=false;
    applies=requests=0;
}

// Taking off a temporary watch returns the wrist to the game. Leaving
// another clothing edit active must not keep stripping later game choices.
void later_wrist_choice(){
    enum Mode {Direct,Delayed,Partial,OpeningPick};
    int cases=0,blocked=0,reload=0,stale=0,guards=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool reverse:{false,true})
    for(bool paired:{false,true})for(bool history:{false,true})for(auto mode:{Direct,Delayed,Partial,OpeningPick}){
        if(history && mode>=Partial)continue;
        wd_copy_reset();g_wear={};g_sup={};g_tb={};g_subj={};g_cc={};g_gt_game.clear();++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_game_open_set.clear();g_game_open_clothes.clear();
        CcDoll d;d.who=g_cc_who=g_who_played=g_game_open_who=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_cc.page=P_WD-4;
        sex=who==PERSCHAR_LUCIA?1:2;response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        mirrorNative=true;g_wd_changed_in_subj=false;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        Item pick{sex==1?0x4a5c93b6u:0xddaa75d6u,WD_BASE},other{sex==1?0x887bdc26u:0xd6ee987eu,WD_BASE};
        if(reverse)std::swap(pick,other);
        other.v=0x12345678;
        Outfit base={{who,7},{0xabcd,5}};
        if(paired)base.push_back(other);
        worn=base;
        for(const auto& p:wd::PIECES)if(p.cat==4 && wd_fits(p,sex)){worn.push_back({p.h,WD_BASE});break;}
        assert(worn.size()==base.size()+1);
        frames(90);
        auto toggle=[&]{wd_press(A_WD_PIECE,int(wd_find(pick.h)-wd::PIECES),-1);};
        toggle();frames(80);
        if(mode==OpeningPick)g_game_open_set=g_game_open_clothes=g_wear.kinds;
        wd_press(A_WD_NONE,4,-1);frames(80);
        auto both=base;both.push_back(pick);
        assert(wd_exact_same(worn,both));
        const auto on=g_wear.kinds;
        toggle();
        assert(!game_layers(who) && !g_wear.has(23) && wd_wrist_pending(d));
        if(mode==Partial || mode==OpeningPick){
            // Keep the restore row if the sample lost a body item or
            // the visit began with a saved watch to take off the player.
            frames(2);assert(wd_exact_same(worn,base));
            if(mode==Partial)worn.erase(worn.begin()+1);
            frames(100);
            assert(g_wear.was.count(23) && !g_wear.has(23));
            ++guards;
            continue;
        }
        if(mode==Delayed){
            response=Response::Delayed;frames(40);
            assert(wd_exact_same(worn,both) && g_wear.was.count(23));
            response=Response::OK;
        }
        frames(160);
        assert(wd_exact_same(worn,base) && !wd_wrist_pending(d));
        if(history){
            const auto off=g_wear.kinds;
            su_undo_wd_put(on,who,false);frames(100);
            assert(wd_exact_same(worn,both));
            su_undo_wd_put(off,who,false);frames(100);
            assert(wd_exact_same(worn,base));
        }
        worn.push_back({pick.h,0x11223344});
        auto fresh=worn;
        const int asked=requests;
        frames(150);
        blocked+=requests!=asked || !wd_exact_same(worn,fresh) || !wd_exact_same(wd_close_list(d),fresh);
        if(history){
            const auto off=g_wear.kinds;
            su_undo_wd_put(on,who,false);frames(100);
            su_undo_wd_put(off,who,false);frames(100);
            stale+=!wd_exact_same(worn,fresh) || !wd_exact_same(wd_close_list(d),fresh);
        }
        FILE* file=tmpfile();assert(file);wd_write(file,g_wear);rewind(file);
        WearSet saved;char line[512];
        while(fgets(line,sizeof line,file))assert(wd_read_line(line,saved));
        fclose(file);
        assert(saved.has(4) && saved.kinds.at(4).empty() && !saved.has(23));
        reload+=!wd_exact_same(wd_merge(fresh,saved),fresh);
        ++cases;
    }
    printf("Later wrist with jacket off: blocked %d/%d, wrong reload %d/%d, stale history %d/%d, protected %d\n",
           blocked,cases,reload,cases,stale,cases/2,guards);
    fflush(stdout);assert(!blocked && !reload && !stale && guards==16 && cases==32);
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_wd_changed_in_subj=mirrorNative=g_su_reselect=false;
    g_game_open_set.clear();g_game_open_clothes.clear();g_game_open_who=0;sex=1;g_who_played=g_cc_who=PERSCHAR_LUCIA;applies=requests=0;
}

// A second watch can be tried on before the first removal has finished.
// A cancelled preview must leave the bracelet alone, even at immediate close.
void wrist_preview_after_removal(){
    const Item original{0xc4b12183,WD_BASE},watch{0x4fe62ba4,WD_BASE};
    const Item alternate{0x3ca00518,WD_BASE},left{0x0aad7ffb,WD_BASE},cap{0xe7cf39d5,WD_BASE};
    auto row=[](Item x){return int(wd_find(x.h)-wd::PIECES);};
    assert(wd_arg_kind(row(alternate))==23);
    unsigned cases=0,staleCopy=0,staleClose=0;
    enum End {Cancel,CancelAndDress,Keep,RetryCancel,RetryKeep,SecondCancel,Repeat};
    for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA})for(int delay:{0,1,2,80})
    for(int dwell:{1,2,80})for(auto end:{Cancel,CancelAndDress,Keep,RetryCancel,RetryKeep,SecondCancel,Repeat}){
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;
        g_cc.page=P_WD-4;sex=who==PERSCHAR_JASON?2:1;
        response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        Outfit expected={{who,7},left};
        worn=expected;worn.push_back(original);frames(80);
        wd_press(A_WD_PIECE,row(watch),-1);frames(end==SecondCancel?2:80);
        assert(contains(worn,watch.h) && contains(worn,left.h));
        wd_press(A_WD_PIECE,row(watch),-1);frames(delay);
        CcView view{};
        auto hover=[&](Item x){
            view.rows={{A_WD_PIECE,row(x)}};
            su_prev_tick(view);g_now+=.33;su_prev_tick(view);
            assert(g_sup.active() && g_sup.piece==row(x));
            frames(dwell);
        };
        hover(alternate);
        if(end==SecondCancel)hover(original);
        if(end==RetryCancel || end==RetryKeep)hover(watch);
        if(end==Keep || end==RetryKeep){
            assert(su_prev_press(view.rows.front()));
            expected.push_back(end==Keep?alternate:watch);
        }else{
            su_prev_back("cancel");
            if(end==Repeat){
                // After readback but before the next settled sample.
                frames(45);hover(alternate);su_prev_back("cancel again");
            }
            if(end==CancelAndDress){
                wd_press(A_WD_PIECE,row(cap),-1);
                expected.push_back(cap);
            }
        }
        for(int n:{0,1,1,80}){
            frames(n);
            staleClose+=!wd_exact_same(wd_close_list(d),expected);
        }
        staleCopy+=!wd_exact_same(worn,expected);
        const int count=requests;
        frames(160);assert(requests==count && !wd_copy_asking());
        ++cases;
    }
    printf("Wrist try-on after removal: wrong copy %u/%u, wrong close %u/%u\n",staleCopy,cases,staleClose,cases*4);
    fflush(stdout);
    assert(!staleCopy && !staleClose);
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_wd_changed_in_subj=false;
    applies=requests=0;
}

// Remove the only watch and cancel a second try-on on an otherwise
// unchanged native outfit. The merge ignores 'was' when the game owns it.
void native_wrist(){
    unsigned cases=0,stale=0,closed=0,blocked=0;
    const Item left{0x0aad7ffb,WD_BASE};
    auto row=[](Item x){const auto* p=wd_find(x.h);assert(p && p->cat==23);return int(p-wd::PIECES);};
    mirrorNative=true;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool bracelet:{false,true})
    for(int wait:{0,1,2,75})for(int dwell:{1,2,75})for(bool accept:{false,true}){
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        CcDoll d;d.who=g_cc_who=g_game_open_who=g_who_played=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;
        g_cc.page=P_WD-4;sex=who==PERSCHAR_JASON?2:1;
        response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        const Item first{sex==1?0x4a5c93b6u:0xddaa75d6u,WD_BASE};
        const Item next{sex==1?0x5bee36d9u:0x4fe62ba4u,WD_BASE};
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        CcView v{};
        auto hover=[&](Item item,int ticks){
            v.rows={{A_WD_PIECE,row(item)}};
            su_prev_tick(v);frames(20);su_prev_tick(v);
            assert(g_sup.active() && g_sup.piece==row(item));frames(ticks);
        };
        Outfit expected={{who,7}};
        for(unsigned i=1;i<38;++i)expected.push_back({0xfb00+i,9});
        if(bracelet)expected.push_back(left);
        worn=expected;frames(100);hover(first,80);
        assert(contains(worn,first.h) && su_prev_press(v.rows.front()));
        wd_press(A_WD_PIECE,row(first),-1);frames(wait);
        assert(game_layers(who) && !g_wear.has(23));
        hover(next,dwell);
        if(accept){
            assert(su_prev_press(v.rows.front()));
            expected.push_back(next);
        }else su_prev_back("cancel");
        for(int n:{0,1,1,80}){
            frames(n);closed+=!wd_exact_same(wd_close_list(d),expected);
        }
        stale+=!wd_exact_same(worn,expected);
        int count=requests;frames(160);assert(requests==count && !wd_copy_asking());
        if(!accept){
            worn=expected;worn.push_back({next.h,0xb8ccc339});auto fresh=worn;
            frames(90);blocked+=!wd_exact_same(worn,fresh)||!wd_exact_same(wd_close_list(d),fresh);
        }
        ++cases;
    }
    printf("Native wrist: wrong copy %u/%u, wrong close %u/%u, blocked later %u/%u\n",stale,cases,closed,cases*4,blocked,cases/2);
    fflush(stdout);assert(!stale && !closed && !blocked);
    mirrorNative=false;g_game_open_who=0;
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_wd_changed_in_subj=false;
    applies=requests=0;
}

// One category covers both wrists. Cancel or keep a change on the other
// wrist while the first removal is waiting for the copy's next sample.
void cross_wrist_edits(){
    enum Edit {Click,Keep,Cancel,CancelClick,Reselect,SecondKeep,SecondCancel};
    unsigned cases=0,stale=0,closed=0,later=0,blocked=0;
    mirrorNative=true;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool reverse:{false,true})
    for(bool replace:{false,true})for(bool paired:{false,true})
    for(int wait:{0,1,2,80})for(int dwell:{1,2,80})
    for(auto edit:{Click,Keep,Cancel,CancelClick,Reselect,SecondKeep,SecondCancel}){
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        CcDoll d;d.who=g_cc_who=g_game_open_who=g_who_played=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_cc.page=P_WD-4;
        sex=who==PERSCHAR_JASON?2:1;
        response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        Item old{sex==1?0x4a5c93b6u:0xddaa75d6u,WD_BASE},first{sex==1?0x5bee36d9u:0x4fe62ba4u,WD_BASE};
        Item other{sex==1?0x4275e4afu:0x0aad7ffbu,WD_BASE},next{sex==1?0x887bdc26u:0xd6ee987eu,WD_BASE};
        if(reverse){std::swap(old,other);std::swap(first,next);}
        assert(!wd_share_place(wd_places(first.h),wd_places(next.h)));
        auto row=[](Item x){const auto* p=wd_find(x.h);assert(p && p->cat==23);return int(p-wd::PIECES);};
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        auto click=[&](Item x){wd_press(A_WD_PIECE,row(x),-1);};
        CcView v{};
        auto hover=[&](Item x){
            v.rows={{A_WD_PIECE,row(x)}};
            su_prev_tick(v);g_now+=.33;su_prev_tick(v);
            assert(g_sup.active() && g_sup.piece==row(x));frames(dwell);
        };
        Outfit expected={{who,7},{0x95955ccb,WD_BASE}};
        if(paired)expected.push_back(other);
        worn=expected;if(replace)worn.push_back(old);
        frames(90);click(first);frames(80);
        assert(contains(worn,first.h) && !contains(worn,old.h));
        click(first);frames(wait);
        if(edit==CancelClick || edit==SecondKeep || edit==SecondCancel)hover(old);
        if(edit==CancelClick)su_prev_back("cancel before click");
        if(edit==Click || edit==CancelClick || edit==Reselect)click(next);
        else{
            hover(next);
            if(edit==Keep || edit==SecondKeep)assert(su_prev_press(v.rows.front()));
            else su_prev_back("cancel");
        }
        if(edit!=Cancel && edit!=SecondCancel){
            std::erase(expected,other);expected.push_back(next);
        }
        if(edit==Reselect){click(first);expected.push_back(first);}
        for(int n:{0,1,1,80}){
            frames(n);closed+=!wd_exact_same(wd_close_list(d),expected);
        }
        stale+=!wd_exact_same(worn,expected);++cases;
        // A deliberately empty category still means None. In all other
        // cases the game may put a new variant on the vacated wrist.
        if(edit!=Reselect && !(g_wear.has(23) && g_wear.kinds.at(23).empty())){
            worn=expected;worn.push_back({first.h,0xb8ccc339});const auto fresh=worn;
            frames(150);++later;
            blocked+=!wd_exact_same(worn,fresh) || !wd_exact_same(wd_close_list(d),fresh);
        }
    }
    printf("Other wrist: wrong copy %u/%u, wrong close %u/%u, blocked later %u/%u\n",stale,cases,closed,cases*4,blocked,later);
    fflush(stdout);assert(!stale && !closed && !blocked);
    mirrorNative=false;g_game_open_who=0;
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_wd_changed_in_subj=false;
    applies=requests=0;
}

// Default on a different category must not cancel a pending watch removal.
// A deliberate wrist reset must still be able to put that same watch back.
void wrist_defaults(){
    enum Reset {NoHat,OriginalHat,Unknown,RestoreWatch,ClearWrist};
    unsigned cases=0,stale=0,closed=0;
    auto row=[](Item x){const auto* p=wd_find(x.h);assert(p);return int(p-wd::PIECES);};
    mirrorNative=true;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool paired:{false,true})
    for(int wait:{0,1,2,80})for(auto reset:{NoHat,OriginalHat,Unknown,RestoreWatch,ClearWrist}){
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        CcDoll d;d.who=g_cc_who=g_game_open_who=g_who_played=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_cc.page=P_WD-4;
        sex=who==PERSCHAR_JASON?2:1;
        response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        const Item old{sex==1?0x4a5c93b6u:0xddaa75d6u,WD_BASE},watch{sex==1?0x5bee36d9u:0x4fe62ba4u,WD_BASE};
        const Item bracelet{sex==1?0x4275e4afu:0x0aad7ffbu,WD_BASE};
        const Item hat{sex==1?0xe7cf39d5u:0xa630830fu,WD_BASE},original{sex==1?0x938996b3u:0x4bfbc724u,WD_BASE};
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        auto click=[&](Item x){wd_press(A_WD_PIECE,row(x),-1);};
        Outfit expected={{who,7},{0x95955ccb,WD_BASE}};
        if(paired)expected.push_back(bracelet);
        worn=expected;worn.push_back(old);
        frames(80);click(hat);frames(80);click(watch);frames(80);
        assert(contains(worn,hat.h) && contains(worn,watch.h) && !contains(worn,old.h));
        click(watch);frames(wait);
        const bool wrist=reset==RestoreWatch || reset==ClearWrist;
        if(wrist)expected.push_back(hat);
        if(reset==RestoreWatch)expected.push_back(watch);
        if(reset==ClearWrist)std::erase(expected,bracelet);
        if(reset==OriginalHat)expected.push_back(original);
        defaults.deflt={{who,7}};
        if(reset==Unknown)defaults.deflt.clear();
        if(reset==OriginalHat)defaults.deflt.push_back(original);
        if(reset==RestoreWatch){
            defaults.deflt.push_back(watch);
            if(paired)defaults.deflt.push_back(bracelet);
        }
        // Resetting an already empty wrist is a no-op.
        const bool unchanged=cr_default_on(g_wear,23) && wd_wrist_pending(d);
        wd_press(A_WD_DEFAULT,wrist?23:17,-1);
        if(wrist)assert(wd_wrist_pending(d)==unchanged);
        for(int n:{0,1,1,80}){
            frames(n);closed+=!wd_exact_same(wd_close_list(d),expected);
        }
        stale+=!wd_exact_same(worn,expected);++cases;
    }
    printf("Category defaults: wrong copy %u/%u, wrong close %u/%u\n",stale,cases,closed,cases*4);
    fflush(stdout);assert(!stale && !closed);
    defaults={};mirrorNative=false;g_game_open_who=0;
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_wd_changed_in_subj=false;
    applies=requests=0;
}

// Three accepted requests can leave the old watch visible. Only another
// explicit Default click can retry, and only on the unchanged copy.
void wrist_default_retry(){
    enum Action {Idle,Default,Double,OtherCategory,LateSuccess,NewVariant,DuringLoad,Reordered,Refused,Failed,TimedOut,StillDelayed};
    unsigned cases=0,stale=0,wrongCount=0,closed=0;
    mirrorNative=true;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool left:{false,true})
    for(int wait:{80,180})for(auto action:{Idle,Default,Double,OtherCategory,LateSuccess,NewVariant,DuringLoad,Reordered,Refused,Failed,TimedOut,StillDelayed}){
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        CcDoll d;d.who=g_cc_who=g_game_open_who=g_who_played=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_cc.page=P_WD-4;
        sex=who==PERSCHAR_JASON?2:1;
        response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        const Item old{sex==1?0x4a5c93b6u:0xddaa75d6u,WD_BASE};
        const Item watch{sex==1?0x5bee36d9u:0x4fe62ba4u,WD_BASE};
        const Item bracelet{sex==1?0x887bdc26u:0xd6ee987eu,WD_BASE};
        const Item original{sex==1?0x4275e4afu:0x0aad7ffbu,WD_BASE};
        const Item pick=left?bracelet:watch;
        const int row=int(wd_find(pick.h)-wd::PIECES);
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        defaults.deflt={{who,7},{0x95955ccb,WD_BASE}};
        g_wear.kinds[17]={};  // other category also at its default
        worn=defaults.deflt;worn.push_back(left?original:old);
        frames(80);wd_press(A_WD_PIECE,row,-1);frames(80);
        assert(contains(worn,pick.h));
        response=Response::Delayed;requests=0;
        wd_press(A_WD_PIECE,row,-1);frames(wait);
        assert(requests==3 && !wd_copy_asking() && wd_wrist_pending(d) && cr_default_on(g_wear,23));
        const auto gen=g_wd_gen;
        response=Response::OK;
        if(action==Refused)response=Response::Refuse;
        if(action==Failed)response=Response::Fail;
        if(action==TimedOut)response=Response::Timeout;
        if(action==StillDelayed)response=Response::Delayed;
        if(action==OtherCategory)wd_press(A_WD_DEFAULT,17,-1);
        else if(action!=Idle){
            wd_press(A_WD_DEFAULT,23,-1);
            if(action==Double)wd_press(A_WD_DEFAULT,23,-1);
        }
        if(action==LateSuccess)worn=defaults.deflt;
        if(action==NewVariant)for(auto& x:worn)if(x.h==pick.h)x.v=0xb8ccc339;
        if(action==Reordered)std::reverse(worn.begin(),worn.end());
        if(action==DuringLoad){
            for(int i=0;i<80 && !wd_copy_asking();++i)frames(1);
            worn[1].v=0xb8ccc339;  // another piece changes before the apply tick
        }
        const auto before=worn;
        const bool success=action==Default || action==Double || action==Reordered;
        const bool retry=success || action==DuringLoad || action==Refused || action==Failed ||
                         action==TimedOut || action==StillDelayed;
        auto expected=defaults.deflt;
        if(action==DuringLoad)expected[1]=worn[1];
        for(int n:{1,1,80,660}){
            frames(n);closed+=!wd_exact_same(wd_close_list(d),expected);
        }
        assert(g_wd_gen==gen && !wd_copy_asking());
        stale+=!wd_exact_same(worn,success?defaults.deflt:before);
        wrongCount+=requests!=(retry?4:3);
        ++cases;
    }
    printf("Explicit wrist retry: wrong copy %u/%u, wrong request count %u/%u, wrong close %u/%u\n",
           stale,cases,wrongCount,cases,closed,cases*4);
    fflush(stdout);assert(!stale && !wrongCount && !closed);
    defaults={};mirrorNative=false;g_game_open_who=0;response=Response::OK;
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_wd_changed_in_subj=false;
    applies=requests=0;
}

// A preview can be kept after all three requests have settled. If only
// the new wrist piece survived, repairing the old one can undo that pick.
void kept_wrist_pair(){
    enum Mode {Both, NewOnly, Early, Retrying, Unconfirmed, Cancel, LateBoth, ChangedBody, ChangedActor, ChangedRevision, ChangedVariant};
    unsigned total=0, wrong=0, repairs=0, unsaved=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool reverse:{false,true})
    for(auto mode:{Both,NewOnly,Early,Retrying,Unconfirmed,Cancel,LateBoth,ChangedBody,ChangedActor,ChangedRevision,ChangedVariant}){
        wd_copy_reset();g_wear={};g_sup={};g_tb={};g_subj={};g_cc={};++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        CcDoll d;d.who=g_cc_who=g_game_open_who=g_who_played=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_cc.page=P_WD-4;
        sex=who==PERSCHAR_JASON?2:1;
        response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        Item prior{sex==1?0x887bdc26u:0xd6ee987eu,WD_BASE},pick{sex==1?0x4a5c93b6u:0xddaa75d6u,WD_BASE};
        if(reverse)std::swap(prior,pick);
        const int row=int(wd_find(pick.h)-wd::PIECES);
        assert(row>=0 && wd_arg_kind(row)==23 && !wd_share_place(wd_places(prior.h),wd_places(pick.h)));
        Outfit base={{who,7}};
        for(unsigned i=1;i<38;++i)base.push_back({0xfb00+i,9});
        worn=base;worn.push_back(prior);
        g_wear.kinds[23]={prior};g_wear.was[23]={};
        auto frames=[&](int n){while(n--){
            g_now+=1./60;wd_copy_tick(d);
            if(mode!=Both && contains(worn,pick.h))std::erase(worn,prior);
        }};
        frames(90);
        CcView v{};v.rows={{A_WD_PIECE,row}};
        su_prev_tick(v);g_now+=.33;su_prev_tick(v);
        assert(g_sup.active());
        if(mode==Early)frames(3);
        else if(mode==Retrying){
            for(int i=0;i<120 && requests<2;++i)frames(1);
            assert(requests==2 && wd_copy_asking());
        }else if(mode==Unconfirmed){
            frames(1);assert(requests==1 && wd_copy_asking());
            worn=base;worn.push_back(pick);
        }else{
            frames(220);
            assert(!wd_copy_asking());
            if(mode!=Both)assert(requests==3 && !contains(worn,prior.h));
        }
        assert(contains(worn,pick.h));
        const bool alone=mode==NewOnly || mode==Early || mode==Retrying;
        if(mode==LateBoth)worn.push_back(prior);
        if(mode==ChangedBody)++worn.front().v;
        if(mode==ChangedActor)++g_subj.ptr;
        if(mode==ChangedRevision)++g_wd_gen;
        if(mode==ChangedVariant)++worn.back().v;
        // A long preview already autosaved the outfit from before the try-on.
        assert(&su_wear_for_file()!=&g_wear && su_wear_for_file().kinds.at(23)==Outfit{prior});
        dirty=false;
        if(mode==Cancel){su_prev_back("cancel");frames(100);}
        else {
            assert(su_prev_press(v.rows.front()));
            if(mode==Both || alone)unsaved+=!dirty;
        }
        Outfit expected;
        if(!alone)expected.push_back(prior);
        if(mode!=Cancel)expected.push_back(pick);
        wrong+=!wd_exact_same(g_wear.kinds.at(23),expected);
        if(mode==Both || alone || mode==Cancel){
            frames(120);
            base.insert(base.end(),expected.begin(),expected.end());
            wrong+=!wd_exact_same(wd_close_list(d),base);
            g_cc.open=g_subj.on=false;
            repairs+=!garment::missing(g_wear,base,sex).empty();
        }
        ++total;
    }
    printf("Kept wrist pair: %u cases, wrong selections or closes %u, unwanted repairs %u, missed saves %u\n",total,wrong,repairs,unsaved);
    fflush(stdout);assert(!wrong && !repairs && !unsaved);
    g_game_open_who=0;sex=1;g_who_played=g_cc_who=PERSCHAR_LUCIA;
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_wd_changed_in_subj=false;
    applies=requests=0;
}

// Undo restores picks, while the copy can still show the previous watch.
// Test real snapshot capture and restore, including the original variant.
void wrist_undo(){
    using Picks=decltype(g_wear.kinds);
    enum Step {Undo,Redo,UndoOff,RedoOff,UndoCap,PickAgain};
    unsigned count=0,bad=0,closed=0,later=0,blocked=0;
    for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA})for(bool reverse:{false,true})
    for(bool native:{false,true})for(bool bracelet:{false,true})for(int delay:{0,1,2,85})
    for(bool replace:{false,true})for(auto step:{Undo,Redo,UndoOff,RedoOff,UndoCap,PickAgain}){
        if(replace && step>=RedoOff)continue;
        wd_copy_reset();g_wear={};g_sup={};g_tb={};g_subj={};g_cc={};g_gt_game.clear();++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_game_open_set.clear();g_game_open_clothes.clear();
        CcDoll d;d.who=g_cc_who=g_who_played=g_game_open_who=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_cc.page=P_WD-4;
        sex=who==PERSCHAR_LUCIA?1:2;response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        g_wd_changed_in_subj=false;mirrorNative=native;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        auto press=[](Item x){wd_press(A_WD_PIECE,int(wd_find(x.h)-wd::PIECES),-1);};
        Item pick{sex==1?0x4a5c93b6u:0xddaa75d6u,WD_BASE},other{sex==1?0x887bdc26u:0xd6ee987eu,WD_BASE};
        Item old{sex==1?0x5bee36d9u:0x4fe62ba4u,0x92384301u},oldLeft{sex==1?0x4275e4afu:0x0aad7ffbu,0x52921381u};
        if(reverse){std::swap(pick,other);std::swap(old,oldLeft);}
        Outfit original={{who,7}};
        if(bracelet && native)original.push_back(other);
        if(replace)original.push_back(old);
        worn=original;frames(80);
        if(bracelet && !native){press(other);frames(85);original.push_back(other);}
        assert(wd_exact_same(worn,original));
        Picks before,after,off;uint32_t owner=0;bool cross=true;
        assert(su_undo_wd_take(before,owner,cross));press(pick);frames(85);
        auto both=original;std::erase(both,old);both.push_back(pick);assert(wd_exact_same(worn,both));
        assert(su_undo_wd_take(after,owner,cross));
        auto put=[&](const Picks& k){su_undo_wd_put(k,owner,cross);assert(g_wear.kinds==k);};
        if(step==Undo || step==Redo){
            put(before);frames(delay);
            if(step==Redo)put(after);
        }else{
            press(pick);frames(delay);assert(su_undo_wd_take(off,owner,cross));
            if(step==UndoOff || step==RedoOff){
                put(after);
                if(step==RedoOff){frames(85);put(off);}
            }else{
                press({0xe7cf39d5,WD_BASE});frames(1);put(off);
                if(step==PickAgain){frames(85);press(pick);}
            }
        }
        const bool on=step==Redo || step==UndoOff || step==PickAgain;
        const auto& expected=on?both:original;
        for(int n:{0,1,1,85}){frames(n);closed+=!wd_exact_same(wd_close_list(d),expected);}
        ++count;bad+=!wd_exact_same(worn,expected);
        if(!on && native){
            auto game=original;std::erase(game,old);game.push_back({pick.h,0x1234567});
            worn=game;frames(130);
            ++later;blocked+=!wd_exact_same(worn,game)||!wd_exact_same(wd_close_list(d),game);
        }
    }
    printf("Wrist history: wrong preview %u/%u, wrong close %u/%u, blocked later choices %u/%u\n",bad,count,closed,count*4,blocked,later);
    fflush(stdout);assert(!bad && !closed && !blocked);
    g_game_open_who=0;sex=1;g_who_played=g_cc_who=PERSCHAR_LUCIA;
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_wd_changed_in_subj=mirrorNative=g_su_reselect=false;
    applies=requests=0;
}

// A try-on can displace the other wrist between taking a snapshot and
// restoring it. Checking just the two saved selections misses that change.
void wrist_history_during_preview(){
    using Picks=decltype(g_wear.kinds);
    enum Step {Undo,CancelUndo,Redo,UndoRedo,NewColour};
    unsigned count=0,bad=0,closed=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool reverse:{false,true})
    for(bool replace:{false,true})for(int delay:{2,85})
    for(auto result:{Response::OK,Response::Refuse,Response::Delayed,Response::Timeout,Response::Fail})
    for(auto step:{Undo,CancelUndo,Redo,UndoRedo,NewColour}){
        wd_copy_reset();g_wear={};g_sup={};g_tb={};g_subj={};g_cc={};g_gt_game.clear();++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_game_open_set.clear();g_game_open_clothes.clear();
        CcDoll d;d.who=g_cc_who=g_who_played=g_game_open_who=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_cc.page=P_WD-4;
        sex=who==PERSCHAR_LUCIA?1:2;response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        g_wd_changed_in_subj=false;mirrorNative=true;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        Item pick{sex==1?0x4a5c93b6u:0xddaa75d6u,WD_BASE},other{sex==1?0x887bdc26u:0xd6ee987eu,WD_BASE};
        Item old{sex==1?0x5bee36d9u:0x4fe62ba4u,WD_BASE},trial{sex==1?0x4275e4afu:0x0aad7ffbu,WD_BASE};
        if(reverse){std::swap(pick,other);std::swap(old,trial);}
        other.v=0x22330001;old.v=0x22330002;
        Outfit before={{who,7},other},after={before.front(),other,pick};
        if(replace)before.push_back(old);
        worn=before;frames(80);
        Picks base,chosen,hovered;uint32_t owner=0;bool cross=true;
        assert(su_undo_wd_take(base,owner,cross));
        wd_press(A_WD_PIECE,int(wd_find(pick.h)-wd::PIECES),-1);frames(85);
        assert(wd_exact_same(worn,after) && su_undo_wd_take(chosen,owner,cross));
        if(step==Redo){su_undo_wd_put(base,owner,cross);frames(85);}
        CcView view{};view.rows={{A_WD_PIECE,int(wd_find(trial.h)-wd::PIECES)}};
        su_prev_tick(view);g_now+=.33;su_prev_tick(view);frames(delay);
        assert(g_sup.active() && contains(worn,trial.h) && !contains(worn,other.h));
        assert(su_undo_wd_take(hovered,owner,cross) && hovered==(step==Redo?base:chosen));
        if(step==CancelUndo)su_prev_back("cancel");
        response=result;
        su_undo_wd_put(step==Redo?chosen:base,owner,cross);
        if(step==UndoRedo)su_undo_wd_put(chosen,owner,cross);
        assert(!g_sup.active());
        auto expected=step==Redo||step==UndoRedo?after:before;
        if(step==NewColour){
            for(auto& item:worn)if(item.h==trial.h)item.v=0x22330003;
            expected[1]={trial.h,0x22330003};
        }
        for(int n:{0,1,1,20}){frames(n);closed+=!wd_exact_same(wd_close_list(d),expected);}
        response=Response::OK;frames(440);
        ++count;bad+=!wd_exact_same(worn,expected);
    }
    printf("Wrist history during try-on: wrong preview %u/%u, wrong close %u/%u\n",bad,count,closed,count*4);
    fflush(stdout);assert(!bad && !closed);
    g_game_open_who=0;sex=1;g_who_played=g_cc_who=PERSCHAR_LUCIA;
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_wd_changed_in_subj=mirrorNative=g_su_reselect=false;
    applies=requests=0;
}

// A shirt hover hides the jacket. Keep must fill that gap once, without
// replaying the old outfit over a later change made by the game.
void kept_layers(){
    enum Step {Reordered,Early,NewJacket,NewState,Removed,LateRead,NextKeep,NextCancel,
               PickShirt,PickWatch,PendingShirt,PendingWatch,DuringPress,ChangedShirt,NewLoad,RemoveJacket,QuickUndo,
               WatchKeep,WatchCancel,WatchQueued,WatchFail,WatchRetry,WatchUndo,WatchColour,WatchRemoved,QueuedUndo,QueuedRedo,
               BackNow,BackWaiting,BackRefused,BackReplace,BackUndo,BackRedo,BackChanged,BackDelayed,BackBracelet,
               TrialKeep,TrialBack,TrialClick,TrialQueued,TrialRefused,TrialUndo,TrialRedo,TrialCompanion,TrialVariant,TrialJacket,TrialNone,
               TrialAppliedUndo,TrialRetry,TrialParts,CapHistory,TrialReload,TrialBody,TrialNpc,
               CrossDone,CrossKeep,CrossBack,CrossClick,CrossRepeat,CrossRefused,CrossRetry,CrossVariant,CrossNpc,
               CrossUndo,CrossRedo,CrossRedoChanged,CrossRefusedUndo,CrossRefusedRedo,CrossLate,CrossReadback,
               RedoQueued,RedoLate,RedoColour,RedoSettled,
               ReadLate,ReadColour,ReadHidden,ReadNative,ReadQueued,
               ReadUndo,WatchEarly,WatchLoading,WatchClosing,WatchBaseline,WatchRecolour,WatchReplace,
               WatchReclose,WatchStable,ClickRetry,ClickMissing,ClickNew,ClickColour,
               ClickGame,ClickLater,ClickVisible,ClickExact,ClickAccepted,
               ClickJacket,ClickPartial,ClickReady,ClickGap,ClickDouble,
               ClickDelayed,ClickUnseen,ClickReturn,ClickNewTint,ClickRemoved,
               ClickBoth,ClickSuperseded,LeaveGame,WatchSame,SecondUndo,SecondColour,SecondUnseen,
               SecondLateColour,SecondJacket,RetryDelayed,RetryRefused,RetryFailed,RetryReselect,
               RetryRedoDelayed,RetryRedoRefused,RetryRedoFailed,RetryRedoColour,RetryNoApply,
               PartialRedo,PartialColour,PartialNoApply,SecondClosing,SecondCopy,
               CrossChanged,CrossLoad,CrossBody,CrossOwner,End};
    enum Wrist {Untouched,Removing,Off,Native};
    int cases=0,wrong=0,close=0,stale=0,interrupted=0,leaks=0;
    int retries=0,early=0,missed=0,reselected=0;
    int reversals=0,redoClose=0,redoMiss=0;
    int reads=0,wrongRead=0,wrongReturn=0;
    int edits=0,badClose=0,badEdit=0;
    int clicks=0,wrongClick=0,clickClose=0,jacketCloses=0;
    int partial=0,emptyClose=0,lateClose=0,lostPick=0;
    const auto previousSlots=g_wd_kind_slots;
    g_wd_kind_slots.resize(WD_N); // include the synthetic haircut with its own tint slot
    assert(!wd_can_none(35));
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(auto watch:{Untouched,Removing,Off,Native})
    for(bool hood:{false,true})for(int dwell:{2,80})for(int kind:{17,18,19,20,21,31,35,40})
    for(int step=kind==17?0:TrialKeep;step<End;++step)for(bool replace:{false,true}){
        if(replace && step<CrossUndo)continue;
        if(!replace && step==CrossRedoChanged)continue;
        const bool delayedRedo=step>=RedoQueued && step<=WatchSame;
        if(step>=ReadUndo && step<=WatchSame && watch!=Untouched)continue;
        const bool secondUndo=step>=SecondUndo && step<=SecondCopy;
        if((delayedRedo || secondUndo) && !replace)continue;
        if((step==TrialParts || step>=TrialNpc) && kind!=21 && kind!=35 && kind!=40)continue;
        if(watch==Native && step<BackNow)continue;
        if(step==CapHistory && (watch==Native || kind>=19))continue;
        if(step==TrialJacket && !hood)continue; // jacket already back, hoodie still missing
        if((step==BackDelayed || step==BackBracelet) && (watch==Removing || watch==Off))continue;
        wd_copy_reset();g_wear={};g_sup={};g_tb={};g_subj={};g_cc={};g_gt_game.clear();++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_game_open_set.clear();g_game_open_clothes.clear();
        CcDoll d;d.who=g_cc_who=g_game_open_who=g_who_played=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_cc.page=P_WD-3;
        sex=who==PERSCHAR_LUCIA?1:2;response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        g_wd_changed_in_subj=false;mirrorNative=true;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        auto first=[](int k,uint32_t skip=0,uint32_t skip2=0,uint32_t skip3=0,uint32_t skip4=0){
            for(const auto& p:wd::PIECES)
                if(p.cat==k && wd_fits(p,sex) && p.h!=skip && p.h!=skip2 && p.h!=skip3 && p.h!=skip4)return int(&p-wd::PIECES);
            std::abort();
        };
        const Item jacket{wd_arg_item(first(4)).h,0x12345678};
        worn={{who,7},jacket,{0x98761234,6}};
        if(hood)worn.push_back(wd_arg_item(first(3)));
        const int nextKind=kind==21?35:kind==35?40:21;
        Item head{},companion{},original{};
        if(step>=TrialKeep){
            const int other=kind==17?18:17;
            head={wd_arg_item(first(watch==Native || kind>=19?kind:other)).h,0x12345679};
            if(kind==31 && who==PERSCHAR_LUCIA)head={0xae3555cf,WD_BASE};
            if(step==CapHistory)g_wear.was[other]={head};
            companion=wd_arg_item(first(kind==31?32:31));
            worn.push_back(head);worn.push_back(companion);
            if(step>=CrossDone){
                original={wd_arg_item(first(nextKind)).h,0x1234567b};
                worn.push_back(original);
            }
            if(step==TrialParts || (step>=CrossDone && step!=CrossVariant)){
                const auto pick=wd_arg_item(first(kind,head.h));
                auto second=wd_arg_item(first(kind,head.h,pick.h));
                if(hood)second.v=0x1234567a;
                assert(!wd_share_place(wd_places(head.h),wd_places(second.h)));
                worn.push_back(second);
            }
        }
        const int row=first(1);
        auto target=worn;target.push_back(wd_arg_item(row));
        const Item old{wd_arg_item(first(23)).h,0x12345678};
        const Item bracelet{sex==1?0x887bdc26u:0xd6ee987eu,WD_BASE};
        if(watch==Native){
            // The trial replaces one watch and leaves the other wrist alone.
            worn.push_back(old);target.push_back(old);
            assert(!wd_share_place(wd_places(old.h),wd_places(bracelet.h)));
            worn.push_back(bracelet);target.push_back(bracelet);
        }
        frames(90);
        if(replace){
            // Undo must return the saved pick, not the native one underneath.
            const int saved=first(nextKind,original.h);
            wd_press(A_WD_PIECE,saved,-1);frames(90);
            std::erase(target,original);
            original=wd_arg_item(saved);
            target.push_back(original);
            assert(g_wear.kinds.at(nextKind)==Outfit{original} && contains(worn,original.h));
        }
        if(watch==Removing || watch==Off){
            int w=first(23);
            wd_press(A_WD_PIECE,w,-1);frames(85);
            wd_press(A_WD_PIECE,w,-1);
            if(watch==Removing)response=Response::Timeout;
        }
        CcView v{};v.rows={{A_WD_PIECE,row}};
        // Let the copy tick during the dwell, including any wrist request.
        auto hover=[&](bool queued=false,Response result=Response::OK){
            for(int i=0;i<22 && !g_sup.active();++i){
                su_prev_tick(v);
                if(g_sup.active())response=result;
                frames(1);
            }
            assert(g_sup.active());
            if(!queued)frames(dwell-1);
            response=Response::OK;
        };
        hover();
        assert(g_sup.active() && !contains(worn,jacket.h) && contains(worn,wd_arg_item(row).h));
        assert(su_prev_press(v.rows.front()));
        if(step!=Early && step!=PickShirt && step!=PickWatch){
            response=Response::Timeout;frames(30);
            assert(wd_copy_asking() && wd_exact_same(queue,target));
            response=Response::OK;
        }
        if(step>=TrialKeep){
            // Change pages while the jacket is still loading. Lucia selects
            // the undercut but her copy previews the fitted alternative.
            g_cc.page=(kind==31 || kind==35)?P_WD:P_WD-4;
            su_prev_tick(CcView{});
            const auto kept=g_wear.kinds;
            const bool fit=kind==31 && who==PERSCHAR_LUCIA;
            const int next=fit?int(wd_find(hairwear::undercut)-wd::PIECES):first(kind,head.h);
            const Item piece=fit?Item{hairwear::choppy,WD_BASE}:wd_arg_item(next);
            if(step==TrialClick){
                wd_press(A_WD_PIECE,next,-1);
                std::erase(target,head);target.push_back(piece);
            }else{
                if(step==TrialJacket){
                    std::erase(target,jacket);
                    worn.push_back({jacket.h,jacket.v+1});target.push_back(worn.back());
                }
                v.rows={{A_WD_PIECE,next}};
                response=Response::Timeout;
                const bool queued=step==TrialQueued || step==TrialUndo || step==TrialRedo;
                hover(queued,step==TrialRefused?Response::Refuse:Response::OK);
                assert(contains(worn,piece.h)==(!queued && step!=TrialRefused));
                if(step>=CrossDone){
                    // Leave the first rack. Only the control waits for Back to finish.
                    g_cc.page=nextKind==35?P_WD:P_WD-4;
                    su_prev_tick(CcView{});assert(!g_sup.active());
                    if(step==CrossDone){
                        frames(150);assert(wd_exact_same(worn,target));
                    }else{
                        response=Response::Timeout;frames(1);assert(wd_copy_asking());
                    }
                    if(step==CrossVariant){
                        // The same piece in a new state belongs to the game.
                        std::erase(worn,piece);std::erase(target,head);
                        worn.push_back({piece.h,piece.v+1});target.push_back(worn.back());
                    }
                    int pick=first(nextKind,original.h,replace?wd_arg_item(first(nextKind)).h:0);
                    if(step==CrossClick){
                        wd_press(A_WD_PIECE,pick,-1);response=Response::OK;
                    }else{
                        v.rows={{A_WD_PIECE,pick}};
                        const bool refused=step==CrossRefused || step==CrossRetry || step==CrossRefusedUndo || step==CrossRefusedRedo;
                        const bool late=step==CrossLate || step==CrossReadback;
                        const bool queuedPick=step==CrossNpc || step==CrossUndo || step==CrossRedo || step==CrossRedoChanged ||
                                              step==SecondUnseen || late;
                        hover(queuedPick,refused?Response::Refuse:Response::OK);
                        if(queuedPick)assert(wd_copy_asking() && contains(worn,piece.h));
                        if(step>=CrossUndo){
                            // Keep can beat the second readback. Undo returns the
                            // original pieces of both kinds, Redo only the second pick.
                            if(late){response=Response::Delayed;frames(1);}
                            if(refused)assert(!wd_copy_asking() && contains(worn,piece.h));
                            const auto preview=queue;
                            assert(su_prev_press(v.rows.front()));
                            const auto chosen=g_wear.kinds;
                            su_undo_wd_put(kept,who,false);
                            if(secondUndo){
                                // Undo applies without a readback. Redo and Undo again before the next tick.
                                const auto item=wd_arg_item(pick);
                                const auto start=applies;
                                const bool applied=step!=RetryNoApply && step!=PartialNoApply;
                                if(applied){
                                    response=Response::Delayed;frames(2);response=Response::OK;
                                    assert(applies==start+1 && wd_exact_same(queue,target));
                                    assert(contains(worn,item.h)==(step!=SecondUnseen));
                                    su_undo_wd_put(chosen,who,false);
                                    su_undo_wd_put(kept,who,false);
                                }
                                assert(g_wear.kinds==kept);
                                if(step>=SecondLateColour){
                                    frames(1);
                                    assert(wd_copy_asking() && wd_exact_same(queue,target));
                                    if(step>=SecondJacket && step<=PartialNoApply){
                                        // Cancel the stale request but keep Undo for a close on this tick.
                                        for(auto list:{&worn,&target}){
                                            assert(std::erase(*list,jacket)==1);
                                            list->push_back({jacket.h,jacket.v+1});
                                        }
                                        if(step!=SecondJacket){
                                            // Rebuild with the new jacket. Even a failed request
                                            // must not put the undone accessory in the close list.
                                            const auto later=worn;
                                            frames(1);
                                            assert(!wd_copy_asking() && applies==start+applied);
                                            if(step>=RetryRedoDelayed){
                                                // Redo before the last retry. Only a successful Undo
                                                // can deliver the earlier accessory after this tick.
                                                response=step==RetryRedoDelayed?Response::Delayed:
                                                         step==RetryRedoFailed?Response::Fail:Response::Refuse;
                                                frames(2);assert(!wd_copy_asking() && wd_exact_same(worn,later));
                                                const int writes=applies;
                                                response=Response::OK;
                                                su_undo_wd_put(chosen,who,false);
                                                assert(wd_exact_same(wd_close_list(d),later));
                                                frames(1);
                                                const bool split=step>=PartialRedo;
                                                if(split){
                                                    // Neither accessory is visible at the next read.
                                                    // The request to fill that slot doesn't go through.
                                                    assert(std::erase(worn,item)==1 && !contains(worn,original.h));
                                                    response=dwell==2?Response::Refuse:Response::Fail;
                                                    frames(63);response=Response::OK;++partial;
                                                    assert(!wd_copy_asking() && wd_exact_same(queue,later) && applies==writes);
                                                    emptyClose+=!wd_exact_same(wd_close_list(d),applied?later:worn);
                                                }else ++reversals;
                                                worn=target;
                                                const bool colour=step==RetryRedoColour || step==PartialColour;
                                                if(colour){
                                                    assert(std::erase(worn,original)==1);
                                                    worn.push_back({original.h,original.v+1});
                                                }
                                                const bool latePick=applied && !colour;
                                                (split?lateClose:redoClose)+=!wd_exact_same(wd_close_list(d),latePick?later:worn);
                                                if(!applied)worn=later;
                                                const auto wanted=latePick?later:worn;
                                                frames(200);
                                                const bool miss=!wd_exact_same(worn,wanted) || !wd_exact_same(wd_close_list(d),wanted) ||
                                                                applies!=writes+latePick || g_wear.kinds!=chosen;
                                                if(split){
                                                    worn=target; // A fresh selection after settling must survive close.
                                                    lostPick+=miss || !wd_exact_same(wd_close_list(d),target);
                                                }else redoMiss+=miss;
                                                continue;
                                            }
                                            response=step==RetryDelayed?Response::Delayed:step==RetryRefused?Response::Refuse:
                                                     step==RetryFailed?Response::Fail:Response::OK;
                                            frames(2);++retries;
                                            assert(!wd_copy_asking() && wd_exact_same(queue,target));
                                            early+=!wd_exact_same(wd_close_list(d),target);
                                            response=Response::OK;frames(200);
                                            missed+=!wd_exact_same(worn,target) || !wd_exact_same(wd_close_list(d),target) ||
                                                    applies!=start+2+(step==RetryDelayed) || g_wear.kinds!=kept;
                                            // The same accessory can be chosen again after readback.
                                            const int writes=applies;
                                            worn=later;frames(120);
                                            reselected+=!wd_exact_same(worn,later) || !wd_exact_same(wd_close_list(d),later) ||
                                                        applies!=writes || g_wear.kinds!=kept;
                                            continue;
                                        }
                                    }else if(step==SecondClosing || step==SecondCopy){
                                        const auto prior=worn;
                                        const int asked=requests;
                                        if(step==SecondClosing)g_cc.open=false;
                                        else ++d.ptr;
                                        frames(1);++interrupted;
                                        leaks+=wd_copy_asking() || requests!=asked || applies!=start+1 ||
                                               !wd_exact_same(worn,prior) ||
                                               !wd_exact_same(wd_close_list(d),step==SecondClosing?target:prior);
                                        continue;
                                    }
                                }
                                if(step==SecondColour || step==SecondUnseen || step==SecondLateColour){
                                    // Only a pick actually worn before Undo can have a newer colour.
                                    worn=target;std::erase(worn,original);
                                    worn.push_back({item.h,item.v+1});
                                    if(step!=SecondUnseen)target=worn;
                                }
                            }else if(delayedRedo){
                                // Redo sees the kept pick before the Undo result is readable.
                                const auto restored=target;
                                std::erase(target,original);target.push_back(wd_arg_item(pick));
                                const auto start=applies;
                                const bool queued=step==RedoQueued || step==ReadQueued;
                                response=Response::Delayed;frames(queued?1:2);
                                assert(wd_exact_same(queue,restored) && wd_exact_same(worn,target));
                                assert(wd_copy_asking()==queued && applies==start+!queued);
                                response=Response::OK;
                                su_undo_wd_put(chosen,who,false);
                                frames(step==RedoSettled?150:dwell==2?1:40);
                                assert(!wd_copy_asking() && wd_exact_same(worn,target));
                                if(step>=ReadLate){
                                    // Redo succeeds but the slot is empty on the first scheduled read.
                                    const auto item=wd_arg_item(pick);
                                    assert(std::erase(worn,item)==1 && !contains(worn,original.h));
                                    const auto empty=worn;
                                    response=Response::Delayed;frames(105);response=Response::OK;
                                    assert(wd_exact_same(queue,target) && applies==start+!queued+1 && !wd_copy_asking());
                                    const int asked=requests;
                                    if(step>=ReadUndo){
                                        // A new edit during the extra read can outlive the delayed Redo.
                                        assert(!g_wd_copy_skip.has(item.h) && wd_exact_same(wd_close_list(d),target));
                                        const bool undo=step==ReadUndo, closing=step==WatchClosing || step==WatchReclose;
                                        const bool rebuilt=step>=WatchRecolour && step<=WatchStable;
                                        const auto watchRow=first(23);
                                        if(undo)su_undo_wd_put(kept,who,false);
                                        else wd_press(A_WD_PIECE,watchRow,-1);
                                        const auto edited=g_wear.kinds;
                                        if(step>=ClickRetry && step<=LeaveGame){
                                            // Only the accessory changes after the watch goes on.
                                            // A game replacement after the first read has no hidden flag.
                                            const bool game=step>=ClickGame;
                                            response=Response::OK;frames(game?45:3);
                                            target.push_back(wd_arg_item(watchRow));
                                            assert(wd_exact_same(worn,target));
                                            std::erase(worn,item);
                                            const auto base=wd_arg_item(first(nextKind));
                                            if(game){
                                                worn.push_back(wd_arg_item(first(nextKind,original.h,item.h,base.h)));
                                                gate=true;g_gt_game[who].pieces={worn.back()};
                                                assert(!gt_main_set(who).has(nextKind));
                                            }else if(step==ClickColour)worn.push_back({item.h,item.v+1});
                                            else if(step!=ClickMissing)worn.push_back(original);
                                            const auto prior=worn;
                                            frames(180);
                                            assert(wd_exact_same(worn,prior) && requests==asked+1);
                                            assert(g_wd_copy_skip.has(item.h)==(!game && step!=ClickColour));
                                            g_cc.page=nextKind==35?P_WD:P_WD-4;
                                            if(step!=LeaveGame)wd_press(A_WD_PIECE,pick,-1);
                                            const bool retry=step!=ClickColour && step!=LeaveGame;
                                            if(!retry)target=prior;
                                            if(game)assert(gt_main_set(who).has(nextKind)==retry);
                                            ++clicks;
                                            const bool visible=step==ClickVisible || step==ClickExact || step==ClickAccepted;
                                            const bool recolour=step>=ClickJacket && step<=ClickSuperseded;
                                            const bool rebuild=recolour && step!=ClickBoth && step!=ClickRemoved;
                                            if(step==ClickAccepted)response=Response::Delayed;
                                            for(int ticks:{0,1,2,180}){
                                                frames(ticks);
                                                if(recolour && ticks==1){
                                                    assert(wd_copy_asking());
                                                    for(auto* list:{&worn,&target}){
                                                        assert(std::erase(*list,jacket)==1);
                                                        list->push_back({jacket.h,jacket.v+1});
                                                    }
                                                    if(step>=ClickPartial && step<=ClickRemoved){
                                                        // Simulate an incomplete read, including when the request is ready.
                                                        const auto complete=worn;
                                                        if(step==ClickDouble)worn.push_back(jacket);
                                                        else if(step==ClickGap || step>=ClickDelayed)worn.pop_back();
                                                        else assert(std::erase(worn,wd_arg_item(watchRow))==1);
                                                        if(step==ClickPartial)response=Response::Timeout;
                                                        frames(2);response=Response::OK;
                                                        if(who==PERSCHAR_LUCIA && (step==ClickGap || step==ClickDouble)){
                                                            // The copy is incomplete. Use a separate live player read,
                                                            // including a colour never present on the editor copy.
                                                            const auto partial=worn;
                                                            const auto closing=wd_close_list(d);
                                                            for(int count:{0,1,2}){
                                                                worn=complete;
                                                                std::erase_if(worn,[](Item x){return wd_in_kind(4,x.h);});
                                                                auto want=target;
                                                                std::erase_if(want,[](Item x){return wd_in_kind(4,x.h);});
                                                                if(count)worn.push_back({jacket.h,jacket.v+7});
                                                                if(count==1)want.push_back(worn.back());
                                                                if(count==2)worn.push_back(jacket);
                                                                auto out=closing;
                                                                Outfit guard;
                                                                assert(wd_close_jacket(who,out,guard)==(count!=2));
                                                                if(count==2)assert(guard.empty() && out==closing);
                                                                else assert(guard==worn && wd_exact_same(out,want));
                                                                ++jacketCloses;
                                                            }
                                                            worn=partial;
                                                        }
                                                        if(step==ClickRemoved){
                                                            // A lasting removal must neither resurrect the jacket
                                                            // nor queue another whole outfit from this read.
                                                            target=prior;
                                                            assert(std::erase(target,jacket)==1);
                                                            g_now+=10.1;frames(1);
                                                            assert(!wd_copy_asking() && !collections);
                                                        }else{
                                                            assert(wd_copy_asking() && requests==asked+2 && applies==start+3);
                                                            worn=complete;
                                                        }
                                                    }
                                                    if(step==ClickBoth){
                                                        assert(std::erase(worn,prior.back())==1);
                                                        worn.push_back({item.h,item.v+1});
                                                        target=worn;
                                                    }
                                                }
                                                if(ticks==2 && step>=ClickDelayed && step<=ClickNewTint){
                                                    // The retry was rebuilt with the current jacket. Acceptance
                                                    // alone need not mean its accessory is visible yet.
                                                    const auto previous=worn;
                                                    assert(wd_copy_asking() && wd_exact_same(queue,target));
                                                    response=Response::Delayed;frames(1);response=Response::OK;
                                                    assert(!wd_copy_asking() && applies==start+4 && wd_exact_same(worn,previous));
                                                    assert(wd_exact_same(wd_close_list(d),target));
                                                    frames(12);
                                                    assert(wd_exact_same(wd_close_list(d),target));
                                                    if(step==ClickDelayed)worn=queue;
                                                    if(step==ClickUnseen)frames(30);
                                                    if(step==ClickReturn){
                                                        // Once visible, a return to the old piece is a new choice.
                                                        worn=queue;frames(1);worn=previous;
                                                    }
                                                    if(step==ClickNewTint){
                                                        for(auto& x:worn)if(x.h==jacket.h)++x.v;
                                                    }
                                                    target=worn;
                                                }
                                                if(((step==ClickNew || step==ClickLater) && ticks==1) ||
                                                   (step==ClickSuperseded && ticks==2)){
                                                    // A new game choice during the retry still wins.
                                                    const auto prev=prior.back();
                                                    const auto fresh=wd_arg_item(first(nextKind,original.h,item.h,base.h,prev.h));
                                                    gate=true;g_gt_game[who].pieces={fresh};g_gt_game[who].from_game=true;
                                                    if(step==ClickSuperseded)
                                                        assert(std::erase_if(worn,[&](Item x){return wd_in_kind(nextKind,x.h);})==1);
                                                    else assert(std::erase(worn,prev)==1);
                                                    worn.push_back(fresh);
                                                    target=worn;
                                                }
                                                if(visible && ticks==(step==ClickAccepted?2:1)){
                                                    // The saved accessory returns during loading or after acceptance.
                                                    assert(wd_copy_asking()==(step!=ClickAccepted));
                                                    assert(std::erase(worn,prior.back())==1);
                                                    worn.push_back({item.h,item.v+(step!=ClickExact)});
                                                    g_gt_game[who].pieces={worn.back()};
                                                    assert(gt_main_set(who).has(nextKind));
                                                    response=Response::OK;
                                                    target=worn;
                                                }
                                                clickClose+=!wd_exact_same(wd_close_list(d),target);
                                            }
                                            wrongClick+=!wd_exact_same(worn,target) || wd_copy_asking() || g_wear.kinds!=edited ||
                                                        requests!=asked+1+retry+rebuild ||
                                                        applies!=start+3+(step==ClickRetry || step==ClickMissing || step==ClickGame ||
                                                                          step==ClickExact || step==ClickAccepted ||
                                                                          (step>=ClickJacket && step<=ClickNewTint));
                                            continue;
                                        }
                                        const bool loading=step!=WatchEarly;
                                        response=Response::Timeout;
                                        if(loading)frames(dwell==2?1:10);
                                        assert(wd_copy_asking()==loading);
                                        if(undo || step==WatchSame){
                                            worn=target;
                                            if(undo)target=restored;
                                        }else if(step==WatchBaseline){
                                            // An already known piece cannot override the menu.
                                            const auto base=wd_arg_item(first(nextKind));
                                            gate=true;g_gt_game[who].pieces={base};
                                            worn.push_back(base);
                                            assert(gt_main_set(who).has(nextKind));
                                        }else{
                                            const auto base=wd_arg_item(first(nextKind));
                                            const auto fresh=wd_arg_item(first(nextKind,original.h,item.h,base.h));
                                            gate=true;g_gt_game[who].pieces={fresh};g_gt_game[who].from_game=true;
                                            worn.push_back(fresh);
                                            assert(!gt_main_set(who).has(nextKind));
                                            if(rebuilt){
                                                // The replacement request can itself become stale before polling.
                                                frames(2);
                                                assert(wd_copy_asking() && contains(queue,fresh.h));
                                                if(step==WatchStable)std::reverse(worn.begin(),worn.end());
                                                else{
                                                    worn.back()=step==WatchReplace
                                                        ?wd_arg_item(first(nextKind,original.h,item.h,base.h,fresh.h))
                                                        :Item{fresh.h,fresh.v+1};
                                                    g_gt_game[who].pieces={worn.back()};
                                                    assert(!gt_main_set(who).has(nextKind));
                                                }
                                            }
                                            target=worn;
                                        }
                                        if(!undo)target.push_back(wd_arg_item(watchRow));
                                        ++edits;
                                        const auto live=worn;
                                        response=Response::OK;
                                        g_cc.open=!closing;
                                        for(int ticks:{0,1,1,120}){
                                            frames(ticks);
                                            badClose+=!wd_exact_same(wd_close_list(d),target);
                                        }
                                        badEdit+=!wd_exact_same(worn,closing?live:target) || wd_copy_asking() ||
                                                 g_wear.kinds!=edited || applies!=start+2+!closing ||
                                                 requests!=asked+loading+rebuilt+(undo || step==WatchEarly || step==WatchLoading ||
                                                                                  step==WatchRecolour || step==WatchReplace);
                                        continue;
                                    }
                                    ++reads;
                                    wrongRead+=g_wd_copy_skip.has(item.h)!=queued ||
                                               !wd_exact_same(wd_close_list(d),queued?empty:target);
                                    if(step==ReadLate || step==ReadQueued)worn=restored;
                                    if(step==ReadColour)worn.push_back({original.h,original.v+1});
                                    if(step==ReadNative){
                                        // A new choice must also differ from the opening piece.
                                        const auto fresh=wd_arg_item(first(nextKind,original.h,item.h,wd_arg_item(first(nextKind)).h));
                                        gate=true;g_gt_game[who].pieces={fresh};g_gt_game[who].from_game=true;
                                        worn.push_back(fresh);
                                        assert(!gt_main_set(who).has(nextKind));
                                    }
                                    if(step!=ReadLate)target=worn;
                                    frames(75);
                                    const bool hidden=g_wd_copy_skip.has(item.h);
                                    frames(165);
                                    wrongReturn+=!wd_exact_same(worn,target) || !wd_exact_same(wd_close_list(d),target) ||
                                                 requests!=asked+(step==ReadLate) || applies!=start+!queued+1+(step==ReadLate) ||
                                                 hidden!=(queued || step==ReadHidden) || g_wear.kinds!=chosen;
                                    continue;
                                }
                                worn=restored;
                                if(step==RedoQueued || step==RedoSettled){
                                    // With no outstanding result, the game can pick it again.
                                    assert(wd_exact_same(wd_close_list(d),restored));
                                    worn=target;
                                }else if(step==RedoColour){
                                    assert(std::erase(worn,original)==1);
                                    worn.push_back({original.h,original.v+1});target=worn;
                                }
                                assert(g_wear.kinds==chosen);
                            }else if(step==CrossRedo || step==CrossRefusedRedo || step==CrossRedoChanged){
                                su_undo_wd_put(chosen,who,false);
                                if(step==CrossRedoChanged){
                                    // Undo never reached the copy. A variant of the
                                    // earlier saved piece must not cancel Redo.
                                    assert(std::erase(worn,original)==1);
                                    worn.push_back({original.h,original.v+1});
                                }
                                std::erase(target,original);target.push_back(wd_arg_item(pick));
                            }else if(late){
                                // The preview becomes visible only after Undo was accepted.
                                if(step==CrossReadback)response=Response::OK;
                                const auto start=applies;
                                frames(2);assert(applies==start+1 && contains(preview,wd_arg_item(pick).h));
                                worn=preview;response=Response::OK;
                            }else if(step>=CrossChanged){
                                frames(1);assert(wd_copy_asking());
                                if(step==CrossChanged){
                                    const auto item=wd_arg_item(pick);
                                    std::erase(worn,item);std::erase(target,original);
                                    worn.push_back({item.h,item.v+1});target.push_back(worn.back());
                                }else{
                                    const auto prior=applies;
                                    if(step==CrossLoad)++g_load_over_gen;
                                    if(step==CrossBody)++g_full_model;
                                    if(step==CrossOwner)g_pe.on=true;
                                    frames(1);++interrupted;
                                    leaks+=wd_copy_asking() || applies!=prior || !contains(worn,wd_arg_item(pick).h);
                                    if(step==CrossBody)--g_full_model;
                                    g_pe.on=false;
                                    continue;
                                }
                            }
                        }else if(step==CrossNpc){
                            const auto prior=applies;
                            const bool pending=wd_copy_asking();
                            g_pe.on=true;frames(1);g_pe.on=false;
                            ++interrupted;
                            leaks+=!pending || wd_copy_asking() || applies!=prior || !contains(worn,piece.h);
                            continue;
                        }else{
                            if(step==CrossRepeat){
                                pick=first(nextKind,original.h,wd_arg_item(pick).h);
                                v.rows={{A_WD_PIECE,pick}};
                                su_prev_tick(v);g_now+=.33;su_prev_tick(v);frames(dwell);
                            }
                            if(refused)assert(contains(worn,piece.h) && !contains(worn,wd_arg_item(pick).h));
                            if(step==CrossKeep || step==CrossRetry)assert(su_prev_press(v.rows.front()));
                            else su_prev_back("cancel second kind");
                        }
                    }
                    if(step==CrossKeep || step==CrossClick || step==CrossRetry){
                        std::erase(target,original);target.push_back(wd_arg_item(pick));
                    }
                }else if(step==TrialAppliedUndo || step==TrialReload || step==TrialBody || step==TrialNpc){
                    if(kind>=19 && step!=TrialAppliedUndo){
                        // A second hover can arrive after the jacket returns.
                        v.rows={{A_WD_PIECE,first(kind,piece.h,head.h)}};
                        su_prev_tick(v);g_now+=.33;su_prev_tick(v);
                        frames(1);
                        if(step==TrialBody)assert(su_prev_press(v.rows.front()));
                    }else{
                        assert(su_prev_press(v.rows.front()));
                        su_undo_wd_put(kept,who,false);
                        if(step!=TrialAppliedUndo)frames(1);
                    }
                    if(step!=TrialAppliedUndo){
                        const bool pending=wd_copy_asking();
                        const auto prior=applies;
                        if(step==TrialReload)++g_load_over_gen;
                        else if(step==TrialNpc)g_pe.on=true;
                        else ++g_full_model;
                        frames(1);
                        g_pe.on=false;
                        if(step==TrialBody)--g_full_model;
                        ++interrupted;
                        leaks+=!pending || wd_copy_asking() || applies!=prior || !contains(worn,piece.h);
                        continue;
                    }
                }else if(step==TrialParts){
                    // Hover one original part alone. Back must restore both original variants.
                    const auto other=first(kind,piece.h,head.h);
                    v.rows={{A_WD_PIECE,other}};
                    su_prev_tick(v);g_now+=.33;su_prev_tick(v);frames(dwell);
                    assert(g_sup.piece==other && contains(worn,wd_arg_item(other).h));
                    su_prev_back("cancel second preview");
                }else if(step==TrialRetry){
                    // The first preview is visible when the second request is refused.
                    const int other=first(kind,piece.h,head.h);
                    v.rows={{A_WD_PIECE,other}};
                    su_prev_tick(v);g_now+=.33;su_prev_tick(v);
                    response=Response::Refuse;frames(1);response=Response::OK;
                    assert(g_sup.piece==other && contains(worn,piece.h) && su_prev_press(v.rows.front()));
                    std::erase(target,head);target.push_back(wd_arg_item(other));
                }else if(step==TrialKeep || step==CapHistory || step==TrialUndo || step==TrialRedo){
                    assert(su_prev_press(v.rows.front()));
                    const auto picked=g_wear.kinds;
                    if(queued)su_undo_wd_put(kept,who,false);
                    if(step==TrialRedo)su_undo_wd_put(picked,who,false);
                    if(step!=TrialUndo){std::erase(target,head);target.push_back(piece);}
                }else{
                    su_prev_back("cancel preview");
                    if(step==TrialNone){
                        wd_press(A_WD_NONE,4,-1);std::erase(target,jacket);
                    }else if(step==TrialCompanion || step==TrialVariant){
                        // A later change during Back belongs to the game.
                        frames(1);
                        std::erase(worn,step==TrialCompanion?companion:piece);
                        std::erase(target,step==TrialCompanion?companion:head);
                        worn.push_back(step==TrialCompanion?wd_arg_item(first(kind==31?32:31,companion.h)):Item{piece.h,piece.v+1});
                        target.push_back(worn.back());
                    }
                }
            }
        }else if(step>=WatchKeep){
            // Let the watch reach its own dwell threshold before the
            // previous request can return the shirt's outer layers.
            const auto kept=g_wear.kinds;
            const int next=first(23,wd_arg_item(first(23)).h);
            v.rows={{A_WD_PIECE,next}};
            response=Response::Timeout;
            for(int i=0;i<22 && !g_sup.active();++i){
                su_prev_tick(v);
                if(g_sup.active())break;
                frames(1);
            }
            assert(g_sup.active() && !contains(worn,jacket.h));
            response=step==WatchFail?Response::Fail:step==WatchRetry?Response::Refuse:Response::OK;
            const bool queued=step==WatchQueued || step==QueuedUndo || step==QueuedRedo;
            frames(queued?1:dwell);
            response=Response::OK;
            const bool shown=!queued && step!=WatchFail && step!=WatchRetry;
            assert(contains(worn,wd_arg_item(next).h)==shown);
            if(step==WatchColour || step==WatchRemoved){
                std::erase(worn,jacket);std::erase(target,jacket);
                if(step==WatchColour){
                    worn.push_back({jacket.h,jacket.v+1});target.push_back(worn.back());
                }
            }
            const bool undo=step==WatchUndo || step==QueuedUndo || step==QueuedRedo;
            if(step==WatchKeep || step==WatchRetry || undo){
                assert(su_prev_press(v.rows.front()));
                const auto withWatch=g_wear.kinds;
                if(undo)su_undo_wd_put(kept,who,false);
                if(step==QueuedRedo)su_undo_wd_put(withWatch,who,false);
                if(!undo || step==QueuedRedo)target.push_back(wd_arg_item(next));
            }else if(step>=BackNow){
                // A direct garment edit interrupts the watch cancellation.
                const CcRow edit=step==BackReplace?CcRow{A_WD_PIECE,first(4,jacket.h)}:CcRow{A_WD_NONE,4};
                assert(!su_prev_press(edit));
                if(step==BackRefused)response=Response::Refuse;
                if(step!=BackNow)frames(1);
                response=Response::OK;
                wd_press(edit.act,edit.arg,-1);
                if(step==BackReplace)target.push_back(wd_arg_item(edit.arg));
                if(step==BackUndo || step==BackRedo){
                    const auto off=g_wear.kinds;
                    frames(1);su_undo_wd_put(kept,who,false);
                    if(step==BackRedo)su_undo_wd_put(off,who,false);
                }
                if(step!=BackUndo)std::erase(target,jacket);
                if(step==BackChanged){
                    frames(1);
                    ++worn.front().v;++target.front().v;
                }else if(step==BackBracelet){
                    frames(1);
                    wd_press(A_WD_PIECE,int(wd_find(bracelet.h)-wd::PIECES),-1);
                    if(watch==Native)std::erase(target,bracelet);else target.push_back(bracelet);
                }else if(step==BackDelayed)response=Response::Delayed;
            }else su_prev_back("cancel");
        }else if(step==NextKeep || step==NextCancel){
            // A second hover starts while the previous jacket is loading.
            const int next=first(1,wd_arg_item(row).h);
            v.rows={{A_WD_PIECE,next}};
            response=Response::Timeout;hover();
            assert(g_sup.active() && contains(worn,wd_arg_item(next).h));
            if(step==NextKeep){
                assert(su_prev_press(v.rows.front()));
                target.back()=wd_arg_item(next);
            }else su_prev_back("cancel");
        }else if(step==RemoveJacket){
            wd_press(A_WD_NONE,4,-1);std::erase(target,jacket);
        }else if(step>=PickShirt){
            // A click before the next hover starts supersedes the pending
            // outfit. Do not inherit the gap from a different shirt or load.
            if(step==ChangedShirt || step==NewLoad){
                if(step==ChangedShirt){
                    for(auto& x:worn)if(x.h==wd_arg_item(row).h)++x.v;
                }else ++g_load_over_gen;
                target=worn;
            }
            const auto kept=g_wear.kinds;
            const bool wrist=step==PickWatch || step==PendingWatch;
            const int next=wrist?first(23,wd_arg_item(first(23)).h):first(1,wd_arg_item(row).h);
            v.rows={{A_WD_PIECE,next}};
            su_prev_tick(v);assert(!g_sup.active() && !su_prev_press(v.rows.front()));
            wd_press(A_WD_PIECE,next,-1);
            if(step==QuickUndo){
                frames(1);su_undo_wd_put(kept,who,false);
            }else{
                if(!wrist)std::erase_if(target,[](Item x){return wd_kind_of(x.h)==1;});
                target.push_back(wd_arg_item(next));
            }
            if(step==DuringPress){
                frames(1);
                worn.push_back({jacket.h,jacket.v+1});
                std::erase(target,jacket);target.push_back(worn.back());
            }
        }else if(step==Removed || step==LateRead){
            if(step==LateRead)response=Response::Delayed;
            frames(1);
            if(step==LateRead){worn=target;response=Response::OK;frames(80);}
            assert(wd_exact_same(worn,target));
            std::erase(target,jacket);
            worn=target;
        }else if(step==Reordered){
            std::reverse(worn.begin(),worn.end());
        }else{
            std::erase(target,jacket);
            target.push_back(step==NewJacket?wd_arg_item(first(4,jacket.h)):Item{jacket.h,jacket.v+1});
            worn=target;
        }
        ++cases;
        const auto prior=applies;
        for(int n:{0,1,1,150}){
            if(step==BackDelayed && n==150){worn=queue;response=Response::OK;}
            frames(n);
            const auto out=wd_close_list(d);
            bool mismatch=!wd_exact_same(out,target);
            if(kind==31 && who==PERSCHAR_LUCIA && step==TrialBack)
                mismatch|=std::find(out.begin(),out.end(),head)>std::find(out.begin(),out.end(),companion);
            close+=mismatch;
        }
        bool bad=!wd_exact_same(worn,target);
        if(step==BackDelayed){
            // The game can later choose the exact watch that was cancelled.
            std::erase(target,old);target.push_back(wd_arg_item(first(23,old.h)));
            worn=target;frames(90);
            bad|=!wd_exact_same(worn,target) || !wd_exact_same(wd_close_list(d),target);
        }
        if(step==NewJacket || step==NewState || step==Early){
            // Taking the replacement off must not resurrect the old one.
            target.pop_back();worn=target;frames(100);
            bad|=!wd_exact_same(worn,target);
        }
        wrong+=bad;
        const bool write=secondUndo ? step!=SecondColour && step!=SecondLateColour : delayedRedo ? step==RedoLate :
                         step==Reordered || (step>=NextKeep && step!=WatchKeep && step!=TrialKeep && step!=CapHistory &&
                         step!=TrialVariant && step!=CrossKeep && step!=CrossChanged && (step!=RemoveJacket || hood));
        stale+=applies!=prior+write;
        if(kind==35 && step==TrialKeep){
            // A default outfit without brows means the character's own, never None.
            const auto saved=defaults.deflt;
            defaults.deflt={{who,7}};
            wd_press(A_WD_DEFAULT,35,-1);frames(90);
            assert(!g_wear.has(35) && wd_worn_in(worn,35)==Outfit{head});
            defaults.deflt=saved;
        }
    }
    g_wd_kind_slots=previousSlots;
    printf("Kept layers: wrong copy %d/%d, wrong close %d/%d, unexpected writes %d/%d\n",
           wrong,cases,close,cases*4,stale,cases);
    printf("Preview and Undo interrupted by close, copy, load, body or NPC change: failures %d/%d\n",leaks,interrupted);
    printf("Accessory Undo retries: wrong close %d/%d, missed return %d/%d, lost later pick %d/%d\n",
           early,retries,missed,retries,reselected,retries);
    printf("Redo during accessory retry: wrong close %d/%d, wrong return or writes %d/%d\n",
           redoClose,reversals,redoMiss,reversals);
    printf("Partial Redo: wrong empty close %d/%d, wrong late close %d/%d, wrong return, writes or selection %d/%d\n",
           emptyClose,partial,lateClose,partial,lostPick,partial);
    printf("Delayed Redo: wrong first read %d/%d, wrong return, requests or selection %d/%d\n",
           wrongRead,reads,wrongReturn,reads);
    printf("Edit during delayed Redo: wrong close %d/%d, wrong result or requests %d/%d\n",
           badClose,edits*4,badEdit,edits);
    printf("Accessory reselect: wrong close %d/%d, wrong result or requests %d/%d\n",
           clickClose,clicks*4,wrongClick,clicks);
    printf("Partial jacket closes checked: %d\n",jacketCloses);
    fflush(stdout);assert(jacketCloses==72);assert(!clickClose && !wrongClick && clicks==528);
    assert(!badClose && !badEdit && edits==240);
    assert(!wrongRead && !wrongReturn && reads==480);
    assert(!wrong && !close && !stale && !leaks && interrupted==1472);
    assert(!emptyClose && !lateClose && !lostPick && partial==288);
    assert(!redoClose && !redoMiss && reversals==480);
    assert(!early && !missed && !reselected && retries==384);
    g_game_open_who=0;sex=1;g_who_played=g_cc_who=PERSCHAR_LUCIA;
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_wd_changed_in_subj=mirrorNative=g_su_reselect=false;
    applies=requests=0;
}

// Undoing the last clothing edit hands the outfit back to the game.
// The editor copy still needs to take off the shirt it actually applied.
void shirt_history(bool replace=false){
    enum Step {Undo,Redo,QuickRedo,Again,NewState,DuringLoad,Unapplied};
    int cases=0,wrong=0,close=0,guards=0,stale=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool original:{false,true})
    for(bool jacket:{false,true})for(bool hover:{false,true})for(bool watch:{false,true})
    for(int delay:{0,1,2,110})for(auto step:{Undo,Redo,QuickRedo,Again,NewState,DuringLoad,Unapplied}){
        const bool quick=step==QuickRedo || step==Again;
        if(delay<2 && !(quick && hover && jacket))continue; // the jacket is still off
        if(step==Unapplied && (watch || replace))continue;
        wd_copy_reset();g_wear={};g_sup={};g_tb={};g_subj={};g_cc={};g_gt_game.clear();++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_game_open_set.clear();g_game_open_clothes.clear();
        CcDoll d;d.who=g_cc_who=g_game_open_who=g_who_played=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_cc.page=P_WD-3;
        sex=who==PERSCHAR_LUCIA?1:2;response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        g_wd_changed_in_subj=false;mirrorNative=true;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        auto first=[](int kind,uint32_t skip=0,uint32_t other=0){
            for(const auto& p:wd::PIECES)
                if(p.cat==kind && wd_fits(p,sex) && p.h!=skip && p.h!=other)return int(&p-wd::PIECES);
            std::abort();
        };
        const int row=first(1);
        const Item shirt=wd_arg_item(row);
        Outfit base={{who,7},{0x98761234,6}};
        if(jacket)base.push_back(wd_arg_item(first(4)));
        auto expected=base;expected.push_back(shirt);
        if(original)base.push_back({wd_arg_item(first(1,shirt.h)).h,0x12345678});
        worn=base;frames(80);
        if(watch){
            int wrist=first(23);
            wd_press(A_WD_PIECE,wrist,-1);frames(80);
            wd_press(A_WD_PIECE,wrist,-1);
        }
        decltype(g_wear.kinds) before,after;uint32_t owner=0;bool cross=true;
        assert(su_undo_wd_take(before,owner,cross) && before.empty());
        if(step==Unapplied)response=Response::Fail;
        auto choose=[&](int index){
            if(hover){
                CcView v{};v.rows={{A_WD_PIECE,index}};
                su_prev_tick(v);g_now+=.33;su_prev_tick(v);frames(2);
                assert(su_prev_press(v.rows.front()));
            }else wd_press(A_WD_PIECE,index,-1);
        };
        choose(row);frames(replace?110:delay);
        assert(su_undo_wd_take(after,owner,cross) && after.size()==1 && after.count(1));
        if(replace || delay>=2)assert(wd_exact_same(worn,step==Unapplied?base:expected));
        else assert(contains(worn,shirt.h) && wd_worn_in(worn,4).empty());
        if(replace){
            // Undo the second shirt. The first may still be loading when
            // the last edit is undone, even with its jacket still off.
            const int second=first(1,shirt.h,original?base.back().h:0);
            choose(second);frames(delay);
            assert(contains(worn,wd_arg_item(second).h));
            su_undo_wd_put(after,owner,cross);
            frames(quick ? (delay==1 || delay==110) : delay);
            if(!quick)assert(wd_exact_same(worn,expected));
        }
        if(delay==110)std::reverse(worn.begin(),worn.end());
        response=Response::OK;
        su_undo_wd_put(before,owner,cross);
        assert(game_layers(who) && g_wear.kinds.empty());
        if(step==NewState || step==DuringLoad || step==Unapplied){
            if(step==DuringLoad)frames(1);
            if(step==Unapplied)worn=expected;
            else for(auto& x:worn)if(x.h==shirt.h)++x.v;
            const auto fresh=worn;
            ++guards;frames(140);
            stale+=!wd_exact_same(worn,fresh) || !wd_exact_same(wd_close_list(d),fresh);
            continue;
        }
        if(quick){
            if(delay==1 || delay==110)frames(1);
            su_undo_wd_put(after,owner,cross);
            if(step==Again)su_undo_wd_put(before,owner,cross);
        }
        const auto& target=step==QuickRedo?expected:base;
        ++cases;
        for(int n:{0,1,1,4}){frames(n);close+=!wd_exact_same(wd_close_list(d),target);}
        wrong+=!wd_exact_same(worn,target);
        if(step==Undo)worn=expected; // a new game choice before the next regular sample
        if(step==Redo){frames(120);su_undo_wd_put(after,owner,cross);}
        if(!quick){
            ++guards;frames(140);
            stale+=!wd_exact_same(worn,expected) || !wd_exact_same(wd_close_list(d),expected);
        }
    }
    printf("%s: wrong copy %d/%d, wrong close %d/%d, stale or missed changes %d/%d\n",
           replace?"Two shirt Undos":"Shirt Undo",wrong,cases,close,cases*4,stale,guards);
    fflush(stdout);assert(!wrong && !close && !stale);
    g_game_open_who=0;sex=1;g_who_played=g_cc_who=PERSCHAR_LUCIA;
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_wd_changed_in_subj=mirrorNative=g_su_reselect=false;
    applies=requests=0;
}

// Undo can give clothing back to the game while the copy still wears the
// cap or helmet. A wrist hover can apply both pieces in a single request.
void cap_history(bool helmets=false){
    using Picks=decltype(g_wear.kinds);
    enum Step {Undo,Redo,Recolour,ChangeWhileLoading,Unapplied,Closing,KeepGlassesOff};
    unsigned cases=0,bad=0,closed=0,late=0,outgoing=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(int originalKind:{-1,17,18})
    for(bool hover:{false,true})for(int delay:{2,85})
    for(auto result:{Response::OK,Response::Refuse,Response::Delayed,Response::Timeout,Response::Fail})
    for(auto step:{Undo,Redo,Recolour,ChangeWhileLoading,Unapplied,Closing,KeepGlassesOff}){
        if(step==KeepGlassesOff && originalKind!=(helmets?17:18))continue;
        if(step==Unapplied && (hover || result==Response::OK || result==Response::Delayed))continue;
        if(step==ChangeWhileLoading && result!=Response::Timeout)continue;
        wd_copy_reset();g_wear={};g_sup={};g_tb={};g_subj={};g_cc={};g_gt_game.clear();++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_game_open_set.clear();g_game_open_clothes.clear();
        CcDoll d;d.who=g_cc_who=g_who_played=g_game_open_who=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_cc.page=P_WD-4;
        sex=who==PERSCHAR_LUCIA?1:2;response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        g_wd_changed_in_subj=false;mirrorNative=true;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        const Item helmet{sex==1?0x14cfc80du:0x17af82e7u,0x33220104};
        const Item old{sex==1?0x938996b3u:0x858a9b93u,0x33220101};
        Item cap{sex==1?0xe7cf39d5u:0x4bfbc724u,WD_BASE};
        if(helmets){
            for(const auto& piece:wd::PIECES)
                if(piece.cat==18 && piece.h!=helmet.h && wd_fits(piece,sex)){cap=wd_catalog_item(piece.h);break;}
            assert(wd_kind_of(cap.h)==18);
        }
        const Item arm{sex==1?0x887bdc26u:0xd6ee987eu,0x33220102},trial{sex==1?0x4275e4afu:0x0aad7ffbu,WD_BASE};
        Outfit original={{who,7},arm},chosen=original;chosen.push_back(cap);
        assert(wd_kind_of(helmet.h)==18 && wd_fits(*wd_find(helmet.h),sex));
        if(originalKind==17)original.push_back(old);
        if(originalKind==18)original.push_back(helmet);
        worn=original;frames(80);
        if(step==KeepGlassesOff){wd_press(A_WD_NONE,20,-1);frames(80);}
        Picks before,after;uint32_t owner=0;bool cross=true;
        assert(su_undo_wd_take(before,owner,cross));
        if(step==Unapplied)response=result;
        wd_press(A_WD_PIECE,int(wd_find(cap.h)-wd::PIECES),-1);frames(delay);
        assert(su_undo_wd_take(after,owner,cross) && wd_exact_same(worn,step==Unapplied?original:chosen));
        if(hover){
            CcView v{};v.rows={{A_WD_PIECE,int(wd_find(trial.h)-wd::PIECES)}};
            su_prev_tick(v);g_now+=.33;su_prev_tick(v);frames(delay);
            assert(g_sup.active() && contains(worn,trial.h) && !contains(worn,arm.h));
        }
        response=result;
        su_undo_wd_put(before,owner,cross);
        assert(g_wear.kinds==before && !g_sup.active());
        if(step==Closing){
            if(delay==85)frames(1); // the restore has already been requested
            const auto prior=applies;
            const int asked=requests;
            g_cc.open=false;frames(3);
            outgoing+=applies!=prior || requests!=asked || wd_copy_asking() || !wd_exact_same(wd_close_list(d),original);
            continue;
        }
        auto expected=original;
        if(step==Redo){su_undo_wd_put(after,owner,cross);expected=chosen;}
        if(step==Unapplied)worn=expected=chosen;
        if(step==Recolour || step==ChangeWhileLoading){
            if(step==ChangeWhileLoading)frames(3);
            for(auto& item:worn)if(item.h==cap.h)item.v=0x33220103;
            expected=chosen;expected.back().v=0x33220103;
        }
        for(int n:{0,1,1,20}){frames(n);closed+=!wd_exact_same(wd_close_list(d),expected);}
        response=Response::OK;frames(450);
        ++cases;bad+=!wd_exact_same(worn,expected);
        if(step==Undo){worn=chosen;frames(140);late+=!wd_exact_same(worn,chosen) || !wd_exact_same(wd_close_list(d),chosen);}
    }
    printf("%s history: wrong preview %u/%u, wrong close %u/%u, blocked later picks %u, outgoing failures %u/120\n",
           helmets?"Helmet":"Cap",bad,cases,closed,4*cases,late,outgoing);
    fflush(stdout);assert(!bad && !closed && !late && !outgoing);
    g_game_open_who=0;sex=1;g_who_played=g_cc_who=PERSCHAR_LUCIA;
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_wd_changed_in_subj=mirrorNative=g_su_reselect=false;
    applies=requests=0;
}

// A copy can report the chosen cut twice, or still report the original
// alongside it. Neither belongs in the next preview or the close list.
void primary_hair(){
    const Item old{0x1d013211,WD_BASE},other{0x6324c736,WD_BASE},cap{0xe7cf39d5,WD_BASE};
    const Item tint{0x1f0805bf,0x1234},unknown{0x12345678,11};
    int merged=0,closed=0,preview=0,restored=0,cases=0;
    g_cc.open=g_subj.on=gate=true;keep=false;sex=1;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;g_subj.ptr=d.ptr;
        g_wear_cross=who==PERSCHAR_JASON;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        for(int mode=0;mode<3;++mode)for(bool mixed:{false,true})for(bool reverse:{false,true}){
            wd_copy_reset();++g_wd_gen;g_wd_copy_skip.clear();g_wear={};g_sup={};
            hairwear::enabled(who)=mode==2;
            const Item picked=mode ? Item{hairwear::undercut,WD_BASE} : other;
            const Item cut=mode==2 ? Item{hairwear::choppy,WD_BASE} : picked;
            worn={{who,7},old,tint,unknown,{0xafd953d3,42}};
            response=Response::Delayed;requests=0;
            frames(2);
            wd_press(A_WD_PIECE,int(wd_find(picked.h)-wd::PIECES),-1);
            frames(3);
            assert(requests==1 && g_wd_copy_real.on && contains(queue,cut.h) && !contains(queue,old.h));
            const auto saved=g_wear;
            assert(saved.base.at(31)==Outfit{old});
            const Outfit target={{who,7},tint,unknown,{0xafd953d3,42},cut};
            worn=target;
            worn.insert(worn.begin()+1,mixed ? old : cut);
            if(reverse)std::reverse(worn.begin(),worn.end());
            ++cases;
            merged+=!wd_exact_same(wd_on_main(worn,who),target);
            closed+=!wd_exact_same(wd_close_list(d),target);
            frames(110); // a late sample can become the settled outfit
            response=Response::OK;
            g_sup={SuPrev::Phase::Preview,false,who,g_wear_cross,saved};
            g_wear.kinds[17]={cap};++g_wd_gen;
            frames(4);
            auto shown=target;shown.push_back(cap);
            preview+=!wd_exact_same(worn,shown);
            su_prev_back("cancel cap");
            const bool unsafe=!wd_exact_same(wd_close_list(d),target);
            frames(150);
            restored+=unsafe || !wd_exact_same(worn,target) || !wd_exact_same(wd_close_list(d),target);
            assert(!collections && wd_set_same(g_wear,saved) && g_wear.base==saved.base);
        }
        // An ambiguous read is not permission to choose a variant or a cut.
        for(int guard=0;guard<16;++guard){
            wd_copy_reset();++g_wd_gen;g_wd_copy_gen=g_wd_gen;
            g_wear={};g_wear.kinds[31]={other};g_wear.base[31]={old};
            worn={{who,7},other,mask,tint,unknown,cap,old,unknown};
            switch(guard){
            case 0: ++worn[1].v;break;
            case 1: ++worn[6].v;break;
            case 2: worn[6]={other.h,other.v+1};break;
            case 3: g_wear.kinds[31].push_back(old);break;
            case 4: g_wear.kinds.clear();break;
            case 5: g_wear.base.clear();break;
            case 6: g_pe.on=true;g_pe.wear=g_wear;break;
            case 7: ++g_subj.ptr;break;
            case 8: g_subj.real_who=0;break;
            case 9: g_subj.cross=true;break;
            case 10: g_gt_game[who].pieces={{hairwear::choppy,WD_BASE}};break;
            case 11: worn[1]=unknown;break;
            case 12: g_wear.base[31]={unknown};break;
            case 13: g_wear.base[31].push_back(other);break;
            case 14: g_cc.cmp=true;break;
            case 15: g_who_played=0;break;
            }
            assert(wd_close_list(d)==worn);
            if(guard==6){
                worn[6]=other;
                assert(wd_close_list(d)==worn && wd_merge(worn,g_pe.wear)==worn);
                assert(wd_on_main(worn,who)==worn);
                g_pe.on=false;g_pe.wear={};
            }
            if(guard==10){
                worn=g_gt_game[who].pieces;
                assert(!gt_main_set(who).has(31) && wd_on_main(worn,who)==worn);
                g_gt_game.clear();
            }
            g_subj.ptr=d.ptr;g_subj.real_who=g_who_played=who;g_subj.cross=g_cc.cmp=false;
        }
        hairwear::enabled(who)=true;
    }
    printf("Primary hair: %d cases, wrong main %d, late close %d, cap %d, restore %d\n",cases,merged,closed,preview,restored);
    fflush(stdout);assert(!merged && !closed && !preview && !restored);
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_who_played=g_cc_who=PERSCHAR_LUCIA;gate=g_wear_cross=g_wd_changed_in_subj=false;
    applies=requests=0;
}

// Giving back a colour can restore a whole kit, including its former cut.
// Start with no old cut on the actor and no recorded hairstyle baseline.
void hair_history(){
    const Item old{0x1d013211,WD_BASE},pick{0x6324c736,WD_BASE},tint{0x1f0805bf,37};
    const Item extra{0x12345678,42},aux{0x87654321,13},cap{0xe7cf39d5,WD_BASE};
    int cases=0,merged=0,closed=0,copy=0,repeat=0,guards=0;
    g_cc.open=g_subj.on=gate=true;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;g_subj.ptr=d.ptr;
        g_wear_cross=who==PERSCHAR_JASON;sex=1;
        for(int mode=0;mode<4;++mode)for(bool present:{false,true})for(bool reverse:{false,true}){
            wd_copy_reset();++g_wd_gen;g_wear={};requests=0;response=Response::OK;
            hairwear::enabled(who)=mode==2;
            const Item selected=mode==0 ? pick : mode==3 ? Item{pick.h,73} : Item{hairwear::undercut,WD_BASE};
            const Item cut=mode==2 ? Item{hairwear::choppy,WD_BASE} : selected;
            g_wear.kinds[31]={selected};
            g_wear.was[32]={old,tint,extra};
            if(reverse)std::reverse(g_wear.was[32].begin(),g_wear.was[32].end());
            const auto saved=g_wear;
            worn={{who,7},aux,cap};
            if(present)worn.push_back(cut);
            Outfit target={{who,7},aux,cap,cut,tint,extra};
            assert(!contains(worn,old.h) && gt_main_set(who).kinds.at(31)==Outfit{cut});
            ++cases;
            merged+=!wd_exact_same(wd_on_main(worn,who),target);
            closed+=!wd_exact_same(wd_close_list(d),target);
            auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
            frames(5);
            copy+=!wd_exact_same(worn,target);
            frames(140);
            repeat+=requests!=1 || !wd_exact_same(worn,target);
            assert(!collections && wd_set_same(g_wear,saved) && g_wear.was==saved.was && g_wear.base==saved.base);
        }
        for(int n=0;n<19;++n){
            wd_copy_reset();++g_wd_gen;g_wear={};g_wear.kinds[31]={pick};g_wear.was[32]={tint,old};
            worn={{who,7},aux,pick};
            switch(n){
            case 0: ++worn.back().v;break;
            case 1: ++g_wear.was[32].back().v;break;
            case 2: g_wear.kinds[31].push_back(old);break;
            case 3: g_wear.kinds.clear();break;
            case 4: g_wear.kinds[31]={extra};break;
            case 5: g_wear.was[32].back()=extra;break;
            case 6: g_pe.on=true;break;
            case 7: g_who_played=0;break;
            case 8: g_subj.real_who=0;break;
            case 9: g_subj.cross=true;break;
            case 10: worn.push_back(old);break;
            case 11: g_wear.was[32].push_back({0x1db87671,WD_BASE});break;
            case 12: g_wear.base[31]={};worn.back()=old;g_gt_game[who].pieces=worn;
                     assert(!gt_main_set(who).has(31));break;
            case 13: g_wear.kinds[31].clear();break;
            case 14: g_wear.kinds[32]={extra};break;
            case 15: g_wear.was[32].push_back({old.h,old.v+1});break;
            case 16: g_wear.kinds[31]={{hairwear::choppy,WD_BASE}};choppyAvailable=false;break;
            case 17: g_wear.was[32].back()={0x02b84ee7,WD_BASE};break;
            case 18: g_wear.kinds[31]={tint};break;
            }
            const auto expected=wd_merge(worn,gt_main_set(who));
            assert(wd_on_main(worn,who)==expected && wd_close_list(d)==expected);
            ++guards;choppyAvailable=true;
            g_pe.on=g_subj.cross=false;g_subj.real_who=g_who_played=who;g_gt_game.clear();
        }
        hairwear::enabled(who)=true;
    }
    printf("Hair history: %d cases, wrong main %d, close %d, copy %d, unsettled %d, %d guards passed\n",
           cases,merged,closed,copy,repeat,guards);
    fflush(stdout);assert(!merged && !closed && !copy && !repeat);
    wd_copy_reset();g_wear={};g_subj={};g_cc={};worn.clear();queue.clear();
    g_who_played=g_cc_who=PERSCHAR_LUCIA;gate=g_wear_cross=false;applies=requests=0;
}

// Drive the real keeper with a synthetic clock, native body and shop.
enum class OlState{Off};
struct {uint32_t who;OlState st=OlState::Off;uint64_t model=0;Outfit own,items;std::vector<uint32_t> stays,kept;}g_ol;
namespace vise { struct NativeCall { bool return_bool(){return false;} }; }
bool call(uint64_t,vise::NativeCall&){return false;}
Handle playedBody;
Handle player_ped(){return playedBody;}
bool bs_body_ours_now(){return true;}
bool ol_on(){return false;}
bool g_ol_clothing=false;  // copy_over_one_piece: a piece someone wears counts as clothing
bool ol_clothing(uint32_t){return g_ol_clothing;}
bool un_manual_on(){return false;}
bool game_style_due(uint32_t){return false;}
void wd_cross_was_fix(uint32_t){}
std::string gt_diff(const Outfit&,const Outfit&){return "";}
bool g_ol_back_real=false,g_ol_backing_real=false,g_gt_on=false;
double g_ol_put_at=0;
""" + section('dressgate.inc','bool gt_only_ours(','// the clothes of the game\'s last own outfit') + section(
    'wear_ui.inc','double g_wd_keep_done_at =',None) + r"""

// A failed capture between request and apply is not a new outfit.
void close_readback(){
    const Outfit base={{1,10},{2,20},{3,30},{4,40},{5,50},{6,60},{7,70},{8,80}};
    auto target=base;
    target.push_back({9,90});
    auto tick=[](double dt){g_now+=dt;wd_keep_tick();};
    enum { recover, reordered, recoloured, removed, added, already, reopen, empty_timeout, late_read, long_pause };
    for(int mode=recover;mode<=long_pause;++mode){
        ++g_wd_gen;
        g_now+=2;
        worn=base;
        wd_exact_note(PERSCHAR_LUCIA,target);
        g_wd_exact.before=base;
        const auto writes=applies;
        tick(.3);
        assert(g_wd_keep.st && queue==target);
        const auto request=g_wd_keep.coll;
        worn.clear();
        tick(.3);
        assert(worn.empty() && applies==writes && g_wd_keep.st && wd_exact_live(PERSCHAR_LUCIA));
        if(mode!=empty_timeout)worn=base;
        if(mode==reordered)std::reverse(worn.begin(),worn.end());
        if(mode==recoloured)++worn.front().v;
        if(mode==removed)worn.pop_back();
        if(mode==added)worn.push_back({10,100});
        if(mode==already)worn=target;
        const bool apply=mode==recover || mode==reordered;
        const auto expected=apply ? target : worn;
        g_cc.open=mode==reopen;
        tick(mode==long_pause ? 31 : mode>=empty_timeout ? 10.1 : .3);
        g_cc.open=false;
        assert(!g_wd_keep.st && g_wd_keep.coll==request);
        assert(worn==expected && applies==writes+apply);
        assert(wd_exact_live(PERSCHAR_LUCIA)==apply);
    }
    g_wd_exact={};g_wd_keep_kick=0;worn.clear();queue.clear();
    puts("PASS 10 guarded close readback cases");
}

// A second visit with no edits can rebuild the saved pick. The first
// close's player read must still match when the new request is applied.
void reopened_outfit(){
    Outfit glasses;
    for(const auto& p:wd::PIECES)
        if(p.cat==20 && wd_fits(p,1) && !contains(glasses,p.h))
            glasses.push_back(wd_arg_item(int(&p-wd::PIECES)));
    assert(glasses.size()>=3);
    const auto who=PERSCHAR_LUCIA;
    const Outfit base={{1,10},{2,20},{3,30},{4,40},{5,50},{6,60},{7,70},glasses[0]};
    auto target=base;
    target.back()=glasses[1];
    auto tick=[&](double dt=.5){
        keep=g_game_layers.keep(who,actor,g_load_over_gen);
        g_now+=dt;
        wd_keep_tick();
    };
    enum { unchanged, reordered, recoloured, removed, duplicate, cancelled, new_pick, native, late_colour, expired };
    enum { requested, before_tick, missed_read };
    for(int when=requested;when<=missed_read;++when)for(int mode=unchanged;mode<=expired;++mode){
        g_now=std::ceil(g_now)+2;
        ++g_wd_gen;
        g_game_layers.observe(who,actor,g_load_over_gen,true);
        g_game_layers.commit(who,actor,g_load_over_gen);
        g_wear.kinds[20]={glasses[1]};
        g_wear.was[20]={glasses[0]};
        worn=base;
        wd_exact_note(who,target);
        g_wd_exact.before=base;
        const auto writes=applies;
        // Reopen before the keeper sees the close, after a failed capture,
        // or while the first request is still waiting to be applied.
        if(when==requested){
            tick();
            assert(g_wd_keep.st && queue==target);
        }
        worn.clear();
        if(when!=before_tick)tick();
        assert(bool(g_wd_keep.st)==(when==requested));
        g_cc.open=true;
        tick();
        assert(!g_wd_keep.st && !g_wd_exact.who && applies==writes);
        worn=base;
        if(mode==reordered)std::reverse(worn.begin(),worn.end());
        g_game_open_who=who;
        g_game_open_set=g_wear.kinds;
        if(mode==cancelled)g_wd_gen+=2;  // try on, then return to the opening picks
        if(mode==recoloured || mode==native || mode==cancelled)++worn.back().v;
        if(mode==removed)worn.pop_back();
        if(mode==duplicate)worn.push_back(worn.front());
        if(mode==new_pick){
            ++g_wd_gen;
            g_wear.kinds[20]={glasses[2]};
            ++worn.back().v;
        }
        g_cc.open=false;
        if(mode==native)g_game_layers.observe(who,actor,g_load_over_gen,true);
        tick();
        if(mode==late_colour || mode==expired){
            assert(g_wd_keep.st && queue==target);
            if(mode==late_colour)++worn.back().v;
        }
        const bool apply=mode==unchanged || mode==reordered || mode==new_pick;
        auto expected=apply ? target : worn;
        if(mode==new_pick)expected.back()=glasses[2];
        tick(mode==expired ? 10.5 : .5);
        tick();
        assert(!g_wd_keep.st && applies==writes+apply && wd_exact_same(worn,expected));
    }
    keep=false;g_game_layers={};g_wear={};worn.clear();queue.clear();g_wd_keep_kick=0;
    g_game_open_who=0;g_game_open_set.clear();
    puts("PASS 30 reopened outfit cases");
}

void barber_readback(bool missing){
    const Item pick{0x6324c736,WD_BASE},other{0x1d013211,WD_BASE},tint{0x1f0805bf,37};
    const Outfit replacement={{0x12345678,7},tint,other,{0xe7cf39d5,WD_BASE}};
    int gates=0,yields=0,timers=0,early=0,missed=0,repairs=0;
    auto tick=[](){g_now+=1;wd_keep_tick();};
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        g_who_played=g_cc_who=g_ol.who=who;
        for(int mode=0;mode<4;++mode)for(bool reverse:{false,true}){
            sex=mode==2 ? 1 : who==PERSCHAR_JASON ? 2 : 1;
            g_wear_cross=who==PERSCHAR_JASON && sex==1;
            hairwear::enabled(who)=mode==2;
            const Item saved=mode==0 ? pick : mode==3 ? Item{pick.h,73} : Item{hairwear::undercut,WD_BASE};
            const Item cut=mode==2 ? Item{hairwear::choppy,WD_BASE} : saved;
            g_wear={};g_wear.kinds[31]={saved};g_wear.base[31]={};
            // Either the visible pick is still present, or two different
            // base cuts arrived without it. Neither identifies a replacement.
            auto mixed=replacement;mixed.push_back(missing ? Item{0x1db87671,WD_BASE} : cut);
            if(reverse)std::reverse(mixed.begin(),mixed.end());
            auto expected=replacement;expected[2]=cut;
            gate=true;g_gt_game[who].pieces=mixed;
            ++gates;
            yields+=!wd_exact_same(wd_on_main(mixed,who),expected);
            assert(gt_steps_aside(who,31,{other,other},g_wear));
            assert(gt_steps_aside(who,31,{{0x1db87671,73},other},g_wear));
            if(cut.v!=WD_BASE)assert(gt_steps_aside(who,31,{{cut.h,WD_BASE},other},g_wear));
            assert(gt_steps_aside(who,31,{{cut.h,cut.v+1},other},g_wear));
            assert(gt_steps_aside(who,31,{cut,{other.h,other.v+1}},g_wear));
            g_pe.on=true;assert(gt_steps_aside(who,31,mixed,g_wear));g_pe.on=false;
            g_gt_game[who].pieces=replacement;
            assert(!gt_main_set(who).has(31) && wd_on_main(replacement,who)==replacement);
            assert(g_wear.kinds.at(31)==Outfit{saved});

            // The replacement arrives while the mixed read's request is loading.
            for(bool active:{true,false}){
                if(!active && g_wear_cross)continue;
                gate=active;++g_load_over_gen;
                g_gt_game[who].pieces=worn=mixed;tick();
                g_gt_game[who].pieces=worn=replacement;tick();
                assert(worn==replacement && !g_wd_keep.st);
            }
            g_gt_game.clear();gate=false;
            if(g_wear_cross)continue;

            ++timers;++g_load_over_gen;
            const auto gen=g_wd_gen;
            const auto writes=applies;
            worn=replacement;tick(); // interrupted before four seconds
            for(int i=0;i<12;++i){
                worn=mixed;tick();
                if(i==1)assert(worn==mixed || wd_exact_same(worn,expected));
            }
            repairs+=applies==writes+1;
            worn=replacement;
            for(int i=0;i<4;++i)tick();
            early+=gen!=g_wd_gen || g_wear.kinds.at(31)!=Outfit{saved};
            tick();
            missed+=g_wd_gen!=gen+1 || g_wear.kinds.at(31)!=Outfit{other};
        }
        hairwear::enabled(who)=true;
    }
    printf("Barber readback%s: wrong yields %d/%d, early changes %d/%d, wrong final changes %d, single repairs %d\n",
           missing ? " without pick" : "",yields,gates,early,timers,missed,repairs);
    fflush(stdout);assert(!yields && !early && !missed && repairs==timers);
    g_wear={};g_wear_cross=dirty=false;sex=1;g_who_played=g_cc_who=PERSCHAR_LUCIA;
    worn.clear();queue.clear();applies=0;
}

// A new lead, body or editor choice needs its own four seconds, even without a load.
void barber_timer(){
    const Item pick{0x6324c736,WD_BASE},other{0x1d013211,WD_BASE},renewed{0x1db87671,WD_BASE};
    const Item tint{0x1f0805bf,37},colour{0x416aca84,WD_BASE};
    auto play=[](uint32_t who){
        g_who_played=g_cc_who=g_ol.who=who;
        sex=who==PERSCHAR_JASON?2:1;
    };
    auto tick=[](){g_now+=1;wd_keep_tick();};
    enum { uninterrupted, delayed, switch_lead, reselect, close_editor, change_lo, change_hi,
           stale_lead, invalid_body, empty_read, cancelled };
    int early=0,late=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        for(auto mode:{uninterrupted,delayed,switch_lead,reselect,close_editor,change_lo,change_hi,
                       stale_lead,invalid_body,empty_read,cancelled}){
            play(who);
            ++g_load_over_gen;
            g_wear={};g_wear.kinds[31]={pick};g_wear.base[31]={};
            worn={{0x12345678,7},other};
            tick();tick();tick();
            assert(g_wear.kinds.at(31)==Outfit{pick});
            switch(mode){
            case uninterrupted: break;
            case delayed: g_now+=2;break; // no failed read, the next poll is simply late
            case switch_lead: play(who==PERSCHAR_JASON?PERSCHAR_LUCIA:PERSCHAR_JASON);break;
            case reselect: g_wear.kinds[31]={renewed};++g_wd_gen;break;
            case close_editor: g_wd_keep_kick=g_now;break;
            case change_lo: ++playedBody.lo;break;
            case change_hi: ++playedBody.hi;break;
            case stale_lead: freshLead=false;tick();freshLead=true;break;
            case invalid_body: {
                const auto body=playedBody;
                playedBody={0,0};tick();playedBody=body;
                break;
            }
            case empty_read: {
                const auto preview=worn;
                worn.clear();
                for(int i=0;i<5;++i)tick();
                worn=preview;
                break;
            }
            case cancelled: worn.back()=pick;tick();worn.back()=other;break;
            }
            const auto saved=g_wear.kinds.at(31);
            const auto start=g_wd_gen;
            const int remaining=mode==uninterrupted?1:mode==delayed?0:4;
            for(int i=0;i<remaining;++i)tick();
            early+=g_wd_gen!=start || g_wear.kinds.at(31)!=saved;
            tick();
            late+=g_wd_gen!=start+1 || g_wear.kinds.at(31)!=Outfit{other};
            assert(!g_wd_keep.st);
        }
        // Keeping a colour from the same visit must not restart the cut's clock.
        ++g_load_over_gen;
        g_wear={};g_wear.kinds[31]={pick};g_wear.kinds[32]={tint};
        worn={pick,colour};tick();
        worn={other,colour};
        for(int i=0;i<4;++i)tick();
        assert(g_wear.kinds.at(32)==Outfit{colour} && g_wear.kinds.at(31)==Outfit{pick});
        tick();assert(g_wear.kinds.at(31)==Outfit{other});
    }
    printf("Barber timers: early %d, late %d, both staggered colour changes passed\n",early,late);
    fflush(stdout);assert(!early && !late);
    playedBody={};play(PERSCHAR_LUCIA);g_wear={};worn.clear();dirty=false;g_wd_keep_kick=0;
}

""" + section('creator.inc','struct CutHistory {','struct CcSnap {') + r"""
// The native clothing branch also sees salon previews. A new primary
// temporarily wins. Follow game releases the pick and pending restoration.
void salon_follow(){
    // A compound hairstyle teaches the cut kind three places. Its colour
    // place also belongs to the independent colour kind.
    g_wd_kind_slots.resize(WD_N);
    g_wd_kind_slots[31]={cutSlot,tieSlot,colourSlot};
    g_wd_kind_slots[32]={colourSlot};
    const Item before{0x1d013211,WD_BASE},pick{0x6324c736,WD_BASE},shop{0x1db87671,WD_BASE};
    const Item tint{0x1f0805bf,37},cap{0xe7cf39d5,WD_BASE};
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        wd_copy_reset();g_wear={};g_cc={};g_subj={};g_sup={};g_gt_game.clear();
        CcDoll d;d.who=g_who_played=g_cc_who=g_subj.real_who=who;g_subj.ptr=d.ptr;
        sex=who==PERSCHAR_LUCIA?1:2;
        gate=keep=true;g_wear_cross=false;g_cc.page=P_WD;
        auto& sample=g_gt_game[who];
        auto& game=sample.pieces;
        game=g_wd_seen=worn={{who,7},before,tint,cap};
        g_wear.kinds[32]={tint};
        wd_press(A_WD_PIECE,int(wd_find(pick.h)-wd::PIECES),-1);
        const WearSet saved=g_wear;
        assert(wd_worn_in(game,31)==Outfit({before,tint}) && wd_worn_in(game,32)==Outfit{tint});
        auto matches=[&](const Outfit& items,Item cut){
            auto hair=wd_worn_in(items,31);
            return hair.size()==2 && std::count(hair.begin(),hair.end(),cut)==1 &&
                   std::count(items.begin(),items.end(),tint)==1 &&
                   std::count_if(items.begin(),items.end(),[](Item i){return wd_kind_of(i.h)==32;})==1;
        };
        auto wants=[&](Item cut){return matches(wd_on_main(game,who),cut);};
        assert(wants(pick));
        game[1]=shop;assert(wants(shop));
        game[1]=before;assert(wants(pick)); // cancel
        game[2]={0x416aca84,WD_BASE};assert(wants(pick)); // only colour changed
        game[2]=tint;game[1]=shop;assert(wants(shop));   // buy
        std::swap(game[1],game[2]);assert(wants(shop));std::swap(game[1],game[2]);
        for(Item extra:{unknownCut,unknownTie,Item{shop.h,73},Item{0xae3555cf,WD_BASE}}){
            game.push_back(extra);assert(gt_native_set(who).has(31));game.pop_back();
        }
        sample.from_game=false;assert(wants(pick));sample.from_game=true;
        game.push_back(before);assert(wants(pick));game.pop_back();
        game.push_back(pick);assert(wants(pick));game.pop_back();
        g_full_model=1;assert(wants(pick));g_full_model=0;
        g_who_played=0;assert(wants(pick));g_who_played=who;
        assert(wd_set_same(g_wear,saved) && g_wear.base==saved.base);
        g_pe.on=true;g_pe.wear=saved;wd_press(A_WD_OWN,31,-1);
        assert(wd_set_same(g_pe.wear,saved) && wd_set_same(g_wear,saved));g_pe={};

        g_cc.open=g_subj.on=true;game[1]=before;
        worn[1]=pick;g_wd_copy_settled={who,worn,saved,g_now};
        g_sup={SuPrev::Phase::Preview,false,who,false,saved};g_sup.page=P_WD;
        g_sup.piece=int(wd_find(shop.h)-wd::PIECES);
        wd_press(A_WD_PIECE,g_sup.piece,-1);worn[1]=shop;
        assert(&su_wear_for_file()!=&g_wear && wd_set_same(su_wear_for_file(),saved));
        assert(!su_prev_press({A_WD_OWN,31}));
        CutHistory history;history.take(g_wear);
        dirty=false;wd_press(A_WD_OWN,31,-1);
        assert(dirty && !g_wear.has(31) && !g_wear.was.count(31) && !g_wear.base.count(31));
        assert(g_wear.kinds.at(32)==Outfit{tint} && matches(wd_close_list(d),pick));
        const auto released=g_wear;
        su_undo_wd_put(saved.kinds,who,false);history.apply(g_wear,false);
        assert(wd_set_same(g_wear,saved) && g_wear.base==saved.base);
        su_undo_wd_put(released.kinds,who,false);history.apply(g_wear,true);
        assert(wd_set_same(g_wear,released) && g_wear.base==released.base);
        g_subj.on=g_cc.open=false;
        for(bool native:{false,true}){
            keep=native;game[1]=shop;assert(wants(shop));
            game[1]=before;assert(wants(before));
        }
        g_wear.was[31]={before};g_wear.base[31]={};
        wd_press(A_WD_OWN,31,-1);assert(!g_wear.was.count(31) && !g_wear.base.count(31));
        const Item compound{0xae3555cf,WD_BASE};
        keep=true;game[1]=compound;assert(wants(compound));
        assert(!contains(wd_merge(game,g_wear,false),compound.h)); // no change for NPCs
        for(bool reverse:{false,true})for(bool mixed:{false,true}){
            g_wear={};g_wear.was[32]={tint};g_wear.base[32]={before,tint};g_wear.kinds[17]={cap};
            if(mixed)g_wear.was[32].push_back(before);
            game={shop,tint,cap};
            if(reverse){
                std::reverse(game.begin(),game.end());
                std::reverse(g_wear.was[32].begin(),g_wear.was[32].end());
            }
            const auto original=g_wear;
            CutHistory step;step.take(g_wear);
            const auto gen=g_wd_gen;
            wd_press(A_WD_OWN,31,-1);
            assert(g_wd_gen==gen+int(mixed) && g_wear.was.at(32)==Outfit{tint});
            assert(g_wear.base==original.base && g_wear.kinds==original.kinds && wants(shop));
            if(mixed){
                step.apply(g_wear,false);assert(g_wear.was==original.was);
                step.apply(g_wear,true);assert(g_wear.was.at(32)==Outfit{tint});
            }
            FILE* file=tmpfile();assert(file);wd_write(file,g_wear);rewind(file);
            g_wear={};char line[1024];
            while(fgets(line,sizeof line,file))assert(wd_read_line(line,g_wear));
            fclose(file);
            assert(wants(shop) && g_wear.was.at(32)==Outfit{tint} && g_wear.base==original.base);
        }
        const auto generation=g_wd_gen;
        wd_press(A_WD_OWN,31,-1);assert(generation==g_wd_gen);
    }
    wd_copy_reset();g_wear={};g_cc={};g_sup={};g_subj={};g_gt_game.clear();
    g_who_played=g_cc_who=PERSCHAR_LUCIA;sex=1;gate=keep=dirty=g_wd_changed_in_subj=false;
    puts("PASS salon preview, cancel, buy, release from try-on, Undo/Redo history, pending release and isolation on both leads");
}

// #47: a tattoo can be removed separately from the rest of the stack.
void tattoo_removal(){
    using Picks=decltype(g_wear.kinds);
    int cases=0;
    for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA})
    for(bool reverse:{false,true})for(bool saved:{false,true})for(int delay:{0,1,2,85}){
        wd_copy_reset();g_wear={};g_sup={};g_tb={};g_subj={};g_cc={};g_gt_game.clear();++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_game_open_set.clear();g_game_open_clothes.clear();
        CcDoll d;d.who=g_cc_who=g_who_played=g_game_open_who=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;
        sex=who==PERSCHAR_LUCIA?1:2;response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        g_wd_changed_in_subj=false;mirrorNative=false;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        auto press=[](Item x){wd_press(A_WD_PIECE,int(wd_find(x.h)-wd::PIECES),-1);};
        Item a{0x014e455e,WD_BASE},b{0x0274b368,WD_BASE},extra{0x0366c929,0x12345678};
        if(reverse)std::swap(a,b);
        const Outfit start={{who,7},a,b}, kept={{who,7},b};
        worn=start;
        if(saved)g_wear.kinds[38]={a,b};
        frames(85);
        Picks before,after; Outfit off0,off1; uint32_t owner=0;bool cross=false;
        assert(su_undo_wd_take(before,owner,cross,&off0));
        press(a);frames(delay);
        assert(!wd_satisfied(start,g_wear) && wd_satisfied(kept,g_wear));
        assert(wd_exact_same(wd_close_list(d),kept));
        assert(su_undo_wd_take(after,owner,cross,&off1)&&off1==Outfit{a});
        frames(85);assert(wd_exact_same(worn,kept));
        su_undo_wd_put(before,owner,!cross,off0);assert(g_wear.tattoo_off==off1);
        su_undo_wd_put(before,who==PERSCHAR_JASON?PERSCHAR_LUCIA:PERSCHAR_JASON,cross,off0);
        assert(g_wear.tattoo_off==off1);
        su_undo_wd_put(before,owner,cross,off0);frames(85);
        assert(wd_exact_same(worn,start)&&g_wear.tattoo_off.empty());
        su_undo_wd_put(after,owner,cross,off1);frames(85);
        assert(wd_exact_same(worn,kept));
        FILE* f=tmpfile();assert(f);
        wd_write(f,g_wear,"x");rewind(f);
        WearSet reloaded;char line[256];
        while(fgets(line,sizeof line,f))assert(line[0]=='x' && wd_read_line(line+1,reloaded));
        fclose(f);assert(wd_set_same(reloaded,g_wear));
        Outfit incoming=start;incoming.push_back(extra);
        Outfit expected=kept;expected.push_back(extra);
        assert(wd_merge(incoming,reloaded)==expected);
        assert(wd_merge(incoming,WearSet{})==incoming);
        WearSet legacy;assert(wd_read_line(reverse?"wear 38 014e455e":"wear 38 0274b368",legacy));
        assert(wd_merge(incoming,legacy)==incoming);
        press(a);frames(85);assert(wd_exact_same(worn,start)&&g_wear.tattoo_off.empty());
        press(a);press(b);frames(85);
        assert(!contains(worn,a.h)&&!contains(worn,b.h));
        assert(wd_merge(incoming,g_wear)==Outfit({{who,7},extra}));
        wd_press(A_WD_NONE,38,-1);
        assert(g_wear.tattoo_off.empty()&&wd_merge(incoming,g_wear)==Outfit({{who,7}}));
        su_undo_wd_put(after,owner,cross,off1);
        wd_press(A_WD_OWN,38,-1);assert(g_wear.tattoo_off.empty()&&!g_wear.has(38));
        su_undo_wd_put(after,owner,cross,off1);
        wd_press(A_WD_DEFAULT,38,-1);assert(g_wear.tattoo_off.empty());
        // Existing save has only B picked. A is present from the game.
        g_wear={};g_wear.kinds[38]={b};wd_copy_reset();++g_wd_gen;
        worn=start;frames(85);
        assert(contains(wd_tattoos(g_wd_seen,g_wear),a.h));
        press(a);frames(85);
        assert(wd_exact_same(worn,kept)&&!contains(wd_tattoos(g_wd_seen,g_wear),a.h));
        assert(wd_merge(incoming,g_wear)==expected);
        press(a);frames(85);assert(wd_exact_same(worn,start)&&g_wear.tattoo_off.empty());
        ++cases;
    }
    printf("PASS %d tattoo removal, close, undo, redo, reload, new game tattoo and reset sequences\n",cases);
}

// A save while hovering writes the opening outfit. Keep must request
// another save even if the copy attached while the preview was active.
void preview_save_then_keep(){
    const Item old{0x1d013211,WD_BASE},cut{0x6324c736,WD_BASE},tint{0x1f0805bf,37},cap{0xe7cf39d5,WD_BASE};
    const double start=g_now;
    const auto revision=g_wd_gen;
    int missedSave=0, missedClose=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool early:{false,true})for(bool accept:{false,true}){
        g_cc={};g_sup={};g_wear={};g_subj={};g_tb={};g_gt_game.clear();
        g_cc_who=g_who_played=g_subj.real_who=who;
        sex=who==PERSCHAR_LUCIA?1:2;
        g_cc.open=true;g_cc.page=P_WD;g_subj.on=!early;g_wear_cross=false;
        g_wd_seen={old,tint,cap};g_wd_changed_in_subj=dirty=false;
        g_wear.kinds[31]={old};g_wear.kinds[32]={tint};g_wear.kinds[17]={cap};
        const auto opening=g_wear.kinds;
        CcView v{0,{{A_WD_PIECE,int(wd_find(cut.h)-wd::PIECES)}}};
        su_prev_tick(v);g_now+=.325;su_prev_tick(v);
        assert(g_sup.active() && dirty && g_wear.kinds.at(31)==Outfit{cut});
        auto save=[](){
            FILE* f=tmpfile();assert(f);wd_write(f,su_wear_for_file());rewind(f);
            WearSet read;char line[1024];
            while(fgets(line,sizeof line,f))assert(wd_read_line(line,read));
            fclose(f);dirty=false;
            return read.kinds;
        };
        auto file=save();
        assert(file==opening && g_wear.kinds.at(31)==Outfit{cut});
        g_subj.on=true;
        if(early)g_wd_changed_in_subj=false; // exercise Keep even after a visit flag reset
        const auto gen=g_wd_gen;
        if(accept){
            assert(su_prev_press(v.rows.at(0)) && gen==g_wd_gen);
            missedClose+=!g_wd_changed_in_subj;
        }else{
            su_prev_back("closed");
            assert(!g_wd_changed_in_subj);
        }
        auto expected=opening;
        if(accept)expected[31]={cut};
        assert(!g_sup.active() && g_wear.kinds==expected);
        if(dirty)file=save();
        if(accept)missedSave+=file!=expected;
        else assert(file==opening);
    }
    printf("Keep after preview save: missed save %d/4, missed close %d/4, cancellations ok 4/4\n",missedSave,missedClose);
    fflush(stdout);assert(!missedSave && !missedClose);
    g_cc={};g_sup={};g_subj={};g_wear={};g_wd_seen.clear();g_cc_who=g_who_played=PERSCHAR_LUCIA;
    g_now=start;g_wd_gen=revision;g_cc_note.clear();
    sex=1;g_wd_changed_in_subj=dirty=false;
}

#include <mutex>
namespace panel {
#include "core/view.hpp"
struct {CcView v;} g_ccw;
struct {std::mutex mx;std::vector<CcEv> ev;CcView view;} g_ccui;
""" + section('creator.inc','void cc_ev(int type,','int cc_px(') + r"""
void haircut_clicks(){
    {
        auto& v=g_ccw.v; auto& q=g_ccui.ev;
        v.import_id=77;g_ccui.view.import_id=78;
        cc_ev(5);assert(q.empty());
        v.import_id=g_ccui.view.import_id=0;
        v={};v.rows.resize(1);v.who=1;v.view_session=7;
        v.rows[0].arg=12;
        for (int t:{2,3,4,6,23}) {
            cc_ev(t,0);
            auto e=q.back();
            assert(e.matches_row(v));
            auto next=v; ++next.rows[0].arg;assert(!e.matches_row(next));
            next=v; ++next.rows[0].act;assert(!e.matches_row(next));
            next=v; ++next.tab;assert(!e.matches_row(next));
            next=v; next.rows.clear();assert(!e.matches_row(next));
            next=v; ++next.who;assert(!e.matches_row(next));
        }
        q.clear();
        for(int t:{8,9,10,11,12,14,15,16,23,29,30}) {
            cc_ev(t,0);
            assert(q.back().matches_row(v));
            ++v.view_session;assert(!q.back().matches_row(v));
            const auto n=q.size();cc_ev(t,0);assert(q.size()==n+1);
        }
        q.clear();v={};
    }
    auto& v=g_ccw.v;
    v.who=1;v.ver=1;v.rows.resize(2);
    auto& r=v.rows[1];r.wk=31;r.key=42;r.act=A_WD_PIECE;r.arg=7;
    auto& q=g_ccui.ev;
    cc_ev(6,1);cc_ev(6,1);
    assert(q.size()==2 && q[0].type==6 && q[1].type==4 && q[1].f==-1.f);
    for(const auto& e:q){
        assert(e.matches_row(v));
        auto now=v;now.view_session++;assert(!e.matches_row(now));
        now=v;now.rows[1].key++;assert(!e.matches_row(now));
        now=v;now.rows[1].arg++;assert(!e.matches_row(now));
        now=v;now.who=2;assert(!e.matches_row(now));
        now=v;now.tab++;assert(!e.matches_row(now));
        now=v;now.rows.pop_back();assert(!e.matches_row(now));
    }
    cc_ev(6,1);++v.ver;cc_ev(6,1);assert(q.back().type==6);
    cc_ev(1,2);cc_ev(6,1);assert(q.back().type==6);
    ++v.ver;r.wk=17;cc_ev(6,1);cc_ev(6,1);assert(q.back().type==6);
    r.wk=31;cc_ev(6,1);++v.view_session;cc_ev(6,1);
    assert(q.back().type==6 && q.back().matches_row(v) && !q[q.size()-2].matches_row(v));
    puts("PASS haircut double click, stale rows, lead, session and tab changes, unrelated clicks");
}
void garment_clicks(){
    auto& v=g_ccw.v;
    auto& q=g_ccui.ev;
    for(int who:{1,2}) for(int type:{6,4}) {
        v={};v.who=who;v.tab=14;v.rows.resize(2);q.clear();
        auto& r=v.rows[1];r.wk=0;r.act=A_WD_PIECE;r.arg=3;r.key=0x7b585c0f;r.garment_pick=true;
        cc_ev(type,1,-1.f);
        assert(q.size()==1 && q[0].type==4 && q[0].f==-1.f && q[0].matches_row(v));
        auto now=v;now.who=3-who;assert(!q[0].matches_row(now));
        now=v;now.tab++;assert(!q[0].matches_row(now));
        now=v;now.npc_session=1;assert(!q[0].matches_row(now));
        now=v;now.rows[1].key++;assert(!q[0].matches_row(now));
        now=v;now.rows[1].arg++;assert(!q[0].matches_row(now));
        now=v;now.rows[1].garment_pick=false;assert(!q[0].matches_row(now));
        now=v;now.rows.pop_back();assert(!q[0].matches_row(now));
        r.garment_pick=false;cc_ev(6,1);assert(q.back().type==6);
        cc_ev(4,1);r.garment_pick=true;assert(!q.back().matches_row(v));
        v.dye_session=123;r.dye_rgb=0x123456;r.dye_item=r.key;
        for (int event : {31,32}) {
            cc_ev(event,1,float((359<<14)|(100<<7)|100));
            assert(q.back().type==event && q.back().matches_row(v));
            now=v;now.rows[1].dye_item++;assert(!q.back().matches_row(now));
            now=v;now.dye_session++;assert(q.back().matches_row(now)==(event==31));
            now=v;now.rows[1].dye_rgb=-1;assert(q.back().matches_row(now)==(event==31));
            now=v;now.rows[1].arg++;assert(!q.back().matches_row(now));
            now=v;now.rows[1].key=0;assert(q.back().matches_row(now));
        }
        r.garment_pick=false;r.key=0;r.dye_rgb=-1;r.on=false;
        cc_ev(31,1);assert(q.back().matches_row(v));
        cc_ev(32,1);assert(!q.back().matches_row(v));
    }
    v={};q.clear();
    puts("PASS garment mouse dispatch and character, page, item and fit guards");
    constexpr int surprise=410;
    int count=0;
    for (int who:{1,2}) for (int row:{5,6}) for(int attempt=0;attempt<16;++attempt) {
        v={};v.rows.resize(8);v.tab=14;v.who=who;v.dye_session=1+attempt;
        auto& button=v.rows[row];button.text="Surprise me";button.act=surprise;button.arg=3;
        cc_ev(4,row,-1.f);auto now=v;++now.dye_session;
        assert(q.back().matches_row(now));++count;
        now.rows[row].act++;assert(!q.back().matches_row(now));
        now=v;now.tab++;assert(!q.back().matches_row(now));
        now=v;now.who=3-who;assert(!q.back().matches_row(now));
        cc_ev(29,(17<<24));now=v;++now.dye_session;assert(!q.back().matches_row(now));
    }
    printf("PASS %d repeated Surprise clicks across dye refresh, stale drags rejected\n",count);
    v={};q.clear();
}
}

// A missing tattoo in an old save is not a request to take it off.
// These synthetic slots are independent (one per catalogue ID).
void tattoo_toggle(){
    Outfit pieces;
    for(const auto& p:wd::PIECES)
        if(p.cat==38 && !contains(pieces,p.h) && pieces.size()<3)pieces.push_back({p.h,WD_BASE});
    assert(pieces.size()==3);
    int retained=0,satisfied=0,closed=0,reloaded=0,unsettled=0,total=0;
    for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA})for(int which:{0,1})
    for(int saved:{0,1,2,3,4})for(int delay:{0,1,85}){
        wd_copy_reset();g_wear={};g_sup={};g_tb={};g_subj={};g_cc={};g_gt_game.clear();++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;g_game_open_set.clear();g_game_open_clothes.clear();
        CcDoll d;d.who=g_cc_who=g_who_played=g_game_open_who=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_cc.page=P_WD;
        sex=who==PERSCHAR_LUCIA?1:2;response=Response::OK;requests=0;
        gate=keep=g_wear_cross=g_wd_changed_in_subj=mirrorNative=false;
        auto frames=[&](int count){while(count--){g_now+=1./60;wd_copy_tick(d);}};
        auto press=[](Item x){wd_press(A_WD_PIECE,int(wd_find(x.h)-wd::PIECES),-1);};
        const auto a=pieces[which],b=pieces[1-which],other=pieces[2];
        const Item body{who,7};
        const Outfit start={body,pieces[0],pieces[1]},target={body,b};
        worn=start;
        if(saved==1)g_wear.kinds[38]={b}; // A is a native addition
        if(saved==2)g_wear.kinds[38]={a,b};
        if(saved==3){g_wear.kinds[38]={a};g_wear.was[38]={};} // B arrived later
        if(saved==4){g_wear.kinds[38]={a,b};g_wear.was[38]={b};}
        frames(85);
        assert(wd_exact_same(worn,start));
        press(a);frames(delay);
        ++total;
        retained+=!wd_exact_same(wd_merge(start,g_wear),target);
        satisfied+=wd_satisfied(start,g_wear);
        closed+=!wd_exact_same(wd_close_list(d),target);
        frames(85);
        FILE* f=tmpfile();assert(f);wd_write(f,g_wear);rewind(f);
        WearSet read;char line[2048];
        while(fgets(line,sizeof line,f))assert(wd_read_line(line,read));
        fclose(f);
        const Outfit native={body,a,b,other};
        reloaded+=!wd_exact_same(wd_merge(native,read),{body,b,other});
        if(!wd_exact_same(worn,target)){++unsettled;continue;}
        assert(wd_satisfied(target,read) && wd_set_same(g_wear,read));
        assert(wd_merge(native,WearSet{})==native);
        press(a);frames(85);assert(wd_exact_same(worn,start));
        press(a);press(b);frames(85);
        assert(wd_exact_same(wd_merge(native,g_wear),{body,other}));
        wd_press(A_WD_NONE,38,-1);
        assert(wd_merge(native,g_wear)==Outfit{body});
    }
    printf("Tattoos: %d cases, retained %d, falsely satisfied %d, wrong close %d, wrong reload %d, unsettled %d\n",
           total,retained,satisfied,closed,reloaded,unsettled);
    fflush(stdout);assert(!retained && !satisfied && !closed && !reloaded && !unsettled);
}

// A loading copy or a one-second autosave can consume the preview's
// dirty bit. The file must still get the old choice until explicit Keep.
void review_save_then_keep(){
    const Item old{0xfbbf3287,WD_BASE},cut{0xb54c9127,WD_BASE},tint{0x321a31ce,WD_BASE},cap{0xe7cf39d5,WD_BASE};
    const double start=g_now;
    const auto revision=g_wd_gen;
    int missedSave=0, missedClose=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool early:{false,true})for(bool accept:{false,true}){
        g_cc={};g_sup={};g_wear={};g_subj={};g_tb={};g_gt_game.clear();
        g_cc_who=g_who_played=g_subj.real_who=who;
        sex=who==PERSCHAR_LUCIA?1:2;
        g_cc.open=true;g_cc.page=P_WD;g_subj.on=!early;g_wear_cross=false;
        g_wd_seen={old,tint,cap};g_wd_changed_in_subj=dirty=false;
        g_wear.kinds[31]={old};g_wear.kinds[32]={tint};g_wear.kinds[17]={cap};
        const auto opening=g_wear.kinds;
        CcView v{0,{{A_WD_PIECE,int(wd_find(cut.h)-wd::PIECES)}}};
        su_prev_tick(v);g_now+=.325;su_prev_tick(v);
        assert(g_sup.active() && dirty && g_wear.kinds.at(31)==Outfit{cut});
        assert(&su_wear_for_file()!=&g_wear && su_wear_for_file().kinds==opening);
        dirty=false;g_subj.on=true;
        if(early)g_wd_changed_in_subj=false; // simulate an attach resetting visit state
        const auto gen=g_wd_gen;
        if(accept){
            assert(su_prev_press(v.rows.at(0)) && gen==g_wd_gen);
            missedSave+=!dirty;missedClose+=!g_wd_changed_in_subj;
        }else{
            su_prev_back("closed");
            assert(!g_wd_changed_in_subj);
        }
        auto expected=opening;
        if(accept)expected[31]={cut};
        assert(&su_wear_for_file()==&g_wear && g_wear.kinds==expected);
        FILE* f=tmpfile();assert(f);wd_write(f,g_wear);rewind(f);
        WearSet read;char line[1024];
        while(fgets(line,sizeof line,f))assert(wd_read_line(line,read));
        fclose(f);assert(read.kinds==expected);
    }
    printf("Keep after preview save: missed save %d/4, missed close %d/4, cancellations ok 4/4\n",missedSave,missedClose);
    fflush(stdout);assert(!missedSave && !missedClose);
    g_cc={};g_sup={};g_subj={};g_wear={};g_wd_seen.clear();g_cc_who=g_who_played=PERSCHAR_LUCIA;
    g_now=start;g_wd_gen=revision;g_cc_note.clear();
    sex=1;g_wd_changed_in_subj=dirty=false;
}

// A queued wardrobe fit must yield even if the activity starts after the request.
void activity_fit(){
 g_wd_kind_slots.assign(1,{});g_cc={};g_subj={};g_sup={};g_gt_game.clear();g_wd_keep.drop();

 const Item cut{0x30d31103,WD_BASE},fit{0x5063c02a,WD_BASE};
 unsigned during=0,queued=0,restored=0;
 for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool waiting:{false,true})for(bool hat:{false,true}){
   garment::tick(false);g_wear={};g_now+=10;
   g_who_played=g_cc_who=g_ol.who=who;
   hairwear::enabled(who)=true;g_wear_cross=who==PERSCHAR_JASON;sex=1;keep=true;
   g_wear.kinds[31]={cut};worn={{33,7},cut,{11,9}};
   if(hat)worn.push_back({0xe7cf39d5,WD_BASE});
   auto start=worn,expected=start;expected[1]=fit;
   auto before=applies;
   auto tick=[](){g_now+=.25;wd_keep_tick();};
   if(waiting){tick();assert(garment::pending());}
   activity=true;
   for(int i=0;i<12;i++){tick();queued+=garment::pending();}
   during+=applies-before;
   assert(g_wear.kinds.at(31)==Outfit{cut});
   activity=false;
   for(int i=0;i<16;i++)tick();
   restored+=worn==expected && applies==before+1;
 }
 assert(!during && !queued && restored==8);
 puts("PASS 8 active outfit cases, no fit writes during activity, one fit after exit");
}
// A cut kit can supply a default colour. A cut-only pick must leave
// the current separate dye in effect, even if slots arrive after the pick.
void compound_dye(){
    g_wd_kind_slots.resize(WD_N);
    g_wd_kind_slots[31]={cutSlot,tieSlot,colourSlot};
    g_wd_kind_slots[32]={colourSlot};
    Item kit{},prior{},tint{},replacement{};
    for(const auto& p:wd::PIECES){
        if(p.cat==31 && wd_in_kind(32,p.h))kit={p.h,WD_BASE};
        if(p.cat==31 && !prior.h && !wd_in_kind(32,p.h))prior={p.h,WD_BASE};
        if(p.cat==32 && !tint.h)tint={p.h,37};
        else if(p.cat==32 && !replacement.h)replacement={p.h,WD_BASE};
    }
    assert(kit.h && prior.h && tint.h && replacement.h);
    int cases=0,lost=0,closed=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool late:{false,true})for(bool reverse:{false,true}){
        wd_copy_reset();g_wear={};g_subj={};g_cc={};g_cc.open=g_subj.on=true;
        CcDoll d;d.who=g_who_played=g_cc_who=g_subj.real_who=who;g_subj.ptr=d.ptr;
        sex=who==PERSCHAR_LUCIA?1:2;
        worn={{who,7},prior,unknownTie,tint};
        if(reverse)std::reverse(worn.begin(),worn.end());
        g_wd_seen=worn;
        auto slots=g_wd_kind_slots;
        if(late)g_wd_kind_slots.assign(1,{});
        wd_press(A_WD_PIECE,int(wd_find(kit.h)-wd::PIECES),-1);
        g_wd_kind_slots=slots;
        const auto saved=g_wear;
        assert(!saved.has(32) && !saved.was.count(32));
        const Outfit target={{who,7},unknownTie,kit,tint};
        auto correct=[&](const Outfit& items){
            return wd_exact_same(items,target) && std::find(items.begin(),items.end(),kit)<std::find(items.begin(),items.end(),tint);
        };
        ++cases;
        lost+=!correct(wd_on_main(worn,who));
        closed+=!correct(wd_close_list(d));
        assert(g_wear.kinds==saved.kinds && g_wear.was==saved.was && g_wear.base==saved.base);
        assert(!contains(wd_merge(worn,g_wear),tint.h)); // NPC merge
        auto check=[&](){
            assert(wd_exact_same(wd_on_main(worn,who),{{who,7},unknownTie,kit,replacement}));
        };
        g_wear.kinds[32]={replacement};check();
        g_wear.kinds.erase(32);g_wear.was[32]={replacement};check();
    }
    printf("Compound cuts: %d cases, lost dye %d, wrong close %d\n",cases,lost,closed);
    fflush(stdout);assert(!lost && !closed);
    // In the other direction, Own for colour remembers both the old kit
    // and its separate dye. The next cut can arrive before either goes away.
    int wrong=0,reloaded=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool reverse:{false,true}){
        wd_copy_reset();g_wear={};g_subj={};g_cc={};g_cc.open=g_subj.on=true;
        CcDoll d;d.who=g_who_played=g_cc_who=g_subj.real_who=who;g_subj.ptr=d.ptr;
        sex=who==PERSCHAR_LUCIA?1:2;
        worn={{who,7},kit,tint};
        if(reverse)std::reverse(worn.begin(),worn.end());
        g_wd_seen=worn;
        wd_press(A_WD_PIECE,int(wd_find(replacement.h)-wd::PIECES),-1);
        wd_press(A_WD_OWN,32,-1);
        wd_press(A_WD_PIECE,int(wd_find(prior.h)-wd::PIECES),-1);
        const auto saved=g_wear;
        assert(!saved.has(32) && wd_exact_same(saved.was.at(32),{kit,tint}));
        const Outfit target={{who,7},prior,tint};
        wrong+=!wd_exact_same(wd_on_main(worn,who),target) || !wd_exact_same(wd_close_list(d),target);
        FILE* f=tmpfile();assert(f);wd_write(f,g_wear);rewind(f);
        g_wear={};char line[1024];
        while(fgets(line,sizeof line,f))assert(wd_read_line(line,g_wear));
        fclose(f);
        assert(wd_set_same(g_wear,saved) && g_wear.base==saved.base);
        reloaded+=!wd_exact_same(wd_on_main(worn,who),target);
        assert(contains(wd_merge(worn,saved),kit.h)); // NPC
        auto guarded=[&](WearSet w){
            assert(contains(wd_merge(worn,w,true),kit.h));
        };
        auto w=saved;w.base.erase(31);guarded(w);
        w=saved;w.was.erase(31);guarded(w);
        w=saved;w.base[31].push_back(prior);guarded(w);
        w=saved;w.was[31]={{kit.h,37}};guarded(w);
        wd_press(A_WD_OWN,31,-1);
        assert(!g_wear.has(31) && g_wear.was.at(32)==Outfit{tint});
    }
    printf("Colour, Own, new cut: wrong merge or close %d/4, reload %d/4\n",wrong,reloaded);
    fflush(stdout);assert(!wrong && !reloaded);
    wd_copy_reset();g_wear={};g_cc={};g_subj={};g_wd_seen.clear();worn.clear();
    sex=1;g_cc_who=g_who_played=PERSCHAR_LUCIA;dirty=g_wd_changed_in_subj=false;
}

// The rack displayed a tee, then Keep covered it with the blue hoodie.
// Use the two catalogue entries and the hoodie state from that sequence.
void shirt_over_live_jacket(){
    for(bool solo:{false,true}) for(bool commit:{false,true}) {
        g_solo_preview=solo;
        CcDoll d; d.who=g_cc_who=g_who_played=g_subj.real_who=PERSCHAR_LUCIA;
        g_subj.ptr=d.ptr; g_subj.on=g_cc.open=true; g_cc.page=P_WD-4; sex=1;
        wd_copy_reset(); g_wear={}; g_sup={}; g_tb={}; ++g_wd_gen;
        g_wd_copy_skip.clear(); g_wd_copy_skip_who=0;
        response=Response::OK; requests=0; gate=true; keep=g_wear_cross=mirrorNative=false;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        const auto* shirt=wd_find(0x0300020b);
        const auto* jacket=std::find_if(std::begin(wd::PIECES),std::end(wd::PIECES),
            [](const auto& p){return p.cat==4 && wd_fits(p,1);});
        const Item layer=wd_catalog_item(jacket->h);
        g_wear.kinds[4]={layer};
        g_wear.base[4]={{0x98765432,WD_BASE}};
        const auto opening=g_wear.base;
        worn={{d.who,7},layer,{0x5d8591e7,WD_BASE}};
        g_gt_game[d.who].pieces=worn;
        frames(80);
        CcView view{}; view.rows={{A_WD_PIECE,int(shirt-wd::PIECES)}};
        su_prev_tick(view); g_now+=.33; su_prev_tick(view); frames(80);
        assert(g_sup.active() && contains(worn,layer.h)==!solo && contains(worn,shirt->h));
        assert(su_wear_for_file().base==opening);
        if(commit)assert(su_prev_press(view.rows.front()));
        else su_prev_back("cancel shirt");
        frames(80);
        assert(g_wear.base.at(4)==opening.at(4) && contains(worn,layer.h));
        assert(contains(worn,shirt->h)==commit);
        gate=false; g_gt_game.clear();
    }
    puts("PASS saved jacket in live game sample hides only during shirt preview, cancel and keep restore it");
}
void dyed_layers(){
    const Item hoodie{0x1be2fd88,0x9ed83011},pants{0x5d8591e7,0xca9532a};
    unsigned cases=0,wrong=0,close=0;
    for(bool solo:{false,true}) for(int dye:{0,1,2,3})for(bool saved:{false,true})for(int mode:{0,1,2,3,4})
    for(int delay:{1,80})for(int kind:{0,1}){
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=PERSCHAR_LUCIA;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;
        g_cc.page=P_WD-4;sex=1;
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        Outfit start={{d.who,7},hoodie,pants};
        if(saved)g_wear.kinds[3]={hoodie};
        worn=start;frames(80);
        g_solo_preview=solo;
        auto& choices=clothing_rgb::choices;
        choices.clear();
        if(dye){
            clothing_rgb::Choice entry{};
            entry.who=dye==2?PERSCHAR_JASON:d.who;
            entry.source.g.item=hoodie.h;entry.rgb=0x0015ff;entry.restore=dye==3;
            choices.push_back(entry);
        }
        int pick=int(wd_find(0x6f6ef2be)-wd::PIECES);
        int other=int(wd_find(0x65c86091)-wd::PIECES);
        if(kind==1){
            pick=other=-1;
            for(const auto& p:wd::PIECES)if(p.cat==kind && wd_fits(p,sex) && wd_usable(p)){
                if(pick<0)pick=int(&p-wd::PIECES);
                else{other=int(&p-wd::PIECES);break;}
            }
        }
        assert(pick>=0 && other>=0 && wd_arg_kind(pick)==kind);
        const Item item=wd_arg_item(pick);
        CcView view{};view.rows={{A_WD_PIECE,other},{A_WD_PIECE,pick}};
        auto hover=[&](int row){
            view.sel=row;su_prev_tick(view);g_now+=.33;su_prev_tick(view);
            assert(g_sup.active());frames(delay);
        };
        if(mode==0)su_wardrobe_press(A_WD_PIECE,pick,-1,g_wd_seen);
        else if(mode==4){
            hover(0);
            assert(!su_prev_press(view.rows[1]));
            su_wardrobe_press(A_WD_PIECE,pick,-1,g_sup.cover_base);
        }else{
            if(mode==2)hover(0);
            hover(1);
            if(mode==3)su_prev_back("cancel");
            else assert(su_prev_press(view.rows[1]));
        }
        Outfit expected=start;
        if(mode!=3){
            if(solo && (kind==0 || dye==1))std::erase(expected,hoodie);
            expected.push_back(item);
        }
        frames(80);
        wrong+=!wd_exact_same(worn,expected);
        close+=!wd_exact_same(wd_close_list(d),expected);
        assert(choices.size()==unsigned(dye!=0));
        ++cases;
    }
    printf("Dyed layers: wrong copy %u/%u, wrong close %u/%u\n",wrong,cases,close,cases);
    fflush(stdout);assert(!wrong && !close);
    clothing_rgb::choices.clear();wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};
    g_wd_seen.clear();worn.clear();queue.clear();applies=requests=0;
}

void dress_to_top(){
    const Item dress{0x7ddfa321,WD_BASE}, shoes{0xc58c715f,WD_BASE};
    unsigned cases=0;
    for(auto h:{0x1a2fc3f7u,0x7b585c0fu,0xcc4c41a7u}) for(int mode:{0,1,2,3,4,5}) for(int wait:{1,80}){
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=PERSCHAR_LUCIA;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_cc.page=P_WD-4;sex=1;
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        response=Response::OK;requests=0;gate=keep=g_wear_cross=false;
        auto frames=[&](int n){while(n--){g_now+=1./60;wd_copy_tick(d);}};
        const int arg=int(wd_find(h)-wd::PIECES);
        const auto top=wd_arg_item(arg);
        const auto other=int(wd_find(h==0x1a2fc3f7?0x7b585c0f:0x1a2fc3f7)-wd::PIECES);
        const Outfit before={{d.who,7},dress,shoes}, after={{d.who,7},shoes,top};
        g_wear.kinds[8]={dress};g_wear.kinds[15]={shoes};g_wear.kinds[0]={};
        worn=before;frames(80);
        CcView v{};v.rows={{A_WD_PIECE,other},{A_WD_PIECE,arg}};
        auto hover=[&](int i){
            v.sel=i;su_prev_tick(v);g_now+=.34;su_prev_tick(v);assert(g_sup.active());
            assert(g_wear.kinds.at(8).empty());
            frames(wait);
        };
        if(mode==5){
            // Old files can have both the failed shirt and the previous romper.
            g_wear.kinds[0]={top};
            auto gen=g_wd_gen;
            su_wardrobe_press(A_WD_PIECE,arg,-1,g_wd_seen);
            assert(g_wd_gen!=gen && g_wear.kinds.at(8).empty());
        }else if(mode==0)su_wardrobe_press(A_WD_PIECE,arg,-1,g_wd_seen);
        else if(mode==4){
            hover(0);assert(!su_prev_press(v.rows[1]));
            su_wardrobe_press(A_WD_PIECE,arg,-1,g_sup.cover_base);
        }else{
            if(mode==2)hover(0);
            hover(1);
            if(mode==3)su_prev_back("cancel");else assert(su_prev_press(v.rows[1]));
        }
        frames(90);
        const auto& expected=mode==3?before:after;
        assert(wd_exact_same(worn,expected));
        assert(wd_exact_same(wd_close_list(d),expected));
        assert(wd_exact_same(wd_merge(before,g_wear),expected));
        if(mode!=3){
            WearSet implicit=g_wear;
            implicit.kinds.erase(8);
            implicit.was[8]={dress};
            assert(wd_exact_same(wd_merge(before,implicit),after));
        }
        if(mode!=3){
            wd_press(A_WD_PIECE,int(wd_find(dress.h)-wd::PIECES),-1);frames(90);
            assert(wd_exact_same(worn,before) && wd_exact_same(wd_close_list(d),before));
        }
        ++cases;
    }
    printf("PASS %u dress, top, switch, cancel, keep, close and reverse sequences\n",cases);
    wd_copy_reset();g_wear={};g_sup={};g_subj={};g_cc={};
    g_wd_seen.clear();worn.clear();queue.clear();applies=requests=0;
}
void clothing_layers(){
    const Item bra{0x8be4b594,WD_BASE}, bikini{0x34fc6d17,WD_BASE}, shoe{0xc58c715f,WD_BASE};
    const Item tshirt{0x67ea713f,WD_BASE}, crop{0xa6edf990,WD_BASE}, trouser{0x5d8591e7,WD_BASE};
    int pairs=0;
    for(int k=0;k<WD_N;++k) for(int j=0;j<WD_N;++j){
        const bool clash=(wd_alternatives(k)&wd_bit(j))!=0;
        assert(clash==bool(wd_alternatives(j)&wd_bit(k)));
        assert(!clash || k!=j);
        ++pairs;
    }
    assert(!wd_bit(-1) && !wd_bit(64));
    assert(!(wd_alternatives(0)&wd_bit(4)));
    const Item ivory{0x154503dc,WD_BASE}, jersey{0x45d40b48,WD_BASE};
    assert(wd_kind_of(ivory.h)==6 && wd_kind_of(jersey.h)==1);
    for(bool reverse:{false,true}){
        WearSet pair;
        const auto first=reverse?jersey:ivory, second=reverse?ivory:jersey;
        pair.kinds[wd_kind_of(first.h)]={first};
        assert(!wd_replace_conflicts(pair,wd_kind_of(second.h),second));
        pair.kinds[wd_kind_of(second.h)]={second};
        assert(wd_exact_same(wd_merge({},pair),{ivory,jersey}));
        pair.kinds.erase(wd_kind_of(first.h));
        assert(wd_exact_same(wd_merge({first},pair),{ivory,jersey}));
    }
    unsigned cases=0;
    g_who_played=g_cc_who=PERSCHAR_LUCIA;sex=1;
    for(bool saved:{false,true})for(bool past:{false,true})for(bool legacy:{false,true})
    for(auto top:{tshirt,crop})for(bool reverse:{false,true}){
        Outfit base={bra,bikini,shoe};
        if(reverse)std::reverse(base.begin(),base.end());
        g_wear={};g_wd_seen=base;
        if(saved)g_wear.kinds[6]={bra},g_wear.kinds[13]={bikini};
        if(past)g_wear.was[6]={bra},g_wear.was[13]={bikini};
        if(legacy){
            g_wear.kinds[0]={top};
            assert(wd_exact_same(wd_merge(base,g_wear),{top,bikini,shoe}));
        }
        auto live=base;
        for(auto next:{top,crop,tshirt,crop,top}){
            wd_press(A_WD_PIECE,int(wd_find(next.h)-wd::PIECES),-1);
            live=wd_merge(live,g_wear);
            assert(wd_exact_same(live,{next,bikini,shoe}));
            assert(wd_exact_same(wd_merge(base,g_wear),live));
            assert(!wd_fill_garments(live,base,g_wear,1));
            g_wd_seen=live;
            ++cases;
        }
        wd_press(A_WD_PIECE,int(wd_find(trouser.h)-wd::PIECES),-1);
        assert(wd_exact_same(wd_merge(live,g_wear),{top,trouser,shoe}));
        assert(wd_exact_same(wd_merge(base,g_wear),{top,trouser,shoe}));
    }
    printf("PASS %d category pairs, %u alternating top changes and lower-body isolation\n",pairs,cases);
    g_wear={};g_wd_seen.clear();dirty=g_wd_changed_in_subj=false;
}
void split_fittings(){
    const Item suit{0xb84d5351,WD_BASE}, top{0xa8d13700,WD_BASE}, jeans{0x5d8591e7,WD_BASE};
    const Item shorts{0xdaf6ac13,WD_BASE}, oldTop{0x18cd978d,WD_BASE};
    defaults.deflt={shorts,oldTop};
    sex=1;g_cc_who=g_who_played=PERSCHAR_LUCIA;
    g_pe.on=g_cc.cmp=g_wear_cross=g_subj.cross=false;
    g_subj.on=g_cc.open=true;g_subj.real_who=g_cc_who;g_subj.ptr=123;
    for(bool saved:{false,true})for(bool history:{false,true})for(bool upper:{false,true}){
        g_wear={};g_wd_seen={suit};
        if(saved)g_wear.kinds[7]={suit};
        if(history)g_wear.was[10]={jeans},g_wear.was[0]={top};
        const int k=upper?0:10;
        const Item x=upper?top:jeans, y=upper?(history?jeans:shorts):(history?top:oldTop);
        wd_press(A_WD_PIECE,int(wd_find(x.h)-wd::PIECES),-1);
        const auto out=wd_merge(g_wd_seen,g_wear);
        assert(out.size()==2 && contains(out,x.h) && contains(out,y.h));
    }
    // An explicit None outside a one-piece must remain empty.
    g_wear={};g_wd_seen={oldTop};g_wear.kinds[11]={};
    wd_press(A_WD_PIECE,int(wd_find(top.h)-wd::PIECES),-1);
    assert(wd_merge(g_wd_seen,g_wear)==Outfit{top});
    for(bool saved:{false,true}){
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        if(saved)g_wear.kinds[10]={jeans};
        worn=g_wd_seen={oldTop,jeans};
        const auto before=g_wear;
        wd_press(A_WD_PIECE,int(wd_find(top.h)-wd::PIECES),-1);
        wd_track_pick(0,before);
        assert(g_wd_fitting.current() && g_wd_fitting.missing({top})==jeans.h);
        assert(!g_wd_fitting.missing({top,jeans}));
        assert(wd_check_fitting({top},true) && wd_set_same(before,g_wear));
    }
    defaults={};wd_copy_reset();g_wear={};g_subj={};g_cc={};worn.clear();g_wd_seen.clear();
    puts("PASS split one-piece, previous and original halves, explicit None and lost pants");
}
void checked_fittings(){
    const Item top{0x67ea713f,WD_BASE},bottom{0x5d8591e7,WD_BASE},good{0xb84d5351,WD_BASE};
    int cases=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool rapid:{false,true})
    for(auto id:{0xb7a8b93du,0xdd6dd556u})for(int mode=0;mode<6;++mode){
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        gate=keep=g_wear_cross=g_pe.on=g_subj.cross=g_cc.cmp=false;
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;
        response=Response::OK;g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        const Outfit base={{who,7},top,bottom};
        g_wear.kinds[0]={top};g_wear.kinds[10]={bottom};
        worn=base;g_wd_copy_settled={who,base,g_wear,g_now};
        const WearSet old=g_wear;
        auto pick=[&](Item i){
            const auto before=g_wear;wd_replace_conflicts(g_wear,7,i);
            g_wear.kinds[7]={i};++g_wd_gen;wd_track_pick(7,before);
            assert(g_wd_fitting.current());
        };
        if(rapid)pick(good);
        pick({id,WD_BASE});
        assert(&su_wear_for_file()!=&g_wear && wd_set_same(old,su_wear_for_file()));
        assert(g_wd_fitting.current());
        auto tick=[&](double dt){g_now+=dt;wd_copy_tick(d);};
        tick(.02);tick(.04);
        assert(contains(worn,id));
        if(mode!=0) std::erase_if(worn,[&](Item i){return i.h==id;});
        if(mode==1)wd_finish_fitting();
        else if(mode==4 || mode==5){
            if(mode==4)++g_load_over_gen;else ++g_wd_gen;
            wd_finish_fitting();assert(g_wear.has(7));++cases;continue;
        }else{
            tick(.65);
            if(mode==2)worn.push_back({id,WD_BASE});
            tick(.2);
        }
        assert(!g_wd_fitting.current());
        if(mode==0 || mode==2){
            assert(contains(worn,id) && g_wear.has(7) && &su_wear_for_file()==&g_wear);
        }else{
            assert(wd_set_same(old,g_wear) && old.base==g_wear.base);
            assert(wd_exact_same(wd_close_outfit(d,worn),base));
            tick(.02);tick(.04);tick(.7);
            assert(wd_exact_same(worn,base));
        }
        ++cases;
    }
    wd_copy_reset();
    printf("PASS %d fitting checks including missing suits, rapid picks, save, close and late delivery\n",cases);
}
void lucia_cosmetics(){
    const Item head{0xdeadbeef,7},before{0x1d013211,WD_BASE},saved{0x6324c736,WD_BASE},shop{0x1db87671,WD_BASE};
    const Item tint{0x1f0805bf,37},cap{0xe7cf39d5,WD_BASE};
    const Item a{0x014e455e,WD_BASE},b{0x0274b368,WD_BASE},extra{0x0366c929,0x12345678};
    for(auto x:{before,saved,shop})assert(story_style::known(x,31));
    for(auto x:{a,b,extra})assert(story_style::known(x,38));
    const Outfit baseline{head,before,a},chosen{head,saved,tint,b,cap},incoming{head,shop,a,extra};
    WearSet settings;
    settings.kinds[31]={saved};settings.kinds[32]={tint};settings.kinds[38]={b};
    settings.tattoo_off={a};
    story_style::Baseline start;
    start.observe(123,1,baseline);start.observe(123,1,incoming);
    auto preview=[&](const Outfit& row){return start.preview(123,1,row,chosen,settings);};
    auto view=preview(incoming);
    assert(view.size()==6 && contains(view,shop.h) && contains(view,extra.h) &&
           !contains(view,saved.h) && !contains(view,a.h) && contains(view,head.h) &&
           contains(view,b.h) && contains(view,cap.h) && contains(view,tint.h));
    assert(preview(baseline)==chosen && preview(incoming)==view);
    assert(preview({before,shop})==chosen && preview({unknownCut})==chosen);
    assert(start.preview(124,1,incoming,chosen,settings)==chosen);
    assert(start.preview(123,2,incoming,chosen,settings)==chosen);
    start.observe(123,2,incoming);assert(start.preview(123,2,incoming,chosen,settings)==chosen);
    FILE* f=tmpfile();assert(f);wd_write(f,settings);
    fprintf(f,"xwear 31 1db87671:44e21c90\nwear 1 e7cf39d5:44e21c90\n");
    rewind(f);story_style::Profile companion;companion.read(f);fclose(f);
    assert(companion.picks.kinds==settings.kinds && companion.picks.tattoo_off==settings.tattoo_off);
    auto on=companion.companion({head},incoming);
    assert(wd_exact_same(on,{head,saved,tint,b,extra}));
    assert(wd_exact_same(companion.companion(on,on),on));
    assert(wd_exact_same(companion.companion({head,before,a,cap},{}),chosen));
    LayerTrace trace;
    WearSet first;first.kinds[38]={a};
    trace.record("A",1,Handle{},1,1,1,first,{head,a},true);
    first.kinds[38].clear();first.tattoo_off={a};
    trace.record("clear",1,Handle{},1,2,2,first,{head},true);
    assert(trace.lines.back().find("cleared=")!=std::string::npos);
    Outfit coat=on;coat.push_back(cap);
    trace.record("coat",1,Handle{},1,3,3,settings,coat,true,coat);
    trace.record("sleep",1,Handle{},1,3,4,settings,{},false,coat);
    assert(trace.lines.back().find("incomplete")!=std::string::npos && trace.lines.back().find("missing")==std::string::npos);
    auto awake=companion.companion({head},incoming);
    assert(contains(awake,b.h)&&!contains(awake,a.h)&&contains(awake,extra.h)&&!contains(awake,cap.h));
    trace.record("wake",1,Handle{},2,3,5,settings,awake,true,coat);
    assert(trace.lines.back().find("missing=")!=std::string::npos);
    for(auto& i:awake)if(i.h==b.h)++i.v;
    trace.record("alternate",1,Handle{2},2,3,5,settings,awake,true);
    assert(trace.lines.back().find("variant=")!=std::string::npos);
    for(int n=0;n<80;++n)trace.record("reload",1,Handle{},3,n,5,settings,on,true);
    assert(trace.lines.size()==32 && companion.companion({head},incoming)==on);
    puts("PASS tattoo clear, stacked B, coat, sleep, reload, alternate actor, recolour and bounded diagnostic trace");
    companion.picks.kinds[38]={};companion.picks.tattoo_off.clear();
    assert(wd_exact_same(companion.companion({head,b},incoming),{head,saved,tint}));
    companion.read(nullptr);
    assert(wd_exact_same(companion.companion({head},incoming),incoming));
    assert(wd_exact_same(companion.companion({head},{before,shop}),{head}));
    puts("PASS Lucia shop preview, cancellation, load and actor boundaries, companion profile, native tattoos and explicit removals");
}

struct {
    unsigned kit=0,load=0;
    uintptr_t actor=0;
    bool clothes=false,tracked=false;
    std::map<int,Outfit> picks;
    bool same_appearance() const {return true;}
} g_cc_opening_outfit;
namespace body_preset {Outfit closing(Outfit v,bool){return v;}}
""" + section('creator.inc','bool su_outfit_kind(int k);  // outfitlib.inc','#include "ui1.inc"') + r"""
void apply_layers(){
    const Item top{0xc2896a70,WD_BASE},shirt{0x1d93b99c,WD_BASE};
    assert(wd_kind_of(top.h)==0 && wd_kind_of(shirt.h)==1);
    const Outfit ink={{0xb247ea02,WD_BASE},{0xc34a93fd,WD_BASE},{0xac0e3a97,WD_BASE},
                      {0xdd56dbfa,WD_BASE},{0xdfab263d,WD_BASE}};
    layer1021::enabled=true;
    forcedOverlap=true;
    // call: what the game asks for 10 to 35 ms after the closing write. 0 nothing, 1 the list it was just given once
    // more (#112; the players' logs have it after nearly every close), 2 a new outfit of its own.
    for(int mode=0;mode<3;++mode) for(int call=0;call<3;++call){
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        gate=keep=g_wear_cross=g_pe.on=g_subj.cross=g_cc.cmp=false;g_gt_game.clear();
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=PERSCHAR_LUCIA;sex=1;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_now+=2;
        response=Response::OK;g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        const auto add=mode==0?shirt:mode==1?top:ink.back();
        const Outfit prior=mode==2?Outfit(ink.begin(),ink.end()-1):Outfit{mode?shirt:top};
        Outfit base={{d.who,7},{2,20},{3,30},{4,40},{5,50},{6,60},{7,70},{8,80}};
        base.insert(base.end(),prior.begin(),prior.end());
        g_wear.kinds[wd_kind_of(prior.front().h)]=prior;
        g_wd_seen=worn=base;g_wd_copy_settled={d.who,base,g_wear,g_now};
        const auto old=g_wear;
        wd_press(A_WD_PIECE,int(wd_find(add.h)-wd::PIECES),-1);wd_track_pick(wd_kind_of(add.h),old);
        assert(g_wd_fitting.current()&&wd_set_same(old,su_wear_for_file()));
        assert(!g_wd_close_fit.take(true) && !g_wd_close_fit.take(false));
        assert(g_wd_close_fit.take(true)); // explicit second close
        assert(!g_wd_close_fit.take(true));
        auto tick=[&](double dt){g_now+=dt;wd_copy_tick(d);};
        tick(.02);tick(.04);Outfit whole=base;whole.push_back(add);
        assert(wd_exact_same(worn,whole));
        for(auto x:prior)std::erase(worn,x);
        const auto partial=worn;
        layer1021::calls=0;
        tick(.65);tick(.2);
        assert(wd_set_same(old,su_wear_for_file()));
        for(int i=0;i<12 && g_wd_fitting.current();++i)tick(.09);
        assert(!g_wd_fitting.current() && wd_exact_same(worn,whole));
        assert(g_wd_close_fit.take(false) && !g_wd_close_fit.take(false));
        assert(layer1021::calls==int(prior.size()*2));
        assert(wd_set_same(g_wear,su_wear_for_file()));
        auto target=wd_close_outfit(d,worn);
        assert(wd_exact_same(target,whole));
        g_cc.open=false;
        d.h.lo=456;
        playerList=base;
        g_cc_opening_outfit.load=g_load_over_gen;
        g_cc_opening_outfit.actor=real_player_ptr();
        g_cc_opening_outfit.tracked=true;
        g_cc_opening_outfit.picks=old.kinds;
        wd_close_player(d);
        assert(wd_exact_same(g_wd_exact.items,whole)&&g_wd_exact.before==base);
        g_subj.on=false;
        worn=base;playerList.clear();
        auto player=[](double dt){g_now+=dt;wd_keep_tick();};
        player(.3);player(.3);
        assert(wd_exact_same(worn,whole) && g_wd_exact.verify_at);
        worn=partial;
        if(call){
            g_now+=.02;
            Outfit asked=whole;
            std::reverse(asked.begin(),asked.end());  // the game may read the list back in another order
            if(call==2)for(auto& x:asked)if(x.h==add.h)x={mode==0?0xc2896a70u:0x1d93b99cu,WD_BASE+1};
            g_gt_game[d.who]={g_now,asked,true};
            keep=true;  // the clothes on are the game's from here on (GameLayers::observe)
            if(call==2){
                worn=asked;
                const int puts=applies,calls=layer1021::calls;
                for(int i=0;i<30;++i)player(.09);
                assert(!g_wd_exact.who && worn==asked && applies==puts && layer1021::calls==calls);
                g_wd_exact={};g_wd_keep_kick=0;
                continue;
            }
        }
        player(.51);
        for(int i=0;i<12 && g_wd_exact.verify_at;++i)player(.09);
        assert(!g_wd_exact.verify_at && wd_exact_same(worn,whole));
        if(call){player(.1);assert(!g_wd_exact.who && wd_exact_same(worn,whole));}  // and then the clothes are the game's
        assert(layer1021::calls==int(prior.size()*4));
        modmee::wardrobe::LayerRepair job;
        auto changed=partial;changed.front().v++;
        assert(!wd_repair_layers(job,d.h,d.ptr,whole,changed));
        assert(wd_repair_layers(job,d.h,d.ptr,whole,partial));
        auto swapped=base;
        assert(!wd_repair_layers(job,d.h,d.ptr,whole,swapped));
        g_now+=1.5;
        assert(!wd_repair_layers(job,d.h,d.ptr,whole,partial));
        g_wd_exact={};g_wd_keep_kick=0;
    }
    forcedOverlap=false;
    for(bool reverse:{false,true}){
        Outfit expected={{11,7},{0xcdf66351,WD_BASE},{0x02a95f3b,WD_BASE},{0x76e451a0,WD_BASE},
                         {0x27aeeb44,WD_BASE},{0x67071aa5,WD_BASE}};
        if(reverse)std::swap(expected[3],expected[4]);
        worn=expected;worn.erase(worn.begin()+4);
        worn.insert(worn.end(),{{2,11},{3,22},{4,33}});
        modmee::wardrobe::LayerRepair job;
        auto changed=worn;changed[0].v++;
        assert(!wd_repair_layers(job,{},2,expected,changed));
        assert(wd_repair_layers(job,{},2,expected,worn));
        assert(wd_repair_layers(job,{},2,expected,worn));
        assert(!wd_repair_layers(job,{},2,expected,worn));
        assert(worn.size()==9 && contains(worn,expected[4].h));
    }
    puts("PASS five reported designs with three extra game components, both omissions");
    layer1021::enabled=forcedOverlap=false;
    wd_copy_reset();g_wear={};g_wd_seen.clear();g_subj={};g_cc={};worn.clear();g_gt_game.clear();
    puts("PASS top and shirt in both orders, five tattoos, preview through player apply, changed and expired requests");
}
// F5 is asked to close while a layer just picked still goes on, and the game leaves that layer off: the outfit before it comes
// back. The close went with the layer - F5 stayed open until it was asked for again. The player wears other clothes than the
// copy in F5 all the while, and ends in exactly what F5 showed.
void refused_close(){
    const Item top{0xc2896a70,WD_BASE},shirt{0x1d93b99c,WD_BASE};
    layer1021::enabled=true;
    forcedOverlap=true;
    for(int mode=0;mode<2;++mode) for(int sure=1;sure>=0;--sure){
        g_cfg.f5_close_sure=sure;
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        gate=keep=g_wear_cross=g_pe.on=g_subj.cross=g_cc.cmp=false;g_gt_game.clear();
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=PERSCHAR_LUCIA;sex=1;
        g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_now+=10;
        response=Response::OK;g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        const auto prior=mode?shirt:top,add=mode?top:shirt;
        const Outfit body={{d.who,7},{2,20},{3,30},{8,80},{9,90}};
        Outfit base=body,street=body;                    // in F5: other trousers and shoes, and a piece she does not wear
        base.insert(base.end(),{{4,40},{5,50},{6,60},prior});
        street.insert(street.end(),{{4,41},{5,52},{7,70}});
        g_wear.kinds[wd_kind_of(prior.h)]={prior};
        g_wd_seen=worn=base;g_wd_copy_settled={d.who,base,g_wear,g_now};
        const auto old=g_wear;
        wd_press(A_WD_PIECE,int(wd_find(add.h)-wd::PIECES),-1);wd_track_pick(wd_kind_of(add.h),old);
        assert(g_wd_fitting.current());
        g_cc_note.clear();g_cc_later_note.clear();
        assert(!g_wd_close_fit.take(true));              // F5 pressed: it waits for the layer
        const double asked=g_now;bool closed=false,dropped=false;
        // a tick of the editor: the copy first, then the press (creator.inc: cc_doll_tick, ... g_wd_close_fit.take)
        for(int i=0;i<1200 && !closed;++i){
            g_now+=1./60;wd_copy_tick(d);
            std::erase(worn,add);                        // the game leaves this layer off, however it is asked
            dropped|=!g_wd_fitting.current();
            closed=g_wd_close_fit.take(false);
            assert(!closed || dropped);
        }
        assert(dropped && wd_set_same(old,g_wear));      // the outfit before it is back
        if(!sure){assert(!closed);continue;}             // f5_close_sure=0: as 0.42.2, it stays open
        if(!closed)puts("FAIL the game left the picked layer off, and the close that waited for it was forgotten: F5 stays open");
        assert(closed && g_now-asked<4.);
        assert(!g_wd_close_fit.take(false));             // once
        if(g_cc_later_note.empty())puts("FAIL the player is not told why the layer is missing");
        assert(!g_cc_later_note.empty());
        // the same steps as at any close
        wd_finish_fitting();
        auto target=wd_close_outfit(d,worn);
        assert(wd_exact_same(target,base));
        g_cc.open=false;d.h.lo=456;playerList=street;
        g_cc_opening_outfit.load=g_load_over_gen;
        g_cc_opening_outfit.actor=real_player_ptr();
        g_cc_opening_outfit.tracked=true;
        g_cc_opening_outfit.picks=old.kinds;
        wd_close_player(d);
        assert(wd_exact_same(g_wd_exact.items,base));
        g_subj.on=false;worn=street;playerList.clear();
        for(int i=0;i<40;++i){g_now+=.1;wd_keep_tick();}
        assert(wd_exact_same(worn,base) && !wd_exact_same(worn,street));
        g_wd_exact={};g_wd_keep_kick=0;
    }
    g_cfg.f5_close_sure=true;
    // the player picks something else before the refusal is known: the waiting close is about clothes that are gone
    wd_copy_reset();layer1021::enabled=forcedOverlap=false;
    g_wear={};g_wd_seen.clear();g_subj={};g_cc={};worn.clear();playerList.clear();g_gt_game.clear();
    puts("PASS a close that waits for a layer goes on when the game leaves the layer off, and the player ends in what F5 showed");
}
void stack_checks(){
    assert(wd_layers(0,1) && wd_layers(1,0) && wd_layers(2,3) && wd_layers(3,2));
    g_cc_who=g_who_played=PERSCHAR_LUCIA;sex=1;
    g_pe.on=g_wear_cross=g_cc.cmp=g_subj.cross=false;
    CcDoll d;d.who=g_subj.real_who=g_cc_who;g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;
    g_stack_clothes=true;
    for(int k:WD_PAGES[3].kinds) for(int j:WD_PAGES[3].kinds){
        assert(wd_additive(k) && wd_additive(j) && !wd_alternatives(k));
        if(k!=j)assert(wd_layers(k,j) && !gt_related(k,j));
    }
    auto press=[](Item p){wd_press(A_WD_PIECE,int(wd_find(p.h)-wd::PIECES),-1);};
    const Item a{0x67ea713f,WD_BASE},b{0xa6edf990,WD_BASE};
    assert(wd_kind_of(a.h)==0&&wd_kind_of(b.h)==0);
    g_wear={};g_wd_seen={a};press(b);
    assert(wd_exact_same(wd_merge({a},g_wear),{b}));
    press(a);assert(wd_exact_same(wd_merge({a,b},g_wear),{a}));
    press(a);assert(wd_merge({a},g_wear).empty());
    WearSet legacy;
    assert(wd_read_line("wear 0 67ea713f:44e21c90 a6edf990:44e21c90",legacy));
    assert(legacy.kinds.at(0)==Outfit{b});
    g_stack_clothes=false;
    const Outfit ink={{0xb247ea02,WD_BASE},{0xc34a93fd,WD_BASE},{0xac0e3a97,WD_BASE},
                      {0xdd56dbfa,WD_BASE},{0xdfab263d,WD_BASE}};
    for(bool late:{false,true})for(size_t count=1;count<ink.size();++count){
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        Outfit old(ink.begin(),ink.begin()+count);
        g_wear.kinds[38]=old;worn=g_wd_seen=old;
        const auto before=g_wear;
        g_wd_copy_settled={g_cc_who,old,before,g_now};
        press(ink[count]);wd_track_pick(38,before);
        assert(g_wd_fitting.current());
        const Outfit last={ink[count]};
        assert(wd_check_fitting(last,false));
        assert(wd_set_same(before,su_wear_for_file()));
        Outfit all=old;all.push_back(ink[count]);
        assert(wd_check_fitting(late?all:last,false)==!late);
        assert(!g_wd_fitting.current());
        assert(wd_exact_same(g_wear.kinds.at(38),late?all:old));
        if(!late)assert(g_wd_cancel_gen==g_wd_gen&&g_cc_note.find("tattoo")!=std::string::npos);
    }
    wd_copy_reset();g_wear={};g_wd_seen.clear();g_subj={};g_cc={};worn.clear();g_gt_game.clear();
    puts("PASS all Clothes pairs, same-kind toggle, 5 tattoo IDs, delayed and partial game readback");
}
void layered_picks(){
    assert(!g_solo_preview && g_stack_clothes);
    forcedOverlap=true;
    unsigned cases=0;
    for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA}) {
        g_cc_who=g_who_played=who;sex=who==PERSCHAR_LUCIA?1:2;
        auto first=[](int k){
            for(const auto& p:wd::PIECES)if(p.cat==k&&wd_fits(p,sex)&&wd_usable(p))return wd_catalog_item(p.h);
            return Item{};
        };
        auto tap=[](Item item){wd_press(A_WD_PIECE,int(wd_find(item.h)-wd::PIECES),-1);};
        auto reload=[](){
            FILE* fp=tmpfile();assert(fp);wd_write(fp,g_wear);rewind(fp);
            WearSet read;char line[4096];
            while(fgets(line,sizeof line,fp))assert(wd_read_line(line,read));
            fclose(fp);return read;
        };
        for(int a=0;a<=5;++a)for(int b=0;b<=5;++b){
            if(!wd_layers(a,b)) continue;
            Item x=first(a),y=first(b);
            if(!x.h||!y.h)continue;
            assert(wd_share_place(wd_places(x.h),wd_places(y.h)));
            assert(!gt_in_related(a,y.h) && !gt_in_related(b,x.h));
            g_wear={};g_wd_seen={x};tap(y);
            assert(wd_exact_same(wd_merge({x},g_wear),{x,y}));
            g_wear={};g_wd_seen.clear();tap(x);tap(y);
            assert(wd_exact_same(wd_merge({},reload()),{x,y}));
            wd_press(A_WD_NONE,a,-1);
            assert(wd_exact_same(wd_merge({x,y},g_wear),{y}));
            ++cases;
        }
        assert(cases>=8);
        g_wear={};g_wd_seen.clear();g_gt_game.clear();
    }
    printf("PASS %u shared-slot clothing pairs, native, explicit, reverse, reload, individual removal\n",cases);
    g_cc_who=g_who_played=0;g_wd_changed_in_subj=dirty=false;
    tattoo_toggle();tattoo_removal();
    g_wear={};g_wd_seen.clear();
    Item a{0x014e455e,WD_BASE},b{0x0274b368,WD_BASE};
    assert(wd_kind_of(a.h)==38&&wd_kind_of(b.h)==38);
    for(auto p:{a,b}) wd_press(A_WD_PIECE,int(wd_find(p.h)-wd::PIECES),-1);
    assert(wd_exact_same(wd_merge({},g_wear),{a,b}));
    assert(wd_exact_same(wd_merge({a},g_wear),{a,b}));
    assert(wd_satisfied({a,b},g_wear));
    g_wear={};g_wd_seen.clear();forcedOverlap=false;
    puts("PASS overlapping ink addition and removal in forced upper back placement");
}
bool g_wd_slots_done=true;
template<size_t N> bool in(const uint32_t (&keys)[N],uint32_t h){return std::find(keys,keys+N,h)!=keys+N;}
bool tb_busy(){return false;}
""" + section('creator.inc','bool wd_outer_eligible(Item x)','void cc_press(') + section(
    'creator.inc','void wd_plan_outer();','// Keep the fit switch stable') + r"""
// GTAFits looks wear these category pairs together. They stay together only
// when both kits are known and apart. A shared place is still one or the
// other, and pairs outside the list keep the category rule.
void separate_layers(){
    const bool layered=g_stack_clothes,slots=simulateSlot;
    const auto seen=g_wd_seen;const auto who=g_cc_who,played=g_who_played;const int body=sex;
    simulateSlot=true;g_wd_seen.clear();g_pe.on=g_wear_cross=false;
    g_wd_kits.resize(std::size(wd::PIECES));
    for(size_t i=0;i<g_wd_kits.size();++i)g_wd_kits[i].items={wd::PIECES[i].h};
    g_cc_who=g_who_played=PERSCHAR_LUCIA;sex=1;
    auto piece=[](int k){
        for(const auto& p:wd::PIECES)
            if(p.cat==k && p.name && p.sex!=1 && wd_kind_of(p.h)==k && wd_slot(p.h)==p.h)return Item{p.h,WD_BASE};
        return Item{};
    };
    struct Case {int a,b;bool listed;};
    // (The catalog has no Hoodies and no women's Vests.)
    const Case pairs[]={{6,1,true},{6,0,true},{6,2,true},{6,7,true},{6,8,true},{6,9,true},{4,8,true},{4,7,true},{4,9,true},{9,10,true},
                        {7,12,true},{7,14,true},{8,13,true},{8,14,true},{11,13,true},{12,14,true},{10,11,true},
                        {0,8,false},{1,8,false},{10,12,false},{7,8,false},{8,10,false},{8,11,false},{8,12,false}};
    unsigned cases=0;
    for(auto [ka,kb,listed]:pairs)for(bool shared:{false,true}){
        const auto a=piece(ka),b=piece(kb);
        if(!a.h || !b.h){printf("FAIL no piece for kinds %d %d\n",ka,kb);assert(false);}
        g_shared_place=shared?std::vector<uint32_t>{a.h,b.h}:std::vector<uint32_t>{};
        const bool apart=listed && !shared;
        assert(wd_separate_layers(ka,a,kb,b)==apart && wd_separate_layers(kb,b,ka,a)==apart);
        WearSet both;both.kinds[ka]={a};both.kinds[kb]={b};
        for(bool stacked:{false,true}){
            g_stack_clothes=stacked;
            if(!stacked){
                const bool category=(wd_alternatives(ka)&wd_bit(kb))!=0;
                for(bool reverse:{false,true}){
                    const auto x=reverse?b:a,y=reverse?a:b;
                    WearSet w;w.kinds[wd_kind_of(x.h)]={x};
                    wd_replace_conflicts(w,wd_kind_of(y.h),y);
                    assert((w.has(wd_kind_of(x.h)) && w.kinds.at(wd_kind_of(x.h))==std::vector<Item>{x})==apart);
                    ++cases;
                }
                const auto blocked=wd_blocked_layers(both);
                assert(!(blocked&(wd_bit(ka)|wd_bit(kb)))==(apart || !category));
                if(apart){
                    const auto merged=wd_merge({},both);
                    assert(contains(merged,a.h) && contains(merged,b.h));
                }
            }
            // Classic sends an apart pair natively. Layered keeps its copy over a one-piece.
            g_wear=both;g_wd_outer={};g_wd_fitting={};wd_plan_outer();
            const bool onePiece=wd_one_piece_pair(ka,kb) || wd_one_piece_pair(kb,ka);
            if(apart && !stacked)assert(!g_wd_outer.count);
            if(stacked && onePiece)assert(g_wd_outer.count==1 && wd_one_piece_base(wd_kind_of(g_wd_outer.rows[0].base.h)));
            ++cases;
        }
    }
    g_shared_place.clear();g_wear={};g_wd_outer={};g_wd_fitting={};
    g_stack_clothes=layered;simulateSlot=slots;g_wd_seen=seen;g_cc_who=who;g_who_played=played;sex=body;
    printf("PASS %u separate-layer cases: bra under tops and one-pieces, jacket over one-pieces, bodysuit or coverall with bottoms, dress or romper with bikini bottoms or leggings, bikini or leggings under bottoms, shorts over pants; shared places and unlisted pairs still one or the other\n",cases);
}
""" + section('outfitlib.inc','constexpr int SU_OUTFIT_PAGES[]','\n') + section(
    'outfitlib.inc','bool su_outfit_kind(int k)\n{','// The file checked whole first') + section(
    'creator.inc','void su_put(WearSet& w, int k, std::vector<Item> v)\n{','// one random piece of kind k') + section(
    'creator.inc','void su_mark_outfit(const WearSet& picks)\n{','void cc_slot_wardrobe(int n)') + r"""
// GTAFits review picks and Try on selected, on this file's wardrobe.
namespace sharing { bool guard(){return true;} }
bool g_wd_unavailable=false;
bool wd_kits_ready(){return true;}
#include "gtafits.hpp"
namespace gf { using Outfit=gtafits::Outfit; }  // this file's Outfit is a worn list
""" + section('gtafits_ui.inc','namespace gf {','void jump(') + section('gtafits_ui.inc','bool compatible()','bool rows(CcView& v)') + r"""}
// A GTAFits look tried over a one-piece the game put on. The look's top
// splits it and brings the default outfit's bottom for the legs. The look's
// own bottom must take its place, also where the two could be worn as
// separate layers. A look without a bottom keeps the default one, and a
// bottom picked before stays under the look's as a separate layer.
void look_over_one_piece(){
    const bool layered=g_stack_clothes,slots=simulateSlot,done=g_wd_slots_done;
    const auto seen=g_wd_seen;const auto who=g_cc_who,played=g_who_played;const int body=sex;
    const auto wear=g_wear;const auto dflt=defaults;const auto subj=g_subj;const auto cc=g_cc;
    simulateSlot=g_wd_slots_done=true;g_stack_clothes=false;
    g_wd_kits.resize(std::size(wd::PIECES));
    for(size_t i=0;i<g_wd_kits.size();++i)g_wd_kits[i].items={wd::PIECES[i].h};
    sex=1;g_cc_who=g_who_played=PERSCHAR_LUCIA;
    g_pe.on=g_cc.cmp=g_wear_cross=g_subj.cross=false;
    g_subj.on=g_cc.open=true;g_subj.real_who=g_cc_who;g_subj.ptr=123;g_cc.page=P_WD-3;
    auto piece=[](int k){
        for(const auto& p:wd::PIECES)
            if(p.cat==k && p.name && p.sex!=1 && wd_kind_of(p.h)==k && wd_slot(p.h)==p.h)return Item{p.h,WD_BASE};
        return Item{};
    };
    // The game's one-piece, the look's top, the default bottom, the look's
    // bottom (-1 none) and that bottom's kind in the set before: 0 not
    // picked, 1 None, 2 the same bottom picked.
    struct Case {int one,top,stand,bottom,held;};
    const Case looks[]={{8,0,10,11,0},{8,0,10,14,0},{8,0,10,13,0},{8,0,14,12,0},{8,0,13,11,0},{7,1,10,11,0},
                        {9,3,10,11,0},{8,0,10,11,1},{8,0,10,11,2},{8,0,10,12,0},{8,0,10,-1,0},
                        {8,7,0,12,0}};  // a bodysuit and a skirt: the default top would lie over the bodysuit
    unsigned cases=0,apart=0;
    for(auto [kone,ktop,kstand,kbottom,held]:looks){
        const Item one=piece(kone),top=piece(ktop),stand=piece(kstand),bottom=kbottom<0?Item{}:piece(kbottom);
        if(!one.h || !top.h || !stand.h || (kbottom>=0 && !bottom.h)){
            printf("FAIL no piece for kinds %d %d %d %d\n",kone,ktop,kstand,kbottom);assert(false);
        }
        defaults={};defaults.deflt={stand};
        g_wear={};g_wd_seen={one};
        if(held)g_wear.kinds[kstand]=held==2?std::vector<Item>{stand}:std::vector<Item>{};
        const auto before=g_wear;
        gf::ui={};gf::ui.open=true;gf::ui.detail="1";
        gf::ui.outfit={"1","Look",2,{{gf::fullName(*wd_find(top.h)),top.h}}};
        if(bottom.h)gf::ui.outfit.tags.push_back({gf::fullName(*wd_find(bottom.h)),bottom.h});
        gf::match();
        assert(gf::count()==int(gf::ui.outfit.tags.size()));
        gf::apply();
        const auto out=wd_merge(g_wd_seen,g_wear);
        const bool layer=bottom.h && wd_separate_layers(kbottom,bottom,kstand,stand);
        apart+=layer;
        const bool shown=!bottom.h || (held==2 && layer);
        if(!contains(out,top.h) || (bottom.h && !contains(out,bottom.h)) || contains(out,one.h) || contains(out,stand.h)!=shown){
            printf("FAIL the game's kind %d, look kinds %d %d, default bottom kind %d, held %d:",kone,ktop,kbottom,kstand,held);
            for(auto x:out)printf(" kind %d",wd_kind_of(x.h));
            printf("\n");fflush(stdout);
            assert(false);
        }
        // Without the stand-in that kind is as it was, its notes included.
        if(layer && held!=2)
            assert(g_wear.kinds.count(kstand)==before.kinds.count(kstand) && (!held || g_wear.kinds.at(kstand).empty()) &&
                   !g_wear.was.count(kstand) && !g_wear.base.count(kstand));
        ++cases;
    }
    assert(apart==9);
    gf::ui={};g_wear=wear;defaults=dflt;g_subj=subj;g_cc=cc;g_wd_seen=seen;g_wd_slots_done=done;
    g_stack_clothes=layered;simulateSlot=slots;g_cc_who=who;g_who_played=played;sex=body;
    printf("PASS %u GTAFits looks over the game's dress, bodysuit or coverall: the look's own bottom replaces the default one, also as a separate layer; a look without a bottom keeps it, a bottom picked before stays\n",cases);
}
// A look tried on over pieces already in the set ("Already selected.") shows other clothes on the played one, so the
// F5 close puts it on only while its mark is current. The mark must survive a piece looked at or kept, a tattoo picked
// and undone, and a re-selected tattoo must stay marked over a hover. Undoing the Try on drops it, and without a Try on
// the game keeps its clothes. 0.42.3 lost the mark on any later change, a hover's included; look_stays=0 still does.
void reselected_look_stays(){
    const bool layered=g_stack_clothes,slots=simulateSlot,done=g_wd_slots_done,mirrored=mirrorNative;
    const auto seen=g_wd_seen;const auto who=g_cc_who,played=g_who_played,opened=g_game_open_who;const int body=sex;
    const auto wear=g_wear;const auto subj=g_subj;const auto cc=g_cc;const auto doll=g_doll;const auto shown=worn;
    const auto openSet=g_game_open_set,openClothes=g_game_open_clothes;const auto openOff=g_game_open_tattoo_off;
    simulateSlot=g_wd_slots_done=true;g_stack_clothes=false;
    g_wd_kits.resize(std::size(wd::PIECES));
    for(size_t i=0;i<g_wd_kits.size();++i)g_wd_kits[i].items={wd::PIECES[i].h};
    enum Then {HoverOff,HoverClose,HoverKeep,Tattoo,TattooUndone,TryUndone,HoverNoTry,TattooNoTry,Cosmetics,Thens};
    unsigned cases=0;
    for(bool stays:{true,false})for(auto lead:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(int then=0;then<Thens;++then){
        g_cfg.look_stays=stays;
        const int cat=lead==PERSCHAR_LUCIA?2:1;  // the catalog's sex: 1 men, 2 women
        auto piece=[&](int k,int skip){
            for(const auto& p:wd::PIECES)
                if(p.cat==k && p.name && (!p.sex || p.sex==cat) && wd_kind_of(p.h)==k && (k==38 || wd_slot(p.h)==p.h) && !skip--)
                    return Item{p.h,WD_BASE};
            return Item{};
        };
        const Item top=piece(0,0),pants=piece(10,0),other=piece(0,1),gameTop=piece(0,2),gamePants=piece(10,1),ink=piece(38,0);
        assert(top.h && pants.h && other.h && gameTop.h && gamePants.h && ink.h);
        auto row=[](Item x){return int(wd_find(x.h)-wd::PIECES);};
        wd_copy_reset();g_wear={};g_sup={};g_tb={};g_wd_outer={};g_wd_fitting={};++g_wd_gen;clear_outfit_pick();
        g_doll={};g_doll.h.lo=2;g_doll.who=g_cc_who=g_game_open_who=g_who_played=g_subj.real_who=lead;
        g_subj.ptr=g_doll.ptr;g_subj.on=g_cc.open=mirrorNative=true;
        g_wear_cross=g_pe.on=g_cc.cmp=g_subj.cross=false;sex=lead==PERSCHAR_JASON?2:1;g_wd_changed_in_subj=false;
        g_wear.kinds[0]={top};g_wear.kinds[10]={pants};
        if(then==Cosmetics)g_wear.kinds={{38,{ink}}};
        g_game_open_set=g_wear.kinds;g_game_open_tattoo_off=g_wear.tattoo_off;g_game_open_clothes=wardrobe_clothes();
        worn={{lead,7},gameTop,gamePants};g_wd_seen=worn;
        if(then==Cosmetics)su_mark_outfit(g_wear);  // a saved character's cosmetics, chosen again
        else if(then!=HoverNoTry && then!=TattooNoTry){
            g_cc.page=P_WD-3;gf::ui={};gf::ui.open=true;gf::ui.detail="1";
            gf::ui.outfit={"1","Look",cat,{{gf::fullName(*wd_find(top.h)),top.h},{gf::fullName(*wd_find(pants.h)),pants.h}}};
            gf::match();assert(gf::count()==2);
            gf::apply();
            assert(g_wear.kinds==g_game_open_set && g_outfit_pick.current(lead));
        }
        g_cc.page=P_WD-4;
        CcView view{};
        auto hover=[&](){
            view.rows={{A_WD_PIECE,row(other)}};
            su_prev_tick(view);g_now+=.33;su_prev_tick(view);
            assert(g_sup.active() && g_sup.piece==row(other));
        };
        switch(then){
        case HoverOff: case Cosmetics: hover();su_prev_back("moved off the pieces");break;
        case HoverClose: case HoverNoTry: hover();break;
        case HoverKeep: hover();assert(su_prev_press(view.rows.front()));break;
        case Tattoo: case TattooNoTry: wd_press(A_WD_PIECE,row(ink),-1);assert(g_wear.has(38));break;
        case TattooUndone:{
            const auto before=g_wear.kinds;
            wd_press(A_WD_PIECE,row(ink),-1);assert(g_wear.has(38));
            su_undo_wd_put(before,lead,false);assert(!g_wear.has(38));
            break;}
        case TryUndone: su_undo_wd_put({{0,{gameTop}},{10,{gamePants}}},lead,false);break;
        }
        // The F5 close gives a try-on back first, then decides on the mark.
        g_cc.open=false;su_prev_back("the copy leaves");
        const bool marked=then==Cosmetics?g_style_pick.current(lead):g_outfit_pick.current(lead);
        const bool noTry=then==HoverNoTry || then==TattooNoTry;
        if(marked!=(stays && !noTry && then!=TryUndone) || (noTry && wardrobe_edited(lead))){
            printf("FAIL look_stays=%d %s step %d: mark %d, edited %d\n",int(stays),lead==PERSCHAR_JASON?"Jason":"Lucia",then,int(marked),int(wardrobe_edited(lead)));
            fflush(stdout);assert(false);
        }
        ++cases;
    }
    assert(cases==36);
    g_cfg.look_stays=true;
    wd_copy_reset();g_sup={};g_tb={};g_wd_outer={};g_wd_fitting={};clear_outfit_pick();gf::ui={};
    g_wear=wear;g_subj=subj;g_cc=cc;g_doll=doll;worn=shown;g_wd_seen=seen;g_wd_slots_done=done;mirrorNative=mirrored;
    g_game_open_set=openSet;g_game_open_clothes=openClothes;g_game_open_tattoo_off=openOff;g_game_open_who=opened;
    g_stack_clothes=layered;simulateSlot=slots;g_cc_who=who;g_who_played=played;sex=body;g_wd_changed_in_subj=false;
    printf("PASS %u re-selected looks: still marked after a piece is looked at or kept, a tattoo picked or undone; dropped when the Try on is undone, none without one; look_stays=0 drops them all, as 0.42.3\n",cases);
}
// A separate layer picked in F5 over a one-piece the game put on (a shop's,
// not a pick): the split leaves the one-piece whole, so it must stay on under
// the layer. Neither half of the body may end up bare. A shared place or an
// unlisted pair still swaps the one-piece for the other half.
void live_one_piece(){
    const bool layered=g_stack_clothes,slots=simulateSlot;
    const auto seen=g_wd_seen;const auto who=g_cc_who,played=g_who_played;const int body=sex;
    const auto wear=g_wear;const auto dflt=defaults;const auto subj=g_subj;const auto cc=g_cc;
    simulateSlot=true;g_stack_clothes=false;
    g_wd_kits.resize(std::size(wd::PIECES));
    for(size_t i=0;i<g_wd_kits.size();++i)g_wd_kits[i].items={wd::PIECES[i].h};
    sex=1;g_cc_who=g_who_played=PERSCHAR_LUCIA;
    g_pe.on=g_cc.cmp=g_wear_cross=g_subj.cross=false;
    g_subj.on=g_cc.open=true;g_subj.real_who=g_cc_who;g_subj.ptr=123;
    auto piece=[](int k){
        for(const auto& p:wd::PIECES)
            if(p.cat==k && p.name && p.sex!=1 && wd_kind_of(p.h)==k && wd_slot(p.h)==p.h)return Item{p.h,WD_BASE};
        return Item{};
    };
    const Item tee=piece(0),shorts=piece(11),pants=piece(10);
    defaults={};defaults.deflt={shorts,tee};
    struct Case {int one,layer;bool listed;};
    // (The catalog has no women's Vests.)
    const Case pairs[]={{8,4,true},{7,4,true},{9,4,true},{9,10,true},{7,12,true},{7,14,true},{9,11,true},
                        {8,13,true},{8,14,true},{8,0,false},{8,10,false}};
    unsigned cases=0;
    for(auto [kone,klayer,listed]:pairs)for(bool shared:{false,true}){
        const Item one=piece(kone),layer=piece(klayer);
        if(!one.h || !layer.h){printf("FAIL no piece for kinds %d %d\n",kone,klayer);assert(false);}
        g_shared_place=shared?std::vector<uint32_t>{one.h,layer.h}:std::vector<uint32_t>{};
        const bool apart=listed && !shared;
        assert(wd_separate_layers(klayer,layer,kone,one)==apart);
        g_wear={};g_wd_seen={one};
        wd_press(A_WD_PIECE,int(wd_find(layer.h)-wd::PIECES),-1);
        const auto out=wd_merge(g_wd_seen,g_wear);
        const bool upper=klayer<7;
        const bool half=std::any_of(out.begin(),out.end(),[&](Item x){
            const int k=wd_kind_of(x.h);return wd_top_bottom(k) && k!=klayer && (upper ? k>=10 : k<10);
        });
        if(!contains(out,layer.h) || contains(out,one.h)!=apart || half==apart){
            printf("FAIL one-piece kind %d (the game's), pick kind %d, apart %d:",kone,klayer,apart);
            for(auto x:out)printf(" kind %d",wd_kind_of(x.h));
            printf("\n");fflush(stdout);
            assert(false);
        }
        assert(!g_wear.has(kone) && wd_satisfied(out,g_wear));
        ++cases;
    }
    // Another pick that rules the one-piece out still takes it off.
    {
        const Item dress=piece(8),jacket=piece(4);
        g_shared_place.clear();
        WearSet w;w.kinds[4]={jacket};w.kinds[10]={pants};
        const auto out=wd_merge({dress},w);
        assert(contains(out,jacket.h) && contains(out,pants.h) && !contains(out,dress.h));
        ++cases;
    }
    g_shared_place.clear();g_wear=wear;g_wd_outer={};g_wd_fitting={};defaults=dflt;g_subj=subj;g_cc=cc;
    g_stack_clothes=layered;simulateSlot=slots;g_wd_seen=seen;g_cc_who=who;g_who_played=played;sex=body;
    printf("PASS %u one-piece cases: a jacket or bottom picked over the game's own dress, bodysuit or coverall keeps it on; a shared place, an unlisted pair or another pick still swaps it for the other half\n",cases);
}
// Copy -> Clothes and Everything (lc_put) read a person; these are their game reads.
namespace zt { constexpr uint32_t HEADS[]={0xfffffff0u}, BARE_LAYERS[]={0xfffffff1u}, PUBIC[]={0xfffffff2u}; }
bool is_body_mesh(uint32_t){return false;}
bool g_copy_v2=false;
bool dv2_on(){return g_copy_v2;}
int dv2_kind_any(uint32_t){return -1;}
int dv2_extra_add(uint32_t,uint32_t,uint64_t,int,const std::string&){return -1;}
void wd_sex_sync(){}
bool cc_other(){return g_cc_who!=PERSCHAR_LUCIA;}
bool ol_cross(){return false;}
bool src_default(){return false;}
bool src_clothes(){return false;}
struct PersonRead{uint64_t model=0;std::vector<Item> items;};
bool person_load(uint64_t,PersonRead&){return false;}
""" + section('creator.inc','void lc_put(uint64_t model','// Explicit clothing-only copy.') + r"""
// Copy -> Clothes onto Lucia while the game shows a dress, bodysuit or
// coverall. The person's top splits it and brings the default outfit's
// bottom for the legs. With dress_v2=0 their pieces go over hers and the
// kinds they lack stay hers, so that stand-in is not taken off: their own
// bottom must replace it, also where the two could be worn as separate
// layers. Without a bottom of theirs it stays, and a bottom picked before
// stays under theirs. Everything (their clothes too) and dress_v2=1 take
// off the Clothes kinds they lack, so only their pieces are worn there.
void copy_over_one_piece(){
    const bool layered=g_stack_clothes,slots=simulateSlot,done=g_wd_slots_done,clothing=g_ol_clothing;
    const auto seen=g_wd_seen;const auto who=g_cc_who,played=g_who_played;const int body=sex;
    const auto wear=g_wear;const auto dflt=defaults;const auto subj=g_subj;const auto cc=g_cc;const auto items=g_src_items;
    simulateSlot=g_wd_slots_done=g_ol_clothing=true;g_stack_clothes=false;
    g_wd_kits.resize(std::size(wd::PIECES));
    for(size_t i=0;i<g_wd_kits.size();++i)g_wd_kits[i].items={wd::PIECES[i].h};
    sex=1;g_cc_who=g_who_played=PERSCHAR_LUCIA;
    g_pe.on=g_cc.cmp=g_wear_cross=g_subj.cross=false;
    g_subj.on=g_cc.open=true;g_subj.real_who=g_cc_who;g_subj.ptr=123;
    auto piece=[](int k){
        for(const auto& p:wd::PIECES)
            if(p.cat==k && p.name && p.sex!=1 && wd_kind_of(p.h)==k && wd_slot(p.h)==p.h)return Item{p.h,WD_BASE};
        return Item{};
    };
    // The game's one-piece, their top, the default bottom, their bottom (-1
    // none) and that default bottom's kind in the set before: 0 not picked,
    // 1 None, 2 the same bottom picked.
    struct Case {int one,top,stand,bottom,held;};
    const Case copies[]={{8,0,10,11,0},{8,0,10,14,0},{8,0,10,13,0},{8,0,14,12,0},{8,0,13,11,0},{7,1,10,11,0},
                         {9,3,10,11,0},{8,0,10,11,1},{8,0,10,11,2},{8,0,10,12,0},{8,0,10,-1,0}};
    const char* paths[]={"Copy clothes","Everything","Copy clothes with dress_v2=1"};
    unsigned cases=0,apart=0;
    for(int path=0;path<3;++path)for(auto [kone,ktop,kstand,kbottom,held]:copies){
        if(path && (held || kbottom<0))continue;  // these take off the Clothes kinds they lack
        const Item one=piece(kone),top=piece(ktop),stand=piece(kstand),bottom=kbottom<0?Item{}:piece(kbottom);
        if(!one.h || !top.h || !stand.h || (kbottom>=0 && !bottom.h)){
            printf("FAIL no piece for kinds %d %d %d %d\n",kone,ktop,kstand,kbottom);assert(false);
        }
        g_copy_v2=path==2;
        defaults={};defaults.deflt={stand};
        g_wear={};g_wd_seen={one};
        if(held)g_wear.kinds[kstand]=held==2?std::vector<Item>{stand}:std::vector<Item>{};
        const auto before=g_wear;
        std::vector<Item> theirs{top};
        if(bottom.h)theirs.push_back(bottom);
        g_src_items=theirs;
        if(path==1)lc_put(0x1234,"Alicia");
        else lc_put(0x1234,"Alicia",&theirs);
        const auto out=wd_merge(g_wd_seen,g_wear);
        const bool layer=bottom.h && wd_separate_layers(kbottom,bottom,kstand,stand);
        apart+=layer && !path;
        const bool shown=!bottom.h || (held==2 && layer);
        if(!contains(out,top.h) || (bottom.h && !contains(out,bottom.h)) || contains(out,one.h) || contains(out,stand.h)!=shown){
            printf("FAIL %s, the game's kind %d, their kinds %d %d, default bottom kind %d, held %d:",paths[path],kone,ktop,kbottom,kstand,held);
            for(auto x:out)printf(" kind %d",wd_kind_of(x.h));
            printf("\n");fflush(stdout);
            assert(false);
        }
        // Without the stand-in that kind is as it was, its notes included.
        if(!path && layer && held!=2)
            assert(g_wear.kinds.count(kstand)==before.kinds.count(kstand) && (!held || g_wear.kinds.at(kstand).empty()) &&
                   !g_wear.was.count(kstand) && !g_wear.base.count(kstand));
        ++cases;
    }
    assert(cases==27 && apart==9);
    g_wear=wear;defaults=dflt;g_subj=subj;g_cc=cc;g_wd_seen=seen;g_wd_slots_done=done;g_src_items=items;g_copy_v2=false;
    g_stack_clothes=layered;simulateSlot=slots;g_ol_clothing=clothing;g_cc_who=who;g_who_played=played;sex=body;
    printf("PASS %u copied outfits over the game's dress, bodysuit or coverall: their own bottom replaces the default one, also as a separate layer; without one it stays, a bottom picked before stays; Everything and dress_v2=1 as before\n",cases);
}
// A swimsuit or coverall put on together with a bottom or a jacket, or a dress with leggings or bikini bottoms, while
// the game shows a dress or uniform that no pick holds. The one-piece put on covers the other half, so nothing of the
// default outfit belongs there: a default top hid the swimsuit, and GTAFits' Try on refused the whole look.
void own_one_piece(){
    const bool layered=g_stack_clothes,slots=simulateSlot,done=g_wd_slots_done,clothing=g_ol_clothing;
    const auto seen=g_wd_seen;const auto who=g_cc_who,played=g_who_played;const int body=sex;
    const auto wear=g_wear;const auto dflt=defaults;const auto subj=g_subj;const auto cc=g_cc;const auto items=g_src_items;
    simulateSlot=g_wd_slots_done=g_ol_clothing=true;g_stack_clothes=false;
    g_wd_kits.resize(std::size(wd::PIECES));
    for(size_t i=0;i<g_wd_kits.size();++i)g_wd_kits[i].items={wd::PIECES[i].h};
    sex=1;g_cc_who=g_who_played=PERSCHAR_LUCIA;
    g_pe.on=g_cc.cmp=g_wear_cross=g_subj.cross=false;
    g_subj.on=g_cc.open=true;g_subj.real_who=g_cc_who;g_subj.ptr=123;g_cc.page=P_WD-3;
    auto piece=[](int k,int nth=0){
        for(const auto& p:wd::PIECES)
            if(p.cat==k && p.name && p.sex!=1 && wd_kind_of(p.h)==k && wd_slot(p.h)==p.h && !nth--)return Item{p.h,WD_BASE};
        printf("FAIL no piece for kind %d\n",k);assert(false);return Item{};
    };
    auto pick=[](Item x){wd_press(A_WD_PIECE,int(wd_find(x.h)-wd::PIECES),-1);};
    const Item deflTop=piece(0,1),deflBottom=piece(10,1),dress=piece(8),trousers=piece(10);
    // The game's one-piece, the one-piece put on and what goes with it.
    struct Case {int game,one,with;};
    const Case looks[]={{8,7,11},{8,9,10},{29,7,12},{29,9,13},{29,7,4},{29,8,13},{29,8,14}};  // (a dress with leggings or bikini bottoms)
    const char* paths[]={"Try on","Copy clothes","two picks before the body shows the first"};
    unsigned cases=0;
    for(int path=0;path<3;++path)for(auto [kgame,kone,kwith]:looks){
        const Item game=piece(kgame),one=piece(kone),with=piece(kwith);
        defaults={};defaults.deflt={deflTop,deflBottom};
        g_wear={};g_wd_outer={};g_wd_fitting={};g_wd_seen={game};
        if(path==0){
            gf::ui={};gf::ui.open=true;gf::ui.detail="1";
            gf::ui.outfit={"1","Look",2,{{gf::fullName(*wd_find(one.h)),one.h},{gf::fullName(*wd_find(with.h)),with.h}}};
            gf::match();
            assert(gf::count()==2);
            gf::apply();
        }else if(path==1){
            g_src_items={one,with};
            const std::vector<Item> theirs=g_src_items;
            lc_put(0x1234,"Alicia",&theirs);
        }else{pick(one);pick(with);}
        const auto out=wd_merge(g_wd_seen,g_wear,false);
        if(!contains(out,one.h) || !contains(out,with.h) || contains(out,game.h) || contains(out,deflTop.h) || contains(out,deflBottom.h)){
            printf("FAIL %s, the game's kind %d, put on kinds %d %d:",paths[path],kgame,kone,kwith);
            for(auto x:out)printf(" kind %d",wd_kind_of(x.h));
            printf("\n");fflush(stdout);
            assert(false);
        }
        ++cases;
    }
    // A dress picked first and then pants: the split still takes the dress off and puts the default top on.
    defaults={};defaults.deflt={deflTop,deflBottom};
    g_wear={};g_wd_outer={};g_wd_fitting={};g_wd_seen={dress};
    pick(dress);pick(trousers);
    const auto out=wd_merge(g_wd_seen,g_wear,false);
    assert(contains(out,trousers.h) && contains(out,deflTop.h) && !contains(out,dress.h));
    ++cases;
    // Someone who wears a dress and trousers that cannot be worn together here: the trousers stay, and the default top
    // stands in for the dress that did not.
    for(const Item game:{piece(8,2),piece(29),piece(0,3)}){
        g_wear={};g_wd_outer={};g_wd_fitting={};g_wd_seen={game};
        g_src_items={dress,trousers};
        const std::vector<Item> theirs=g_src_items;
        lc_put(0x1234,"Alicia",&theirs);
        const auto now=wd_merge(g_wd_seen,g_wear,false);
        assert(contains(now,trousers.h) && !contains(now,dress.h) && (contains(now,deflTop.h) || contains(now,game.h)));
        ++cases;
    }
    assert(cases==25);
    gf::ui={};g_wear=wear;g_wd_outer={};g_wd_fitting={};defaults=dflt;g_subj=subj;g_cc=cc;g_wd_seen=seen;
    g_wd_slots_done=done;g_src_items=items;g_stack_clothes=layered;simulateSlot=slots;g_ol_clothing=clothing;
    g_cc_who=who;g_who_played=played;sex=body;
    printf("PASS %u one-piece picks over the game's dress or uniform: a swimsuit or coverall with a bottom or a jacket, and a dress with leggings or bikini bottoms, keep the default outfit off; a picked dress swapped for pants still gets the default top\n",cases);
}
void shared_slot(){
    simulateSlot=true;
    unsigned cases=0;
    g_wd_kits.resize(std::size(wd::PIECES));
    for(size_t i=0;i<g_wd_kits.size();++i)g_wd_kits[i].items={wd::PIECES[i].h};
    {
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        g_wd_outer={};g_wd_fitting={};
        gate=keep=g_wear_cross=g_pe.on=g_subj.cross=g_cc.cmp=false;
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=PERSCHAR_LUCIA;
        sex=1;g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_cc.page=P_WD-3;
        Item dress=wd_catalog_item(0x2bccc7b5),tee=wd_catalog_item(0xc2896a70);
        g_wear.kinds[8]={dress};g_wd_seen=worn={dress};
        CcView page{0,{{A_WD_PIECE,int(wd_find(tee.h)-wd::PIECES),false}}};
        for(int keep=0;keep<2;keep++){
            assert(su_preview_click(page,0) && su_tryon_on());
            assert(g_wd_outer.count==1 && g_wd_outer.selected(g_wear));
            assert(!su_wear_for_file().has(0) && su_wear_for_file().has(8));
            if(!keep){
                su_prev_back("exit without keeping");wd_resume_outer();
                assert(!g_wd_outer.count && !g_wear.has(0) && g_wear.has(8));
                continue;
            }
            assert(!su_preview_click(page,0) && su_prev_press(page.rows[0]));
            assert(!su_tryon_on() && g_wd_outer.selected(su_wear_for_file()));
        }
        wd_press(A_WD_PIECE,page.rows[0].arg,-1);
        g_sup.tookOff(su_owner(),g_cc.page,page.rows[0].arg);
        for(int f=0;f<50;f++){g_now+=.1;su_preview_layers(page);}
        assert(!su_tryon_on() && g_wear.has(0) && g_wear.kinds.at(0).empty() && g_wear.has(8));
        assert(su_preview_click(page,0) && su_tryon_on());
        su_prev_back("return after take off");
        for(bool solo:{false,true}){
            g_stack_clothes=false;g_solo_preview=solo;
            g_wd_outer={};g_sup={};g_wear={};g_wear.kinds[8]={dress};g_wd_seen=worn={dress};
            assert(su_preview_click(page,0) && su_tryon_on());
            assert(!g_wd_outer.count && !su_wear_for_file().has(0) && su_wear_for_file().has(8));
            su_prev_back("cancel in classic mode");
            assert(!g_wear.has(0) && g_wear.has(8));
            assert(su_preview_click(page,0) && !su_preview_click(page,0));
            assert(su_prev_press(page.rows[0]) && su_wear_for_file().has(0));
        }
        g_stack_clothes=true;g_solo_preview=false;
        puts("PASS first click still previews in Classic and Solo, cancel and keep");
        puts("PASS one-click dress and tee, autosave isolation, cancel, keep, take off and retry");
    }
    for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA}) for(auto tee:{0xc2896a70u,0x4c5414feu})for(bool reverse:{false,true})for(int outcome=0;outcome<4;outcome++){
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        g_wd_outer={};g_wd_fitting={};
        gate=keep=g_wear_cross=g_pe.on=g_subj.cross=g_cc.cmp=false;
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=who;
        sex=who==PERSCHAR_LUCIA?1:2;g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;
        response=Response::OK;g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        Item base=wd_catalog_item(tee),extra=wd_catalog_item(0x1d93b99c);
        if(!wd_fits(*wd_find(base.h),sex)||!wd_fits(*wd_find(extra.h),sex))continue;
        if(reverse)std::swap(base,extra);
        int a=wd_kind_of(base.h), b=wd_kind_of(extra.h);assert(a!=b);
        Outfit original={{who,7},base,{0x5d8591e7,WD_BASE}};
        g_wear.kinds[a]={base};
        g_wd_seen=worn=original;g_wd_copy_settled={who,original,g_wear,g_now};
        const auto old=g_wear;
        wd_press(A_WD_PIECE,int(wd_find(extra.h)-wd::PIECES),-1);wd_track_pick(b,old);
        assert(g_wd_fitting.current());wd_offer_outer(b);
        assert(g_wd_outer.selected(g_wear));
        auto tick=[&](double dt){g_now+=dt;wd_copy_tick(d);};
        tick(.02);tick(.04);tick(.55);
        assert(g_wd_outer.rows[0].base.h==tee && g_wd_outer.rows[0].extra.h==0x1d93b99c);
        assert(contains(worn,tee)&&!contains(worn,0x1d93b99c));
        assert(g_wd_fitting.current());
        if(outcome==0)g_wd_outer.rows[0].shown=d.ptr;
        if(outcome==1)g_wd_outer.rows[0].shown=d.ptr+1;
        if(outcome==2)g_wd_outer.failed=true;
        for(int i=0;i<65&&g_wd_fitting.current();i++)tick(.11);
        assert(!g_wd_fitting.current());
        if(!outcome){
           assert(g_wd_outer.selected(g_wear));
           auto out=wd_close_outfit(d,worn);assert(contains(out,tee)&&!contains(out,0x1d93b99c));
           assert(g_wd_outer.selected(su_wear_for_file()));
           g_wd_outer={};wd_resume_outer();
           assert(g_wd_outer.rows[0].base.h==tee && g_wd_outer.rows[0].extra.h==0x1d93b99c);
           g_wd_outer.failed=true;wd_resume_outer();assert(g_wd_outer.failed);
           g_wear.kinds.erase(1);g_wd_outer={};wd_resume_outer();assert(!g_wd_outer.rows[0].extra.h);
        }else assert(wd_set_same(old,g_wear));
        ++cases;
    }
    // A garment that the player is wearing when F5 opens may be absent
    // from the saved editor selections. Try both directions of each pair.
    for (auto top : {0xc2896a70u,0x1d93b99cu}) for (bool dressFirst : {false,true}) for (bool pants : {false,true}) {
        wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
        g_wd_outer={};g_wd_fitting={};
        CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=PERSCHAR_LUCIA;
        sex=1;g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;g_cc.page=P_WD-3;
        response=Response::OK;g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
        const Item base=wd_catalog_item(dressFirst?0x2bccc7b5u:top);
        const auto pick=dressFirst?top:0x2bccc7b5u;
        const auto a=wd_kind_of(base.h), b=wd_kind_of(pick);
        CcView page{0,{{A_WD_PIECE,int(wd_find(pick)-wd::PIECES),false}}};
        Outfit original={{d.who,7},base};
        if(pants)original.push_back({0x5d8591e7,WD_BASE});
        const int expected=1+int(pants && !dressFirst);
        for(int confirm=0;confirm<3;++confirm){
            wd_copy_reset();g_wear={};g_sup={};g_wd_outer={};g_wd_fitting={};++g_wd_gen;
            g_wd_seen=worn=original;g_wd_copy_settled={d.who,original,g_wear,g_now};
            const auto old=g_wear;
            if(confirm!=2){
                assert(su_preview_click(page,0) && su_tryon_on());
                assert(!su_wear_for_file().has(a)&&!su_wear_for_file().has(b));
                assert(g_wd_outer.count==expected && g_wd_outer.selected(g_wear));
                if(!confirm){
                    su_prev_back("native baseline cancel");wd_resume_outer();
                    assert(!g_wd_outer.count && wd_set_same(old,g_wear));
                    continue;
                }
                assert(!su_preview_click(page,0) && su_prev_press(page.rows[0]));
            }else wd_press(A_WD_PIECE,page.rows[0].arg,-1);
            wd_track_pick(b,old);wd_offer_outer(b);
            assert(g_wd_outer.count==expected && g_wd_outer.selected(g_wear));
            assert(g_wd_outer.includes(top) && g_wd_outer.rows[0].base.h==0x2bccc7b5u);
            assert(g_wd_outer.includes(0x5d8591e7)==(expected==2));
            for(int t=0;t<45 && g_wd_fitting.current();++t){
                g_now+=.10;
                if(t>=3)for(int j=0;j<expected;++j)g_wd_outer.rows[j].shown=d.ptr;
                wd_copy_tick(d);
            }
            assert(!g_wd_fitting.current() && g_wd_outer.selected(su_wear_for_file()));
            auto close=wd_close_outfit(d,worn);
            assert(contains(close,0x2bccc7b5u)&&!contains(close,top));
            g_wd_outer={};wd_resume_outer();
            assert(g_wd_outer.count==expected && g_wd_outer.includes(top));
            const auto savedLayers=g_wear;
            g_stack_clothes=false;g_wd_outer={};wd_resume_outer();
            auto classic=wd_merge(worn,g_wear);
            assert(contains(classic,0x2bccc7b5u) && !contains(classic,top) && !contains(classic,0x5d8591e7));
            assert(wd_set_same(g_wear,savedLayers) && g_wd_outer.until==0);
            g_stack_clothes=true;g_wd_outer={};wd_resume_outer();
            assert(g_wd_outer.count==expected && g_wd_outer.includes(top));
        }
    }
    puts("PASS 24 initially equipped dress, shirt, tee and pants cases, try, cancel, keep, direct and reload");
    {
        const Item tee=wd_catalog_item(0xc2896a70u),other=wd_catalog_item(0x4c5414feu);
        const Item dress=wd_catalog_item(0x2bccc7b5u);
        g_wear={};g_wear.kinds[8]={dress};
        const auto clean=g_wear;
        wd_include_worn(8,{tee,other});
        assert(wd_set_same(g_wear,clean));
        for(bool* flag:{&g_wd_slots_done,&g_stack_clothes,&g_pe.on,&g_wear_cross}){
            *flag=!*flag;wd_include_worn(8,{tee});*flag=!*flag;
            assert(wd_set_same(g_wear,clean));
        }
        g_wear.kinds[0].clear();
        wd_include_worn(8,{tee});
        assert(g_wear.has(0)&&g_wear.kinds.at(0).empty());
        g_wear.kinds[0]={other};
        wd_include_worn(8,{tee});
        assert(g_wear.kinds.at(0)==Outfit{other});
        puts("PASS explicit None, same-category replacement, ambiguous native rows and preview guards");
    }
    for(auto tee:{0xc2896a70u,0xedb94a31u,0x4c5414feu}){
        std::vector<uint32_t> ids={0x2bccc7b5,0x1d93b99c,tee};
        std::sort(ids.begin(),ids.end());
        do{
            wd_copy_reset();g_wear={};g_sup={};g_tb={};++g_wd_gen;
            g_wd_outer={};g_wd_fitting={};
            CcDoll d;d.who=g_cc_who=g_who_played=g_subj.real_who=PERSCHAR_LUCIA;
            sex=1;g_subj.ptr=d.ptr;g_subj.on=g_cc.open=true;
            response=Response::OK;g_wd_copy_skip.clear();g_wd_copy_skip_who=0;
            g_wd_seen=worn={{d.who,7},{0xb594d9a6,WD_BASE},{0xdd11a726,WD_BASE}};
            for(auto id:ids){
                ++g_wd_gen;
                g_wd_copy_settled={d.who,worn,g_wear,g_now};
                const auto old=g_wear;
                wd_press(A_WD_PIECE,int(wd_find(id)-wd::PIECES),-1);
                wd_track_pick(wd_kind_of(id),old);wd_offer_outer(wd_kind_of(id));
                for(int t=0;t<45 && g_wd_fitting.current();++t){
                    g_now+=.10;
                    if(t>=3)for(int i=0;i<g_wd_outer.count;++i)g_wd_outer.rows[i].shown=d.ptr;
                    wd_copy_tick(d);
                }
                assert(!g_wd_fitting.current());
                assert(g_wear.has(wd_kind_of(id))&&contains(g_wear.kinds.at(wd_kind_of(id)),id));
            }
            auto close=wd_close_outfit(d,worn);
            assert(contains(close,0x2bccc7b5)&&!contains(close,tee)&&!contains(close,0x1d93b99c));
            assert(g_wd_outer.count==2&&g_wd_outer.selected(su_wear_for_file()));
            g_wd_outer={};wd_resume_outer();
            assert(g_wd_outer.rows[0].extra.h==tee && g_wd_outer.rows[1].extra.h==0x1d93b99c);
            assert(g_wd_outer.rows[1].depth==2);
            const auto trio=g_wear;
            for(const auto remove:{tee,0x1d93b99cu}){
                const auto remaining=remove==tee?0x1d93b99cu:tee;
                wd_press(A_WD_PIECE,int(wd_find(remove)-wd::PIECES),-1);
                const auto request=wd_merge(worn,g_wear);
                assert(contains(request,0x2bccc7b5) && !contains(request,tee) && !contains(request,0x1d93b99c));
                wd_track_pick(wd_kind_of(remove),trio);wd_offer_outer(wd_kind_of(remove));
                assert(g_wd_outer.count==1 && g_wd_outer.rows[0].extra.h==remaining);
                assert(g_wd_outer.selected(g_wear) && g_wd_outer.rows[0].depth==1);
                g_wear=trio;++g_wd_gen;wd_resume_outer();
                assert(g_wd_outer.count==2);
            }
            g_wear.kinds.erase(0);wd_resume_outer();
            assert(g_wd_outer.count==1&&g_wd_outer.rows[0].extra.h==0x1d93b99c);
            g_wear.kinds.erase(8);wd_resume_outer();assert(!g_wd_outer.count);
        }while(std::next_permutation(ids.begin(),ids.end()));
    }
    puts("PASS 18 dress, tee and jersey apply orders, native dress, save, restore and removal");
    for (int path=0;path<6;++path) {
        wd_copy_reset();g_sup={};g_tb={};g_wd_outer={};g_wd_fitting={};g_wear={};
        ++g_wd_gen;clear_outfit_pick();g_doll={};g_doll.h.lo=2;
        g_doll.who=g_cc_who=g_game_open_who=g_who_played=g_subj.real_who=PERSCHAR_LUCIA;
        g_subj.ptr=g_doll.ptr;g_subj.on=g_cc.open=mirrorNative=true;
        g_cc.page=P_WD-3;sex=1;g_stack_clothes=true;g_wear_cross=g_pe.on=false;
        const Item tee=wd_catalog_item(0xc2896a70u), dress=wd_catalog_item(0x2bccc7b5u);
        g_wear.kinds[0]={tee};g_wear.kinds[8]={dress};
        g_game_open_clothes=wardrobe_clothes();wd_plan_outer();
        worn={{g_cc_who,7},{0xb594d9a6,WD_BASE},{0xdd11a726,WD_BASE}};
        if(path!=5)for(int j=0;j<6;++j)worn.push_back({0xf0000000u+uint32_t(j),WD_BASE});
        if(path==2)worn.push_back(tee);
        if(path==3)g_wd_outer.rows[0].shown=g_doll.ptr;
        if(path==4)g_doll.veiled=true;
        g_wd_seen=worn;
        assert(wd_saved_only(0,tee)==(path<2));
        if(path>=2)continue;
        // Input receives the raw saved row. Publishing clears the visual badge separately.
        CcView page{0,{{A_WD_PIECE,int(wd_find(tee.h)-wd::PIECES),true}}};
        const auto saved=g_wear;
        assert(su_preview_click(page,0) && su_tryon_on());
        assert(wardrobe_edited(g_cc_who) && g_outfit_pick.current(g_cc_who));
        assert(g_outfit_pick.includes(0) && g_outfit_pick.includes(8) && !g_outfit_pick.includes(1));
        assert(contains(g_wear.kinds.at(0),tee.h) && g_wd_outer.includes(tee.h));
        assert(wd_set_same(saved,su_wear_for_file()));
        if(!path){
            su_prev_back("cancel saved retry");
            assert(!wardrobe_edited(g_cc_who) && wd_set_same(saved,g_wear));
        }else{
            assert(!su_preview_click(page,0)&&su_prev_press(page.rows[0]));
            assert(wardrobe_edited(g_cc_who) && !su_tryon_on());
            assert(contains(g_wear.kinds.at(0),tee.h) && contains(g_wear.kinds.at(8),dress.h));
            playerList=worn;
            worn=wd_merge(worn,g_wear);
            assert(contains(worn,dress.h) && !contains(worn,tee.h));
            g_wd_outer.rows[0].shown=g_doll.ptr;
            g_wd_copy_settled={g_cc_who,worn,g_wear,g_now};
            g_cc_opening_outfit.load=g_load_over_gen;
            g_cc_opening_outfit.actor=real_player_ptr();
            g_cc_opening_outfit.tracked=true;
            g_cc_opening_outfit.picks=saved.kinds;
            g_cc.open=false;
            wd_close_player(g_doll);
            assert(contains(g_wd_exact.items,dress.h) && !contains(g_wd_exact.items,tee.h));
            assert(g_wd_exact.before==playerList && !contains(playerList,dress.h));
            playerList.clear();
        }
    }
    puts("PASS saved pink shirt over dress, cancel, keep, native or attached shirt, loading and partial reads");
    assert(cases>=16);
    printf("PASS %u actual reported garment pairs, reversed, wrong actor, failure, timeout and close\n",cases);
}
int main(int argc,char**){
    assert(!g_stack_clothes && !g_solo_preview);
    if(argc==3){kept_hair();return 0;}
    g_stack_clothes=true; // Explicit opt-in for the layer replays.
    if(argc==2){shared_slot();return 0;}
    layered_picks();
    apply_layers();
    refused_close();
    stack_checks();
    g_solo_preview=true; // Exercise original hide-and-restore transitions in Solo mode.
    lucia_cosmetics();
    clothing_layers();
    separate_layers();
    panel::garment_clicks();
    dress_to_top();
    shirt_over_live_jacket();
    dyed_layers();
    preview_save_then_keep();
    panel::haircut_clicks();
    compound_dye();
    review_save_then_keep();
    salon_follow();
    barber_timer();
    close_readback();
    reopened_outfit();
    g_wd_kind_slots.assign(1,{});
    barber_readback(false);
    barber_readback(true);
    hair_history();
    primary_hair();
    kept_layers();
    shirt_history();
    shirt_history(true);
    cap_history();
    cap_history(true);
    wrist_history_during_preview();
    wrist_undo();
    kept_wrist_pair();
    wrist_default_retry();
    wrist_defaults();
    remove_watch_with_bracelet();
    wrist_after_shirt();
    later_wrist_choice();
    native_wrist();
    cross_wrist_edits();
    wrist_preview_after_removal();
    necklace_after_close();
    wardrobe_test();
    const Item shirt{0x250779e3,WD_BASE};
    g_wear.kinds[1]={shirt};
    const Outfit base={{33,7},shirt,{11,9}};
    for(int i=0;i<12;++i){
        worn=base;g_now+=5;garment::tick(true);assert(garment::pending());
        switch(i){
        case 0:++actor;break;
        case 1:++g_outfit_epoch;break;
        case 2:++g_story_dresses;break;
        case 3:++g_load_over_gen;break;
        case 4:++g_wd_gen;break;
        case 5:worn[0].v++;break;
        case 6:queue.pop_back();break;
        case 7:g_game_cut=true;break;
        case 8:g_subj.on=true;break;
        case 9:g_cc.open=true;break;
        case 10:g_now+=4;break;
        case 11:g_wd_keep.req.first++;break;
        }
        garment::tick(true);
        assert(!garment::pending() && applies==0);
        if(i==11)assert(g_wd_keep.st==1);
        else assert(g_wd_keep.st==0);
        g_wd_keep.drop();g_game_cut=g_cc.open=g_subj.on=false;garment::tick(false);
    }
    worn=base;g_now+=5;garment::tick(true);assert(garment::pending());
    garment::tick(true);assert(applies==1 && worn[1].v==0x4d27f6a9);
    for(int i=0;i<10;i++){g_now+=5;garment::tick(true);}
    assert(applies==1 && !garment::pending() && garment::state.settled);
    int cases=0;
    for(sex=1;sex<=2;++sex)for(int k=22;k<=25;k++){
        std::vector<Item> picks;
        for(const auto& p:wd::PIECES)if(p.cat==k&&wd_fits(p,sex))picks.push_back({p.h,WD_BASE});
        if(picks.size()<2)continue;
        const Item pick=picks[0],old=picks[1];
        for(int mode=0;mode<14;++mode){
            garment::tick(false);g_wear={};worn={{33,7},{11,9}};
            char line[90];snprintf(line,sizeof line,"wear %d %08x:%08x",k,pick.h,pick.v);
            assert(wd_read_line(line,g_wear));
            if(mode==1)worn.push_back(old);
            if(mode==2)g_wear.was[k]={pick};
            if(mode==3){g_wear.was[k]={old};worn.push_back(old);}
            if(mode==4)worn.push_back(pick);
            if(mode==5)g_wear.kinds[k].clear();
            if(mode==6)g_game_cut=true;
            if(mode>=10){
                g_wear.kinds[k].clear();g_wear.was[k]={old};worn.push_back(old);
                if(mode==11)worn.back().v++;
                if(mode==12)g_wear.kinds.erase(k);
                if(mode==13)worn.back()=pick;
            }
            g_now+=10;const auto start=applies;
            garment::tick(true);
            if(mode==7)++g_story_dresses;
            if(mode==8)++g_load_over_gen;
            if(mode==9)queue.pop_back();
            garment::tick(true);
            assert(applies==start+(mode==0||mode==3||mode==10));
            if(mode==0||mode==3)assert(worn==Outfit({{33,7},{11,9},pick}));
            if(mode==10)assert(worn==Outfit({{33,7},{11,9}}));
            g_game_cut=false; ++cases;
        }
    }
    assert(cases>=40);printf("PASS %d jewellery retention and cancellation cases\n",cases);
    // Replay a saved watch + two explicit removals from the same character file.
    // Keep unrelated watch slots and changes made after the save.
    for(int mode=0;mode<8;++mode){
        garment::tick(false); g_wear={}; sex=2;
        for(auto line:{"wear 22","wear 23 bd36eecf:44e21c90","wear 24","wear 25",
                       "wearwas 22 afd953d3:06ab1945","wearwas 23","wearwas 24 fe65abc4:44e21c90",
                       "wearbase 22 afd953d3:06ab1945 6b0c3d1a:44e21c90",
                       "wearbase 24 fe65abc4:44e21c90 95955ccb:44e21c90"})
            assert(wd_read_line(line,g_wear));
        const Item chain{0xafd953d3,0x06ab1945},bracelet{0xfe65abc4,WD_BASE};
        const Item otherWatch{0x0aad7ffb,WD_BASE},pick{0xbd36eecf,WD_BASE};
        worn={{33,7},chain,bracelet,otherWatch};
        if(mode&1)worn[1].v++;
        if(mode&2)worn[2]={0x95955ccb,WD_BASE};
        if(mode&4)worn.push_back({0x79eeebd3,WD_BASE});
        auto expected=worn;
        std::erase(expected,chain); std::erase(expected,bracelet);
        if(!(mode&4))expected.push_back(pick);
        auto before=applies;
        for(int j=0;j<8;j++){g_now+=1;garment::tick(true);}
        assert(worn==expected && applies==before+(mode!=7));
    }
    puts("PASS 8 saved jewellery combinations with independent watch slots");
    puts("PASS 12 cancellation paths, one same-shirt apply and no repeat");
    floating_hair();
    preview_restore();
    first_preview();
    dressed_preview();
    pending_real();
    quiet_change();
    hair_preview();
    switch_during_preview();
    pending_cap();
    tattoo_toggle();
    tattoo_removal();
    activity_fit();
    split_fittings();
    checked_fittings();
    look_over_one_piece();
    reselected_look_stays();
    live_one_piece();
    copy_over_one_piece();
    own_one_piece();
}
"""
with TemporaryDirectory() as d:
    exe=Path(d)/'garment'
    subprocess.run(['clang++','-std=c++20','-O2','-I',str(src),'-x','c++','-','-o',str(exe)],input=code.encode(),check=True)
    subprocess.run([str(exe)],check=True)
    subprocess.run([str(exe),'shared-slot'],check=True)
    subprocess.run([str(exe),'kept','row'],check=True)
