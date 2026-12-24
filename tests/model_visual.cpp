#include <cstdint>
#include <algorithm>
#include <array>
#include <cassert>
#include "core/wardrobe.hpp"
#include <cmath>
#include <vector>
#include <map>
#include <string>
#include <cstdio>
using namespace std;
struct H {int i=0;bool valid()const{return i>0;}};
struct Vec {float x=0,y=0,z=0;};
bool hold=false,linked=false,canAttach=true,childVis=true,mayHide=true,canQuery=true;
int releases=0,detaches=0,attachments=0;
bool borrowed=false;int alpha1=255,inventory=7,vehicle=0,driver=0,deleted=0,poses=0,storyMoves=0,reads=0;
bool alive=true,onscreen=true,world=true,own=true,dead=false,cut=false,swapNow=false,load=false,key=false,front=true,valid=true,ok=true,modelHere=true,visible=true;
struct Item {unsigned h,v;bool operator==(const Item&)const=default;};
unsigned importedKit=0xdf1798ee,WD_BASE=42;
std::vector<Item> current;
std::vector<Item> capture(H h){assert(h.i==2);if(current.size())return current;return {{ok?importedKit:1u,WD_BASE}};}
int g_story_key=0,CC_DOLL_MODEL=21,S_SKEL_UPDATE=1,S_BONE_ID_TO_IDX=2;
constexpr unsigned PERSCHAR_LUCIA=7,PERSCHAR_JASON=8;unsigned g_who_played=7;void reset_model_mesh(){}
struct {int editor_vk=116;}g_cfg;
bool cc_key(int,int&){return key;}
bool cc_key(int,int&,bool){return key;}
bool g_load_black=false,g_load_screen=false;
double g_now=1;
unsigned g_load_over_gen=0;
enum class BodySwap{Off,On};
struct {BodySwap st=BodySwap::Off;double quiet_until=0;} g_bs;
struct {bool on=false;}g_subj;struct{bool open=false;}g_cc;
struct {double until=0;unsigned load=0,who=0;int vk=0;}g_story_open;
struct O{H a;uintptr_t p;double d;unsigned k;int i;bool b;};
std::vector<O>g_bs_orphans;
uintptr_t marked=0;
map<uintptr_t,int>g_editor_peds;
bool gameFront(){return front;}
bool in_load(){return load;}
unsigned long long ms=12000;
unsigned long long GetTickCount64(){return ms;}
bool bs_same(H a,H b){return a.i==b.i;}
bool propHeld=false,propSeen=true,propLinked=true,propStale=false;
int propCalls=0,propShows=0;
bool bs_armed(H h){assert(h.i==1);return propHeld;}
bool exists(H h){return h.i==1?alive:h.i==2?modelHere:h.i==9||h.i==10;}
uintptr_t ped_ptr_by_handle(H h){return 10*h.i;}
bool gt_ped_live(uintptr_t p){return (p==10&&alive)||(p==20&&modelHere);}
H entity_guid(uintptr_t p){return H{int(p/10)};}
H real_player_ped(){return borrowed?H{2}:H{1};}
uintptr_t real_player_ptr(){return ped_ptr_by_handle(real_player_ped());}
int entity_model(H h){return h.i==2?CC_DOLL_MODEL:90;}
bool story_model(unsigned who,uintptr_t p){return who==g_who_played&&(who==7||who==8)&&p==10;}
int story_alpha(H h){assert(h.i==1);return alpha1;}
Vec coords_of(H){return Vec{1,2,3};}
bool site_ok(int){return true;}
bool bs_native_switching(){return swapNow;}
bool bs_ask(uint64_t){return cut;}
namespace bsn {enum{IS_PED_IN_ANY_VEHICLE=3,GET_VEHICLE_PED_IS_USING,GET_PED_IN_VEHICLE_SEAT,RESET_ENTITY_ALPHA,SET_ENTITY_COORDS_NO_OFFSET,IS_ENTITY_VISIBLE,IS_CUTSCENE_PLAYING,IS_ENTITY_DEAD,SET_ENTITY_VISIBLE};}
int bs_q(uint64_t what,H h){
 if(what==0x5C8A0210F5D85AB9ULL)return h.i==10;
 if(what==bsn::IS_ENTITY_VISIBLE&&h.i==10)return propSeen;
 if(what==bsn::IS_PED_IN_ANY_VEHICLE)return vehicle;
 if(what==bsn::IS_ENTITY_DEAD)return dead;
 if(what==bsn::IS_ENTITY_VISIBLE)return h.i==1?(visible&&!hold):childVis;
 assert(false);return -1;
}
namespace vise {using Vec3=Vec;
struct NativeCall{ H h{},first{};int v=0,res=0;vector<int> flags,ints;bool return_bool(){return res!=0;}
 void push_handle(H a){if(!h.i)first=a;h=a;}
 vector<uint64_t> args;
 void push_u64(uint64_t a){args.push_back(a);}
 void push_u32(uint32_t a){args.push_back(a);}
 void push_i32(int a){v=a;ints.push_back(a);}
 void push_vec3(Vec){}
 void push_bool(bool b){flags.push_back(b);}
 int return_i32(){return res;}
 H return_handle(){return H{res};}
 Vec return_vec3(){return Vec{};}
};}
namespace nat {enum {INSERT_OUTFIT_COLLECTION_ITEM=101,APPLY_INVENTORY_ITEM_TO_PED};}
vector<Item> queued;
bool refuse=false,stale=false,ready=true,full=true,applied=true;
int dresses=0,freed=0;
bool call(uint64_t op,vise::NativeCall& n){
 if(op==nat::INSERT_OUTFIT_COLLECTION_ITEM){
    assert(n.args[0]==333);
    if(unsigned(n.args[1])==118){queued.push_back({2001,7});queued.push_back({2002,8});}
    else queued.push_back({unsigned(n.args[1]),unsigned(n.args[1]>>32)});
    n.res=!refuse;return true;
 }
 if(op==nat::APPLY_INVENTORY_ITEM_TO_PED){
   assert(own&&n.h.i==2&&n.args[0]==111&&n.args[1]==222&&n.flags[0]==0&&!stale&&ready);
   ++dresses;if(applied)current=queued;n.res=applied;return true;
 }
 if(op==0x650F4A03C4C6F56CULL){assert(n.h.i==1&&!n.v);++propCalls;n.res=propStale&&propCalls%2==0?0:10;return true;}
 if(op==0x6B68FAC1EAB5C3ADULL&&n.first.i==10){assert(n.h.i==1);n.res=propLinked;return true;}
 if(op==bsn::SET_ENTITY_VISIBLE&&n.h.i==10){assert(hold&&propLinked&&n.flags[0]&&own);++propShows;propSeen=true;return true;}
 if(op==bsn::SET_ENTITY_VISIBLE){assert(own&&n.h.i==1&&n.flags.size()==1);if(!mayHide&&!n.flags[0])return false;hold=!n.flags[0];}
 else if(op==0x54F86920946442C7ULL){assert(own&&n.h.i==1&&n.first.i==2&&n.flags==vector<int>({0,0,0,1})&&n.ints==vector<int>({-1,2}));linked=canAttach;++attachments;}
 else if(op==0x6B68FAC1EAB5C3ADULL){assert(n.first.i==2&&n.h.i==1);n.res=linked;}
 else if(op==0x4071352C9B321629ULL){assert(own&&n.h.i==2);linked=false;++detaches;}
 else if(op==0x5C09919CEC2DCB5DULL){assert(n.h.i==1);n.res=inventory;reads++;}
 else if(op==bsn::GET_VEHICLE_PED_IS_USING){assert(n.h.i==1);n.res=9;}
 else if(op==bsn::GET_PED_IN_VEHICLE_SEAT){assert(n.h.i==9&&n.v==-1);n.res=driver;}
 else if(op==bsn::RESET_ENTITY_ALPHA){assert(n.h.i==1);alpha1=255;}
 else if(op==0xE2618458F20896D4ULL){assert(n.h.i==1);alpha1=n.v;}
 else if(op==bsn::SET_ENTITY_COORDS_NO_OFFSET||op==0x0121BBE16337CEB2ULL){assert(n.h.i==2);poses++;}
 else assert(op==0x3CD34B701F635079ULL&&n.h.i==1);
 return true;
}
bool bs_in_maker(uintptr_t,unsigned){return own;}
int reveals=0,linkedReveals=0;
void bs_vis(H h,bool show){assert(h.i==2);if(show){if(linked)++linkedReveals;else ++reveals;}}
void bs_col(H h,bool v){assert(h.i==2&&!v);}
void bs_maker_note(uintptr_t,unsigned){}
bool delete_ped_checked(H& h){assert(h.i==2&&!borrowed);deleted++;return true;}
void logf(const char*,...){}
std::string st_hook_install(){return "";}
void st_hook_attach(){}
namespace nat{enum{FREEZE_ENTITY_POSITION};}
void ent_call(int,H h,int){assert(own&&h.i==2);}
unsigned bs_lists_of(H h,unsigned k){assert(k==3&&h.i==1);return hold?15:7;}
int bs_untake(H h,unsigned k,uint8_t keep){assert(h.i==1&&k==3&&keep==247);hold=false;++releases;return 1;}
uintptr_t vis_part(uintptr_t s){return s==10&&canQuery?1:0;}
namespace model_pose{ struct Counter {unsigned x=0;unsigned load(){return x;}void operator=(unsigned a){x=a;}}count,faults,captures,repeats,fallbacks,interpolated;
 void stop(){}bool sample(uintptr_t a,uintptr_t b){assert(a==10&&b==20);return valid;} }
namespace outfits{bool tick(uint64_t);bool matches(const vector<Item>&);void clear();}
#include "characters/model_view.inc"
#include "model_outfit_fixture.hpp"
#include "characters/model_outfit.inc"

int main(){
 using namespace visual;
 auto start=[](){marked=20;g_editor_peds[20]=0;
    assert(begin({1},{2},20,8,3));assert(live());
    uintptr_t actor=0; // delivery clears the module's transient pointer
    if(marked&&!actor){g_editor_peds.erase(marked);marked=0;}
    assert(g_editor_peds.count(20)==1&&marked==0);assert(alpha1==255);model_pose::count=4;ms+=12;assert(tick());assert(hold&&alpha1==255);};
 auto end=[](){assert(!live()&&!hold&&alpha1==255&&real_player_ptr()==10&&inventory==7&&!g_editor_peds.count(20));};
 assert(!begin({1},{1},10,8,3));
 assert(!begin({1},{2},10,8,3));
 valid=false;assert(begin({1},{2},20,8,3));assert(alpha1==255);ms+=2100;tick();end();assert(deleted==1);valid=true;
 start();
 auto sample=[](){ms+=130;model_pose::count=model_pose::count.load()+1;assert(tick()&&live()&&hold);};
 propHeld=true;sample();assert(propShows==0);
 propSeen=false;propLinked=false;sample();assert(propShows==0);
 propLinked=true;vehicle=1;sample();assert(propShows==0);vehicle=0;
 propCalls=0;propStale=true;sample();assert(!propShows);propStale=false;
 sample();assert(propShows==1&&propSeen);sample();assert(propShows==1);
 propSeen=false;sample();propSeen=false;sample();assert(propShows==2);
 propHeld=false;
 int before=poses;assert(linked);for(int i=0;i<18000;i++){
   ms+=20;model_pose::count=5+i;vehicle=(i/80)%2;driver=vehicle?1:0;
   assert(tick()&&live()&&hold&&alpha1==255&&seat({1})==vehicle&&inventory==7);
 }
 assert(poses==before);driver=3;vehicle=1;assert(seat({1})==2);vehicle=0;
 key=true;ms+=30;tick();key=false;end();assert(deleted==2&&g_story_open.who==PERSCHAR_LUCIA);
 g_who_played=PERSCHAR_JASON;start();key=true;ms+=30;tick();key=false;end();assert(g_story_open.who==PERSCHAR_JASON);
 g_who_played=9;assert(!begin({1},{2},20,8,3));g_who_played=7;
 start();dead=true;tick();dead=false;end();
 start();swapNow=true;tick();swapNow=false;end();
 start();cut=true;tick();cut=false;end();
 start();g_load_black=true;ms+=500;tick();g_load_black=false;g_load_over_gen++;tick();end();
 start();ok=false;ms+=900;tick();ok=true;end();
 start();own=false;ms+=3200;tick();own=true;end();assert(g_bs_orphans.size()==1);
 start();ms+=2100;tick();end();
 start();alpha1=120;leave("external visibility");assert(alpha1==120);alpha1=255;end();
 start();front=false;ms+=2700;assert(tick()&&live());front=true;ms+=5000;assert(tick()&&live());leave("shutdown");end();assert(deleted==11);
 start();g_editor_peds.erase(20);ms+=800;tick();end();assert(deleted==12);
 assert(releases==1);
 start();linked=false;ms+=800;tick();assert(live()&&!view.linked);leave("detach");end();
 canAttach=false;start();assert(!linked&&live());ms+=100;before=poses;tick();assert(poses>before);leave("no attach");end();canAttach=true;
 start();own=false;key=true;tick();key=false;own=true;end();assert(releases==2);
 start();key=true;ms+=16;tick(true);key=false;assert(live()&&hold);leave("studio test");end();
 start();childVis=false;ms+=800;tick();assert(live()&&linked&&linkedReveals==1);
 childVis=true;before=poses;ms+=52;tick();assert(live()&&linked&&poses==before);leave("kept link");end();
 start();childVis=false;ms+=800;tick();assert(linked&&linkedReveals==2);
 ms+=52;tick();assert(live()&&!linked&&reveals==1);
 ms+=32;childVis=true;tick();assert(live()&&hold&&reveals==1);leave("resumed");end();
 start();childVis=false;ms+=800;tick();ms+=52;tick();assert(live()&&reveals==2);
 ms+=350;tick();childVis=true;end();
 start();childVis=false;ok=false;ms+=800;tick();ok=childVis=true;end();assert(reveals==2);
 start();hold=false;ms+=800;tick();end();
 mayHide=false;assert(begin({1},{2},20,8,3));model_pose::count=3;ms+=100;tick();end();mayHide=true;
 canQuery=false;assert(begin({1},{2},20,8,3));model_pose::count=3;ms+=100;tick();end();canQuery=true;
 assert(begin({1},{2},20,8,3));hold=true;model_pose::count=3;ms+=100;tick();assert(!live()&&hold);hold=false;end();
 propHeld=true;propSeen=false;start();sample();assert(propShows==2);leave("pre-existing hide");end();
 propHeld=false;start();
 {
    using namespace outfits;
    string msg;int sel=0;
    auto press=[&](int action,int arg=0){assert(act(action,arg,msg,sel));};
    auto wear=[&](int k,int arg){press(Browse,k);press(Try,arg);assert(busy());sample();sample();sample();};
    CcView viewBefore;rows(viewBefore);assert(viewBefore.n>0);
    press(Browse,0);assert(camera==1&&state.catalog.size()==19);press(More,16);assert(state.offset==16);
    press(Source,2);assert(state.catalog.size()==1&&state.catalog[0].item.h==201);
    press(Source,1);assert(state.catalog.size()==18);
    press(Variants,5);assert(state.catalog.size()==2&&label(state.catalog[0],true)=="Jacket");
    assert(label(state.catalog[1],false)=="Green"&&family(105)!=family(107));press(Back);press(Variants,0);
    assert(state.catalog.size()==2&&state.catalog[1].item.v==88);
    press(Back);assert(state.catalog.size()==18);
    press(Browse,17);assert(camera==0);remember(2);press(Browse,0);assert(camera==1);
    press(Browse,17);assert(camera==2);press(Browse,0);press(More,16);
    CcView viewAfter;rows(viewAfter);assert(viewAfter.n>3);
    press(Browse,31);assert(state.catalog.empty());
    wear(0,0);assert(dresses==1&&matches(current)&&state.current.size()==1);
    wear(1,20);assert(state.current.size()==2&&current.back().h==120);
    wear(17,21);assert(state.current.size()==3&&dresses==3);
    std::reverse(current.begin(),current.end());sample();assert(matches(current));
    wear(1,20);assert(state.current.size()==2&&current.back().h==121);
    auto before=current;
    refuse=true;wear(1,20);refuse=false;
    full=false;wear(0,1);full=true;
    stale=true;wear(0,2);stale=false;
    assert(current==before&&dresses==4&&!busy());
    press(Browse,0);press(Try,1);sample();g_bs_sv=true;sample();g_bs_sv=false;
    assert(current==before&&!busy()&&dresses==4);
    ready=false;press(Try,1);sample();sample();assert(busy());
    state.expires=ms;sample();ready=true;assert(!busy()&&current==before);
    applied=false;wear(0,0);applied=true;assert(!busy()&&current==before);
    press(RemoveAll);sample();sample();sample();assert(current.size()==1&&matches(current));
    press(Try,0);sample();int releasesBefore=freed;leave("switch");end();
    assert(!busy()&&state.current.empty()&&freed==releasesBefore+1);
    current.clear();start();press(Browse,0);press(Variants,0);press(Try,WD_XARG);
    sample();sample();sample();assert(!busy()&&current.back().v==88);
    press(RemoveAll);sample();sample();sample();assert(current.size()==1);
    assert(!state.stack);
    press(Stack);
    for(bool reverse:{false,true}){
        wear(reverse?4:1,reverse?22:20);wear(reverse?1:4,reverse?20:22);
        assert(state.current.size()==2&&current.size()==3&&matches(current));
        wear(4,22);assert(state.current.size()==1&&current.size()==2&&current.back().h==120);
        wear(1,20);assert(state.current.empty()&&current.size()==1);
    }
    assert(state.stack);
    for(bool layered:{true,false}){
        assert(state.stack==layered);
        wear(0,0);wear(0,1);assert(state.current.size()==1&&current.back().h==101);
        wear(1,20);wear(0,0);assert(state.current.size()==2&&current.back().h==100);
        wear(0,0);assert(state.current.size()==1&&current.back().h==120);
        wear(1,20);assert(state.current.empty());press(Stack);
    }
    puts("PASS imported outfit shares a slot across shirt and jacket, either order, independent removal");
    g_wd_kits[18].items={2001,2002};wear(0,18);assert(current.size()==3&&matches(current));
    auto good=current;current.back().v++;assert(!matches(current));current=good;
    press(RemoveAll);sample();sample();sample();
    g_wd_kits[18].items={2001};wear(0,18);assert(current.size()==1&&!busy());
    press(Browse,0);model_mesh::tex=0;
    auto prior=dresses;wear(0,0);assert(prior==dresses&&!busy());
    model_mesh::tex=5;press(Try,0);sample();sample();
    assert(state.phase==Confirm);model_mesh::tex=8;sample();assert(busy());
    state.expires=ms;ms+=130;tick();end();assert(!busy());current.clear();
    printf("PASS wardrobe preview, accessory stacking, category conflicts, stale, save, timeout, decline, removal and switch.\n");
 }
 printf("PASS held object visibility, stale handles, detached, pre-hidden and vehicle exclusions.\n");
 printf("PASS 18000 simulated ticks, signed driver seat -1, passenger, original inventory, F5, loss of model or pose, shutdown and ownership changes. %d inventory reads, %d model transform operations.\n",reads,poses);
}
