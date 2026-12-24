// Synthetic game calls. Run the production F5 row, event checks and native save logic.
#include <algorithm>
#include <bit>
#include "core/view.hpp"
#include <array>
#include <cassert>
#include <cstdint>
#include <vector>
#include <map>
#include <unordered_set>
#include <string>
#include <cstdio>
#include <utility>
using namespace std;
struct Item{uint32_t h,v;bool operator==(const Item&) const=default;};
using List=vector<Item>;
constexpr uint32_t PERSCHAR_JASON=0x072b3ff4,PERSCHAR_LUCIA=0xd058819f,GT_MAX=255;
struct View {int page=1;bool open=true,cmp=false;} g_cc;
constexpr int P_OUTFITS=1;
void cc_row(CcView& v,int kind,string text,int act=0,int arg=0,string value={}){
    auto& r=v.rows.emplace_back();r.kind=kind;r.act=act;r.arg=arg;r.text=text;r.value=value;
}
struct CcDoll {enum {On=1};int st=On,mir=0;uintptr_t ptr=44;bool want=true;uint32_t want_who=1;bool veiled=false;int h=8;}g_doll;
struct {bool cross=false;uint32_t real_who=0,who=0;} g_subj;
struct {bool on=false;}g_pe;
uint32_t g_cc_who=0,g_who_played=0,g_wd_gen=1,g_wd_copy_gen=1,g_load_over_gen=1;
bool g_wear_cross=false,g_bs_on=false,g_npc_browse=false,g_load_now=false,g_load_screen=false,g_game_cut=false,g_lab_model=false,g_story_manual=false,g_wd_bake_saved=false,g_wd_copy_check=false,g_wd_slots_done=true,g_pool_ok=true;
vector<int> g_wd_kind_slots={1};
struct {int st=0;}g_wd_copy;
bool wd_copy_asking(){return g_wd_copy.st==1;}
bool wd_awaiting_read(){return g_wd_copy_check;}
bool importedBody=false,g_solo_preview=false,originalDue=false;
bool orig_due_for(uint32_t){return originalDue;}
struct {bool armed=false;bool busy(){return armed;}} importSwitch;
struct {int count=0;} g_wd_outer;
namespace garment_visual {bool pendingLayer=false;bool active(){return pendingLayer;}}
struct {uint32_t who=0;List items;int set=1;} g_wd_copy_settled;
double g_now=10;
string g_cc_note;
bool g_gt_test=false,g_hl_transition=false;
bool wd_played_copy(CcDoll& d){return d.ptr!=0 && !g_pe.on;}
struct {bool fitting=false;bool current(){return fitting;}}g_wd_fitting;
int wd_body_sex();
int wd_clothing_body(){return wd_body_sex();}
namespace vise {struct NativeCall{uint32_t params[3]{},cnt=0;uint64_t result=0;void push_u32(uint32_t v){assert(cnt<3);params[cnt++]=v;}void push_handle(int h){push_u32(h);}uint64_t return_u64(){return result;}bool return_bool(){return result!=0;}};}
namespace bsn {constexpr uint64_t IS_SAVE_IN_PROGRESS=1,IS_AUTOSAVE_QUEUED=2;}
namespace zt {constexpr int CHILD_ITEMS=1;}
namespace story_body {uint32_t place(uint32_t x){return x;}bool essential(uint32_t x){return x==43;}}
namespace gtaward {constexpr int Check=921,Confirm=922;}
struct Me {bool valid()const{return true;}};
Me real_player_ped(){return {};}
uintptr_t real=7;
uintptr_t real_player_ptr(){return real;}
bool exists(Me){return true;}
bool exists(int){return true;}
bool bs_same(Me,int){return false;}
bool story_model(uint32_t,uintptr_t){return true;}
bool subj_body_ready(){return true;}bool ol_busy(){return false;}bool full_pending(uint32_t){return false;}
bool shower_active(uint32_t){return false;}bool wd_kits_ready(){return true;}
bool story_saving(){return false;}bool su_tryon_on(){return false;}bool bs_game_switching(){return false;}
uint32_t played_character(){return g_who_played;}
int wd_cur(){return 1;}bool wd_set_same(int a,int b){return a==b;}
bool wd_previous_preview(const auto&,const List&){return false;}
bool wd_exact_same(const List& a,const List& b){return is_permutation(a.begin(),a.end(),b.begin(),b.end());}
bool gt_preview_piece(Item i){return i.h<100;}
bool gt_same_clothes(List a,List b){
    erase_if(a,[](auto i){return !gt_preview_piece(i);});erase_if(b,[](auto i){return !gt_preview_piece(i);});return wd_exact_same(a,b);
}
struct Piece{uint32_t h;int cat;};
const Piece* wd_piece_of_item(uint32_t x){static Piece p;p={x,x==44?38:2};return x==45?nullptr:&p;}
bool wd_fits(Piece p,int){return p.h!=46;}int wd_body_sex(){return g_cc_who==PERSCHAR_JASON?2:1;}
bool wd_usable(Piece p){return p.h!=47;}List wd_places(uint32_t h){return h==48?List{}:List{{h,1}};}
bool in(int,uint32_t h){return h==42;}bool coll_valid(uint32_t id){return (id&65535)!=65535;}
List visible,scratch;
const List clothes={{12,22},{14,66},{3,4}};
List capture(int){return visible;}
bool call(uint64_t,vise::NativeCall&);void logf(const char*,...){}
List coll_items(uint32_t,bool*);
uint32_t orig_active_key(uint32_t);
struct OrigCollection{uint32_t id=77;bool build(const List&);};
#include "wardrobesave.inc"
using namespace gtaward;
array<Slot,10> book;
map<uint32_t,List> stored;
int reads=0,writes=0,failWrite=0,failRead=0,readRounds=0,busyAt=0,slotBecameBusy=0;
uint32_t activeKey=0x9d26590d,otherKey=0xebb951c3,badHandle=0;
bool refuse=false,crossed=false,badStage=false;
List staged;
uint32_t orig_active_key(uint32_t){return activeKey;}
bool OrigCollection::build(const List& items){staged=items;return !badStage;}
List coll_items(uint32_t id,bool* ok){
    *ok=id!=badHandle;
    if(id==77)return scratch;
    if(id==32)return {{23,66}};
    assert(stored.count(id));return stored.at(id);
}
int at(uint32_t k){for(int i=0;i<10;i++)if(keys[i]==k)return i;return -1;}
bool call(uint64_t fn,vise::NativeCall& nc){
    const auto who=nc.params[0],key=nc.params[1],third=nc.params[2];
    if(fn==1||fn==2){
        if(fn==1)++readRounds;
        nc.result=(busyAt==readRounds || refuse);
        return true;
    }
    if(fn==0x01905ce10f8f2159ULL){assert(who==8&&key==77);nc.result=1;return true;}
    assert(who==g_cc_who && who==g_who_played);
    if(nc.cnt==2){
        if(++reads==failRead)return false;
        if(fn==0x191bf9a5317725a0ULL){nc.result=key?otherKey:activeKey;return true;}
        if(key==activeKey&&fn==0x0e21c2761d0fb0ebULL){nc.result=32;return true;}
        const int i=at(key);assert(i>=0);
        if(slotBecameBusy==readRounds&&i==0)book[0].label=title;
        auto& s=book[i];
        switch(fn){
        case 0x0e21c2761d0fb0ebULL:nc.result=s.handle;break;
        case 0xd8fb6fbc27a4da76ULL:nc.result=s.label;break;
        case 0x0acc0aa2a49b0abfULL:nc.result=s.number;break;
        default:assert(false);
        }
        return true;
    }
    assert(nc.cnt==3);
    ++writes;if(writes==failWrite)return false;
    if(fn==0xfe3b247c095de5e5ULL){
        const int i=at(third);assert(i>=0&&key==77&&book[i].empty()&&third!=activeKey&&third!=otherKey);
        book[i].handle=200+i;book[i].items=staged;stored[200+i]=staged;
        assert(staged==clothes);nc.result=1;
        if(crossed)++g_wd_gen;
        return true;
    }
    const int i=at(key);assert(i>=0&&book[i].items==clothes);
    if(fn==0x5dea1f1a979de4fbULL){book[i].number=third;return true;}
    if(fn==0xf33e27c8d1f03dc0ULL){book[i].label=third;return true;}
    assert(false);return false;
}
void reset(uint32_t who=PERSCHAR_LUCIA){
    book={};stored.clear();pending={};uncertain=false;g_now=100;g_cc_note.clear();
    activeKey=0x9d26590d;otherKey=0xebb951c3;real=7;
    g_cc_who=g_who_played=g_doll.want_who=g_subj.real_who=g_subj.who=g_wd_copy_settled.who=who;
    g_wd_gen=g_wd_copy_gen=1;g_load_over_gen=42;g_doll.ptr=44;
    reads=writes=failWrite=failRead=badHandle=readRounds=busyAt=slotBecameBusy=0;
    refuse=crossed=badStage=g_pe.on=g_bs_on=g_game_cut=g_load_now=g_load_screen=g_wear_cross=g_gt_test=g_wd_copy_check=false;
    importedBody=importSwitch.armed=g_solo_preview=garment_visual::pendingLayer=originalDue=false;
    g_wd_outer.count=g_wd_copy.st=0;
    visible=clothes;visible.push_back({222,4});g_wd_copy_settled.items=scratch=visible;
}
int arm(){press(Check,0);assert(pending.id>0&&!writes);g_now+=.55;return pending.id;}
void confirm(int id){press(Confirm,id);}
int main(){
    for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA}){
        reset(who);CcView v;v.tab=P_OUTFITS;v.who=who==PERSCHAR_JASON?2:1;row(v);
        assert(v.rows.at(1).act==Check && !reads && !writes);
        editor_input::Event checkClick{editor_input::Press,1};
        assert(checkClick.bind(v)&&checkClick.matches_row(v));
        int id=arm();CcView next;next.tab=v.tab;next.who=v.who;row(next);
        assert(next.rows.at(1).act==Confirm && !checkClick.matches_row(next));
        editor_input::Event saveClick{editor_input::Press,1};
        assert(saveClick.bind(next)&&saveClick.matches_row(next)&&!saveClick.matches_row(v));
        auto stale=next;stale.rows.at(1).arg++;
        assert(!saveClick.matches_row(stale));
        stale=next;stale.who=3-v.who;assert(!saveClick.matches_row(stale));
        stale=next;stale.view_session++;assert(!saveClick.matches_row(stale));
        reverse(scratch.begin(),scratch.end());confirm(id);assert(writes==3 && !uncertain);confirm(id);assert(writes==3);
        g_cc.open=false;row(v);g_cc.open=true;row(v);Book reopened;assert(collect(reopened)&&pick(reopened).duplicate);
        press(Check,0);assert(!pending.id && writes==3);
        reset(who);id=arm();g_cc.open=false;row(v);g_cc.open=true;confirm(id);assert(!writes);
        reset(who);id=arm();g_now-=.45;confirm(id);assert(!writes);g_now+=.5;confirm(id);confirm(id);assert(writes==3);
        reset(who);id=arm();scratch[0].v++;visible=g_wd_copy_settled.items=scratch;confirm(id);assert(!writes);
        reset(who);id=arm();g_doll.mir=1;confirm(id);assert(!writes);g_doll.mir=0;
        reset(who);id=arm();g_wd_fitting.fitting=true;confirm(id);assert(!writes);g_wd_fitting.fitting=false;
        reset(who);id=arm();book[0].handle=78;stored[78]=clothes;confirm(id);assert(!writes);
    }
    puts("PASS both owners, rows, harmless permutation, reopen, double click, lost focus, variant drift, fitting, busy and occupied.");
    for(int i=104;i<=202;++i){
        reset();failRead=i;confirm(arm());assert(uncertain && writes>0);auto n=writes;press(Check,0);assert(n==writes && !pending.id);
    }
    puts("PASS 99 interrupted readback cases, no automatic retry.");
    int checks=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(int mask=0;mask<1024;++mask){
        reset(who);
        for(int i=0;i<10;++i)if(mask&(1<<i)){
            auto& s=book[i];s.label=title;s.number=i;s.handle=100+i;s.items={{50u+unsigned(i),3}};stored[s.handle]=s.items;
        }
        auto before=book;
        if(mask==1023){press(Check,0);assert(!pending.id&&!writes);}
        else{
            const auto n=arm();confirm(n);assert(!uncertain&&writes==3);
            const int chosen=std::countr_zero(unsigned(~mask));
            for(int i=0;i<10;++i)if(i!=chosen)assert(book[i]==before[i]);
            assert(book[chosen].label==title&&book[chosen].number==uint32_t(chosen)&&book[chosen].items==clothes);
            confirm(n);assert(writes==3);
            CcView view;g_cc.open=false;row(view);g_cc.open=true;row(view);
            Book reopened;assert(collect(reopened)&&pick(reopened).duplicate);
            assert(reopened.slots[chosen]==book[chosen] && !pending.id && writes==3);

            press(Check,0);assert(!pending.id&&writes==3);
        }++checks;
    }
    printf("%d masks on both protagonists. All non-targets unchanged, duplicates and full wardrobes refused. 2046 successful readbacks and reopens, repeated confirm ignored.\n",checks);
    for(int i=1;i<=103;++i){reset();failRead=i;press(Check,0);g_now+=.6;confirm(pending.id);assert(!writes);}
    for(int i=1;i<=8;++i){reset();busyAt=i;press(Check,0);g_now+=.6;confirm(pending.id);assert(!writes);}
    for(int i=0;i<30;++i){
        reset();int n=arm();
        switch(i){
        case 0:g_wd_gen++;break;case 1:g_load_over_gen++;break;case 2:g_doll.ptr++;break;case 3:real++;break;
        case 4:book[0].label=title;break;case 5:book[9].number=2;break;case 6:scratch.pop_back();scratch.pop_back();break;
        case 7:g_pe.on=true;break;case 8:g_game_cut=true;break;case 9:g_load_now=true;break;case 10:refuse=true;break;
        case 11:badStage=true;break;case 12:g_gt_test=true;break;case 13:g_wear_cross=true;break;
        case 14:g_now+=6;break;case 15:g_now-=.3;break;case 16:g_bs_on=true;break;case 17:n++;break;
        case 18:g_wd_copy_check=true;break;case 19:otherKey=keys[0];break;case 20:slotBecameBusy=5;break;
        case 21:activeKey=keys[0];break;case 22:badHandle=77;break;
        case 23:importedBody=true;break;case 24:importSwitch.armed=true;break;
        case 25:g_wd_outer.count=1;break;case 26:garment_visual::pendingLayer=true;break;
        case 27:g_solo_preview=true;break;case 28:originalDue=true;break;case 29:g_wd_copy.st=1;break;
        }
        confirm(n);assert(!writes);
    }
    for(unsigned id:{42,43,44,45,46,47,48,12}){
        reset();visible.push_back({id,4});scratch=g_wd_copy_settled.items=visible;press(Check,0);assert(!pending.id&&!writes);
    }
    for(int i=1;i<=4;++i){reset();int n=arm();if(i<4)failWrite=i;else crossed=true;confirm(n);int saved=writes;assert(uncertain);press(Check,0);assert(writes==saved&&!pending.id);}
    reset();book[0].label=title;book[1].number=2;otherKey=keys[2];book[3].handle=book[4].handle=78;stored[78]={};
    confirm(arm());assert(book[5].items==clothes && book[5].number==1);
    puts("103 read failures, 8 save races, 30 stale or unsafe contexts, 8 invalid lists, 4 ambiguous writes, active and aliased slots passed.");
}
