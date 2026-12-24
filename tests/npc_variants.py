"""Game-free production menu, enumeration, preview, I/O and world profile replay."""
from pathlib import Path
import tempfile,subprocess,collections

root=Path(__file__).resolve().parents[1]
src=root/"source/src"
plugin=(src/"plugin.cpp").read_text()
editor=(src/"creator.inc").read_text()
def part(s,a,b):
    i=s.index(a)
    return s[i:s.index(b,i)]
models=[s.split("=")[0].strip() for s in (root/"plugins/modmee_people.txt").read_text().splitlines() if s and not s.startswith("#")]
groups=collections.Counter(m.split("_",1)[0] for m in models)
assert len(models)==len(set(models))==2198 and all(groups[k] for k in ["cs","g","a","s"])
print("Shipped model rows by prefix (not game category IDs)",groups)
assert "nc.push_u64(kit);" in part(plugin,"std::string spawn_ped(","int spawn_poll(")
assert "spawn_ped(model,pos,0.f,d.task,kit)" in editor
assert "variants::prepare(d)" in editor and "variants::attach();" in editor
assert "variants::tick();" in editor and "variants::press(r)" in editor
assert "if (e.look && e.variant.empty())" in editor and "hold_outfit(e.look,e.kit)" in editor
assert "if (e.variant.empty()) npc_look_split(e)" in editor
assert "if (g_npc.variant) variants::attach();" in editor
code=r'''
#include "core/npc_variant.hpp"
#include "core/document.hpp"
#include "core/snapshot.hpp"
#include <cassert>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <unordered_set>
namespace fs=std::filesystem;
namespace vise {struct NativeHandle {uint64_t lo=0,hi=1;bool valid()const{return lo!=0;}};}
using H=vise::NativeHandle;
int checks=0;
#define CHECK(...) do{++checks; assert((__VA_ARGS__));}while(0)
''' + part(plugin,'struct Item {','bool g_pool_ok') + r'''
using L=modmee::npc::Look<Item>;
using Id=std::pair<uint64_t,uint64_t>;
struct {uint32_t n;bool fail=false;uint32_t idx=0;} list;
std::vector<std::pair<uint32_t,bool>> kits;
uintptr_t outfit_list(uint64_t){return 100;}
uintptr_t g_base=0;
struct {uintptr_t rva=(uintptr_t)outfit_list;} S_PED_OUTFIT_LIST;
template<class T> bool rd(uintptr_t p,T& out){
    if(p==104){out=list.n;return true;}
    if(p==108){out=static_cast<T>(1000);return true;}
    auto i=(p-1000)/32;
    if(i>=kits.size() || (list.fail && i==list.idx))return false;
    out=(p-1000)%32==24?kits[i].second:kits[i].first;
    return true;
}
''' + part(plugin,'std::vector<std::pair<uint32_t, bool>> model_outfits(', 'bool model_outfit_id(') + r'''
bool g_load_now=false,g_load_screen=false,g_wear_ok=true,g_pool_ok=true,g_shape_ok=true,g_spawn_ok=true,g_su_reselect=false,g_npc_browse=true;
constexpr int S_MODEL_REQUEST_RELEASE=1,CC_DOLL_JASON=11,INVALID_MODEL_ID=-1,WD_N=50;
constexpr float CC_MIN_CTL=-.5f,CC_MAX_CTL=1.5f,CC_MIN_SIZE=.942f,CC_MAX_SIZE=1.25f;
bool site_ok(int){return true;}
std::vector<uint64_t> g_copy_models{12};
uint32_t g_load_over_gen=2,g_who_played=1;
bool model_child(uint64_t m){return m==8;}
bool not_offered(uint64_t m){return m==9;}
int model_id_of(uint64_t m){return m==10?-1:7;}
bool src_adult(const std::vector<Item>& items,uintptr_t,uint64_t,std::string&,float size=1.4){
    return size>=1.3 && std::none_of(items.begin(),items.end(),[](auto i){return i.h==666;});
}
L source,copy,other;
bool unstable=false,refuse=false,incomplete=false,loaded=true;
std::map<uint32_t,std::vector<Item>> pool;
int serial=0,writes=0;
L& actor(H h){if(h.lo==4)return other;assert(h.lo==2||h.lo==3);return h.lo==2?source:copy;}
bool exists(H h){return h.valid();}
uint64_t entity_model(H h){return actor(h).model;}
uintptr_t ped_ptr_by_handle(H h){return h.lo*1000;}
uint64_t generation=1;
H entity_guid(uintptr_t p){return {p/1000,generation};}
namespace vise {
struct Vec3 {float x=0,y=0,z=0;};
struct NativeCall {void push_i32(int){} Vec3 return_vec3(){return {};}};
}
bool g_cg_rad=false,cross=false;
bool call(uint64_t,vise::NativeCall&){return true;}
vise::Vec3 coords_of(H h){return {0,h.lo==1?0.f:((h.lo==2)!=cross?1.f:2.f),0};}
uint32_t coll_new(){pool[++serial]={};return serial;}
bool coll_valid(uint32_t c){return c!=0xffffffff;}
void coll_release(uint32_t c){assert(pool.erase(c)==1);}
bool coll_capture(uint32_t c,H h){pool[c]=actor(h).outfit;if(unstable)pool[c][0].v=serial;return true;}
bool coll_capture_appearance(uint32_t c,H h){pool[c]=actor(h).appearance;return true;}
auto coll_items(uint32_t c,bool* ok){*ok=!incomplete;return pool.at(c);}
uint32_t equipped_outfit(H h){return actor(h).kit;}
float frame_of(uintptr_t p){return actor(entity_guid(p)).frame;}
auto read_body(uintptr_t p){return actor(entity_guid(p)).controls;}
bool safe_read(uintptr_t p,float* mat,size_t){mat[7]=mat[11]=actor(entity_guid(p-64)).size-1;return true;}
void insert_items(uint32_t c,const std::vector<Item>& items,int* bad,void*,std::vector<uint32_t>* out=nullptr);
bool stream_start(uint32_t c,Id& req){req={c,4};return true;}
bool request_loaded(Id){return loaded;}
bool stream_apply(H h,uint32_t c,Id req){
    assert(h.lo==3 && req.first==c);
    ++writes;
    copy.outfit=pool.at(c);
    copy.appearance={copy.outfit[0],copy.outfit[1]};
    copy.hair={{1,201+copy.outfit[0].v}};
    return true;
}
uintptr_t real_player_ptr(){return 1000;}
bool in_owner_script(uintptr_t){return true;}
double g_now=10;
void logf(const char*,...);
// The game gives a piece only while the outfit it comes from is in memory. Pieces without a home are always there.
using Outfit=std::pair<uint64_t,uint32_t>;
std::map<uint32_t,Outfit> home;
std::map<uint32_t,uint64_t> owners;  // the pieces the shipped table knows one person for
std::map<Outfit,double> memory;      // asked for since
double streaming=0;                  // how long an outfit takes to come in
size_t most=0;
int hold_outfit(uint64_t m,uint32_t k=0){
    auto it=memory.emplace(Outfit{m,k},g_now).first;
    most=std::max(most,memory.size());
    return g_now-it->second>=streaming?2:0;
}
bool hold_known(uint64_t m,uint32_t k){return memory.count({m,k})!=0;}
void hold_drop(uint64_t m,uint32_t k){CHECK(memory.erase({m,k})==1);}
uint64_t outfit_owner(uint32_t h){auto it=owners.find(h);return it==owners.end()?0:it->second;}
bool contains(const std::vector<Item>& v,uint32_t h){return std::any_of(v.begin(),v.end(),[&](auto i){return i.h==h;});}
bool npc_same_body(const std::vector<Item>& a,const std::vector<Item>& b){  // 1 and 2 are the head and the body
    for(uint32_t h:{1u,2u})if(contains(a,h)!=contains(b,h))return false;
    return contains(b,1)||contains(b,2);
}
void insert_items(uint32_t c,const std::vector<Item>& items,int* bad,void*,std::vector<uint32_t>* out){
    *bad=0;
    for(auto i:items){
        auto it=home.find(i.h);
        auto in=it==home.end()?memory.end():memory.find(it->second);
        if(refuse || (it!=home.end() && (in==memory.end() || g_now-in->second<streaming))){++*bad;if(out)out->push_back(i.h);}
        else pool[c].push_back(i);
    }
}
fs::path g_dir=".";
FILE* _wfopen(const char* f,const wchar_t* mode){return fopen(f,mode[0]=='r'?"rb":"wb");}
constexpr int MOVEFILE_WRITE_THROUGH=1,MOVEFILE_REPLACE_EXISTING=2,ERROR_FILE_NOT_FOUND=2;
int GetLastError(){return errno;}
bool DeleteFileW(const char* p){return !remove(p);}
bool MoveFileExW(const char* a,const char* b,int flags){
    if(!(flags&2)&&fs::exists(b))return false;
    return rename(a,b)==0;
}
#include "snapshot_files.inc"
struct WearSet{};
bool wd_read_line(const char*,WearSet&){return false;}
void wd_write(FILE*,const WearSet&){}
fs::path npc_file(uint64_t){return "world.txt";}
''' + part(editor,'struct NpcEdit {','std::vector<NpcEdit> g_npc_edits') + part(editor,'struct CcNpc {','// The pieces that make the body') + r'''
struct CcDoll{
    enum Status {Off,On,Setup} st=Off;
    bool want=false;
    uint64_t model=0;
    H h{3};
    uint32_t want_who=0,coll=0xffffffff;
    int mir=0;
    double at=0,mir_at=0;
    uintptr_t owner=1,ptr=0;
    float up=0;
    Id req;
    std::vector<Item> mirror;
} g_doll;
''' + part(plugin,'struct CtlFight {','extern uint64_t g_src_active') + r'''
struct IdOut{};
struct PendingOutfit{};
''' + part(editor,'struct PeSession {','extern bool g_npc_browse') + r'''
enum {P_PEOPLE=-2,P_BODY=-1,A_SEARCH=77};
struct {int page=P_PEOPLE,sel=0,top=0,f_age=0,f_skin=0,f_sex=0;bool open=true,cmp=false;std::string search;} g_cc;
struct {bool on=false;uint32_t who=1;}g_subj;
std::string g_cc_note;
bool g_ccam_doll_auto=true;
int g_ccam_show=0,g_ccam_doll_up=0;
uint32_t npc_who(uint64_t m){return uint32_t(m);}
struct CcRow {int act,arg;std::string name;uint64_t transaction=0;};
struct CcView {std::string keys;std::vector<CcRow> rows;};
void cc_row(CcView& v,int,const std::string& s,int act=0,int arg=0,const std::string& hint=""){v.rows.push_back({act,arg,s});}
std::vector<std::pair<std::string,std::string>> g_people={{"cs_a","Same"},{"g_b","Same"},{"a_c","Other"}};
std::vector<uint64_t> cc_people_hashes(){return {20,21,22};}
std::vector<int> cc_face_people(){return {0,1,2};}
void su_prev_back(const char*){}
bool ol_busy(){return false;}
H real_player_ped(){return {1};}
uint64_t g_near_skip_model=0;
std::vector<uintptr_t> g_near_skip;
std::map<uintptr_t,int> g_editor_peds;
uintptr_t cc_doll_ptr(){return 3000;}
bool nearest_person(H,uintptr_t& p,H& h,uint64_t& m,float& d,float reach){
    assert(reach==4 && g_near_skip.at(0)==3000);
    for(auto id:{2u,4u}) {
        p=id*1000;if(std::find(g_near_skip.begin(),g_near_skip.end(),p)!=g_near_skip.end())continue;
        h={id};m=actor(h).model;d=coords_of(h).y;return true;
    } return false;
}
std::vector<NpcEdit> g_npc_edits;
bool hc_variant_ids(uintptr_t p,std::vector<Item>& ids){
    auto& x=actor(entity_guid(p));ids=x.hair;return x.hairRead;
}
#include "npc_variants.inc"
#include "npc_variant_menu.inc"
''' + part(editor,'bool npc_read(const std::filesystem::path&','void npc_load_all()') + part(editor,'bool pe_persist(', '// Save: what differs') + r'''
using namespace variants;
void click(int act,int arg=0){
    CcView v;rows(v);
    for(auto& r:v.rows)if(r.act==act&&r.arg==arg){CHECK(press(r));return;}
    assert(false);
}
L sample(unsigned v){
    L x;
    x.model=21;x.frame=1;x.size=1;x.kit=99;
    x.outfit={{1,v},{2,v+1},{3,8},{4,3}};
    x.appearance={x.outfit[0],x.outfit[1]};
    x.hairRead=true;x.hair={{1,201+v}};
    for(unsigned i=1;i<=21;i++)x.controls.emplace_back(i,(i+v)/100.f);
    return x;
}
void setup(){
    g_doll.st=CcDoll::Setup;
    g_doll.at=g_now-1;
    copy=sample(0);
}
void logf(const char*,...){}
void set_param(uintptr_t st,uint32_t id,float value){
    assert(st==3000);
    for(auto& p:copy.controls)if(p.first==id){p.second=value;return;}
    assert(false);
}
void apply_controls(){
    auto& s=g_pe;
    for(auto [id,v]:copy.controls)s.base_of[id]=v;
    auto p=g_doll.ptr,st=p;
''' + part(editor[editor.index('void pe_tick()'):],'    const auto cur = read_body(p);','    for (uint32_t id : s.back)') + r'''
}
void finish(){
    g_doll.st=CcDoll::On;
    g_pe.on=true;g_pe.session=17;g_pe.model=copy.model;
    attach();
    apply_controls();g_pe.base_ok=true;
    g_now+=2;tick();
    CHECK(ui.checked && ui.matched && !g_pe.dirty);
}
void cancel(){
    click(Back);
    CHECK(!g_doll.want && !g_pe.dirty);
    g_pe={};g_doll={};tick();
    CHECK(!ui.returning && !fs::exists("world.txt"));
}
void replay(const L& expected){
    setup();
    CHECK(prepare(g_doll)==Result::Waiting && g_doll.mir==2);
    loaded=false;CHECK(prepare(g_doll)==Result::Waiting);loaded=true;
    CHECK(prepare(g_doll)==Result::Waiting && g_doll.mir==3);
    g_now+=1;
    CHECK(prepare(g_doll)==Result::Ready);
    finish();
    CHECK(copy==expected && ui.target==expected && pool.empty());
}
int main(){
    kits={{5,false},{0,false},{99,false},{99,true},{101,false}};list.n=kits.size();
    CHECK(catalogue(21)==Kits({{5,false},{99,true},{101,false}}));
    list.fail=true;list.idx=2;CHECK(catalogue(21).empty());list.fail=false;
    list.n=1025;CHECK(catalogue(21).empty());list.n=kits.size();
    for(auto m:{0,8,9,10,11,12})CHECK(catalogue(m).empty());
    for(bool* f:{&g_spawn_ok,&g_pool_ok,&g_wear_ok,&g_shape_ok}){
        *f=false;CHECK(catalogue(21).empty()&&!start(sample(1)));*f=true;
    }
    CHECK(press({Open,0,""}));
    click(Model,1);
    CHECK(ui.model==21 && ui.kits.size()==3);
    click(Kit,1);setup();
    CHECK(g_npc.worn_kit==99);
    copy.kit=5;
    CHECK(prepare(g_doll)==Result::Waiting && writes==0);
    g_now+=16;CHECK(prepare(g_doll)==Result::Failed && writes==0);cancel();
    click(Kit,1);setup();
    CHECK(prepare(g_doll)==Result::Ready && !writes);
    finish();cancel();
    click(Kit,1);replay(sample(0));
    copy.outfit[0].v++;
    g_now+=2;tick();
    CHECK(!ui.equipped && !ui.matched);
    cancel();
    click(Kit,1);replay(sample(0));cancel();
    click(Back);
    printf("PASS catalogue and stock preview including non-first ID, wrong kit, replay and back (%d checks)\n",checks);
    L a=sample(3),b=sample(7);
    source=a;other=b;click(Find);
    CHECK(ui.suggested==0 && ui.crowd.size()==2 && !ui.captured.model);
    click(SelectAdult,1);CHECK(!ui.captured.model);
    CcView staleView; rows(staleView);click(Find);
    for(auto r:staleView.rows)if(r.act==ConfirmAdult)press(r);
    CHECK(!ui.captured.model);
    click(SelectAdult,0);generation++;click(ConfirmAdult,0);generation--;
    CHECK(ui.crowd.empty()&&!ui.captured.model);
    click(Find);click(SelectAdult,0);source=b;click(ConfirmAdult,0);
    CHECK(ui.crowd.empty()&&!ui.captured.model);
    source.model=8;click(Find);CHECK(ui.crowd.size()==1 && ui.crowd.front().ptr==4000);
    click(SelectAdult,0);++g_load_over_gen;click(ConfirmAdult,0);
    CHECK(!ui.captured.model);source=a;
    click(Find);cross=true;click(SelectAdult,1);click(ConfirmAdult,1);
    CHECK(ui.captured==b && ui.page==Browser::Preview);cancel();click(Back);
    printf("PASS frozen crowd, collinear occlusion, stale row, slot generation, outfit, eligibility, load, crossing\n");
    for(const auto& x:{a,b}){
        source=x;click(Nearby);
        CHECK(ui.captured==x);
        replay(x);
        click(Save,17);click(Export,17);
        CHECK(source==x);
        cancel();
        printf("PASS capture, preview, save, export model=%llu kit=%u variant=%u id=%s\n",
            (unsigned long long)x.model,x.kit,x.outfit[0].v,hex(digest(x.encode())).c_str());
    }
    fs::rename(folder("saved"),"first-user");
    for(const auto& f:fs::directory_iterator(folder("export")))fs::copy(f.path(),folder("import")/f.path().filename());
    std::ofstream(folder("import")/"bad.mmnpc")<<"MMNPC 9\n";
    click(Library);
    CHECK(ui.entries.size()==2 && ui.invalid==1 && ui.entries[0].incoming && ui.entries[1].incoming);
    CHECK(ui.entries[0].look!=ui.entries[1].look);
    for(const auto& x:{a,b}){
        int i=ui.entries[0].look==x?0:1;
        click(Record,i);replay(x);click(Save,17);cancel();
        printf("PASS import, replay and save equality %s\n",hex(digest(x.encode())).c_str());
    }
    Look scratch=b;
    auto bytes=a.encode();
    for(size_t i=0;i<bytes.size();i++){
        CHECK(!L::decode(bytes.substr(0,i),scratch) && scratch==b);
        auto corrupt=bytes;corrupt[i]^=1;
        CHECK(!L::decode(corrupt,scratch) && scratch==b);
    }
    CHECK(!L::decode(bytes+"x",scratch));
    CHECK(!L::decode(std::string(L::limit+1,'x'),scratch));
    auto reordered=a;
    std::reverse(reordered.outfit.begin(),reordered.outfit.end());
    CHECK(a.matches(reordered));
    reordered.kit=3;CHECK(!a.matches(reordered));
    auto bad=a;bad.controls.push_back(bad.controls[0]);CHECK(!bad.valid());
    bad=a;bad.controls[0].second=NAN;CHECK(!bad.valid());
    bad=a;bad.outfit.resize(256);CHECK(!bad.valid());
    bad=a;bad.appearance[0].h=666;CHECK(!acceptable(bad));
    bad=a;bad.appearance.clear();CHECK(bad.valid()&&!bad.matches(bad));
    bad=a;bad.hairRead=false;CHECK(!bad.matches(bad));
    bad=a;bad.hair[0].v++;CHECK(!a.matches(bad));
    bad=a;bad.skin=-101;CHECK(!bad.valid());
    bad=a;bad.controls.clear();CHECK(!bad.matches(bad));
    source=a;unstable=true;CHECK(!variants::read({2},2000,21,scratch));unstable=false;
    incomplete=true;CHECK(!variants::read({2},2000,21,scratch));incomplete=false;
    CHECK(!variants::read({2},3000,21,scratch) && scratch==b);
    click(Record,0);setup();refuse=true;
    const int written=writes;
    CHECK(prepare(g_doll)==Result::Waiting);   // the other outfits of the model are tried first
    auto end=Result::Waiting;
    for(int i=0;i<200 && end==Result::Waiting;++i){g_now+=.2;end=prepare(g_doll);}
    CHECK(end==Result::Failed && writes==written && !ui.why.empty());refuse=false;CHECK(pool.empty());cancel();
    click(Record,0);setup();++g_load_over_gen;CHECK(prepare(g_doll)==Result::Failed);cancel();
    auto x=ui.entries[0].look;
    click(Record,0);replay(x);click(Keep,17);
    CHECK(g_pe.dirty && g_cc.page==P_BODY && !fs::exists("world.txt"));
    NpcEdit e,restored;
    e.model=e.look=x.model;e.variant=g_pe.variant;
    CHECK(pe_persist(e,"adult",false) && npc_read("world.txt",restored));
    CHECK(restored.variant==x.encode() && restored.look_items==x.pieces() && restored.kit==99 && restored.look_dofs==x.controls);
    std::ofstream("old.txt")<<"model 15\nlook 14\nsize 1.02\n";
    NpcEdit old;
    CHECK(npc_read("old.txt",old) && old.model==21 && old.look==20 && old.variant.empty());
    CHECK(pool.empty() && source==a);
    printf("PASS malformed inputs, missing reads, refused item, stale load, draft commit, world reload, legacy. %d total checks, %d private stream writes\n",checks,writes);
}
'''
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/'variants'
    subprocess.run(['clang++','-std=c++20','-fsanitize=address,undefined','-fno-sanitize-recover=all',
                    '-I',src,'-x','c++','-','-o',exe],input=code,text=True,check=True)
    subprocess.run([exe],cwd=d,check=True)
