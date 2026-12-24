"""Both characters keep their body sliders while the played one sleeps or has a shower (#29).

Runs the real start of wself_tick (creator.inc), the stop in tick (plugin.cpp) and the functions of dressgate.inc against
two made-up bodies. The order is the one of a player's log: Lucia has her shower and goes to bed, the game dresses Jason
meanwhile; the player switches to Jason, who sleeps; his own shower ends it. The source of 0.41.2 fails.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "source/src"
plugin, creator, gate = ((src / name).read_text() for name in ("plugin.cpp", "creator.inc", "dressgate.inc"))


def section(text, begin, end):
    start = text.index(begin)
    return text[start:text.index(end, start)]


rest = section(gate, "// While the played one sleeps or has a shower nobody is dressed", "void shower_tick()") if "void rest_played()" in gate else ""
code = r'''
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "core/settle.hpp"
constexpr uint32_t PERSCHAR_LUCIA=1,PERSCHAR_JASON=2;
constexpr uint64_t CC_DOLL_JASON=22;
namespace vise {
struct NativeHandle{uint64_t lo=0,hi=0;bool valid()const{return lo!=0;}};
struct NativeCall{bool return_bool(){return false;}};
}
using H=vise::NativeHandle;
struct Item{uint32_t h=0,v=0;};
using List=std::vector<Item>;
using Map=std::unordered_map<uint32_t,float>;
struct{bool rest_sliders=REST,shape=true;}g_cfg;
double g_now=1;
uint32_t g_who_played=PERSCHAR_LUCIA,g_cc_who=PERSCHAR_LUCIA,g_load_over_gen=1,g_character_revision[2]{};
struct{bool on=false,cross=false;uint32_t who=0,real_who=0;uintptr_t ptr=0;}g_subj;
struct{bool on=false,open=false;}g_cc,g_pe;
bool g_shape_ok=true,g_load_now=false,g_load_screen=false,g_hl_transition=false,g_bs_on=false,saving=false,pending=false,fresh=true,resting_now=false,look_on=true;
bool story_saving(){return saving;}
bool full_pending(uint32_t){return pending;}
bool who_fresh(){return fresh;}
bool shower_active(uint32_t who){return resting_now&&who==g_who_played;}
bool activity_holds_target(uint32_t who){return shower_active(who);}
uintptr_t played(){return 100*g_who_played;}
uintptr_t real_player_ptr(){return played();}
H real_player_ped(){return {played(),1};}
uint32_t gt_who_of(uintptr_t p){return uint32_t(p/100);}
bool gt_ped_live(uintptr_t){return true;}
bool story_model(uint32_t who,uintptr_t p){return gt_who_of(p)==who;}
uintptr_t g_shape_hold=0,g_doll_leaving=0,g_tw_ptr=0;
Map g_cc_over;
std::atomic<uint32_t> g_story_dresses{};
struct{uint64_t n=0;uint64_t last(uintptr_t){return n;}}g_other_dresses;
struct Mirror{Map values;uint64_t serial=1;}files[3];
const Mirror& cc_mirror(uint32_t who){return files[who];}
struct{uint32_t who=0,load=0;bool valid(const List&)const{return look_on;}}g_companion;
List capture(H){return {{1,0}};}
std::unordered_map<uintptr_t,Map> body;
int writes=0;
uintptr_t store_of(uintptr_t p){return p;}
std::vector<std::pair<uint32_t,float>> read_body(uintptr_t p){return {body[p].begin(),body[p].end()};}
void set_param(uintptr_t s,uint32_t id,float v){body.at(s).at(id)=v;++writes;}
std::vector<std::string> logs;
void logf(const char* f,...){char b[512];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);logs.emplace_back(b);}
''' + rest + r'''
// ---- wself_tick, up to where the clothes begin
struct{bool ready=true;std::vector<std::pair<uintptr_t,H>> find(uint64_t m,H)const{
    const uint32_t other=3-g_who_played;
    return m==(other==PERSCHAR_JASON?CC_DOLL_JASON:0x6B13B6B43F959856ull)?std::vector<std::pair<uintptr_t,H>>{{100*other,{100*other,1}}}:std::vector<std::pair<uintptr_t,H>>{};
}}g_lead_scan;
std::set<uintptr_t> g_wself_peds;
std::unordered_map<uintptr_t,double> g_editor_peds;
uintptr_t cc_doll_ptr(){return 0;}
H cc_doll_handle(){return {};}
H cc_doll_any(){return {};}
bool subj_pieces_ready(){return false;}
bool subj_body_ready(){return false;}
void wself_snapshot(uint32_t,uintptr_t,H,bool,bool){}
struct WorldSelf{List items;uint32_t gen=0;};
WorldSelf& wself_of(uint32_t who){static WorldSelf w[3];return w[who];}
struct CtlHold{};struct WorldDress{};struct WorldHeight{};struct WorldGap{};struct WorldHollow{void release(){}};
bool coll_valid(uint32_t c){return c!=0xFFFFFFFF;}
void coll_release(uint32_t){}
void hl_drop(uintptr_t){}
void wself_height(WorldHeight&,uint32_t,uintptr_t,H,float){}
bool safe_read(uintptr_t,void*,size_t){return false;}
bool call(uint64_t,vise::NativeCall&){return true;}
uint64_t g_lucia_model=0;
std::filesystem::path g_dir;
FILE* _wfopen(const char*,const wchar_t*){return nullptr;}
#include <cwchar>
namespace story_body{List inspect(const List& l){return l;}bool own(uint32_t,const List&){return true;}}
int clothes=0;
''' + section(creator, "void wself_tick()\n{", "            // #40: follow each handle independently") + r'''
            (void)stock;(void)editing;(void)cut;(void)w;
            ++clothes;  // companion_tick and the rest, as before
        }
}
// ---- the stop in tick(), and what comes after it
int normal=0;
void played_tick()
{
''' + section(plugin, "    if (activity_holds_target(g_who_played))", "    // (12-10) Copies of Lucia") + r'''
    ++normal;
}
int failed=0,checks=0;
void check(bool ok,const char* what){++checks;if(!ok){++failed;printf("FAIL %s\n",what);}}
const Map game={{1,0.2f},{2,0.2f},{3,0.2f},{9,0.5f}},jason={{1,0.8f},{2,0.7f}},lucia={{1,0.9f},{3,0.6f}};
int off(uint32_t who){int n=0;for(auto [id,v]:who==PERSCHAR_JASON?jason:lucia)n+=body[100*who][id]!=v;return n;}
void run(double seconds){for(double end=g_now+seconds;g_now<end;){g_now+=1/24.;played_tick();wself_tick();}}
void game_dress(uint32_t who){body[100*who]=game;if(who==g_who_played)++g_story_dresses;else ++g_other_dresses.n;}
void play(uint32_t who){g_who_played=g_cc_who=who;g_cc_over=who==PERSCHAR_JASON?jason:lucia;g_companion={3-who,g_load_over_gen};g_shape_hold=0;}
void begin(){
    ++g_load_over_gen;g_now+=10;files[1].values=lucia;files[2].values=jason;play(PERSCHAR_LUCIA);
    body[100]=game;body[200]=game;for(auto [id,v]:lucia)body[100][id]=v;for(auto [id,v]:jason)body[200][id]=v;
    writes=clothes=normal=0;resting_now=saving=pending=false;fresh=look_on=true;logs.clear();
}
int main(){
    // Lucia's shower, then her bed. The game dresses Jason in that time.
    begin();resting_now=true;g_shape_hold=100;  // she was played before: the hold of every frame has her sliders
    run(1);game_dress(PERSCHAR_JASON);run(2);
    check(!off(PERSCHAR_JASON)&&!off(PERSCHAR_LUCIA),"Jason keeps his sliders while Lucia has a shower");
    check(body[200][9]==0.5f&&body[200][3]==0.2f,"only his own sliders are written");
    check(!clothes&&!normal,"nobody is dressed meanwhile");
    // The player switches to Jason, who sleeps: the game's body on him, and nothing else runs until he is up.
    game_dress(PERSCHAR_JASON);play(PERSCHAR_JASON);
    run(2);
    check(!off(PERSCHAR_JASON),"Jason has his sliders in bed after the switch");
    game_dress(PERSCHAR_JASON);game_dress(PERSCHAR_LUCIA);run(2);
    check(!off(PERSCHAR_JASON)&&!off(PERSCHAR_LUCIA),"both after another dress");
    check(!clothes&&!normal,"still nobody is dressed");
    resting_now=false;run(1);
    check(clothes&&normal,"up again: the usual way for both");

    // A slider changed in F5 while he sleeps.
    begin();play(PERSCHAR_JASON);resting_now=true;game_dress(PERSCHAR_JASON);run(2);
    check(!off(PERSCHAR_JASON),"a save loaded in bed");
    g_cc_over[1]=0.75f;run(2);
    check(body[200][1]==0.75f,"a changed slider goes on");

    // No fight: one write per slider for a dress, whatever the game does.
    begin();play(PERSCHAR_JASON);resting_now=true;game_dress(PERSCHAR_JASON);writes=0;
    for(int i=0;i<2000;++i){g_now+=1/24.;played_tick();wself_tick();body[200][1]=0.2f;body[200][2]=0.2f+0.001f*(i%90);body[100][1]=0.1f;}
    check(writes<=6,"a body the game holds is not fought over");
    printf("83 s against a game that sets the values on every tick: %d writes\n",writes);

    // Not on: a body with another look, a save on its way, a load, another person's body, F5.
    for(bool* no:{&saving,&g_load_now,&g_load_screen,&g_bs_on,&g_subj.on,&g_cc.open,&g_pe.on,&g_hl_transition}){
        begin();resting_now=true;game_dress(PERSCHAR_JASON);writes=0;*no=true;run(3);
        check(!writes,"nothing is written while something else is going on");
        *no=false;run(2);check(!off(PERSCHAR_JASON),"but afterwards");
    }
    begin();resting_now=true;look_on=false;game_dress(PERSCHAR_JASON);writes=0;run(3);
    check(!writes,"not on a body that is not his");
    begin();resting_now=true;fresh=false;game_dress(PERSCHAR_JASON);game_dress(PERSCHAR_LUCIA);writes=0;run(3);
    check(!writes,"not while it is not known who is played");

    if(!REST)printf("rest_sliders=0: as 0.41.2\n");
    printf("%s: %d checks, %d failed\n",failed?"FAIL":"PASS",checks,failed);
    return failed!=0;
}
'''


def run(rest_on):
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "rest"
        subprocess.run(["c++", "-std=c++20", "-O1", "-I", src, "-x", "c++", "-", "-o", exe],
                       input=code.replace("REST", rest_on), text=True, check=True)
        return subprocess.run([exe], capture_output=True, text=True)


if __name__ == "__main__":
    on = run("true")
    print(on.stdout, end="")
    assert on.returncode == 0, "rest_sliders=1"
    off = run("false").stdout
    assert "FAIL Jason keeps his sliders" in off and "FAIL Jason has his sliders in bed" in off, off
    assert "FAIL nobody is dressed" not in off
    print("PASS rest_sliders=0 leaves both to the game, as 0.41.2")
