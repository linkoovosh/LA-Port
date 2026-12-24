"""A picked person or head that cannot be put on: the look worn before stays.

Compiled from the production source: what a pick does to the settings (creator.inc cc_pick_head), the check for a changed
look, the wait for the person with the mix of two people, and the way back (plugin.cpp). The game and the settings file
are stand-ins. Up to 0.41.2 each of these cases ended on Lucia's own look with the look switched off.
"""
from pathlib import Path
import subprocess, tempfile

root=Path(__file__).resolve().parents[1]
src=root/'source/src'
plugin,editor=[(src/n).read_text() for n in ('plugin.cpp','creator.inc')]
def part(text,start,end):
    i=text.index(start)
    return text[i:text.index(end,i)]
def fn(text,start):
    return part(text,start,'\n}\n')+'\n}\n'

own_back=part(plugin,'            g_was_enabled = false;\n','            g_own_back_real = on_copy;')
code=r'''
#include <algorithm>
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
#include <utility>
#include <vector>
int checks=0,failed=0;
#define TELL(ok,...) do{++checks;if(!(ok)){++failed;printf("FAILED: ");printf(__VA_ARGS__);printf("\n");}}while(0)
struct Item{uint32_t h=0,v=0;bool operator==(const Item&)const=default;};
using Row=std::vector<Item>;
bool contains(const Row& r,uint32_t h){return std::any_of(r.begin(),r.end(),[&](auto& i){return i.h==h;});}
constexpr uint32_t INVALID_MODEL_ID=0x3FFFFF;
constexpr uint64_t DEFAULT_SOURCE_MODEL=1,ANDY=0xA1,VICKI=0xB2,CHILD=0xC3,UNREAD=0xD4,GONE=0xE5,ODD=0xF6;
constexpr float SRC_MIN_STATURE=1.3f;
double g_now=1000;
bool telling=false;
std::vector<std::string> told;
void logf(const char* f,...){char b[600];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);told.push_back(b);if(telling)puts(b);}
struct IdOut{uint32_t v[4]{};};
namespace vise{struct NativeHandle{uint64_t lo=0,hi=0;};}

// ---- the settings: written now, read by the next tick as in the mod ----
struct Config{bool enabled=true,capture_shape=false;uint64_t src_model=DEFAULT_SOURCE_MODEL,head_model=0;uint32_t src_kit=0,source_kit=0;};
Config g_cfg,on_disk;
int writes=0;
void ini_set(const char* k,const std::string& v){
    ++writes;
    if(!strcmp(k,"source_model"))on_disk.src_model=v=="0"?DEFAULT_SOURCE_MODEL:strtoull(v.c_str(),nullptr,16);
    if(!strcmp(k,"source_kit"))on_disk.source_kit=static_cast<uint32_t>(strtoul(v.c_str(),nullptr,16));
    if(!strcmp(k,"head_model"))on_disk.head_model=strtoull(v.c_str(),nullptr,16);
    if(!strcmp(k,"enabled"))on_disk.enabled=v!="0";
}
bool src_default(){return g_cfg.src_model==DEFAULT_SOURCE_MODEL;}
bool head_on(){return g_cfg.head_model && g_cfg.head_model!=g_cfg.src_model;}

// ---- people: a record or a saved look for some, one the mod may not use, one whose pieces the game refuses ----
struct PersonRead{uint64_t model=0;float stature=0,frame=0;Row items;std::vector<std::pair<uint32_t,float>> dofs;bool sure=false;uint32_t kit=0;};
Row pieces(uint64_t m){const auto n=static_cast<uint32_t>(m)<<8;return {{n+1,7},{n+2,7},{n+3,7},{n+4,7}};}
bool person_load(uint64_t m,PersonRead& r,std::string* why=nullptr){
    r={};
    if(m==CHILD){if(why)*why="adults only";return false;}
    if(m==UNREAD||m==GONE)return false;
    r={m,1.7f,1.f,pieces(m),{{1,.5f}},true};
    return true;
}
bool src_adult(const Row&,uintptr_t,uint64_t m,std::string& why,float=-1.f){if(m==CHILD)why="a child's head";return m!=CHILD;}
int wd_sex_of_model(uint64_t){return 1;}
bool body_side(uint32_t h){return (h&0xff)<3;}
bool is_wearable(uint32_t){return true;}
void complete_look_legs(uint64_t,Row&){}
bool look_load();
void look_save(){} void save_shape(){} void load_shape(){} void old_load(){} void old_save(){} void old_release(){} void restore_shape(uintptr_t){}
std::string look_path;const std::string& look_file(){return look_path;} void DeleteFileW(const char*){}
bool wait_model_step();
bool in_load(){return false;}
uintptr_t player_ptr(){return 5;}
std::map<uint32_t,Row> colls;uint32_t coll_next=1;
uint32_t coll_new(){colls[++coll_next]={};return coll_next;}
bool coll_valid(uint32_t c){return c!=0xFFFFFFFF && colls.count(c);}
bool coll_insert(uint32_t c,uint32_t h,uint32_t v){if(h>>8==ODD)return false;colls[c].push_back({h,v});return true;}
void coll_release(uint32_t c){colls.erase(c);}
bool internal_request(uint32_t){return true;}

// ---- the rest of the mod ----
struct {bool on=false,cross=false;} g_subj;
struct {struct{void reset(){}}delivery;}g_look_backend;
std::string g_cc_note;
int cancelled=0;
void lc_cancel(){++cancelled;}
void cc_failed_look(){} void hh_clear_targets(){}
std::unordered_set<uint32_t> g_old;
uint16_t g_old_word=0,g_head_word=0,g_old_head_word=0;
uint32_t g_old_hold=0xFFFFFFFF,g_pending=0xFFFFFFFF,g_head_id=INVALID_MODEL_ID,g_src_head=0;
float g_src_frame=0;
double g_lost_at=0,g_head_req_at=0;
bool g_head_tried=false;
uint64_t g_head_active=0;
uintptr_t g_base=0x140000000ull;
struct SpawnTask{};
std::set<uint32_t> g_nostick;std::map<uint32_t,int> g_stuck;
void src_head_from(const Row&){}
'''+part(plugin,'enum class Stage {','// shape capture')+\
part(plugin,'uint64_t g_src_active = 0;','void live_begin(bool jason, bool editor);')+\
fn(plugin,'void become_back(const char* why)')+fn(plugin,'void become_fail(const char* why)')+fn(plugin,'void source_reset()\n')+r'''
bool look_load(){                                     // the look file of an earlier start: some people have one
    if(g_cfg.src_model!=DEFAULT_SOURCE_MODEL && g_cfg.src_model!=CHILD && g_cfg.src_model!=ODD)return false;
    g_src_items=pieces(g_cfg.src_model);g_src_dofs={{1,.5f}};return true;
}
bool wait_model_step(){return g_cfg.src_model!=GONE && g_now-g_src_since>.4;}

// ---- the editor's row for another person's head ----
struct Person{std::string first,second;};
std::vector<Person> g_people{{"cs_andy","Andy"},{"cs_vicki","Vicki"},{"cs_child","Child"},{"s_unread","Unread"},{"cs_odd","Odd"}};
namespace vise::game{uint64_t model_hash64(const char* n){
    const std::string s=n;return s=="cs_andy"?ANDY:s=="cs_vicki"?VICKI:s=="cs_child"?CHILD:s=="s_unread"?UNREAD:s=="cs_odd"?ODD:0;}}
struct PTag{int skin=0;};
const PTag* cc_tag(const std::string&){return nullptr;}
void cc_body_tags(int& sex,int& skin){sex=1;skin=0;}
void cc_head_pick_end(){} void cc_touch(){}
bool cc_other(){return false;}
int cc_look_now(){return g_cfg.enabled && g_cfg.src_model==ANDY ? 0 : g_cfg.enabled && g_cfg.src_model==VICKI ? 1 : -1;}
namespace body_preset{struct{uint64_t body=0;}saved;void select(std::initializer_list<int>){saved.body=0;}}
'''+fn(editor,'void cc_pick_head(int k)\n')+r'''
int resets=0;
void tick()
{
    g_now+=.05;
    g_cfg=on_disk;
    const auto was=g_src_since;
    do{
'''+part(plugin,'    if (g_base && g_stage != Stage::Init) {\n        // "Become someone"','    if (g_stage == Stage::Init) {').replace('return;','break;')+\
part(plugin,'    if (g_stage == Stage::WaitModel) {\n        g_next = g_now + 0.05;','    if (g_stage == Stage::BuildSrc) {').replace('        return;\n    }\n','        break;\n    }\n')+r'''
    }while(false);
    resets+=g_src_since!=was;
    if(g_stage==Stage::BuildSrc && g_cfg.src_model==UNREAD)g_stage=Stage::Broken;  // (no copy of this one can be made)
    const bool on_copy=false;(void)on_copy;
    if(g_stage==Stage::Ready){
        if(g_cfg.enabled)g_was_enabled=true;
        else if(g_was_enabled){
'''+own_back+r'''
        }
    }
}
void run(double seconds){for(int n=int(seconds/.05);n>0;--n)tick();}
void pick(uint64_t m,uint64_t head=0){                // (become_tick: a person of the list)
    ini_set("head_model",head?std::to_string(0):"0");on_disk.head_model=head;
    on_disk.enabled=true;on_disk.src_model=m;on_disk.source_kit=0;g_src_force=true;
}
void wears(uint64_t m,uint64_t head=0){               // start: she wears this person's look
    colls.clear();g_cfg=on_disk=Config{};g_cfg.src_model=on_disk.src_model=m;g_cfg.head_model=on_disk.head_model=head;
    if(m==DEFAULT_SOURCE_MODEL)g_cfg.enabled=on_disk.enabled=false;
    g_src_active=m;g_head_active=head;g_src_force=false;g_src_since=g_now;g_stage=Stage::WaitModel;g_was_enabled=false;
    run(1);
    resets=writes=cancelled=0;told.clear();g_cc_note.clear();
}
bool on(uint64_t m,uint64_t head=0){return g_stage==Stage::Ready && g_cfg.enabled && g_cfg.src_model==m && g_cfg.head_model==head && !g_src_items.empty() &&
    std::all_of(g_src_items.begin(),g_src_items.end(),[&](auto& i){return i.h>>8==m || (head && i.h>>8==head);});}
void say(const char* what){
    TELL(false,"%s: the look is now %llx (enabled=%d, head from %llx), stage %d; note: %s",what,(unsigned long long)g_cfg.src_model,g_cfg.enabled,
         (unsigned long long)g_cfg.head_model,int(g_stage),g_cc_note.c_str());
}
#define KEEPS(what,ok) do{if(ok)++checks;else say(what);}while(0)
int main()
{
    // 1. The head of a person never read, or of one the mod may not use, onto Andy's whole look.
    wears(ANDY);
    KEEPS("start",on(ANDY));
    for(int k:{3,2}){
        cc_pick_head(k);
        TELL(!writes,"head of %s: %d settings were changed",g_people[k].second.c_str(),writes);
        run(3);
        KEEPS("head of a person that cannot be used",on(ANDY));
        TELL(g_cc_note.find(g_people[k].second)!=std::string::npos,"the page does not say why: %s",g_cc_note.c_str());
        wears(ANDY);
    }
    // ... and one that works goes on
    cc_pick_head(1);
    run(3);
    KEEPS("Vicki's head on Andy's look",on(ANDY,VICKI));

    // 2. A person the mod may not use, one the game never loads, one it gives no copy of, one whose pieces it refuses in a mix.
    for(auto [m,head,what]:std::vector<std::tuple<uint64_t,uint64_t,const char*>>{{CHILD,0,"a refused person"},{GONE,0,"a person that never loads"},
            {UNREAD,0,"a person that cannot be read"},{ODD,VICKI,"a mix the game does not take"},{VICKI,UNREAD,"a mix with a person never read"}}){
        wears(ANDY,VICKI);
        KEEPS("start of 2",on(ANDY,VICKI));
        pick(m,head);
        run(40);
        KEEPS(what,on(ANDY,VICKI));
        TELL(resets<=2,"%s: %d looks were loaded",what,resets);
        TELL(g_cc_note.find("worn before stays")!=std::string::npos,"%s: the page says: %s",what,g_cc_note.c_str());
        TELL(cancelled==1,"%s: the pick was not ended",what);
    }

    // 3. A second pick while the first one still loads: the look on her is still the one before both.
    wears(ANDY);
    pick(GONE);
    run(2);
    pick(CHILD);
    run(3);
    KEEPS("two picks in a row",on(ANDY));

    // 4. Her own look before the pick, or chosen while it loads: that one stays.
    wears(DEFAULT_SOURCE_MODEL);
    pick(CHILD);
    run(3);
    TELL(!g_cfg.enabled && g_cfg.src_model==DEFAULT_SOURCE_MODEL,"her own look: another one is on");
    wears(ANDY);
    ini_set("enabled","0");
    run(1);
    pick(GONE);
    run(30);
    TELL(!g_cfg.enabled,"her own look was chosen: the look before it came back");

    // 5. The look before cannot be made any more either: her own, no loop.
    wears(ANDY);
    g_src_active=on_disk.src_model=g_cfg.src_model=CHILD;    // (its record was taken away meanwhile)
    pick(GONE);
    run(60);
    TELL(!g_cfg.enabled && resets<=3,"neither look can be put on: enabled=%d after %d loads",g_cfg.enabled,resets);
    printf("%d checks, %d failed\n",checks,failed);
    return failed!=0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'pick'
    subprocess.run(['clang++','-std=c++20','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all','-Wno-unused-value',
                    '-I',src,'-x','c++','-','-o',exe],input=code,text=True,check=True)
    subprocess.run([exe],check=True)
print('failed pick: PASS')
