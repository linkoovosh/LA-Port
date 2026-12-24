"""Native-free bed replay for both protagonists, including the companion."""
from pathlib import Path
import subprocess,tempfile
src=Path(__file__).resolve().parents[1]/'source/src'
gate=(src/'dressgate.inc').read_text()
code=r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <set>
#include <map>
#include <atomic>
#include "zrox_tables.hpp"
constexpr uint32_t PERSCHAR_LUCIA=0xd058819f,PERSCHAR_JASON=0x072b3ff4;
struct Item{uint32_t h,v;bool operator==(const Item&)const=default;};
using Row=std::vector<Item>;
template<size_t N> bool in(const uint32_t (&a)[N], uint32_t h){return std::binary_search(a,a+N,h);}
bool contains(const Row& r,uint32_t h){return std::any_of(r.begin(),r.end(),[=](Item x){return x.h==h;});}
uint32_t wd_slot(uint32_t){return 0;}
bool is_wearable(uint32_t h){return in(zt::WARDROBE,h);}
#include "story_body.inc"
''' + gate[gate.index('struct ShowerOutfit {'):gate.index('unsigned activity_layers(')] + r'''
namespace vise{struct NativeHandle{uint64_t lo=0,hi=0;bool valid()const{return lo>0;}};}
using H=vise::NativeHandle;
uint32_t g_who_played,g_cc_who,g_load_over_gen,g_wd_gen;
std::atomic<uint32_t> g_story_dresses{};
struct {uint64_t n=0;uint64_t last(uintptr_t){return n;}}g_other_dresses;
struct {uint32_t slot,who,load;uintptr_t actor;}g_activity;
bool g_gt_on=true,g_load_screen,g_load_now,g_bs_on,g_story_editor_hide,g_story_manual,g_gt_test,g_pool_ok=true,g_req_ok=true;
struct {bool on=false,open=false;} g_cc,g_pe,g_subj;
std::vector<int>g_wd_kind_slots={1};
std::set<uintptr_t>g_editor_peds;
uintptr_t g_doll_leaving,g_tw_ptr;
double g_now=1;
uint64_t CC_DOLL_JASON=123;
uint32_t other(){return g_who_played==PERSCHAR_JASON?PERSCHAR_LUCIA:PERSCHAR_JASON;}
bool exists(H h){return h.valid();}
bool gt_ped_live(uintptr_t p){return p==1||p==2;}
bool bs_is_body_ptr(uintptr_t){return false;}
bool bs_same(H a,H b){return a.lo==b.lo && a.hi==b.hi;}
uintptr_t cc_doll_ptr(){return 0;}
H cc_doll_any(){return {};}
bool saving,ready,duplicate;
bool story_saving(){return saving;}
bool un_manual_on(){return false;}
bool who_fresh(){return true;}
bool bs_game_switching(){return false;}
bool shower_active(uint32_t w){return g_shower.active(w,1,g_load_over_gen,g_now);}
uintptr_t real_player_ptr(){return 1;}
H real_player_ped(){return {1,11};}
uint32_t gt_who_of(uintptr_t p){return p==1?g_who_played:other();}
std::vector<std::pair<uintptr_t,H>> peds_of_model(uint64_t,H){
    if(duplicate)return {{2,{2,22}},{3,{3,33}}};
    return {{2,{2,22}}};
}
Row worn[3]; std::map<int,Row> pool;
int id=0,writes=0;
struct WdPut{
 int st=0,coll=0,req=0;
 void drop(){pool.erase(coll);st=0;}
 bool ask(const Row&r,void*){st=1;coll=req=++id;pool[id]=r;return true;}
};
Row capture(H h){return worn[h.lo];}
Row orig_sorted(Row a){std::sort(a.begin(),a.end(),[](Item x,Item y){return x.h<y.h;});return a;}
bool request_loaded(int){return ready;}
Row coll_items(int c){return pool.at(c);}
bool stream_apply(H h,int c,int req){assert(c==req);assert(h.lo<=2);worn[h.lo]=pool.at(req);++writes;return true;}
void logf(const char*,...){}
#include "bed_body.inc"
Row hollow(uint32_t w){
 auto row=story_body::rebuild(w,{{0x18cd978d,0xaabbccdd}},[](uint32_t){return true;});
 std::erase_if(row,[](Item i){return story_body::essential(story_body::place(i.h));});
 assert(story_body::stripped(w,row));return row;
}
int main(){
 int checks=0;
 for(auto w:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(int target:{1,2})for(int mode=0;mode<18;++mode){
    bed_body::reset(); assert(pool.empty());++g_load_over_gen;
    g_cc_who=g_who_played=w;
    uint32_t slot=w==PERSCHAR_LUCIA?ShowerOutfit::lucia_bed:ShowerOutfit::jason_bed;
    g_activity={slot,w,g_load_over_gen,1};
    g_shower={};g_editor_peds.clear();g_cc.open=saving=ready=duplicate=false;
    uint32_t owner=gt_who_of(target);
    worn[1]=worn[2]={};
    worn[target]=hollow(owner);
    if(mode==1)worn[target]=bed_body::repair(owner,worn[target]);
    if(mode==2)worn[target].push_back({zt::CHILD_ITEMS[0],1});
    if(mode==3)worn[target].push_back({owner==PERSCHAR_LUCIA?0x1ffa54dcu:0x144e6ee3u,story_body::base});
    if(mode==4)worn[target]={{0x18cd978d,0xaabbccdd}};
    if(mode==5)worn[target].push_back({owner==PERSCHAR_LUCIA?0x144e6ee3u:0x1ffa54dcu,story_body::base});
    if(mode==6)slot=ShowerOutfit::key;
    if(mode==7)g_editor_peds.insert(target);
    auto tick=[&](){g_now+=.2;g_shower.observe(w,1,g_load_over_gen,g_now,slot,true);bed_body::tick();};
    auto before=worn[target];int n=writes;
    tick();tick();assert(n==writes);
    switch(mode){
      case 8:saving=true;break;
      case 9:slot=0;break;
      case 10:++g_load_over_gen;break;
      case 11:++g_story_dresses;++g_other_dresses.n;break;
      case 12:++g_wd_gen;break;
      case 13:worn[target].back().v++;break;
      case 14:pool.at(id).pop_back();break;
      case 15:g_cc.open=true;break;
      case 16:duplicate=true;if(target==1)g_load_screen=true;break;
      case 17:g_now+=4;break;
    }
    ready=true;tick();g_load_screen=false;
    if(!mode){
        assert(writes==n+1&&story_body::own(owner,story_body::inspect(worn[target])));
        assert(std::equal(before.begin(),before.end(),worn[target].begin()));
        for(int j=0;j<20;j++)tick();
        assert(writes==n+1);
    }else assert(writes==n);
    assert(worn[3-target].empty());++checks;
 }
 bed_body::reset();assert(pool.empty());
 printf("PASS %d bed cases across both protagonists in both roles, same clothing variants, cancellation and no repeat\n",checks);
}
'''
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/'bed'
    subprocess.run(['clang++','-std=c++20','-O1','-fsanitize=address,undefined','-I',str(src),'-x','c++','-','-o',str(exe)],input=code.encode(),check=True)
    subprocess.run([str(exe)],check=True)
