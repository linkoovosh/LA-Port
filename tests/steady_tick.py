"""One bad read of the game's memory must not end the mod.

Both script hosts call the mod's tick behind a guard of their own and never call it again after the first fault that comes
out of it (VISE core/src/offline_core.cpp "quarantine", ViceHook src/shvihost.cpp "a tick faulted: it is dropped"): the look
stays, but F5 is dead until the game is started again. The production wrapper around the tick and the production row of steps
run here against such a host, with real faults (a read of memory that is not there)."""
from _steady_fixture import cut, faults, new, run, src

plugin = (src / "plugin.cpp").read_text()
creator = (src / "creator.inc").read_text()
start = plugin.index("void VISE_CALL on_tick(void*, double dt)")
wrapper = plugin[plugin.rfind("void tick_steps(double dt);", 0, start):plugin.index("void tick_steps(double dt)\n{", start)]
steps = cut(plugin, "    garment_visual::clock.advance();\n", '    tk_lap("original");', start)
look = cut(plugin, "    if (g_cfg.fault_guard && !g_look_part.ready(", "\n    // Hold the person's body every frame", start) if new else ""
editor = creator[creator.index("// F5 cannot go on: its own steps"):] if new else ""

common = faults + r"""
#define VISE_CALL
using HMODULE=void*;using LPCSTR=const char*;
constexpr int MAX_PATH=260;
constexpr unsigned GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS=4,GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT=2;
bool GetModuleHandleExA(unsigned,LPCSTR,HMODULE* m){*m=reinterpret_cast<void*>(0x10000);return true;}
unsigned GetModuleFileNameA(HMODULE,char* p,unsigned n){return static_cast<unsigned>(snprintf(p,n,"C:\\GTA\\mods\\modmee_core.dll"));}
double g_now=100;
uint64_t clock_ms=1000000;
uint64_t GetTickCount64(){return clock_ms;}
uintptr_t g_base=0;constexpr uintptr_t IMAGE_SIZE_1021=0x1000;
std::vector<std::string> lines;
void logf(const char* f,...){char b[900];va_list v;va_start(v,f);vsnprintf(b,sizeof b,f,v);va_end(v);lines.push_back(b);if(getenv("SHOW"))puts(b);}
struct{const char* last="start";}g_tkp;
void tk_lap(const char* n){g_tkp.last=n;}
struct{bool fault_guard=true,rig_check=true;}g_cfg;
int locks=0,held=0;
bool gt_tick_enter(){assert(!locks);++locks;return true;}
void gt_tick_leave(){--locks;}

// Every step of the tick: counted, and the one named in `bad` goes wrong, as `how` says.
std::map<std::string,int> ran;
std::string bad;
enum How{Read,Write,Error,Code}how=Read;
uint32_t code=0;
int faults_seen=0;
void step(const char* name){
    struct Held{Held(){++held;}~Held(){--held;}}h;      // what a step holds is given back also when it is cut off
    ++ran[name];
    if(bad!=name)return;
    ++faults_seen;
    if(how==Read)bad_read(0x2468);
    if(how==Write)bad_write(0x1357c);
    if(how==Error)throw std::runtime_error("bad \xd0\x9d value");
    if(how==Code)raise_code(code);
    ++ran["not reached"];
}
#define STEP(n) void n(){step(#n);}
namespace body_preset{STEP(tick)}
namespace clothing_rgb{STEP(processLive)STEP(sync)}
namespace iris_live{void tick(){step("iris_live");}}
namespace rigcheck{void tick(){step("rigcheck");}}
int rig_stops=0,hit_cleared=0;
namespace rig{void tick(){step("rig");}void stop(){++rig_stops;}}
namespace surface{void tick(){step("surface");}}
namespace bed_body{void tick(){step("bed_body");}}
namespace garment_visual{struct{void advance(){step("clock");}}clock;bool active(){return true;}void tick(){step("garment");}int released=0;void release(const char*){++released;}}
STEP(live_tick)STEP(hh_tick)STEP(ol_tick)STEP(sk_tick)STEP(hc_tick)STEP(orig_tick)STEP(story_repair_tick)STEP(recover_old_garments)STEP(look_step)
void hh_clear_targets(){++hit_cleared;}
bool g_stack_clothes=false;struct{int count=0;}g_wd_outer;
int g_who_played=1;
bool activity_holds_target(int){return false;}
bool shower_active(int){return false;}
namespace visibility_records{struct{}verified_empty;}
struct Probe{template<class T>void operator=(T){}}g_story_empty_probe;
struct{void cancel(){}}g_story_empty;
struct{struct{bool st=false;}put;std::vector<int> observed;void arm(double){}bool blocked=false;}g_story_fix;

// F5: open or closed, its changes, what it took from the player.
struct{bool open=false;}g_cc;
struct{std::mutex mx;struct{bool open=false;}view;std::vector<int> ev;}g_ccui;
bool pad_taken=false,guarded=false,unsaved=false,close_faults=false;
void cc_pad_toggle(){pad_taken=g_cc.open;}
void cc_guard(bool on){guarded=on;}
void cc_menu_controls(){}
void cc_toggle(){
    if(g_cc.open){
        if(close_faults)bad_read(0x99);
        if(unsaved){unsaved=false;return;}      // "changes are not saved yet": the second press closes
        g_cc.open=false;pad_taken=guarded=false;
    }else g_cc.open=pad_taken=guarded=true;
    g_ccui.view.open=g_cc.open;
}
bool key=false;
void cc_tick(){
    if(key){key=false;cc_toggle();}
    if(g_cc.open)step("editor open");
    step("editor");
}
"""
if new:
    common += '#include "core/fault.hpp"\n#include "core/steady.hpp"\n#include "steady.inc"\n'
common += r"""
void cc_failed_look(){if(g_cc.open){cc_toggle();if(g_cc.open)return;}}
""" + editor + wrapper + r"""
void tick_steps(double dt)
{
    gt_tick_enter();
    struct Lock{~Lock(){gt_tick_leave();}}lock;
    g_now+=dt;
""" + (steps if new else steps.replace("    hh_tick();  // after", "    hh_tick();  // after")) + look + r"""
    look_step();
}

// VISE and ViceHook: a fault that comes out of the tick and the mod is never called again.
struct Host{
    bool dropped=false;
    void tick(){
        clock_ms+=16;
        if(dropped)return;
        try{on_tick(nullptr,.016);}catch(const Seh&){dropped=true;}
        assert(!locks && !held);
    }
}host;
const char* const all[]={"editor","recover_old_garments","garment","tick","processLive","sync","iris_live","live_tick","hh_tick","rigcheck","rig","ol_tick","surface",
                         "sk_tick","hc_tick","bed_body","orig_tick","story_repair_tick","look_step"};
bool said(const char* a,const char* b=""){for(auto& l:lines)if(l.find(a)!=std::string::npos && l.find(b)!=std::string::npos)return true;return false;}
#define SAY(ok,text) do{if(!(ok)){printf("FAIL %s\n",text);return 1;}}while(0)
"""

tests = r"""
int one(){          // one bad read in one step, in one tick
    host.tick();assert(ran["editor"]==1 && lines.empty());
    bad="iris_live";host.tick();bad="";
    key=true;host.tick();
    SAY(!host.dropped,"one bad read in the eye colours and the script host never calls the mod again: F5 is dead until the game is started again");
    SAY(g_cc.open,"F5 does not open after it");
    for(const char* n:all)SAY(ran[n]==3,(std::string(n)+" did not run although only the eye colours failed").c_str());
    SAY(lines.size()==1 && said("error in \"eye colours\"","memory at 0x2468 cannot be read (code c0000005 at modmee_core.dll+0x"),"the log does not say what went wrong and where");
    SAY(!ran["not reached"],"the step went on after the fault");
    puts("PASS one bad read costs one step in one tick; F5 opens as before");
    return 0;
}
int each(){         // every step in turn; a write and a C++ error as well
    for(How h:{Read,Write,Error})for(const char* n:all){
        bad=n;how=h;ran.clear();
        host.tick();clock_ms+=20000;            // far enough apart: no rest
        SAY(!host.dropped,(std::string("the host dropped the mod after one fault in ")+n).c_str());
        for(const char* o:all)SAY(ran[o]==1 || !strcmp(o,n) || (!strcmp(n,"processLive")&&!strcmp(o,"sync")) || (!strcmp(n,"orig_tick")&&!strcmp(o,"story_repair_tick")),
                                  (std::string(o)+" did not run although only "+n+" failed").c_str());
        ran.clear();bad="";host.tick();
        for(const char* o:all)SAY(ran[o]==1,(std::string(o)+" did not run in the next tick").c_str());
    }
    SAY(said("cannot be written") && said("bad ?? value"),"the log lacks what went wrong");
    puts("PASS each of the 19 steps can fail, with a read, a write or an error, and the others run");
    return 0;
}
int again(){        // the same step wrong in every tick, for ten minutes
    host.tick();
    const int before=ran["surface"];
    bad="iris_live";
    int ticks=0;
    for(const uint64_t end=clock_ms+600000;clock_ms<end;++ticks)host.tick();
    SAY(!host.dropped,"the host dropped the mod");
    printf("     %d ticks, %d faults, %zu lines\n",ticks,faults_seen,lines.size());
    SAY(ran["surface"]==before+ticks && ran["editor"]==before+ticks,"the other steps did not run in every tick");
    SAY(faults_seen<=18,"a part that fails again and again must stop trying: the runner writes a report of every fault");
    SAY(lines.size()<=12 && said("stays off until the game is started again"),"the log does not say once that it stays off");
"""
if new:
    tests += r"""
    SAY(g_cc_later_note.find("eye colours")!=std::string::npos,"the player is not told at the next opening of F5");
"""
tests += r"""
    puts("PASS a part that keeps failing rests longer and longer, then stays off, and the player is told");
    return 0;
}
int now_and_then(){ // one fault a minute for four hours is not a part that is broken
    bad="hc_tick";
    for(int i=0;i<240;++i){host.tick();clock_ms+=61000;}
    SAY(!host.dropped,"the host dropped the mod");
    SAY(faults_seen==240,"a rare fault switched the part off");
    SAY(lines.size()<=3,"one line for each of 240 rare faults");
    puts("PASS a rare fault never switches a part off");
    return 0;
}
int editor(){       // F5 itself, open, wrong in every tick
    key=true;host.tick();assert(g_cc.open && pad_taken && guarded);
    bad="editor open";unsaved=true;
    for(int i=0;i<4;++i)host.tick();
    SAY(!host.dropped,"the host dropped the mod with F5 open: the window stays in front, the controls are never given back");
    SAY(!g_cc.open && !g_ccui.view.open && !pad_taken && !guarded,"F5 stands there unanswered, with the player's controls");
    SAY(said("F5 is closed by the mod"),"the log does not say that the mod closed F5");
    const int at=ran["surface"];
    for(int i=0;i<200;++i)host.tick();
    SAY(ran["surface"]==at+200,"the look stands still because F5 failed");
    bad="";key=true;host.tick();
    SAY(g_cc.open,"F5 does not open again");
    // and when closing it the usual way goes wrong as well
    clock_ms+=120000;bad="editor open";close_faults=true;
    for(int i=0;i<4;++i)host.tick();
    SAY(!host.dropped && !g_cc.open && !g_ccui.view.open && !pad_taken && !guarded,"a close that fails too leaves F5 on the screen");
    close_faults=false;bad="";
    for(int i=0;i<200;++i)host.tick();
    key=true;host.tick();SAY(g_cc.open,"F5 does not open again after a close that failed too");
    // an hour of it: it rests, it never stays off
    bad="editor open";faults_seen=0;
    for(const uint64_t end=clock_ms+3600000;clock_ms<end;){if(!g_cc.open)key=true;host.tick();}
    printf("     an hour of a broken F5: %d faults\n",faults_seen);
    SAY(faults_seen<=3*(3600/30+6),"a broken F5 costs a report every few seconds");
    bad="";for(int i=0;i<2000;++i)host.tick();
    if(!g_cc.open){key=true;host.tick();}
    SAY(g_cc.open,"F5 was switched off for good");
    puts("PASS a broken F5 closes, gives everything back, and opens again");
    return 0;
}
int outside(){      // between the steps: the whole tick rests, F5 closes
    key=true;host.tick();assert(g_cc.open);
    bad="clock";const int at=ran["editor"];
    for(int i=0;i<10;++i)host.tick();
    SAY(!host.dropped,"the host dropped the mod after a fault between two steps");
    SAY(faults_seen==3 && ran["editor"]==at,"a tick that fails before its steps must rest after three");
    SAY(!g_cc.open && !pad_taken,"F5 stands there unanswered while the tick rests");
    SAY(said("error in \"tick\"","it rests for 1 s"),"the log does not say that the tick rests");
    bad="";for(int i=0;i<80;++i)host.tick();
    SAY(ran["editor"]>at,"the tick does not come back");
    puts("PASS a fault outside every step rests the tick, closes F5 and goes on");
    return 0;
}
int look(){         // the look's own steps at the end of the tick
    bad="look_step";
    for(int i=0;i<100;++i)host.tick();
    SAY(!host.dropped,"the host dropped the mod after a fault in the look's steps");
    SAY(ran["editor"]==100 && ran["look_step"]<10,"the look's fault stopped F5, or was not left alone");
    key=true;host.tick();SAY(g_cc.open,"F5 does not open while the look rests");
    bad="";clock_ms+=5000;host.tick();host.tick();SAY(ran["look_step"]>5,"the look does not come back");
    puts("PASS a fault in the look's own steps costs the look a rest, not F5");
    return 0;
}
int others(){       // signals that are not ours go on to whoever waits for them
    how=Code;
    for(uint32_t c:{0x80000003u,0x80000001u,0xC00000FDu,0xE06D7363u,0x406D1388u}){
        host.dropped=false;bad="iris_live";code=c;host.tick();
        SAY(host.dropped,"a signal that belongs to somebody else was swallowed");
    }
    for(uint32_t c:{0xC0000006u,0xC000001Du,0xC0000096u,0xC0000094u,0xC0000095u}){
        clock_ms+=70000;host.dropped=false;bad="iris_live";code=c;host.tick();
        SAY(!host.dropped,"a fault of a step was let through");
    }
    puts("PASS only faults are caught: breakpoints, a full stack and the runners' signals pass");
    return 0;
}
int old(){          // modmee.ini fault_guard=0: as 0.42.2
    g_cfg.fault_guard=false;
    host.tick();bad="iris_live";how=Error;host.tick();SAY(!host.dropped && ran["surface"]==1,"fault_guard=0 is not the old way");
    how=Read;host.tick();SAY(host.dropped,"fault_guard=0 is not the old way");
    puts("PASS fault_guard=0 is the old way");
    return 0;
}
int main(int,char** v){
    seh_on();
    const std::map<std::string,int(*)()> t={{"one",one},{"each",each},{"again",again},{"now_and_then",now_and_then},{"editor",editor},{"outside",outside},{"look",look},{"others",others},{"old",old}};
    return t.at(v[1])();
}
"""
run({"tick": (common + tests, [(n,) for n in ("one", "each", "again", "now_and_then", "editor", "outside", "look", "others", "old")])})
