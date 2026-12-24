// Native calls in the F5 motion preview must always target the editor copy, and the legs decide whether it goes on (#87).
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_set>
namespace vise {
using NativeHandle=uintptr_t;
struct NativeCall {
    uintptr_t handle=0;
    float speed=0;
    void push_handle(uintptr_t h){handle=h;}
    void push_f32(float x){speed=x;}
    float return_f32(){return speed;}
};
}
struct CcView{};
struct {bool open=true,cmp=false;int page=1;} g_cc;
struct {bool walk_style=true,walk_motion=true,walk_preview=true;} g_cfg;
struct {uintptr_t ptr=2,h=2;int mir=0;} g_doll;
struct {uintptr_t ptr=2;bool cross=false,tick=true;} g_subj;
std::unordered_set<uintptr_t> g_editor_peds{2};
std::string g_cc_note,g_walk_pick="style";
double g_now=1;
uint32_t g_load_over_gen=1, arch=47, style=91;
uintptr_t player=1;
bool g_npc_browse=false,g_game_cut=false,loading=false;
float ratio=0;
bool same_h(uintptr_t a,uintptr_t b){return a==b;}
bool in_load(){return loading;}
bool exists(uintptr_t h){return h!=0;}
uintptr_t real_player_ptr(){return player;}
uintptr_t real_player_ped(){return player;}
uintptr_t entity_guid(uintptr_t h){return h;}
uintptr_t ped_ptr_by_handle(uintptr_t h){return h;}
uintptr_t cc_pose_target(){return g_doll.ptr;}
std::string said;
void logf(const char* f,...){
    char b[512];va_list a;va_start(a,f);std::vsnprintf(b,sizeof b,f,a);va_end(a);
    said+=b;said+='\n';
}
// the model's feet: 0 cannot be read, 1 it stands (and is turned and carried about), 2 it walks on the spot
int feet=0;
int S_BONE_ID_TO_IDX=0,S_SKEL_WORLD_POS=1;
struct StSkel{uintptr_t obj=0;};
struct StV4{float x=0,y=0,z=0,w=0;};
bool site_ok(int){return true;}
bool st_open(uintptr_t h,StSkel& s){assert(h==2 && player!=2);s.obj=5;return feet!=0;}
uint32_t st_bone_id(const char* n){return n[5]=='l'?0u:1u;}
int un_bone_idx(uintptr_t o,uint32_t id){assert(o==5);return int(id);}
bool st_world_pos(uintptr_t o,int b,StV4& p){
    assert(o==5);
    const float side=b?.09f:-.09f,sway=.004f*std::sin(float(g_now)*3.f);
    const float step=feet==2?(b?.32f:-.32f)*std::sin(float(g_now)*5.7f):0.f,turn=float(g_now)*.8f;
    p.x=100.f+float(g_now)*.2f+(side+sway)*std::cos(turn)-step*std::sin(turn);
    p.y=-40.f+(side+sway)*std::sin(turn)+step*std::cos(turn);p.z=7.f;
    return true;
}
int cc_q(uint64_t,uintptr_t h){assert(h==2);return 1;}
float told=-1;  // what the game reports; below 0: the pace that was asked for
void cc_row(CcView&,int,const char*,int,int,int){}
int cc_flags(int,int){return 0;}
bool rd(uintptr_t addr,uint32_t& x){assert(addr==17);x=arch;return true;}
namespace editor_pose {std::atomic_uint active; void stop(){active=0;}}
namespace walk {
struct Pick {int kind=1;uint32_t loco=23,model=1,style=78;};
constexpr uint32_t UNREAD=~0u,LOCO_WANT=1,LOCO_REPICK=2;
bool here(){return true;}
Pick pick(){return {};}
uint32_t field_of(uintptr_t h){assert(h==2);return style;}
void set_style(uintptr_t h,uint32_t x){assert(h==2 && player!=2);style=x;}
void clear_style(uintptr_t h){set_style(h,0);}
bool in_table(uint32_t){return true;}
uintptr_t loco_part(uintptr_t h){assert(h==2);return 16;}
bool loco_by_hash(uint32_t x){return x==23;}
uint32_t loco_of_model(uint32_t){return 23;}
bool put_guarded(uintptr_t a,uint32_t x,int n){assert(a==17 && n==4 && player!=2);arch=x;return true;}
}
bool call(uint64_t,vise::NativeCall&);
#include "animation_preview.inc"
bool call(uint64_t hash,vise::NativeCall& n){
    assert(n.handle==2 && player!=2);
    if(hash==motion_preview::blend)ratio=n.speed;
    else if(hash==motion_preview::clearBlend)ratio=0;
    else {assert(hash==motion_preview::readBlend);n.speed=told<0?ratio:told;}
    return true;
}
// one press of Walk or Run: how long it went on
double press(int mode,bool by_legs,float says,int f){
    using namespace motion_preview;
    g_cfg.walk_preview=by_legs;told=says;feet=f;said.clear();
    g_cc.open=true;g_cc.cmp=false;g_game_cut=false;
    const double t0=g_now;
    start(mode);assert(live.mode==mode);
    for(int i=1;i<500 && live.mode;++i){g_now=t0+i*.02;tick();assert(!live.mode || ratio==mode);}
    assert(!live.mode && !ratio && arch==47 && style==91);
    return g_now-t0;
}
bool near_to(double a,double b){return std::fabs(a-b)<.05;}
int wrong=0;
void check(bool ok,const char* what){
    if(!ok){++wrong;std::printf("  WRONG %s (note: %s)\n%s",what,g_cc_note.c_str(),said.c_str());}
}
void legs(){
    const std::string still="The preview model stayed still.";
    auto has=[](const char* t){return said.find(t)!=std::string::npos;};
    for(int m=1;m<3;++m){
        // the reported case: the game says 0.00 while the model is held in its place
        check(near_to(press(m,true,0.f,2),6.) && g_cc_note!=still,"the legs move: the preview goes on although the game reports 0");
        check(has("the legs move (") && has("held in place 1)\n") && !has("ended"),"the legs move: said so");
        check(near_to(press(m,true,0.f,1),2.) && g_cc_note==still,"the legs do not move: ended after two seconds");
        check(has("do not move (the feet's distance changed by 0.0") && has("game reported 0.00, held in place 1) - ended"),"the legs do not move: said so");
        check(near_to(press(m,true,1.f,1),2.) && g_cc_note==still,"turned and carried about is not walking, whatever the game reports");
        check(near_to(press(m,true,0.f,0),2.) && g_cc_note==still && has("could not be read"),"no feet to read and no speed: ended");
        check(near_to(press(m,true,1.f,0),6.) && g_cc_note!=still,"no feet to read: the reported speed decides");
        // walk_preview=0: as 0.42.1
        check(near_to(press(m,false,0.f,2),.36) && g_cc_note==still && !has("legs"),"switch off: ended at once when the game reports 0");
        check(near_to(press(m,false,1.f,1),6.) && g_cc_note!=still && !has("legs"),"switch off: goes on when the game reports a speed");
    }
    g_cfg.walk_preview=true;told=-1;feet=0;
}
int main(){
    using namespace motion_preview;
    legs();
    if(wrong){std::printf("FAIL %d wrong\n",wrong);return 1;}
    for(int i=0;i<120;i++){
        g_cc.open=true;g_cc.cmp=false;g_game_cut=false;editor_pose::active=1;
        int m=1+i%2;start(m);tick();
        assert(!editor_pose::active && ratio==m && arch==23 && style==78);
        g_now+=.4;tick();assert(live.checked);
        switch(i%6){
        case 0:start(0);break;
        case 1:g_cc.page++;break;
        case 2:g_game_cut=true;break;
        case 3:g_cc.open=false;break;
        case 4:g_cc.cmp=true;break;
        case 5:g_now+=6.;break;
        }
        tick();assert(!live.mode && !ratio && arch==47 && style==91);
    }
    player=2;start(2);assert(!live.mode);
    player=1;start(1);arch=111;style=222;stop();
    assert(arch==111 && style==222);
    g_editor_peds.clear();start(1);assert(!live.mode);
    puts("PASS walk and run, 120 starts and exits, player and ownership guards, external changes preserved");
    puts("PASS #87: the model's legs decide whether the preview goes on; walk_preview=0 as in 0.42.1");
}
