"""Native-free regression for the editor mirror of the unplayed protagonist.

Use the actual dispatch up to companion handoff and the actual fallback through
apply. The game supplies synthetic candidates, slots, insert results, loaded
collections and equipped reads. No rendering or save I/O is simulated.
"""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / "source/src"
plugin = (src / "plugin.cpp").read_text()
creator = (src / "creator.inc").read_text()
gate = (src / "dressgate.inc").read_text()
ui = (src / "wear_ui.inc").read_text()


def section(text, begin, end):
    start = text.index(begin)
    return text[start:text.index(end, start)]


fixture = (src.parents[1] / "tests/story_visibility.cpp").read_text()
world = creator[creator.index("void wself_tick()"):]
code = fixture[:fixture.index("namespace vise {")] + r'''
#include <cmath>
#include <cstdarg>
#include <unordered_map>
#include <unordered_set>
#include "people_tags.inc"
#include "core/snapshot.hpp"
#include "core/settle.hpp"
#include "core/redress.hpp"  // CompanionChoice (GUESS LMB-J companion_hair)
#ifndef HOLLOW_LEVEL
#define HOLLOW_LEVEL 1  // hollow_fix default for the harness's other users (world_authority.py)
#endif
#ifndef HOLLOW_CUT
#define HOLLOW_CUT 0    // modmee.ini hollow_cut (GUESS H-CUT, private, off by default)
#endif
using SavedSnapshot=modmee::Snapshot<Item>;
using SnapshotKind=SavedSnapshot::Kind;
namespace vise {
struct NativeHandle { uint64_t lo=0,hi=0; bool valid() const {return lo!=0;} };
struct NativeCall {bool return_bool();};
}
using H=vise::NativeHandle;
using namespace story_body;
double g_now;
uint32_t g_load_over_gen=1, g_ol_file_generation=0;
struct { bool custom_looks=true, enabled=true, body_meshes=true, stand=false, companion_hair=true; uint64_t src_model=123; std::set<uint32_t> remove; } g_cfg;
struct { uint32_t who=0; List items; } g_ol;
struct { bool on=false, open=false; uintptr_t ptr=0; } g_cc,g_pe,g_subj;
enum class Stage { Ready };
auto g_stage=Stage::Ready;
uint64_t g_src_active=123;
List g_src_items, worn, built;
std::set<uint32_t> g_nostick,g_stuck,rejected;
std::vector<int> g_wd_kind_slots{1};
uint32_t g_who_played=PERSCHAR_JASON;
bool fresh=true,ready=true,g_gt_on=true,g_load_screen=false,g_bs_on=false;
bool who_fresh(){return fresh;}
bool saving;
bool story_saving(){return saving;}
bool src_default(){return false;}
bool src_clothes(){return false;}
bool full_pending(uint32_t){return false;}
bool is_old(uint32_t){return false;}
bool ol_clothing(uint32_t h){return is_wearable(h);}
int wd_kind_of(uint32_t){return -1;}
bool wd_main_set_piece(uint32_t,uint32_t){return false;}
bool wd_main_set_kind(uint32_t,uint32_t){return false;}
bool story_ok(uint32_t,const List&){return false;}
bool ol_on(){return false;}
std::string ol_file(uint32_t){return {};}
FILE* _wfopen(const char*,const wchar_t*){return nullptr;}
void complete_look_legs(uint64_t,List&){}
bool coll_insert(uint32_t,uint32_t h,uint32_t v){
    if(rejected.count(h)) return false;
    built.push_back({h,v}); return true;
}
uint32_t other=PERSCHAR_LUCIA;
bool wrong,alive=true;
uintptr_t mine=1;
uint32_t gt_who_of(uintptr_t p){return p==mine ? g_who_played : wrong ? 0 : other;}
bool gt_ped_live(uintptr_t){return alive;}
uintptr_t real_player_ptr(){return mine;}
std::vector<std::pair<std::string,std::string>> g_people={{"synthetic_unknown",""}};
std::vector<uint64_t> cc_people_hashes(){return {123};}
''' + section(plugin, '#include "people_adult.inc"', 'bool complete_look_legs(') + section(
    creator, 'const PTag* cc_tag(', 'std::string cc_person_tags('
) + section(ui, 'int wd_sex_of_model(', '// The body main character') + section(
    plugin, 'int insert_items(', '// The built-in person'
) + section(plugin, 'bool converged(', '// Frame size.') + section(
    plugin, 'struct WorldDress {', 'using PendingOutfit='
) + section(creator, 'struct WorldSelf {', 'bool companion_tick(') + section(
    gate, 'bool gt_preview_piece(const Item& i)\n{', 'bool gt_copy_activity('
) + section(gate, 'std::vector<Item> companion_clothes(', '// Keep the selected face/body.') + r'''
CompanionChoice g_companion;
uint32_t g_companion_revision=0,g_character_revision[2]{};
uint64_t g_companion_serial=0;
struct Mirror { uint64_t serial=1; int document=0; std::vector<float> values; } mirror;
const Mirror& cc_mirror(uint32_t who){assert(who==PERSCHAR_LUCIA || who==PERSCHAR_JASON);return mirror;}
struct {int body=0;struct {std::vector<int> kinds; bool has(int k) const {return std::count(kinds.begin(),kinds.end(),k)!=0;}}picks; void read(int document){assert(!document);}} g_companion_style;
namespace story_style { constexpr int cut=31; }
std::map<int,int> g_companion_actors;
''' + section(gate, 'bool companion_tick(', '    const int resident = choice.native') + r'''
    return true; // the dedicated companion path owns this actor
}
struct CtlHold{};
bool resting=false;  // the played one sleeps or has a shower: tests/rest_sliders.py
void rest_companion(uint32_t,uintptr_t,H,bool,modmee::SettledControls&){}
struct WorldHeight{};
void hl_drop(uintptr_t){}
void wself_height(WorldHeight&,uint32_t,uintptr_t,H,float){}
bool safe_read(uintptr_t,void*,size_t){return false;}
int requests,applies,live;
std::vector<std::string> logs;
void logf(const char *fmt,...){
    char buf[512]; va_list args; va_start(args,fmt);
    vsnprintf(buf,sizeof buf,fmt,args); va_end(args); logs.emplace_back(buf);
}
struct {uint64_t seq=0;uint64_t last(uintptr_t){return seq;}} g_other_dresses;
bool coll_valid(uint32_t c){return c==7;}
uint32_t coll_new(){assert(!live);++live;built.clear();return 7;}
void coll_release(uint32_t c){assert(coll_valid(c)&&live==1);--live;}
List coll_items(uint32_t c){assert(coll_valid(c)&&live);return built;}
bool accept=true;
bool internal_request(uint32_t){++requests;return accept;}
bool invalidId;
std::pair<uint64_t,uint64_t> coll_request_id(uint32_t){return {invalidId?0u:2u,0};}
bool request_loaded(std::pair<uint64_t,uint64_t>){return ready;}
List capture(H){return worn;}
int alpha=255;
int cc_q(uint64_t q,H){return q==0x805BFB3500369134ULL;}
int story_alpha(H){return alpha;}
bool apply_request(H h,std::pair<uint64_t,uint64_t>){assert(live && h.lo==2);worn=built;++applies;return true;}
#include "stream_backend_1021.inc"
std::unordered_map<uintptr_t,double> g_editor_peds;
std::set<uintptr_t> g_wself_peds;
uintptr_t doll=0,g_doll_leaving=0,g_tw_ptr=0;
float stand=0;
H me{1,1},dany{};
const uint64_t story=0x6B13B6B43F959856ull;
std::vector<uint64_t> models{story};
H actor{2,1};
bool ambiguous,missing,lateTwin;
std::vector<std::pair<uintptr_t,H>> peds_of_model(uint64_t,H){
    if(missing)return {};
    if(ambiguous || lateTwin)return {{2,actor},{3,{3,1}}};
    return {{2,actor}};
}
struct {
    auto find(uint64_t m,H skip) const {
        auto result=peds_of_model(m,skip);
        if(lateTwin)result.resize(1); // duplicate not yet in the last completed scan
        return result;
    }
} g_lead_scan;
bool cut,editing;
bool g_gt_test,g_game_cut,g_hl_transition,g_story_editor_hide,unsafe,npc,fade,unreadable;
uint32_t g_story_manual,g_cc_who=PERSCHAR_JASON;
int g_gt_pend=-1;
List appearance;
bool vise::NativeCall::return_bool(){return cut;}
bool call(uint64_t,vise::NativeCall&){return !unreadable;}
bool pg_listed(uintptr_t){return npc;}
bool bs_is_body(H){return false;}
bool bs_same(H a,H b){return a.lo==b.lo && a.hi==b.hi;}
bool exists(H h){return h.valid();}
H entity_guid(uintptr_t){return actor;}
H real_player_ped(){return me;}
uint64_t sk_model_of(uintptr_t){return story;}
bool wd_at_work(){return false;}
const char* gt_why_not(uint32_t,bool){return g_load_screen||saving||g_cc.open||g_subj.on?"blocked":"";}
const char* bs_unsafe(H,bool){return unsafe||fade||cut?"busy":"";}
List story_appearance(H){return appearance;}
// hollow_fix (b) doubles: the dress_gate=0 change event, the companion path's own request, orig.inc's level-2 record flag
bool g_load_now,companionBusy;
uint32_t outfitId=0;
int recordDue=0;
uint32_t equipped_outfit(H){return outfitId;}
bool companion_busy(uintptr_t){return companionBusy;}
void orig_record_due(uint32_t){++recordDue;}
struct Copy {uintptr_t ptr; H h;};
std::vector<Copy> g_cc_orphans,g_cc_made;
''' + section(creator,'extern bool g_gt_on, g_gt_test, g_game_cut, g_story_editor_hide;', 'void wself_tick()') + section(
    creator,'bool wself_standin(uintptr_t p, vise::NativeHandle h)\n{','double g_cc_made_sweep_at'
) + r'''
WorldSelf& w=g_wself[0];
void tick(){
    g_now+=.25;
''' + section(world, '    struct Seen {', '    if (seen.size() > 64)') + section(
    world, '    const bool stock =', '            if (sn.dress.native) continue;'
) + r'''
        }
''' + section(world,'    // A missing or excluded actor','// (game4 12-11)') + r'''
List stock_body(uint32_t who){
    List a;
    if(who==PERSCHAR_LUCIA) for(auto x:lucia)a.push_back({x.h,x.variant});
    else for(auto x:jason)a.push_back({x.h,x.variant});
    return a;
}
List lost(List row){
    std::erase_if(row,[](Item i){return essential(place(i.h));});
    return row;
}
int main(){
    setvbuf(stdout,nullptr,_IONBF,0);  // an assert must not swallow the lines before it
    int failures=0,total=0;
    const Item mission{0x41bc0fed,17};
    const List look={{0x00363B81,base},{0x011D3ED8,base},{0x0182B7AA,base}};
    auto start=[&](uint32_t who=PERSCHAR_LUCIA){
        assert(!live); ++g_load_over_gen;
        other=who;g_who_played=who==PERSCHAR_LUCIA?PERSCHAR_JASON:PERSCHAR_LUCIA;
        requests=applies=0;g_other_dresses.seq=0;g_src_items=look;
        appearance.clear();g_src_active=g_cfg.src_model=123;
        lateTwin=missing=invalidId=false;g_cc_made.clear();g_cc_orphans.clear();
        saving=unsafe=fade=wrong=npc=ambiguous=unreadable=g_load_screen=g_cc.open=g_pe.on=false;
        mine=1;alpha=255;accept=alive=true;
        g_cfg.enabled=true;cut=editing=false;ready=fresh=true;
        g_editor_peds.clear();rejected.clear();logs.clear();
        w.items=look;w.ctl={{1,1}};w.gen=1;worn=stock_body(who);
        g_people[0].first="synthetic_unknown";
        companionBusy=g_load_now=false;g_gt_on=true;outfitId=0;recordDue=0;
    };
    auto check=[&](const char* name,const List& want,int writes=0,bool evidence=true){
        const bool ok=worn==want && applies==writes && !live && evidence;
        ++total; failures+=!ok;
        printf("%s %s (requests=%d applies=%d worn=%zu)\n",ok?"PASS":"FAIL",name,requests,applies,worn.size());
        if(!ok) for(size_t i=logs.size()>8?logs.size()-8:0;i<logs.size();++i) printf("  log: %s\n",logs[i].c_str());
    };
    // hollow_fix: tests/world_copy.py runs this program at level 1 (default) and at level 0 (= live/main 9f6e152).
    g_hollow_fix=HOLLOW_LEVEL;
    g_hollow_cut=HOLLOW_CUT;
    const bool fix=g_hollow_fix>0, inCut=fix && g_hollow_cut;  // inCut: the fill goes on during a cut (GUESS H-CUT)
    printf("hollow_fix=%d hollow_cut=%d\n",g_hollow_fix,int(g_hollow_cut));
    auto run=[](int n){while(n--)tick();};
    // hollow_fix (b): the outfit kept as the exact prefix (every garment, variant and order), the added anatomy after it.
    auto with=[](List row,const List& tail){row.insert(row.end(),tail.begin(),tail.end());return row;};
    // the stock pieces of the anatomy places the row lacks, in stock-table order
    auto stockTail=[](uint32_t who,const List& row){
        List t;
        for(const Item& x:stock_body(who))
            if(essential(place(x.h)) && std::none_of(row.begin(),row.end(),[&](Item i){return place(i.h)==place(x.h);}))
                t.push_back(x);
        return t;
    };
    auto logged=[](const char* text){
        return std::count_if(logs.begin(),logs.end(),[&](const std::string& l){return l.find(text)!=std::string::npos;});
    };
    const auto ownL=stock_body(PERSCHAR_LUCIA);
    const auto partial=[&]{auto a=lost(ownL);a.push_back({0x07d27af3,base});return a;}();
    start();tick();tick();tick();check("complete selected mirror",look,1);
    start();tick();tick();worn=partial;
    for(int i=0;i<24;++i)tick();
    auto reported=std::count_if(logs.begin(),logs.end(),[](const auto& l){
        return l.find("readback visible=1 alpha=255")!=std::string::npos &&
               l.find("head=00000000 upper=00000000 lower=07d27af3")!=std::string::npos;
    });
    check("one delayed sample, no forced retry",partial,1,reported==1);
    start();worn=look;tick();tick();check("intact selected copy left alone",look);
    start();rejected={look[0].h};tick();tick();check("source refusal",ownL,0,requests==0);
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        start(who);
        w.items=stock_body(who); worn=look;
        auto body=inspect(w.items);rejected={body.h.h,body.u.h};
        tick();tick();check(who==PERSCHAR_LUCIA?"Lucia non-source head/upper refused":"Jason non-source head/upper refused",look,0,requests==0);
    }
    start();w.items.push_back(mission);rejected={mission.h};tick();tick();check("non-source garment refused",ownL,0,requests==0);
    start();w.items.push_back(mission);tick();built.pop_back();tick();check("garment lost during load",ownL);
    start();w.items.push_back(mission);tick();built.back().v++;tick();check("garment variant changed during load",ownL);
    start();tick();built.erase(built.begin(),built.begin()+2);tick();check("selected head and upper lost during load",ownL);
    start();tick();built.front().v++;tick();check("changed variant",ownL);
    start();tick();built[0]=built[1];tick();check("same count, duplicate torso",ownL);
    start();w.items.insert(w.items.begin(),{0x0040dc7e,base});tick();
    std::reverse(built.begin(),built.end());tick();check("reorder changes effective head",ownL);
    start();tick();built.clear();tick();check("unreadable collection",ownL);
    start();tick();std::reverse(built.begin(),built.end());tick();check("reordered complete collection",List(look.rbegin(),look.rend()),1);
    start();tick();g_cfg.enabled=false;tick();check("selection withdrawn",ownL);
    start();tick();fresh=false;tick();check("player switch",ownL);
    start();tick();worn.push_back(mission);auto intact=worn;tick();check("changed baseline",intact);
    start();tick();cut=true;worn=intact;tick();cut=false;tick();tick();check("cut cancels pending, keeps intact clothing",intact);
    start();tick();++g_load_over_gen;++g_other_dresses.seq;worn=intact;tick();tick();tick();check("checkpoint cancels pending",intact);
    start();tick();++actor.hi;++g_other_dresses.seq;worn=intact;tick();tick();tick();check("reused actor address",intact);
    start();cut=true;worn=partial;tick();cut=false;tick();tick();check("partial game body does not authorize a redress",partial);
    start();worn=lost(ownL);worn.push_back(mission);auto scripted=worn;++g_other_dresses.seq;
    tick();tick();tick();
    if(fix){  // hollow_fix (b): a hollow body fails; the mirror still never answers with its own clothes
        assert(applies==0);run(20);
        check("repair cannot drop a mission garment: whole body, garment kept",with(scripted,look),1,
              requests==1 && logged("fill verified on the outfit")==1);
    } else check("repair cannot drop a mission garment (live/main: left hollow)",scripted);
    start();worn=scripted;w.items.push_back({mission.h,18});++g_other_dresses.seq;
    tick();tick();tick();
    if(fix){assert(applies==0);run(20);check("repair cannot change a mission variant: whole body, variant kept",with(scripted,look),1,requests==1);}
    else check("repair cannot change a mission variant (live/main: left hollow)",scripted);
    start();worn=scripted;w.items.push_back(mission);++g_other_dresses.seq;
    tick();tick();tick();check("existing compatible full-strip repair",w.items,1);
    run(20);check("full-strip repair: no second write by the fill",w.items,1,requests==1);
    start();g_editor_peds[2]=0;tick();tick();check("editor isolation",ownL);
    start();g_people[0].first="a_f_y_example";tick();tick();check("dedicated companion bypasses mirror",ownL);
    start();ready=false;tick();g_now+=16;tick();check("timeout releases pending",ownL);
    printf("%d/%d mirror cases passed\n",total-failures,total);
    const int previous=failures;
    total=failures=0;

    // W3: exact source and equipped input from the transition replay. The
    // old replay had no appearance read. Supply it independently below.
    const List selected={{0x00363B81,base},{0x011D3ED8,base},{0x0182B7AA,base},
        {0x9a20772d,base},{0x343c3d48,base},{0x9d40f390,base},{0x18cd978d,base},
        {0xdc09f658,base},{0xc3705dc9,base}};
    auto remnant=ownL;
    std::erase_if(remnant,[](Item i){return essential(place(i.h)) && place(i.h)!=lower;});
    assert(remnant.size()==22 && !stripped(other,remnant));
    auto missionRow=remnant;
    missionRow.push_back(mission);
    auto complete=[](List row){
        row.insert(row.end(),{{0x9b098d4e,base},{0x144e6ee3,base},{0x492eee75,base}});
        return row;
    };
    auto ticks=[](int n){while(n--)tick();};
    auto scene=[&](List row){
        start();
        worn=w.items=g_src_items=selected;
        assert(wself_selected(other,w.items));
        ticks(4);
        cut=true;tick();
        ++g_other_dresses.seq;worn=row;appearance=remnant;
        ticks(79);
        // hollow_fix (b), GUESS H-CUT: a hollow row gets the selected look's anatomy in the cut (garments kept, nothing
        // waits for WorldGap's post-cut completion). WorldGap's own rows (legs kept) and live/main: no write in the cut.
        if(inCut && wself_hollow_completes(other,row)) assert(requests==1 && applies==1 && !live && worn==with(row,look));
        else assert(!requests && !applies && !live);
        cut=false;
    };
    scene(remnant);
    ticks(6);assert(!requests && !applies);
    tick();assert(requests==1 && live && !applies);
    ticks(70);
    check("W3 native anchors only",complete(remnant),1,requests==1 && w.items==selected &&
        g_cfg.enabled && g_src_items==selected && own(other,inspect(worn)));
    scene(missionRow);ticks(20);
    check("preserve exact mission variant and order",complete(missionRow),1);
    cut=true;tick();++g_other_dresses.seq;worn=lost(ownL);tick();cut=false;ticks(40);
    if(fix) check("second strip in this load: WorldGap once, the fill adds the look's anatomy",with(lost(ownL),look),2,requests==2);
    else check("second strip still capped per load",lost(ownL),1,requests==1);
    scene(remnant);ticks(5);worn=ownL;ticks(40);
    check("streaming recovers",ownL,0,requests==0);
    scene(ownL);ticks(40);check("intact native",ownL,0,requests==0);
    scene(remnant);appearance=ownL;ticks(40);
    check("appearance supplies missing anchors",remnant,0,requests==0);
    scene(remnant);appearance.clear();ticks(40);
    check("appearance unreadable",remnant,0,requests==0);
    scene(remnant);g_src_items.clear();ticks(40);
    check("no trustworthy source",remnant,0,requests==0);
    scene(remnant);worn.push_back({0xdeadbeef,base});auto unknown=worn;ticks(40);
    check("unclassified private item",unknown,0,requests==0);
    scene(remnant);worn.insert(worn.begin(),{0x25789079,base});auto mixed=worn;ticks(40);
    check("hidden foreign legs",mixed,0,requests==0);
    scene(remnant);rejected={0x492eee75};ticks(10);rejected.clear();ticks(60);
    check("stock upper refused, no retry",remnant,0,requests==0);
    scene(remnant);accept=false;ticks(10);accept=true;ticks(60);
    check("internal request rejected",remnant,0,requests==1);
    scene(remnant);ready=false;ticks(80);ready=true;tick();
    check("never loaded",remnant,0,requests==1);
    scene(remnant);invalidId=true;ticks(50);
    check("no request id",remnant,0,requests==1);
    start();worn=w.items=g_src_items=selected;tick();cut=true;worn=appearance=remnant;
    ticks(12);cut=false;ticks(40);
    check("no witnessed game dress",remnant,0,requests==0);
    start();g_cfg.enabled=false;worn=w.items=ownL;tick();cut=true;tick();
    worn=appearance=remnant;++g_other_dresses.seq;ticks(10);cut=false;ticks(25);
    check("verified stock mirror",complete(remnant),1,requests==1 && !g_cfg.enabled);
    auto cancel=[&](const char* name,auto interrupt){
        scene(missionRow);ticks(7);
        assert(live && requests==1 && !applies);
        interrupt();
        const auto expected=worn;
        ticks(15);
        check(name,expected,0,requests==1);
    };
    cancel("new cut",[]{cut=true;});
    cancel("game event",[]{++g_other_dresses.seq;});
    cancel("actor reused",[]{++actor.hi;});
    cancel("actor disappeared",[]{missing=true;});
    cancel("editor orphan",[]{g_cc_orphans.push_back({0,actor});});
    cancel("former stand-in",[]{g_cc_made.push_back({2,{}});});
    cancel("load changed",[]{++g_load_over_gen;});
    cancel("player changed",[]{mine=4;});
    cancel("NPC ownership",[]{npc=true;});
    cancel("invalid actor",[]{alive=false;});
    cancel("wrong model",[]{wrong=true;});
    cancel("actor ambiguous",[]{ambiguous=true;});
    cancel("duplicate appeared after discovery",[]{lateTwin=true;});
    cancel("switch",[]{unsafe=true;});
    cancel("cut status unknown",[]{unreadable=true;});
    cancel("fade",[]{fade=true;});
    cancel("loading screen",[]{g_load_screen=true;});
    cancel("save",[]{saving=true;});
    cancel("editor",[]{g_cc.open=true;});
    cancel("hidden",[]{alpha=0;});
    cancel("withdrawn choice",[]{g_cfg.enabled=false;});
    cancel("different source model",[]{g_src_active=g_cfg.src_model=124;});
    cancel("same model, revised source",[]{g_src_items.pop_back();});
    cancel("new equipped variant",[]{++worn.back().v;});
    cancel("new appearance",[&]{appearance=ownL;});
    cancel("prepared head missing",[]{built.erase(built.end()-2);});
    cancel("prepared variant changed",[]{++built.at(22).v;});
    cancel("prepared order changed",[]{std::swap(built[0],built[1]);});
    printf("%d/%d post-cut cases passed\n",total-failures,total);
    failures+=previous;

    // W1: no face, head, torso or legs. A saved look with different clothes
    // cannot replace this mission outfit. Check writes even if a later game
    // update would hide one. A cancelled request must release its collection.
    const int prior=failures;
    total=failures=0;
    const auto bare=lost(ownL);
    auto outfit=bare;
    outfit.insert(outfit.begin()+4,mission);
    outfit.push_back({0x7998a2d4,23});
    assert(bare.size()==21 && stripped(other,outfit) && !gt_same_clothes(outfit,selected));
    auto beginMission=[&](List app){
        scene(outfit);
        appearance=app;
        ready=false;
    };
    auto unchanged=[&](const char* name){
        ready=true;
        ticks(76);
        // hollow_fix (b): these guards still stop WorldGap's stock completion; the hollow outfit then gets the selected
        // look's anatomy from the fill (garments, variants and order kept, the choice untouched)
        if(fix) check(name,with(outfit,look),1,requests<=2 && w.items==selected && g_src_items==selected);
        else check(name,outfit,0,requests<=1 && w.items==selected && g_src_items==selected);
    };
    beginMission({});unchanged("missing appearance");
    beginMission(ownL);unchanged("appearance already complete");
    beginMission(bare);appearance.pop_back();unchanged("incomplete corroboration");
    beginMission(bare);++appearance.front().v;unchanged("contradictory stock variant");
    beginMission(outfit);appearance.push_back(mission);unchanged("extra mission garment in appearance");

    // At 250 ms per tick the seventh sample ends the 1.5 s stability
    // window. Change one input on the next poll and restore it by load
    // completion. Equal endpoints alone cannot establish continuity.
    auto interruptMission=[&](const char* name,auto change,auto restore){
        beginMission(bare);
        ticks(7);
        change();tick();restore();
        unchanged(name);
    };
    interruptMission("complete appearance while loading",[&]{appearance=ownL;},[&]{appearance=bare;});
    interruptMission("lost appearance while loading",[]{appearance.clear();},[&]{appearance=bare;});
    interruptMission("mission variant changed while loading",[]{++worn.back().v;},[]{--worn.back().v;});
    interruptMission("another cut while loading",[]{cut=true;},[]{cut=false;});
    interruptMission("NPC took ownership while loading",[]{npc=true;},[]{npc=false;});
    printf("%d/%d mission outfit guards passed\n",total-failures,total);
    failures+=prior;

    const int earlier=failures;
    total=failures=0;
    auto filled=outfit;
    filled.insert(filled.end(),{{0x9b098d4e,base},{0x144e6ee3,base},{0x07d27af3,base},{0x492eee75,base}});
    for (const auto& app:{bare,outfit}) {
        beginMission(app);
        if(fix){  // filled in the cut (hollow_cut=1, GUESS H-CUT) or at the cut's end (default): WorldGap stands down
            ready=true;ticks(8);
            check(app==bare ? (inCut ? "native evidence only: filled in the cut, no WorldGap after it" :
                                       "native evidence only: filled at the cut's end, no WorldGap after it") :
                  (inCut ? "native and mission evidence: filled in the cut, no WorldGap after it" :
                           "native and mission evidence: filled at the cut's end, no WorldGap after it"),
                  with(outfit,look),1,requests==1 && g_cfg.enabled && w.items==selected && g_src_items==selected &&
                  logged("Lucia post-cut native completion queued")==0);
        } else {
            ticks(6);assert(!live && !requests && !applies);
            ticks(2);assert(live && requests==1 && !applies && built==filled);
            ready=true;tick();
            check(app==bare ? "native evidence only" : "native and mission evidence",filled,1,
                requests==1 && own(other,inspect(worn)) && g_cfg.enabled && w.items==selected && g_src_items==selected);
        }
        // a strip just before the cut ends: the fill's readback falls after it - the same body as in the cut (the
        // look's), never WorldGap's stock one on top of it
        cut=true;tick();++g_other_dresses.seq;worn=outfit;ticks(6);cut=false;ticks(32);
        if(fix) check("second strip at the end of a cut: the fill again, the same body",with(outfit,look),2,
                      requests==2 && logged("Lucia post-cut native completion queued")==0);
        else check("no second completion on this handle",outfit,1,requests==1);
    }
    beginMission(outfit);appearance.back()=mission;
    unchanged("same length, duplicate of first mission layer");
    beginMission(outfit);ticks(7);
    // (default hollow_cut=0: the request loading now is the fill's own, made at the cut's end - WorldGap stands down)
    ++appearance.back().v;tick();assert(!live || (fix && !inCut && logged("anatomy queued")==1));--appearance.back().v;
    unchanged("temporary appearance variant change");
    beginMission(bare);ticks(7);std::swap(built[4],built[5]);
    unchanged("loaded collection reordered a mission layer");
    beginMission(bare);ticks(7);++built.back().v;
    unchanged("loaded stock anatomy variant changed");
    printf("%d/%d mission completion cases passed\n",total-failures,total);
    failures+=earlier;

    // ---- hollow_fix (b), permanent (worker uo5s 12-19, hollow-mission-1219/ROOT-CAUSE.md). The #54 shapes for BOTH
    // characters as the one not played: a NEW actor (or a dress event, or a cut) whose story/mission outfit has no
    // face, head, torso or legs - with the stock remnants (stripped=1) and with one replaced by a look (stripped=0, the
    // 09:33:26 / 09:38:41 / 09:50:31 rows). Every garment must stay with its variant and order; level 0 leaves them hollow.
    const int hollowPrior=failures;
    total=failures=0;
    for(const uint32_t who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        const bool L=who==PERSCHAR_LUCIA;
        std::string label;
        auto nm=[&](const char* what){label=std::string(L?"Lucia: ":"Jason: ")+what;return label.c_str();};
        const auto stockBody=stock_body(who);
        auto row=lost(stockBody);
        row.insert(row.begin()+2,mission);row.push_back({0x7998a2d4,23});  // one garment mid-list, one at the end
        auto noRemnant=row;std::erase(noRemnant,Item{L?0x9d40f390u:0x8595c4c1u,base});
        assert(hollow(who,row) && stripped(who,row) && hollow(who,noRemnant) && !stripped(who,noRemnant));
        auto stockFill=[&](const List& r){return with(r,stockTail(who,r));};
        assert(own(who,inspect(stockFill(row))) && stockFill(row).size()==row.size()+4);
        // filled at level 1, untouched at level 0 (live/main)
        auto expect=[&](const char* what,const List& filled,const List& hollowRow,int writes,bool evidence){
            if(fix) check(nm(what),filled,writes,evidence);
            else check(nm(what),hollowRow,0,requests==0);
        };
        // no look for the one not played (Lucia: no active source; Jason: no saved look in this harness)
        auto quiet=[&]{start(who);g_cfg.enabled=false;run(4);assert(!applies);requests=applies=0;logs.clear();recordDue=0;};
        auto spawn=[&](const List& r,bool event){quiet();++actor.hi;worn=r;if(event)++g_other_dresses.seq;};
        spawn(row,false);run(40);
        expect("S1 new actor, no cut, no dress event: stock anatomy added, garments kept",stockFill(row),row,1,
               requests==1 && recordDue==1 && logged("fill verified on the outfit")==1);
        spawn(row,true);run(40);
        expect("S2 new actor + dress event",stockFill(row),row,1,requests==1);
        spawn(noRemnant,false);run(40);
        expect("S3 a stock remnant replaced (stripped=0, #54)",stockFill(noRemnant),noRemnant,1,requests==1);
        spawn(noRemnant,true);run(40);
        expect("S4 as S3 + dress event",stockFill(noRemnant),noRemnant,1,requests==1);
        if(L){  // the selected look resolves on her model: its anatomy, not the stock one
            start(who);run(4);assert(worn==look);requests=applies=0;
            ++actor.hi;worn=noRemnant;run(40);
            // the mirror's first decision on this actor is spent on keeping the garments: it does not put its whole
            // list on after the fill either (that dropped the mission garment)
            if(fix) check(nm("S5 look selected: the look's head and body added, garments kept, the mirror holds"),
                          with(noRemnant,look),1,requests==1 && w.items==look && g_src_items==look &&
                          logged("keeps the game's garments of a hollow outfit")==1);
            else check(nm("S5 look selected (live/main: the mirror's whole look, the mission garments dropped)"),look,1,
                       requests==1);
            // stripped again with no dress event, no cut, no new look: no edge - nothing until the next one (owner 12-11:
            // no polled re-applies); the mirror's decision for this change is spent too
            worn=noRemnant;run(40);
            check(nm("L1 stripped again with no dress event: no edge, no poll"),noRemnant,1,requests==1);
            // a new look chosen while she is hollow (review 12-19, finding 5): an edge - the NEW look's head and body,
            // the garments kept; live/main puts the new look on whole (the mission garments dropped)
            const List look2={{0x0014EF91,base},{0x0001DC74,base},{0x00028212,base}};
            w.items=g_src_items=look2;++w.gen;run(40);
            if(fix) check(nm("L2 a new look while hollow: the new look's head and body added, garments kept"),
                          with(noRemnant,look2),2,requests==2 && logged("the look's anatomy queued")==2);
            else check(nm("L2 a new look while hollow (live/main: the new look whole, the mission garments dropped)"),look2,
                       2,requests==2);
            // the fill's cap (3 per actor and load): once it is reached the mirror is not held any more (finding 5) - its
            // old repair puts the chosen look on whole: she is never left hollow by the hold
            worn=noRemnant;++w.gen;run(40);
            if(fix) check(nm("K1 the look saved again while hollow: the third fill"),with(noRemnant,look2),3,requests==3);
            else check(nm("K1 the look saved again while hollow (live/main: the look whole)"),look2,3,requests==3);
            worn=noRemnant;++w.gen;run(40);
            check(nm(fix?"K2 fills capped (3): the mirror is not held, its old repair puts the look on whole":
                         "K2 live/main: the look whole"),look2,4,
                  requests==4 && logged("anatomy queued")==3*int(fix) && logged("hollow outfit: the stock")==0);
            w.items=g_src_items=look;++w.gen;
        }
        // the same strip during a cut, no appearance read
        if(inCut){  // GUESS H-CUT on (private hollow_cut=1): filled in the cut
            quiet();cut=true;tick();++g_other_dresses.seq;worn=row;run(20);
            check(nm("C1 hollow_cut=1, strip during a cut: filled in the cut (GUESS H-CUT)"),stockFill(row),1,requests==1 && cut);
            cut=false;run(40);
            check(nm("C1 hollow_cut=1, after the cut: no second write"),stockFill(row),1,requests==1);
        } else {  // default (hollow_cut=0) and live/main: no write in the cut; the fix fills once at the cut's end (an edge)
            quiet();cut=true;tick();++g_other_dresses.seq;worn=row;run(20);
            check(nm("C2 strip during a cut: no write in the cut"),row,0,
                  requests==0 && cut && logged("hollow_cut=0: filled when the cut ends")==int(fix));
            cut=false;run(40);
            expect("C2 after the cut: filled once",stockFill(row),row,1,requests==1);
        }
        // dress_gate=0 (#54's whole session): no dress events; first sight and a new equipped outfit id are the edges
        quiet();g_gt_on=false;outfitId=5;++actor.hi;worn=row;run(40);
        expect("G1 dress_gate=0: first sight filled",stockFill(row),row,1,requests==1);
        worn=noRemnant;run(40);
        expect("G2 dress_gate=0, same outfit id: no edge, no poll",noRemnant,noRemnant,1,requests==1);
        outfitId=6;run(40);
        expect("G3 dress_gate=0, new outfit id: filled",stockFill(noRemnant),noRemnant,2,requests==2);
        // never while the editor, a save or a load screen is on: one more look when it ends (an edge, no poll)
        for(int k=0;k<3;++k){
            bool& flag=k==0?g_cc.open:k==1?saving:g_load_screen;
            spawn(row,true);flag=true;run(40);
            check(nm(k==0?"W1 editor open: no fill":k==1?"W2 saving: no fill":"W3 load screen: no fill"),row,0,requests==0);
            flag=false;run(40);
            expect(k==0?"W1 editor closed: filled once":k==1?"W2 save over: filled once":"W3 load screen over: filled once",
                   stockFill(row),row,1,requests==1);
        }
        // the companion path dressing the actor: wait, look again once it is done
        spawn(row,true);companionBusy=true;run(10);assert(!requests);companionBusy=false;run(30);
        expect("B1 companion request under way: filled after it",stockFill(row),row,1,requests==1);
        // refusals: never filled
        spawn(row,true);npc=true;run(40);
        check(nm("R1 a person of the world now (NPC list): no fill"),row,0,requests==0);
        {auto foreign=row;foreign.push_back(L?Item{0x25789079,base}:Item{0x07d27af3,base});
         spawn(foreign,true);run(40);check(nm("R2 the other lead's legs: no fill"),foreign,0,requests==0);}
        {auto head=row;head.push_back(stock_item(who,story_body::head));
         spawn(head,true);run(40);check(nm("R3 a bare head (head kept): no fill"),head,0,requests==0);}
        {auto legs=row;legs.push_back(stock_item(who,story_body::lower));
         spawn(legs,true);run(40);check(nm("R4 own legs kept: left to the appearance-checked paths"),legs,0,requests==0);}
        {List few(row.begin(),row.begin()+5);
         spawn(few,true);run(40);check(nm("R5 streaming (under 8 pieces): no fill"),few,0,requests==0);}
        spawn(row,true);mine=2;run(40);
        check(nm("R6 the played one (player ped): not this path"),row,0,requests==0);
        // a game that strips again on every dress: 3 fills per actor and load, then stop (no loop)
        spawn(row,true);run(40);
        for(int k=0;k<3;++k){worn=row;++g_other_dresses.seq;run(40);}
        expect("R7 stripped again after every fill: 3 fills, then none",row,row,3,
               requests==3 && logged("still hollow after 3 fills")==1);
        // the fill's request outlived by a new dress: dropped, then the new outfit is looked at once
        spawn(row,true);ready=false;run(8);assert(requests==int(fix) && !applies && live==int(fix));
        worn=noRemnant;++g_other_dresses.seq;run(2);ready=true;run(40);
        expect("D1 dress during the fill's load: request dropped, the new outfit filled",stockFill(noRemnant),noRemnant,1,
               requests==2 && logged("fill request dropped")==1);
        // a save starting while the fill loads drops it (review 12-19, finding 2): that was not this edge's fill - the
        // save's end is an edge and the same outfit is filled then (live/main: nothing)
        spawn(row,true);ready=false;run(8);assert(requests==int(fix) && !applies && live==int(fix));
        saving=true;run(2);assert(!live);
        saving=false;ready=true;run(40);
        expect("D2 a save starts while the fill loads: dropped, filled once the save is over",stockFill(row),row,1,
               requests==2 && logged("fill request dropped")==1);
        // the loaded list no longer matches (a piece dropped by the loader): not applied - one readback, then filled
        spawn(row,true);ready=false;run(8);assert(requests==int(fix) && !applies);
        if(fix) built.pop_back();
        ready=true;run(40);
        expect("D3 the loaded list lost a piece: not applied, read once more, filled",stockFill(row),row,1,
               requests==2 && logged("fill not applied")==1);
        // stripped again by a dress event while the fill's own check runs (review 12-19, finding 3): looked at again
        spawn(row,true);
        for(int k=0;k<40 && !applies;++k) tick();
        worn=row;++g_other_dresses.seq;run(40);
        expect("V1 stripped again by a dress during the fill's check: filled again",stockFill(row),row,2,
               requests==2 && logged("looked at again")==1);
        // both_leads (#40): the stored appearance had no body and pieces of both leads, and so has everybody dressed from it
        {const auto rivals=stock_body(L?PERSCHAR_JASON:PERSCHAR_LUCIA);
         auto both=noRemnant;int swapped=0;
         for(auto& i:both) for(const auto& t:rivals)
             if(!essential(place(t.h)) && place(t.h)==place(i.h) && swapped<6) {i=t;++swapped;break;}
         assert(swapped==6 && both_leads(who,both)==fix && !hollow(who,both) && !stripped(who,both));
         const auto kept=own_without_body(who,both);
         const auto whole=fix?with(kept,stockTail(who,kept)):both;
         if(fix) {
             assert(own(who,inspect(whole)));
             for(const auto& t:rivals) assert(std::find(whole.begin(),whole.end(),t)==whole.end());
             assert(gt_same_clothes(whole,both));
         }
         spawn(both,false);run(40);
         expect("M1 pieces of both leads and no body: their own body and pieces, garments kept",whole,both,1,
                requests==1 && recordDue==1 && logged("with pieces of both leads: the stock anatomy queued")==1 &&
                logged("fill verified on the outfit")==1);
         check(nm("M1 the log: why it is not a plain hollow outfit, and its pieces"),fix?whole:both,int(fix),
               logged("why=pieces of both leads")>=1);
         if(fix) {
             g_both_leads=false;spawn(both,true);run(40);
             check(nm("M2 both_leads=0: left as it is, as before 0.42.0"),both,0,requests==0);
             g_both_leads=true;
         }
         if(!inCut) {
             quiet();cut=true;tick();++g_other_dresses.seq;worn=both;run(20);
             check(nm("M3 in a cut: no write"),both,0,requests==0 && cut);
             cut=false;run(40);
             expect("M3 after the cut: filled once",whole,both,1,requests==1);
         }
         if(L) {  // a chosen look: the mirror puts it on whole, as before; the fill finds nothing left to do
             start(who);run(4);assert(worn==look);requests=applies=0;logs.clear();
             ++actor.hi;worn=both;run(40);
             check(nm("M4 look selected: the mirror's whole look at once, as before 0.42.0"),look,1,
                   requests==1 && logged("anatomy queued")==0 && logged("keeps the game's garments")==0);
         }}
    }
    printf("%d/%d hollow_fix cases passed\n",total-failures,total);
    failures+=hollowPrior;

    // Feed the diagnostic a synthetic companion read. The equipped body
    // stays complete even when the incoming row is missing three parts.
    start();w.items=worn=ownL;ambiguous=true;tick();
    auto actorTag=[](const std::string& line){
        const auto at=line.find("actor=");
        assert(at!=std::string::npos && line.find("handle ")==std::string::npos);
        return line.substr(at,line.find(' ',at)-at);
    };
    assert(logs.size()==2 && actorTag(logs[0])!=actorTag(logs[1]));
    const auto first=actorTag(logs[0]);
    ambiguous=false;cut=true;
    auto send=[&](const List& row){
        logs.clear();
        g_world_incoming.record(++g_other_dresses.seq,other,g_load_over_gen,row.data(),uint32_t(row.size()));
        tick();
    };
    auto expect=[&](const char* parts){
        assert(logs.at(0).find(std::string("incoming_FHUL=")+parts+" ")!=std::string::npos);
        assert(!requests && !applies && !live && worn==ownL);
    };
    send(partial);expect("0001");
    assert(logs.size()==2 && actorTag(logs[0])==first && actorTag(logs[1])==first);
    assert(logs[1].find("role=mirror")!=std::string::npos && logs[1].find("cut=1")!=std::string::npos);
    ticks(80);assert(logs.size()==3 && logs.back().find("readback")!=std::string::npos);
    send(ownL);expect("1111");
    send(bare);expect("0000");
    send({{0xffffffff,1},{0x07d27af3,base}});expect("???1");
    logs.clear();++actor.hi;tick();expect("unknown");
    const auto second=actorTag(logs[0]);
    assert(second!=first);
    logs.clear();++g_load_over_gen;cut=false;tick();expect("unknown");
    assert(actorTag(logs[0])!=second && logs[0].find("cut=0 new=1")!=std::string::npos);
    send(ownL);expect("1111");
    logs.clear();++g_other_dresses.seq;tick();expect("unknown");
    puts("PASS handoff identity, incoming parts, sample limit and stale events");
    return failures!=0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    # hollow_fix: level 1 (default, hollow_cut=0), level 1 with the private hollow_cut=1 (GUESS H-CUT) and level 0
    # (= live/main, the switch off)
    for level, cut in ((1, 0), (1, 1), (0, 0)):
        exe = Path(tmp) / f"world{level}{cut}"
        subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined", f"-DHOLLOW_LEVEL={level}",
                        f"-DHOLLOW_CUT={cut}", "-I", str(src), "-x", "c++", "-", "-o", str(exe)],
                       cwd=tmp, input=code, text=True, check=True)
        subprocess.run([exe], cwd=tmp, check=True)
