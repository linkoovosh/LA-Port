// Standalone host assembled by appearance.py. No native calls or external data.
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include "zrox_tables.hpp"

#include "local_colours.inc"
// @identity
using Items = std::vector<Item>;
constexpr uint32_t PERSCHAR_LUCIA=0xd058819f, PERSCHAR_JASON=0x072b3ff4;
constexpr uint64_t g_lucia_model=11, CC_DOLL_JASON=22, CC_DOLL_MODEL=11;
uint32_t g_cc_who, g_who_played;
uint64_t g_full_model=0,g_src_active=71,g_head_active=0;
std::atomic<uint32_t> g_story_dresses{};
double g_now=100;
bool g_ol_kick=false;
uint32_t g_wd_gen=0,g_load_over_gen=0;
bool g_load_screen,g_load_now,g_bs_on,g_cc_busy,g_lab_model,g_wd_slots_done=true;
struct {bool on=false, cross=false, tick=true, look_in=true; uint32_t who=0,real_who=0; uintptr_t ptr=0; double since=1;} g_subj;
struct {bool open=false,cmp=false,loaded=true;} g_cc;
struct {bool on=false,base_ok=false; int skin=0; uint64_t model=0;} g_pe;
struct {bool enabled=true,body_meshes=true; uint64_t src_model=71,head_model=0;} g_cfg;
enum class Stage {Ready,Broken};
Stage g_stage=Stage::Ready;
enum class OlState {On,Apply,Off};
struct {OlState st=OlState::Off; uint32_t who=0; uint64_t model=71; Items items;bool read_only=false,loaded=true;} g_ol;
bool ol_on(){return g_ol.st==OlState::On;}
bool ol_busy(){return g_ol.st==OlState::Apply;}
bool full_pending(unsigned){return false;}
uint64_t lc_model(){return 71;}
bool head_on(){return g_cfg.head_model!=0;}
bool cc_other(){return g_cc_who==PERSCHAR_JASON;}
bool bs_game_switching(){return false;}
bool model_adult(uint64_t m){return m==71;}
bool model_child(uint64_t m){return m==72;}
int rig=0;
int wd_sex_of_model(uint64_t){return rig;}
bool who_fresh(){return true;}
uint32_t played_character(){return g_cc_who;}
Items g_src_items,worn;
template<size_t N> bool in(const uint32_t (&a)[N],uint32_t h){return std::binary_search(a,a+N,h);}
bool contains(const Items& v,uint32_t h){return std::any_of(v.begin(),v.end(),[&](Item i){return i.h==h;});}
uint32_t wd_slot(uint32_t h){return h==13 ? 0x977963df : 0;}
bool is_wearable(uint32_t){return false;}
#include "story_body.inc"
// @story
void logf(const char*,...){}
bool safe_read(uintptr_t a,void* dst,size_t n){memcpy(dst,(void*)a,n);return true;}
template<class T> bool rd(uintptr_t a,T& dst){return safe_read(a,&dst,sizeof(dst));}
template<class T> void writeAt(uintptr_t a,T v){memcpy((void*)a,&v,sizeof(v));}
struct Actor {
    alignas(16) char ent[128]{}, handler[512]{}, app[1024]{};
    uintptr_t ptr(){return uintptr_t(ent);}
    Actor(){writeAt(ptr()+0x28,uintptr_t(handler));writeAt(uintptr_t(handler)+0x150,uintptr_t(app));app[0x3a2]=2;}
    uintptr_t stack(int z){uintptr_t s;rd(uintptr_t(app)+0x220+8*z,s);return s;}
} real,copy,peer;
uintptr_t player_ptr(){return g_subj.on ? g_subj.ptr : real.ptr();}
uintptr_t real_player_ptr(){return real.ptr();}
uintptr_t cc_doll_ptr(){return copy.ptr();}
struct Ped {uintptr_t p; bool valid() const{return p!=0;}};
Ped player_ped(){return {player_ptr()};}
uintptr_t ped_ptr_by_handle(Ped p){return p.p;}
int collections=0;
bool completeRead=true;
unsigned coll_new(){++collections;return 1;}
bool coll_valid(unsigned n){return n==1;}
bool coll_capture(unsigned,Ped){return true;}
Items coll_items(unsigned,bool* ok){*ok=completeRead;return worn;}
void coll_release(unsigned){--collections;}
uint64_t sk_model_of(uintptr_t){return cc_other()?22:11;}
bool story_model(unsigned who,uintptr_t p){return who==g_cc_who && (p==copy.ptr()||p==real.ptr());}

// @pose
struct Buffer {float local[256][12]{},world[257][12]{};int16_t map[256]{};} buf;
struct Skel {uintptr_t bufptr=uintptr_t(&buf);char pad[0x1d4-sizeof(uintptr_t)]{};int count=256,n=256;} sk;
static_assert(offsetof(Skel,count)==0x1d4);
struct StSkel {uintptr_t obj=uintptr_t(&sk);int count=256,n=256;uintptr_t slot_tab(){return uintptr_t(buf.map);}};
bool st_open(uintptr_t p,StSkel&){return p==player_ptr();}
void update(uintptr_t){}
struct Site {uintptr_t rva;} S_SKEL_UPDATE{uintptr_t(update)},S_BONE_ID_TO_IDX{};
uintptr_t g_base=0;
bool site_ok(Site){return true;}
int st_bone_id(const char*);
int un_bone_idx(uintptr_t,int n){return n;}
int fs_parent(const StSkel&,int){return 255;}
void st_qrot(const float*, const float*,float*){abort();}
std::string st_hook_install(){return {};}
void st_hook_attach(){}
void Sleep(int){}
struct JgSet {uintptr_t skel;} ;
std::atomic<JgSet*> g_jg_live{nullptr};
float g_jg_out[4][3]{},g_jg_v[2]{};
bool jg_active(int){return false;}
bool jg_any(){return false;}
#include "core/body_finish.hpp"
#include "fit.inc"
#include "edshape.inc"
int st_bone_id(const char* name){
    for(int i=0;i<int(std::size(CF_BONES));i++) if(!strcmp(CF_BONES[i].name,name))return i;
    return -1;
}
// @mesh
struct CcCtl{unsigned id;bool rev=false;};
std::vector<CcCtl> g_cc_ctls;
std::map<unsigned,float> g_cc_over;
int g_cc_skin,g_cc_warmth,g_cc_marks,g_cc_wet,againMask,g_cc_zone[3];
std::string g_cc_note;
constexpr float CC_MIN_CTL=-.5f,CC_MAX_CTL=1.5f,CC_MIN_SIZE=.942f,CC_MAX_SIZE=1.25f;
float g_cc_size,g_other_size=1.f,g_src_frame=.942f;
bool cc_hidden(CcCtl){return false;}
void cc_retry_slider(unsigned,bool=true){}
void cc_touch(){}
void cc_mark(int){}
void ol_marks_again(int mask){againMask=mask;}
float cc_base_of(unsigned){return .2f;}
// @controls
enum {A_PAIR,A_CTL,A_SKIN,A_WARMTH,A_SIZE,A_MARKS,A_CF,A_WET};
struct CcRow { int kind,act,arg; std::string text,value; float frac,base; bool changed; };
struct CcView { std::vector<CcRow> rows; };
// @heightRow
void set(int act,int c,float frac,bool reset=false,int chip=-1,int step=0){
    struct {int arg;} r{c};
    bool have_frac=!step;
    switch(act){
    // @sliders
    }
}
int GetCurrentThreadId(){return 1;}
uintptr_t sk_find(uint32_t);
struct NpcEdit {int skin;uint64_t model;};
std::vector<NpcEdit> g_npc_edits;
// @tint
SkBlock cold{},warm{};
alignas(16) unsigned char presets[2*SK_N][96]{}, stacks[1024][512]{};
int allocated=0;
alignas(16) unsigned char detailPresets[5][96]{};
bool texturesReady=false;
SkBlock simulatedTints{};
uintptr_t sk_find(uint32_t h){
    if(auto i=finish::detailIndex(h);i>=0) return uintptr_t(detailPresets[i]);
    if(h>=101&&h<=108)return simulatedTints.pre[h-101];
    return h>=1 && h<=2*SK_N ? uintptr_t(presets[h-1]) : 0;
}
uint64_t sk_tex_of(uintptr_t,uintptr_t,uintptr_t){return texturesReady?7:0;}
bool sk_call_sort(SkList* g,SkList*,SkList* p,SkList* o,uint64_t,uint64_t m,uintptr_t* out){
    uint64_t args[12]={uintptr_t(o),uintptr_t(p),0,uintptr_t(g)};
    args[10]=m;
    sk_sort_inner(args);
    for(unsigned i=0;i<p->count;i++){
        auto pre=sk_find(p->data[i]);assert(pre);
        int z=sk_zone_of(pre);
        if(!out[z]){assert(allocated<1024);out[z]=uintptr_t(stacks[allocated++]);}
        auto s=out[z];int n;rd(s+0x1d0,n);assert(n<3);
        writeAt(s+16*n,pre);writeAt(s+16*n+8,float(o->data[i])*.01f);writeAt(s+0x1d0,n+1);
    }
    return true;
}
void* InterlockedCompareExchangePointer(void* volatile* slot,void* value,void* expected){
    auto old=*slot;if(old==expected)*slot=value;return old;
}
template<class F> void sk_each_ped(F f){
    for(auto p:{real.ptr(),copy.ptr(),peer.ptr()})f(p,sk_model_of(p));
}
SkBlock* sk_block_find(){return &cold;}
void sk_flush_ring(){}
std::string sk_register(){return {};}
std::string sk_hook_install(){return {};}
namespace surface {bool waiting=false;std::atomic<unsigned> requested{0};}
// @apply
void init(){
    g_skb=&cold;g_warm=&warm;
    g_sk_on=1;
    for(int i=0;i<2*SK_N;i++){
        auto& b=i<SK_N?cold:warm;
        b.placed=1;b.hash[i%SK_N]=i+1;
        b.pre[i%SK_N]=uintptr_t(presets[i]);
        writeAt(uintptr_t(presets[i])+0x48,unsigned(i+1));presets[i][0x50]=(i%SK_N)/2;
    }
}
int value(Actor& a,int z,int channel=0){
    uintptr_t s=a.stack(z);if(!s)return 0;
    int n;rd(s+0x1d0,n);
    for(int i=0;i<n;i++){
        uintptr_t pre;unsigned h;float o;
        rd(s+16*i,pre);rd(pre+0x48,h);rd(s+16*i+8,o);
        int k=-1;assert(sk_is_ours(h,k));
        if(k/SK_N==channel)return int(lround(o*100))*(k%2?-1:1);
    }
    return 0;
}
void step(){g_now+=3;sk_tick();assert(!collections);}
void selectBody(Items v){
    worn=v;
    if(cc_other())g_ol.items=v;else g_src_items=v;
}
Item sample(int z,bool second){
    using namespace story_body;
    auto choose=[&](const auto& ids,uint32_t slot)->Item{
        int skip=second?1:0;
        for(auto id:ids) if(!in(zt::CHILD_ITEMS,id) && !identity_piece(lucia,id) &&
            !identity_piece(jason,id) && place(id)==slot && !skip--) return {id,base};
        abort();
    };
    if(z==2)return choose(zt::HEADS,head);
    if(z==1)return choose(zt::BODY_UPPER,upper);
    return choose(zt::BODY_LOWER,lower);
}
void skinCases(bool measured){
    using namespace story_body;
    bool j=cc_other();rig=j?2:1;
    g_cfg.enabled=!j;g_ol.who=g_cc_who;g_ol.st=j?OlState::On:OlState::Off;
    Items native;
    auto stock=[&](auto& list){for(auto p:list)native.push_back({p.h,p.variant});};
    if(j)stock(jason);else stock(lucia);
    worn=native;step();step();
    assert(!value(real,0)&&!value(real,1));
    if(measured){
        for(int z=0;z<3;z++)for(bool dark:{false,true}){
            auto part=sample(z,dark);
            int light=dark?80:200;
            UN_SKIN.push_back({part.h,part.v,z,light,light-10,light-20});
        }
        auto proxy=inspect(native).u;
        UN_SKIN.push_back({proxy.h,proxy.v,1,160,150,140});
        std::sort(UN_SKIN.begin(),UN_SKIN.end(),[](auto a,auto b){return a.item<b.item;});
    }
    int matched=0;
    for(bool dark:{true,false}){
        Items donor{sample(2,dark),sample(1,!dark),sample(0,!dark)};
        selectBody(donor);step();
        int want=measured?(dark?12:-12):0;
        if(value(real,1)==want)++matched;
        assert(worn==donor && !value(real,0) && !value(real,3) && !value(peer,1));
        assert(value(real,2)==value(real,1)&&value(real,4)==value(real,1));
        auto n=allocated;step();assert(n==allocated);
        for(int bad=0;bad<8;++bad){
            auto v=donor;
            if(bad==0)v.pop_back();
            if(bad==1)v.push_back(v.front());
            if(bad==2)v[1].v=99;
            if(bad==3)v.push_back({zt::CHILD_ITEMS[0],base});
            if(bad==4)v.push_back({j?0x144e6ee3u:0x1ffa54dcu,base});
            if(bad==5)v[0]=sample(2,!dark);
            if(bad==6)rig=3-rig;
            if(bad==7)v.push_back({});
            worn=v;step();assert(value(real,1)==0 && value(real,0)==0);
            if(bad==6)rig=3-rig;
        }
        selectBody(donor);step();
        auto before=value(real,1);
        g_cc.open=g_subj.on=true;g_subj.ptr=copy.ptr();g_subj.who=g_subj.real_who=g_cc_who;
        set(A_SKIN,0,.75);set(A_WARMTH,0,.4);step();step();
        int leak=value(peer,0)!=0 || value(real,1)!=before;
        assert(value(copy,0)==50&&value(copy,1,1)==-20);
        assert(before==want && !leak && value(copy,1)==50+want);
        completeRead=false;step();assert(value(copy,1)==50);
        completeRead=true;g_cc.cmp=true;step();assert(!value(copy,1)&&!value(copy,0)&&value(real,1)==want);
        g_cc.cmp=false;step();assert(value(copy,1)==50+want);
        printf("  preview leak=%d body=%d head=%d\n",leak,value(copy,1),value(copy,0));
        set(A_SKIN,0,0,true);set(A_WARMTH,0,0,true);
        worn=native;step();step();assert(!value(copy,0)&&!value(copy,1)&&!value(copy,1,1));
        g_cc.open=g_subj.on=false;step();step();
        assert(!value(real,1)&&!value(real,0));
    }
    printf("  matched=%d/2 unsupported=16/16 resets=2/2\n",matched);
    assert(matched==EXPECTED*2);
    const auto own=inspect(native);
    Items paired{own.f,own.h,sample(1,true),sample(0,true)};
    selectBody(paired);step();
    assert(worn==paired && !value(real,0) && value(real,1)==(measured?-12:0));
    worn=native;step();assert(!value(real,1));
}
// Synthetic tint-only layers. The strongest pigment starts last in each zone.
void crowdedTints(){
    alignas(16) static unsigned char records[8][SK_PRE]{};
    for(int i=0;i<8;i++){
        auto& b=simulatedTints;
        const auto p=b.pre[i]=uintptr_t(records[i]);
        std::memset(records[i]+0x18,0xff,29);
        records[i][0x18+13]=0;
        records[i][0x50]=i<3?0:i<6?1:2;
        writeAt(p+0x40,uintptr_t(b.ref[i]));
        writeAt(p+0x48,unsigned(101+i));
        b.ref[i][0x75]=1;
        writeAt(uintptr_t(b.ref[i])+0x6c,1.f);
        writeAt(uintptr_t(b.ref[i])+0x60,uintptr_t(b.lay[i]));
        writeAt(uintptr_t(b.lay[i])+0x40,uintptr_t(b.mat[i]));
        const bool pigment=i==2||i==5||i==7;
        writeAt(uintptr_t(b.mat[i])+(pigment?0x80:0x88),.15f);
    }
    for(bool order:{false,true})for(int channels:{0,1,2}){
        uint32_t h[24]{101,102,103,104,105,106,107,108};
        uint32_t pct[24]{50,60,70,50,60,70,50,70};
        SkList P{24,8,h},O{24,8,pct};
        uint64_t args[12]={uintptr_t(&O),uintptr_t(&P)};
        g_sk_order=order;t_sk_rebuild=true;
        t_sk_pct=sk_pair(channels?50:0,channels==2?20:0);
        sk_sort_inner(args);
        t_sk_rebuild=false;t_sk_pct=0;
        assert(P.count==8+4*channels && O.count==P.count);
        int slots[3]{};
        bool tan[3]{};
        for(unsigned k=0;k<P.count;k++){
            int z=sk_zone_of(sk_find(h[k]));
            if(z>2||slots[z]++>=3)continue;
            if(h[k]==103||h[k]==106||h[k]==108){
                assert(pct[k]==70);
                tan[z]=true;
            }
        }
        assert(tan[0]==(order||!channels) && tan[1]==tan[0]);
        assert(tan[2]==(order||channels<2));
    }
    g_sk_order=1;
    puts("  #2 PASS 3 crowded tint cases and 3 original-order controls");
}
// #2. Compare the actual zone requests on the preview and the played body.
// This fixture has no game textures and does not simulate lighting or morphs.
void waistCases(){
    using namespace story_body;
    const bool j=cc_other();
    Items native;
    auto stock=[&](const auto& list){ for(auto p:list)native.push_back({p.h,p.variant}); };
    if(j)stock(jason);else stock(lucia);
    const auto ownParts=inspect(native);
    // cs_nicole kit 31979dc0. Model and other actor data stay synthetic.
    const Items nicole{{0x7283cce7,base},{0x4a597a36,base},{0xab917c53,base}};
    if(!j){
        // Synthetic torso observations only. This head must have no estimate.
        for(int i:{1,2})if(!sk_sample(nicole[i],2-i))
            UN_SKIN.push_back({nicole[i].h,nicole[i].v,2-i,150,140,130});
        std::sort(UN_SKIN.begin(),UN_SKIN.end(),[](auto a,auto b){return a.item<b.item;});
    }
    const Items borrowed=j ? Items{sample(2,true),sample(1,false),sample(0,false)} : nicole;
    const Items kept{ownParts.f,ownParts.h,sample(1,true),sample(0,true)};
    selectBody(borrowed);
    assert(story_ok(g_cc_who,borrowed));
    assert(sk_neck(g_cc_who,borrowed)==(j?12:0));
    if(!j)assert(!sk_sample(nicole[0],2)&&sk_sample(nicole[1],1)&&sk_sample(nicole[2],0));
    int checks=0;
    for(const auto& look:{borrowed,kept}){
        selectBody(look);step();step();
        const int shift=look==kept?-12:(j?12:0);
        for(int tone:{0,-50,50,0}){
            const auto check=[&](Actor& actor){
                assert(value(actor,0)==tone && !value(actor,3));
                for(int z:{1,2,4})assert(value(actor,z)==tone+shift && !value(actor,z,1));
                ++checks;
            };
            g_cc.open=g_subj.on=true;g_subj.ptr=copy.ptr();
            g_subj.who=g_subj.real_who=g_cc_who;
            set(A_SKIN,0,(100+tone)/200.f,tone==0);
            step();step();check(copy);
            g_cc.open=g_subj.on=false;
            step();step();check(real);
            // Lose only the upper or lower overlay during an outfit rebuild.
            for(int lost:{1,2}){
                const auto untouched=real.stack(3-lost);
                writeAt(uintptr_t(real.app)+0x220+8*lost,uintptr_t{});
                if(tone+shift)assert(value(real,lost)!=value(real,3-lost));
                step();check(real);
                assert(real.stack(3-lost)==untouched);
            }
        }
        selectBody(native);step();step();
        for(int z:{0,1,2,3,4})assert(!value(real,z)&&!value(real,z,1));
    }
    printf("  #2 PASS %d preview, close and single-zone rebuild checks, 2 resets\n",checks);
}
bool near(float a,float b){return std::abs(a-b)<1.e-5f;}
Items marked(const Items& input){
    std::string marks;
    Items w;
    for (const auto& i:input){
        if(cc_other()){
            // @jasonMarks
        }else{
            // @luciaMarks
        }
        w.push_back(i);
    }
    return w;
}
void controls(){
    g_cc_ctls.clear();g_cc_over.clear();
    g_cc_over[999]=.42f;
    int k=0;
    for(auto p:CC_PAIRS){
        g_cc_ctls.push_back({p.m});g_cc_ctls.push_back({p.l});
        for(float f:{0.f,1.f}){
            set(A_PAIR,k,f);
            assert(g_cc_over.size()==2 && g_cc_over.count(f?p.m:p.l) && g_cc_over.at(999)==.42f);
            set(A_PAIR,k,0,true);assert(g_cc_over.size()==1);
        }
        k++;
    }
    for(auto id:CC_MUSCLE){
        int i=int(g_cc_ctls.size());g_cc_ctls.push_back({id});
        set(A_CTL,i,.75f);assert(g_cc_over.size()==2&&near(g_cc_over.at(id),1.f));
        set(A_CTL,i,0,true);assert(g_cc_over.size()==1);
    }
    Items kit{{cc_other()?0x1ffa54dcu:0x144e6ee3u,story_body::base}};
    for(auto p:MARK_PIECES)kit.push_back({p.h,42});
    for(int z=0;z<3;z++){
        set(A_MARKS,z,0,false,1);assert(g_cc_marks==(1<<z) && againMask==g_cc_marks);
        auto filtered=marked(kit);
        assert(filtered.front()==kit.front());
        for(auto p:MARK_PIECES)assert(contains(filtered,p.h)==(p.zone!=(1<<z)));
        set(A_MARKS,z,0,false,0);assert(!g_cc_marks && marked(kit)==kit);
    }
    g_pe.on=true;set(A_MARKS,1,0,false,1);g_pe.on=false;
    assert(!g_cc_marks&&skin_mark(13)==1&&skin_mark(14)==0);
    for(auto p:MARK_PIECES)assert(skin_mark(p.h)==p.zone);
    set(A_SIZE,0,0);assert(near(cc_size_now(),cc_other()?1.f:.942f));
    set(A_SIZE,0,.5f);
    assert(near(cc_size_now(),cc_other()?1.125f:1.096f));
    assert(near(heightRow().frac,.5f));
    if(cc_other()){
        set(A_SIZE,0,0,false,-1,-1);assert(near(cc_size_now(),1.12f));
        for(float base:{.92f,1.f,1.075f,1.25f}){
            g_other_size=base;
            g_cc_size=.95f; // old absolute save, clamped on use only
            const float lo=std::max(base,CC_MIN_SIZE);
            assert(near(cc_size_now(),std::max(.95f,lo)) && near(g_cc_size,.95f));
            for(float f:{0.f,.1f,.5f,.9f,1.f}){
                set(A_SIZE,0,f);
                assert(std::abs(cc_size_now()-(lo+f*(CC_MAX_SIZE-lo)))<.00051f);
                auto row=heightRow();
                assert(row.act==A_SIZE && row.changed && (lo==CC_MAX_SIZE ? row.frac==0 :
                    (near(row.base,0) && std::abs(row.frac-f)<.003f)));
            }
            set(A_SIZE,0,0,true);assert(!g_cc_size && near(cc_size_now(),base));
        }
        g_other_size=1.27f; g_cc_size=1.15f;
        set(A_SIZE,0,.6f);assert(near(cc_size_now(),1.27f) && near(g_cc_size,1.15f));
        set(A_SIZE,0,0,true);assert(!g_cc_size);
        g_other_size=1;
    }
    set(A_SIZE,0,1);assert(near(cc_size_now(),1.25f));
    set(A_SIZE,0,0,true);assert(near(cc_size_now(),cc_size_base()));
    printf("  pairs=%d muscle=%zu marks=%zu zones=3 size row, bounds, midpoint and reset PASS\n",k,std::size(CC_MUSCLE),std::size(MARK_PIECES));
}
void fresh(){
    cf_fault();buf={};
    for(int i=0;i<256;i++){
        buf.map[i]=i;
        buf.local[i][4]=.12f;buf.local[i][5]=.16f;
    }
}
void clothing(){
    const auto obj=uintptr_t(&sk);
    int collar=-1,resets=0;
    for(int c=0;c<CF_N;c++){
        if(!strcmp(CF_CTLS[c].key,"collar"))collar=c;
        fresh();set(A_CF,c,1);cf_bind(false);cf_pose(obj);
        auto first=buf;cf_pose(obj);assert(!memcmp(&buf,&first,sizeof(buf)));
        int moved=0;
        for(int i=0;i<int(std::size(CF_BONES));i++){
            auto& b=CF_BONES[i];float* x=buf.local[i];
            bool neck=!strncmp(b.name,"gm_u01_c_neck1_",15);
            bool expected=b.grp==c||(c==4&&neck);
            bool changed=x[4]!=.12f||x[5]!=.16f;
            assert(changed==expected);
            if(changed){
                moved++;
                if(c<CF_AXIAL)assert(near(x[4],.12f)&&near(x[5],.26f));
                else assert(near(std::hypot(x[4],x[5]),c==CF_AXIAL?.3f:.25f));
            }
        }
        assert(moved && buf.local[255][4]==.12f);
        set(A_CF,c,0,true);cf_bind(false);cf_pose(obj);assert(!g_cf_live.load());
        bool reset=true;
        for(int i=0;i<256;++i)reset=reset&&buf.local[i][4]==.12f&&buf.local[i][5]==.16f;
        resets+=reset;
    }
    assert(resets==EXPECTED*CF_N);
    if (EXPECTED) {
        fresh();set(A_CF,0,1);set(A_CF,1,1);cf_bind(false);cf_pose(obj);
        int chest=st_bone_id("gm_u01_l_armpit");assert(chest>=0);
        buf.local[chest][5]=.17f;
        set(A_CF,0,0,true);cf_bind(false);cf_pose(obj);
        assert(buf.local[chest][5]==.17f);
        for(int i=0;i<int(std::size(CF_BONES));++i)
            if (i!=chest) assert(near(buf.local[i][5],CF_BONES[i].grp==1?.26f:.16f));
        set(A_CF,1,0,true);cf_bind(false);cf_pose(obj);
    }
    fresh();set(A_CF,0,1);cf_bind(false);
    auto live=g_cf_live.load();assert(live&&live->n);
    int b=live->e[0].slot;
    std::swap(buf.map[b],buf.map[255]);
    auto old=buf;cf_pose(obj);bool stale=memcmp(&old,&buf,sizeof(buf))!=0;
    assert(!stale && collar==-1 && CF_N==8 && CF_AXIAL==6);
    if(EXPECTED){
        g_now+=2;cf_tick();cf_pose(obj);
        assert(near(buf.local[255][5],.26f) && near(buf.local[b][5],.16f));
        g_subj.on=g_subj.cross=true;cf_tick();assert(!g_cf_live);
        g_subj.on=g_subj.cross=false;
        fresh();buf.map[b]=buf.map[live->e[1].slot];cf_bind(false);assert(!g_cf_live);
    }
    set(A_CF,0,0,true);cf_bind(false);
    printf("  fit groups=%d collar=%d stale remap writes=%d held resets=%d\n",CF_N,collar>=0,stale,resets);
}
void proportions(){
    const auto obj=uintptr_t(&sk);
    fresh();g_finish_allowed=true;
    for(int i=0;i<256;++i)for(int a=8;a<=10;++a)buf.local[i][a]=1;
    const int l=st_bone_id("bm_l_calf"),r=st_bone_id("bm_r_calf");
    const int cloth=st_bone_id("gm_l01_l_calf01_cb");
    assert(l>=0 && r>=0 && cloth>=0);
    g_finish.v[finish::CalfL]=125;
    g_finish.v[finish::ThighR]=80;
    cf_bind(false);
    for(int n=0;n<3000;++n)cf_pose(obj);
    assert(buf.local[l][8]==1 && near(buf.local[l][9],1.25f) && buf.local[r][9]==1);
    assert(near(buf.local[st_bone_id("bm_r_thigh")][10],.8f));
    assert(buf.local[cloth][5]>.16f && buf.local[st_bone_id("gm_l01_r_calf01_cb")][5]==.16f);
    buf.local[l][9]=1.2f;
    cf_pose(obj);assert(near(buf.local[l][9],1.5f)&&near(buf.local[l][10],1.25f));
    g_finish.v[finish::Fit]=0;cf_bind(false);cf_pose(obj);
    assert(buf.local[cloth][5]==.16f && near(buf.local[l][9],1.5f));
    std::swap(buf.map[r],buf.map[l]);buf.local[l][9]=.9f;
    cf_pose(obj);assert(buf.local[l][9]==.9f && buf.local[r][9]==1);
    std::swap(buf.map[r],buf.map[l]);
    g_finish={};cf_bind(false);cf_pose(obj);
    assert(!g_cf_live.load() && buf.local[l][9]==.9f && buf.local[l][10]==1);
    g_finish_allowed=false;
    puts("  PASS asymmetric scaling, 3000 held poses, animated axis, helper clothing, stale mapping and reset");
}
void surfaceCases(){
    for (int i=0;i<5;++i) {
        auto rec=uintptr_t(detailPresets[i]);
        memset(detailPresets[i]+0x18,0xff,16);
        writeAt(rec+0x48,finish::details[i].id);
        writeAt(rec+0x50,uint8_t(finish::details[i].zone));
    }
    Actor preview,other;
    g_finish_allowed=true;
    g_finish.v[finish::Stretch]=20;g_finish.v[finish::Cellulite]=50;g_finish.v[finish::Tan]=90;
    auto apply=[&](){g_now+=2;return sk_apply(preview.ptr(),11,0,0,0,true);};
    assert(apply()==SK_OK && surface::waiting && !preview.stack(1));
    surface::requested.store(6);
    assert(apply()==SK_NOTEX && !preview.stack(1) && !preview.stack(2));
    texturesReady=true;
    assert(apply()==SK_DONE && preview.stack(1) && preview.stack(2));
    int before=allocated;
    for(int i=0;i<500;++i)assert(apply()==SK_OK);
    assert(allocated==before && sk_apply(other.ptr(),11,0)==SK_OK && !other.stack(2));
    auto top=preview.stack(1);
    g_finish.v[finish::Cellulite]=80;
    assert(apply()==SK_DONE && preview.stack(1)==top);
    g_finish={};
    assert(apply()==SK_DONE && !preview.stack(1) && !preview.stack(2));
    SkAppRead a{};a.n=1;a.pre[0]=finish::details[0].id;a.op[0]=33;
    DetailPlan plan{};g_finish.v[finish::Stretch]=77;
    plan.merge(a,other.ptr(),uintptr_t(other.app),detailReceipts[0],g_finish);
    assert(a.n==2 && a.op[0]==33 && !plan.owned[1] && plan.owned[2]);
    g_finish={};g_finish_allowed=false; texturesReady=false;surface::requested.store(0);
    puts("  PASS missing masks, layered opacity, 500 stable polls, no peer edits, stock layer preserved, reset");
}
void mesh(){
    for(double scale:{.95,1.,1.25}){
        CmLod L;
        float base[3]={-1,-1,-1},step[3]={2.f/16777215,2.f/16777215,2.f/65535};
        memcpy(L.hdr+0x60,base,12);memcpy(L.hdr+0x70,step,12);
        uint32_t clamped=0;
        for(double z:{.33,.12,-.11,-.5,.57})
            for(int i=0;i<48;i++){
                double a=i*6.283185307/48;
                double p[]={scale*.15*cos(a),scale*.11*sin(a),z};
                L.orig.push_back(cm_enc(L.hdr,p,clamped));
            }
        L.n=uint32_t(L.orig.size());assert(!clamped);
        for(int c:{CM_CHEST,CM_WAIST,CM_HIPS,CM_LEGS}){
            std::vector<uint64_t> result;
            uint8_t header[128];CmShape st;CmVals v{};v[c]=-.01f;
            assert(cm_words(L,v,result,header,st,false)&&!memcmp(header,L.hdr,128));
            assert(!st.clamped&&st.moved==48&&near(st.most,.01f));
            for(unsigned i=0;i<L.n;i++)assert((result[i]!=L.orig[i])==(i/48==unsigned(c==CM_LEGS?3:c-1)));
            assert(!cm_words(L,{},result,header,st,false)&&result==L.orig);
        }
    }
    puts("  offline encoded mesh 4 isolated bands x 3 widths, untouched neck and exact reset PASS");
}
// Feed the tone tick the exact parts and per-lead slider values after
// simulated handoffs. Outfit delivery and file I/O run in jason_retry.
void toneSwitch(){
    using namespace story_body;
    for(bool meshes:{true,false}) for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA,PERSCHAR_JASON}){
        const bool j=who==PERSCHAR_JASON;
        ++g_load_over_gen;
        g_who_played=g_cc_who=who;rig=j?2:1;
        g_cfg.enabled=!j;g_cfg.body_meshes=meshes;
        g_ol.who=who;g_ol.st=j?OlState::On:OlState::Off;
        const Items source{sample(2,j),sample(1,!j),sample(0,!j)};
        selectBody(source);
        if(!meshes) body_preset::replace(worn,body_preset::storyPair(j?body_preset::jasonBody:body_preset::luciaBody));
        const Items expected=worn;
        assert(story_ok(who,worn));
        set(A_SKIN,0,j?.75f:.35f);set(A_WARMTH,0,j?.4f:.6f);
        step();step();
        for(int lost:{-1,0,1,2}){
            if(lost>=0){
                writeAt(uintptr_t(real.app)+0x220+8*lost,uintptr_t{});
                ++g_story_dresses;step();
            }
            // All three synthetic actors share the active model here.
            // Confirmed tone is shared by model, unlike an F5 draft.
            assert(worn==expected && value(peer,0)==(j?50:-30));
            for(int z:{0,1,2,4})assert(value(real,z)==(j?50:-30) && value(real,z,1)==(j?-20:20));
        }
    }
    set(A_SKIN,0,0,true);set(A_WARMTH,0,0,true);step();step();
    assert(!value(real,0) && !value(real,0,1));
    puts("PASS J/L/J tone and warmth across both mesh modes, 18 dropped layers and reset");
}
int main(){
    setbuf(stdout,nullptr);init();crowdedTints();
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        g_who_played=g_cc_who=who;
        puts(cc_other()?"Jason":"Lucia");
        controls();mesh();clothing();skinCases(false);skinCases(true);waistCases();UN_SKIN.clear();proportions();surfaceCases();
    }
    toneSwitch();
}
