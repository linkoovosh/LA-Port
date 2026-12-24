"""The person beside the player, picked with "Nearest person": the look must stay after that person walks off.

The game gives a person's pieces only while the outfit they come from is in memory: worn by somebody in the world, or
asked for by the mod. Compiled here from the production source: the pick (exact_pick.inc), the requests of Lucia's look
(plugin.cpp), and what is held for Jason's (other_look.inc, creator.inc, wear_ui.inc). The game is a stand-in with one
model in two outfits.
"""
from pathlib import Path
import subprocess, tempfile

root=Path(__file__).resolve().parents[1]
src=root/'source/src'
plugin,other,editor,wear=[(src/n).read_text() for n in ('plugin.cpp','other_look.inc','creator.inc','wear_ui.inc')]
def part(text,start,end):
    i=text.index(start)
    return text[i:text.index(end,i)]
def fn(text,start):
    return part(text,start,'\n}\n')+'\n}\n'

code=r'''
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>
#include "core/redress.hpp"
int checks=0,failed=0;
#define TELL(ok,...) do{++checks;if(!(ok)){++failed;printf("FAILED: ");printf(__VA_ARGS__);printf("\n");}}while(0)
#define CHECK(x) TELL(x,"line %d: %s",__LINE__,#x)
struct Item{uint32_t h=0,v=0;bool operator==(const Item&)const=default;};
using Row=std::vector<Item>;
bool contains(const Row& r,uint32_t h){return std::any_of(r.begin(),r.end(),[&](auto& i){return i.h==h;});}
namespace vise{struct NativeHandle{uint64_t lo=0,hi=0;bool valid()const{return lo!=0;}};}
using Ped=vise::NativeHandle;
constexpr uint32_t INVALID_MODEL_ID=0x3FFFFF,PERSCHAR_JASON=0x072b3ff4,PERSCHAR_LUCIA=0xd058819f,OL_JASON=PERSCHAR_JASON;
constexpr uint16_t MODEL_REQUEST_INDEX_MASK=0x3FFF;
constexpr uint64_t DEFAULT_SOURCE_MODEL=1,M=0x21;
constexpr uint32_t FIRST=99,WORN=102;                 // the model's outfits: the first one, and the one the person wears
constexpr uint32_t HEAD=1,BODY=2,LEGS=3,DRESS=10;
double g_now=1000;
void logf(const char*,...){}
struct IdOut{uint32_t v[4]{};};
struct SpawnTask{};
struct Owner{};
namespace story_body{struct LookProof{};}
namespace modmee{template<class A,class B>struct Delivery{void reset(){}};}

// ---- the game ----
bool standing=true;                                   // the person is still beside the player
std::map<uint16_t,std::pair<uint32_t,uint32_t>> words;  // requests for a model with an outfit
std::set<uint64_t> models;                            // requests for a model alone
uint16_t next_word=0;
bool g_wear_ok=true;
uint32_t model_id_of(uint64_t m){return static_cast<uint32_t>(m);}
std::vector<std::pair<uint32_t,bool>> model_outfits(uint64_t m){return m==M?std::vector<std::pair<uint32_t,bool>>{{FIRST,true},{WORN,true}}:std::vector<std::pair<uint32_t,bool>>{};}
bool model_outfit_id(uint32_t,uint32_t kit,IdOut& o){o.v[0]=kit;return kit!=0;}
uint16_t request_model_wearing(uint32_t mid,const IdOut& o){words[++next_word]={mid,o.v[0]};return next_word;}
bool model_outfit_loaded(uint32_t mid,const IdOut& o){for(auto& [w,x]:words)if(x==std::pair{mid,o.v[0]})return true;return false;}
void request_model(uint64_t m){models.insert(m);}
bool model_loaded(uint64_t m){return standing || models.count(m) || std::any_of(words.begin(),words.end(),[&](auto& w){return w.second.first==m;});}
void ol_word_drop(uint16_t& w){words.erase(w);w=0;}
bool gives(uint32_t h){                               // does the game give this piece now?
    if(standing)return true;
    for(auto& [w,x]:words)if(x.first==M && (h!=DRESS || x.second==WORN))return true;
    return false;
}
bool gives(const Row& r){return !r.empty() && std::all_of(r.begin(),r.end(),[](auto& i){return gives(i.h);});}

// ---- the world and the rest of the mod ----
const Row person{{HEAD,7},{BODY,7},{LEGS,7},{DRESS,7}};
Row capture(Ped){return person;}
uint32_t equipped_outfit(Ped){return WORN;}
bool exists(Ped p){return p.valid();}
uintptr_t player_ptr(){return 5;}
uintptr_t real_player_ptr(){return 5;}
uintptr_t cc_doll_ptr(){return 0;}
Ped player_ped(){return {5,0};}
uintptr_t ped_ptr_of(Ped p,uint64_t){return p.lo;}
std::vector<uintptr_t> g_near_skip;uint64_t g_near_skip_model=0;
bool nearest_person(Ped,uintptr_t& p,Ped& h,uint64_t& m,float& d){p=77,h={77,0},m=M,d=1;return true;}
bool src_adult(const Row&,uintptr_t,uint64_t,std::string&,float=-1.f){return true;}
float src_stature(uintptr_t){return 1.7f;}
float frame_of(uintptr_t){return 1.f;}
std::vector<std::pair<uint32_t,float>> read_body(uintptr_t){return {{1,.5f}};}
std::map<uint32_t,Row> colls;uint32_t coll_next=1;
uint32_t coll_new(){colls[++coll_next];return coll_next;}
bool coll_valid(uint32_t c){return c!=0xFFFFFFFF && colls.count(c);}
bool coll_capture_appearance(uint32_t c,Ped){colls[c]={person[0],person[1],person[2]};return true;}
Row coll_items(uint32_t c){return colls[c];}
bool coll_insert(uint32_t c,uint32_t h,uint32_t v){if(!gives(h))return false;colls[c].push_back({h,v});return true;}
void coll_release(uint32_t c){colls.erase(c);}
bool internal_request(uint32_t){return true;}
std::pair<uint64_t,uint64_t> coll_request_id(uint32_t c){return {c,1};}
void ol_drop(uint32_t& c){if(coll_valid(c))coll_release(c);c=0xFFFFFFFF;}

struct Config{bool enabled=true,picked=true,picked_seen=true,capture_shape=true;uint64_t src_model=DEFAULT_SOURCE_MODEL,head_model=0;uint32_t src_kit=0,source_kit=0;} g_cfg;
bool src_default(){return g_cfg.src_model==DEFAULT_SOURCE_MODEL;}
void ini_set(const char* k,const char* v){
    if(!strcmp(k,"source_model"))g_cfg.src_model=!strcmp(v,"0")?DEFAULT_SOURCE_MODEL:strtoull(v,nullptr,16);
    if(!strcmp(k,"source_kit"))g_cfg.source_kit=static_cast<uint32_t>(strtoul(v,nullptr,16));
}
void load_cfg(bool){g_cfg.src_kit=g_cfg.source_kit?g_cfg.source_kit:FIRST;}
struct {bool on=false,cross=false;double since=0;} g_subj;
struct {bool on=false;} g_pe;
struct {bool open=false;} g_cc;
uint32_t g_who_played=0,g_cc_who=0,g_load_over_gen=0;
bool who_fresh(){return true;} bool hv_on(){return false;}
std::atomic<int> g_bc_want{-1};
double g_bc_head_next=0;
std::string g_cc_note;
void lc_arm(int){} void lc_cancel(){} void cc_touch(){}
void full_target(uint32_t,uint64_t){}
bool full_reselect(uint32_t){return false;}
void complete_look_legs(uint64_t,Row&){}
namespace body_preset{struct{bool body=false;}saved;void select(std::initializer_list<int>){}}
void save_shape(){} void look_save(){} void load_shape(){} void old_load(){} void old_save(){} void restore_shape(uintptr_t){}
bool is_wearable(uint32_t){return true;}
bool head_on(){return false;} bool head_step(){return true;} bool head_resident(){return true;}
void src_head_from(const Row&){}
struct{struct{void reset(){}}delivery;}g_look_backend;
std::unordered_set<uint32_t> g_nostick,g_stuck,g_old;
std::vector<std::pair<std::string,double>> g_want_recent;
int g_head_active_=0;uint64_t g_head_active=0;
uint16_t g_old_word=0,g_head_word=0,g_old_head_word=0;uint32_t g_old_hold=0xFFFFFFFF,g_pending=0xFFFFFFFF;
void old_release(){ol_word_drop(g_old_word);ol_drop(g_old_hold);}
bool g_head_tried=false;uint32_t g_head_id=0;IdOut g_head_outfit{};double g_head_req_at=0;
uint32_t g_src_head=0;float g_src_frame=0;uint64_t g_src_active=0;bool g_src_force=false,g_capture_done=false;double g_src_since=0;
double g_keep_next=0,g_lost_at=-1;bool g_was_enabled=true;
'''+(part(plugin,'uint32_t g_src_kit = 0;','void live_begin(') if 'uint32_t g_src_kit = 0;' in plugin else '')+part(plugin,'enum class Stage {','bool g_applied_once = false')+r'''
bool g_shape_tried=false;std::string g_last_want_dump;int g_fail_streak=0;
'''+part(plugin,'struct PersonRead {','std::filesystem::path person_file(')+r'''
std::map<uint64_t,PersonRead> records;
void person_save(const PersonRead& r){records[r.model]=r;}
bool person_load(uint64_t m,PersonRead& r,std::string* =nullptr){r={};if(!records.count(m))return false;r=records[m];return true;}
'''+(fn(plugin,'uint32_t person_kit(') if 'uint32_t person_kit(' in plugin else '')+r'''
Row ol_pieces(const Row& all,uint64_t){Row out;for(auto& i:all)if(i.h!=DRESS)out.push_back(i);return out;}
'''+part(plugin,'bool src_resident()\n','void keep_src()\n')+fn(plugin,'bool wait_model_step(')+fn(plugin,'void source_reset()\n')+\
part(other,'struct OlState {','void ol_word_drop(')+r'''
bool ol_on(){return g_ol.st!=OlState::Off;}
bool ol_busy(){return g_ol.st!=OlState::Off && g_ol.st!=OlState::On;}
void ol_stop_replay(){}
void OlState::pin_clothes(const Row& all){exact=true;exact_clothes.clear();for(auto& i:all)if(i.h==DRESS)exact_clothes.push_back(i);}
void ol_ask(int,uint64_t m,const char*){g_ol.word_old=g_ol.word;g_ol.word=0;g_ol.model=m;g_ol.st=OlState::Find;}
'''+fn(other,'bool ol_try_cached(uint64_t model)')+part(editor,'struct OutfitHold {','int hold_outfit(')+fn(editor,'int hold_outfit(')+\
fn(wear,'int wd_hold_look(uint32_t who)\n{')+(src/'exact_pick.inc').read_text()+r'''
void clear(uint32_t who)
{
    standing=true;words.clear();models.clear();colls.clear();g_holds.clear();records.clear();
    g_ol=OlState{};g_ol.who=who;g_cfg=Config{};g_src_items.clear();g_wear_word=0;g_wear_tried=false;g_src_id=INVALID_MODEL_ID;
    g_who_played=g_cc_who=who;g_stage=Stage::Ready;g_lost_at=-1;g_keep_next=0;g_cc_note.clear();g_now+=100;
}
bool pick(bool jason)
{
    live_begin(jason,false);
    for(int n=0;n<60 && g_live_pick.donor.valid();++n){g_now+=.05;live_tick();}
    return g_cc_note=="Selected person read.";
}
int main()
{
    // 1. Lucia. The person walks off, and she is dressed anew ten times a second as the look machine does: every piece
    //    of the look has to be given by the game.
    clear(PERSCHAR_LUCIA);
    CHECK(pick(false));
    CHECK(g_stage==Stage::Ready && g_src_items==person && gives(g_src_items));
    CHECK(records[M].kit==WORN);
    standing=false;
    int refused=0;
    for(int n=0;n<850;++n){
        g_now+=.1;
        if(gives(g_src_items))continue;
        ++refused;
        src_gone("her items were refused");
    }
    TELL(refused==0,"Lucia: her look is refused for %.0f of 85 s after the person walked off",refused*.1);
    TELL(model_outfit_loaded(M,IdOut{{WORN}}),"Lucia: the outfit the person wore is not asked for");
    CHECK(src_resident());
    // ... and after the next pick the outfit of the last one is let go
    const auto held=words.size();
    standing=true;
    CHECK(pick(false));
    old_release();                                    // (the look is on: plugin.cpp lets the last one go)
    CHECK(words.size()==held);

    // 2. Jason: his machine wears the pieces and the clothes of the person; what is held has to be the outfit they are from.
    clear(PERSCHAR_JASON);
    CHECK(pick(true));
    CHECK(g_ol.st==OlState::Hold && g_ol.model==M && g_ol.exact_clothes.size()==1);
    g_ol.st=OlState::On;
    standing=false;
    int waited=0;
    refused=0;
    for(int n=0;n<200;++n){
        g_now+=.1;
        if(wd_hold_look(PERSCHAR_JASON)==0){++waited;continue;}
        refused+=!gives(g_ol.items) || !gives(g_ol.exact_clothes);
    }
    TELL(refused==0,"Jason: the clothes of the look are refused for %.0f of 20 s after the person walked off",refused*.1);
    CHECK(waited<20 && words.size()==1);

    // 3. A person read before: the record tells the outfit. One from before 0.42.0, or with an outfit the model does not
    //    list any more, asks for the model's first as before.
    for(auto [kit,want]:std::vector<std::pair<uint32_t,uint32_t>>{{WORN,WORN},{0,FIRST},{777,FIRST}}){
        clear(PERSCHAR_JASON);
        standing=false;
        records[M]={M,1.7f,1.f,person,{{1,.5f}},true};
        records[M].kit=kit;
        CHECK(ol_try_cached(M) && g_ol.cached);
        TELL(model_outfit_loaded(M,IdOut{{want}}),"a recorded person: outfit %u is not asked for",want);
        g_ol.st=OlState::On;
        for(int n=0;n<20;++n){g_now+=.1;wd_hold_look(PERSCHAR_JASON);}
        CHECK(std::all_of(words.begin(),words.end(),[&](auto& w){return w.second.second==want;}));
    }
#ifdef HAVE_PERSON_KIT
    // 4. After a restart the saved look asks for the outfit again, as long as the record is still that read.
    CHECK(person_kit(M,{{DRESS,7}})==777);
    CHECK(person_kit(M,{{DRESS,7},{55,1}})==0 && person_kit(5,{})==0);
#endif
    printf("%d checks, %d failed\n",checks,failed);
    return failed!=0;
}
'''
if 'uint32_t kit = 0;' not in part(plugin,'struct PersonRead {','std::filesystem::path person_file('):
    code=code.replace('.kit==WORN','.items.size()==4').replace('records[M].kit=kit;','(void)kit;')  # (0.41.2 has no such field)
if 'uint32_t person_kit(' in plugin:
    code='#define HAVE_PERSON_KIT\n'+code
    assert 'g_ol.kit = person_kit(g_ol.model, g_ol.exact_clothes);' in fn(other,'void ol_load(uint32_t who)\n{')
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'near'
    subprocess.run(['clang++','-std=c++20','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all','-Wno-unused-value',
                    '-I',src,'-x','c++','-','-o',exe],input=code,text=True,check=True)
    subprocess.run([exe],check=True)
# a pick that cannot be taken gives the look worn before back with its outfit
fail=fn(other,'void ol_fail(const char* why)')
assert 'g_ol.kit = g_ol.prev_kit;' in fail
print('nearest person: PASS')
