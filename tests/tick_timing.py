"""Replay the production timer and opt-in rig measurements with a deterministic clock."""
from pathlib import Path
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / 'source/src/plugin.cpp').read_text()
assert 'bool rig_check = false;' in source
assert 'else if (k == "rig_check") c.rig_check = on;' in source
start = source.index('    hair_hit_part();  // after the editor')
stop = source.index('    if (!activity_holds_target', start)
early = source[source.index('    tk_lap("tick setup");'):source.index('    tk_lap("ViceNet");')+len('    tk_lap("ViceNet");')]
code = r'''
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
struct LARGE_INTEGER {int64_t QuadPart;};
int64_t clock_us=100;
void QueryPerformanceCounter(LARGE_INTEGER* out){out->QuadPart=clock_us;}
void QueryPerformanceFrequency(LARGE_INTEGER* out){out->QuadPart=1000000;}
struct {bool rig_check=false;} g_cfg;
int checks=0, fits=0, hair=0;
// the parts of steady.inc: only run here (what they do with an error: tests/steady_tick.py)
namespace steady {struct Part {const char* name;};}
template<class F> bool steady_part(steady::Part&, F f){f();return true;}
#define STEADY(name,...) do{__VA_ARGS__}while(0)
#define STEADY_VITAL STEADY
namespace rigcheck {void tick(){++checks; clock_us+=1200;}}
namespace rig {void tick(){++fits; clock_us+=300;} void stop(){}}
void hh_tick(){++hair; clock_us+=100;}
void hair_hit_part(){hh_tick();}
#define MODMEE_ANATOMY
bool g_bn_state=true,g_wear_ok=true,g_base=true;
double g_now=1;
void prog_note(){clock_us+=1750;}
void bn_tick(){clock_us+=15;}
void bn_hold(){}
void bn_redress_tick(){clock_us+=5;}
void cc_release_tick(){clock_us+=30;}
void cc_menu_controls(){clock_us+=20;}
namespace vn {void tick(){clock_us+=2;}}
''' + source[source.index('struct TkPart {'):source.index('// nopoll counters')] + r'''
void step(){
    tk_begin(clock_us);
    clock_us+=450;
    tk_lap("wardrobe slots");
''' + source[start:stop] + r'''
    tk_end();
    tk_game_sample();
}
int main(){
    g_tkp.lead.sample(.002,true);
    g_tkp.lead.sample(.004,false);
    g_tkp.pad_source="none";
    g_pad_searches+=3;
    step();
    assert(tk_game_summary.find("lead table 2 reads (1 failed), avg 0.003 max 0.004")!=std::string::npos);
    assert(tk_game_summary.find("controller last source none, 3 Windows device searches")!=std::string::npos);
    assert(hair==1 && fits==1 && !checks);
    assert(tk_game_summary.find("peak wardrobe slots 0.45")!=std::string::npos);
    assert(tk_game_summary.find("hair hit avg 0.100")!=std::string::npos);
    assert(tk_game_summary.find("rig check avg 0.000")!=std::string::npos);
    assert(tk_game_summary.find("rig fit avg 0.300")!=std::string::npos);
    g_cfg.rig_check=true;
    step();
    assert(hair==2 && fits==2 && checks==1);
    assert(tk_game_summary.find("rig check avg 0.600 max 1.20")!=std::string::npos);
    tk_reset();
    g_cfg.rig_check=false;
    step();
    assert(g_tkp.ticks==1 && hair==3 && fits==3 && checks==1);
    assert(tk_game_summary.find("lead table 0 reads (0 failed), avg 0.000")!=std::string::npos);
    assert(tk_game_summary.find("0 Windows device searches")!=std::string::npos);
    assert(tk_game_summary.find("rig check avg 0.000 max 0.00")!=std::string::npos);
    tk_reset();
    tk_begin(clock_us);
''' + early + r'''
    tk_end();
    tk_game_sample();
    assert(tk_game_summary.find("peak script program 1.75")!=std::string::npos);
    assert(tk_game_summary.find("body layers avg 0.020")!=std::string::npos);
    assert(tk_game_summary.find("menu controls avg 0.050")!=std::string::npos);
    assert(tk_game_summary.find("ViceNet avg 0.002")!=std::string::npos);
    puts("PASS separated script, input, ViceNet, hair and rig timings, reset and active correction");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'timing'
    subprocess.run(['clang++','-std=c++20','-O2','-x','c++','-','-o',exe],input=code,text=True,check=True)
    subprocess.run([exe],check=True)
