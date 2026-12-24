"""Exercise the live skin selection and request callbacks with a simulated game catalogue."""
from pathlib import Path
import subprocess, tempfile, sys
src=(Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parents[1])/'source/src'
code=r'''
#include "core/body_finish.hpp"
#include <atomic>
#include <cstring>
#include <cassert>
#include <string>
#include <vector>
#include <cstdio>
namespace finish=modmee::finish;
finish::Settings g_finish;
struct Site {uint32_t id;std::vector<uint8_t> bytes;};
struct SkHook {uintptr_t tramp;int busy=0;void* cb=nullptr;bool installed=true;};
void InterlockedExchangePointer(void** p,void* v){*p=v;}
void Sleep(int){assert(false);}
void cf_pause(){}
void cf_fault(){}
bool g_cf_dirty=false;
unsigned g_cc_who=1,PERSCHAR_JASON=2;
struct {bool open=false;} g_cc;
struct {bool on=false,cross=false,tick=true;uintptr_t ptr=10;unsigned who=1;} g_subj;
struct CcDoll {enum {On} st=On;bool veiled=false,mir=false;} g_doll;
struct {bool on=false;} g_pe,g_su_surp;
bool g_wear_cross=false,g_bs_on=false,g_load_now=false,g_load_screen=false,g_finish_allowed=true;
double g_now=1;
int A_MUSCLE=1,A_FAT=2,scans=0,applied=0,lookups=0;
float muscle=1.3f,fat=0.f;
float cc_macro(int id){++scans;return id==1 ? muscle : fat;}
bool wd_copy_asking(){return false;} bool wd_awaiting_read(){return false;}
bool su_tryon_on(){return false;} bool lc_unconfirmed(){return false;} bool fc_pending(){return false;}
uintptr_t cc_doll_ptr(){return 10;}uintptr_t real_player_ptr(){return 20;}
struct Ped{bool valid()const{return true;}};
Ped player_ped(){return {};} uintptr_t ped_ptr_by_handle(Ped){return 10;}
struct Item{};
int coll_new(){return 1;}bool coll_valid(int){return true;}void coll_release(int){}
bool coll_capture(int,Ped){return true;}
std::vector<Item> coll_items(int,bool* c){*c=true;return {Item{}};}
bool story_ok(unsigned,const std::vector<Item>&){return true;}
bool coll_force_apply(int,Ped){++applied;return true;}
bool safe_read(uintptr_t addr,void* p,size_t n){memcpy(p,(void*)addr,n);return true;}
template<class T>bool rd(uintptr_t addr,T& v){return safe_read(addr,&v,sizeof(T));}
void logf(const char*,...){}
int GetProcessHeap(){return 0;}
int HEAP_ZERO_MEMORY=0;
void* HeapAlloc(int,int,size_t n){static unsigned char buf[100000];assert(sizeof buf>=n);return buf;}
uint32_t available=finish::tags[finish::Abs];
void (*during)()=nullptr;
uintptr_t lookup(uint32_t,uint32_t,uint32_t tag,uint32_t){
    ++lookups;
    if(during)during();
    return tag==available;
}
std::string sk_install_skin_site(SkHook*& dst,const Site& s,const char*,uint64_t,void(*)(uint64_t*)){
    static SkHook h[2]={{uintptr_t(lookup)},{0}};
    dst=&h[s.id==0x278aa20];return {};
}
#include "skin_definition.inc"
int main(){
    using namespace surface;
    for(int n=0;n<5000;++n) {tick();g_now+=.01;}
    assert(scans==0 && !cache && !normalSite && !maskSite && !applied);
    g_finish.v[finish::Tier]=finish::Auto;
    g_finish.v[finish::Tan]=50;g_finish.v[finish::Cellulite]=100;
    g_subj.on=g_cc.open=true;
    for(int n=0;n<1000;++n) {tick();g_now+=.001;}
    assert(scans<=12 && applied==1 && selection.load()==(14+64+32));
    uint64_t args[4]={0,17,0x492eee75,0};
    normalLookup(args);assert(args[1]==finish::tags[finish::Abs] && lookups==2);
    args[1]=17;args[2]=0x3799c88d;
    normalLookup(args);assert(args[1]==17 && lookups==2);
    uint32_t input[]={31,finish::details[2].id};
    Slice source{input,2,0};args[1]=uintptr_t(&source);args[2]=0x07d27af3;
    stream(args);const auto* merged=(Slice*)args[1];
    assert(merged!=&source && merged->count==3 && merged->data[2]==finish::details[4].id && source.count==2);
    for(int i=0;i<200;++i){args[1]=uintptr_t(&source);stream(args);assert(args[1]==uintptr_t(merged));}
    assert(cache->used==1);
    source.count=129;args[1]=uintptr_t(&source);stream(args);assert(args[1]==uintptr_t(&source));
    g_cc_who=g_subj.who=PERSCHAR_JASON;
    tick();g_subj.ptr=20;g_now+=1;tick();
    assert(applied==1 && (selection.load()&15)==9);
    args[1]=17;normalLookup(args);assert(args[1]==17);
    args[2]=0x3799c88d;normalLookup(args);assert(args[1]==finish::tags[finish::Abs]);
    g_finish_allowed=false;tick();args[1]=17;normalLookup(args);assert(args[1]==17);
    g_cc.open=g_subj.on=false;g_finish_allowed=true;
    for(unsigned pass=0;pass<8;++pass){
        g_cc_who=pass%2+1;
        bool male=g_cc_who==2;
        args[2]=male ? 0x3799c88d : 0x492eee75;
        g_finish={};
        for(int tier=finish::Native;tier<=finish::high(finish::Tier,male);++tier){
            g_finish.v[finish::Tier]=tier;
            // Independent inputs to Auto. These are slider values, never game stats.
            muscle=1.3f;fat=1.25f;
            g_now+=2;tick();
            const int expected=tier==finish::Auto?(male?finish::Abs:finish::Builder):tier;
            available=finish::tags[expected];
            for(int outfit=0;outfit<3;++outfit){
                args[1]=17;normalLookup(args);
                assert(args[1]==(tier?available:17));
            }
            available=0;args[1]=17;normalLookup(args);assert(args[1]==17);
            available=finish::tags[finish::Abs];args[1]=17;normalLookup(args);
            assert(args[1]==((expected==finish::Abs||expected>finish::Heavy)?available:17));
        }
        muscle=.8f;fat=1.35f;g_finish.v[finish::Tier]=finish::Auto;
        g_now+=2;tick();assert((selection.load()>>1)==finish::Heavy);
    }
    assert(applied==1);
    g_finish.v[finish::Tier]=finish::Smooth;tick();
    available=finish::tags[finish::Smooth];
    during=[](){surface::pause();};
    args[1]=17;normalLookup(args);
    if(args[1]!=17){puts("FAIL late skin lookup committed after pause");return 23;}
    puts("PASS both leads, 8 swaps, explicit and Auto tiers, repeated outfit requests, unavailable textures and cancelled lookup");
    detach();
    puts("PASS idle cost, auto cadence, one settled preview, tier lookup fallback, actor change, dedup and bounds");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'catalogue'
    subprocess.run(['clang++','-std=c++20','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I',str(src),'-x','c++','-','-o',exe],input=code,text=True,check=True)
    subprocess.run([exe],check=True)
