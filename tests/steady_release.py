"""F5 opens again also when the script that opened it is gone.

Opening takes the controls from the player under the number of the game's script that ran the mod at that moment, and only
that script can give them back. A save loaded or a mission over with F5 open, and it never runs again: the release waited for
good, and "open ignored while the previous pad release is pending" was the answer to F5 until the game was started anew."""
from _steady_fixture import cut, faults, new, run, src

creator = (src / "creator.inc").read_text()
lock = cut(creator, "struct CcLock {\n", "// Both runners map keyboard keys to gameplay actions")
pad = cut(creator, "void cc_pad_toggle()\n", "void cc_toggle()\n")
head = cut(creator, "void cc_toggle()\n", "    if (!g_cc.open && bs_editor_wait())")

program = faults + r"""
double g_now=100;
uint64_t clock_ms=100000;
uint64_t GetTickCount64(){return clock_ms;}
std::vector<std::string> lines;
void logf(const char* f,...){char b[700];va_list v;va_start(v,f);vsnprintf(b,sizeof b,f,v);va_end(v);lines.push_back(b);if(getenv("SHOW"))puts(b);}
struct{bool pad_lock=true,f5_thread_release=true,close_unfreeze=true,f5_lock_free=true;}g_cfg;
struct{bool open=false;}g_cc;
struct{bool running(){return false;}void cancel(){}}importSwitch;
namespace vise{struct NativeCall{std::vector<uint32_t> in;int out=0;void push_i32(int v){in.push_back(static_cast<uint32_t>(v));}void push_u32(uint32_t v){in.push_back(v);}int return_i32(){return out;}};}
constexpr uint64_t CCL_REASON_ADD=1,CCL_REASON_REMOVE=2,CCL_LOCAL_RECORD=3;
constexpr uint32_t CCL_KEY=0x4D4D4535u;
constexpr int CCL_REASONS[]={0,2};
uint32_t g_load_over_gen=0;
// The game: who holds the controls, filed by script. Another script cannot take an entry off.
uint32_t script=1;
int record=5;
bool loading=false;
std::set<std::array<uint32_t,3>> holds;
bool call(uint64_t h,vise::NativeCall& nc){
    if(h==CCL_LOCAL_RECORD){nc.out=record;return true;}
    const std::array<uint32_t,3> e={script,nc.in[0],nc.in[1]};
    if(h==CCL_REASON_ADD)holds.insert(e);else holds.erase(e);
    return true;
}
bool held_by(uint32_t s){return std::any_of(holds.begin(),holds.end(),[&](auto& e){return e[0]==s;});}
bool in_load(){return loading;}
uintptr_t current_program(int& slot){slot=1;return 0x1000+script;}
uint32_t cur_script_key(){return script;}
struct Ped{int h=1;};
Ped real_player_ped(){return {};}
int g_unfz_h=1,g_unfz_open_fz=0;double g_unfz_at=-1;int g_unfz_step=0;
bool unfz_same(Ped p,int h){return p.h==h;}
bool exists(Ped){return true;}
int cc_q(uint64_t,Ped){return 0;}
bool in_owner_script(uintptr_t){return true;}
bool cc_unfreeze_now(const char*){return true;}
"""
if new:
    program += '#include "core/steady.hpp"\n'
program += lock + pad + head + r"""
    g_cc.open=!g_cc.open;
    cc_pad_toggle();
}
// One tick, 16 ms, on the script the game is running just then.
void tick(uint32_t on){script=on;clock_ms+=16;g_now+=.016;if(!loading)cc_release_tick();}
void go(uint32_t on,int ms){for(const uint64_t end=clock_ms+static_cast<uint64_t>(ms);clock_ms<end;)tick(on);}
void press(uint32_t on){script=on;cc_toggle();}
#define SAY(ok,text) do{if(!(ok)){printf("FAIL %s\n",text);return 1;}}while(0)
int gone(){         // the script that opened it never runs again
    go(1,1000);press(1);SAY(g_cc.open && held_by(1),"it does not open");
    go(2,1000);press(2);SAY(!g_cc.open,"it does not close");
    int asked=0;while(!g_cc.open && asked<600){go(2,1000);press(2);++asked;}
    SAY(g_cc.open,"F5 never opens again: ten minutes of presses, all ignored");
    printf("     opens again after %d s\n",asked);
    SAY(asked<=12,"it takes too long");
    SAY(held_by(2),"the new opening does not hold the controls");
    go(2,500);press(2);SAY(!g_cc.open && !held_by(2),"the next close does not give the controls back at once");
    go(2,20000);press(2);SAY(g_cc.open,"and the one after that");press(2);
    go(1,100);
    SAY(holds.empty(),"the first script runs again after all and does not give back what it holds");
    puts("PASS a script that is gone keeps F5 shut for ten seconds, not for good; back again it pays what it owes");
    return 0;
}
int rare(){         // it runs seldom: one tick in every hundred
    go(1,1000);press(1);go(2,500);press(2);SAY(!g_cc.open,"it does not close");
    for(int i=0;i<20 && !holds.empty();++i){go(2,1600);tick(1);}
    SAY(holds.empty(),"its own script did not give the controls back");
    press(2);SAY(g_cc.open,"it does not open after a release that was served");
    SAY(std::none_of(lines.begin(),lines.end(),[](auto& l){return l.find("has not run for")!=std::string::npos;}),"a script that runs now and then was taken for gone");
    puts("PASS a script that runs seldom gives the controls back itself");
    return 0;
}
int load(){         // a loading screen in between does not count
    go(1,1000);press(1);go(2,200);press(2);
    loading=true;go(2,120000);loading=false;
    go(2,5000);SAY(held_by(1),"nobody but its own script takes it off");
    tick(1);SAY(holds.empty(),"its own script gives it back after a long load");
    press(1);SAY(g_cc.open,"it does not open");
    puts("PASS a long load is waited out");
    return 0;
}
int same(){         // the usual case: the same script opens and closes
    for(int i=0;i<50;++i){go(1,300);press(1);SAY(g_cc.open && held_by(1),"open");go(1,300);press(1);SAY(!g_cc.open && holds.empty(),"closed, and the controls are back in the same tick");}
    puts("PASS on one script the controls are back in the tick of the close");
    return 0;
}
int old(){
    g_cfg.f5_lock_free=false;
    go(1,1000);press(1);go(2,1000);press(2);
    for(int i=0;i<300;++i){go(2,1000);press(2);SAY(!g_cc.open,"f5_lock_free=0 is not the old way");}
    puts("PASS f5_lock_free=0 is the old way");
    return 0;
}
int main(int,char** v){
    const std::map<std::string,int(*)()> t={{"gone",gone},{"rare",rare},{"load",load},{"same",same},{"old",old}};
    return t.at(v[1])();
}
"""
run({"release": (program, [(n,) for n in ("gone", "rare", "load", "same", "old")])})
