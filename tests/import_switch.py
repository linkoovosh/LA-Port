"""Run the production import tick with a simulated synchronous module and clock."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / "source/src"
source = (src / "imported.inc").read_text()
tick = source[source.index("bool playtick(double dt)"):].split("\n}\n", 1)[0] + "\n}\n"
target = source[source.index("appearance::ImportSwitch::Target target()"):source.index("bool take(H me")]
code = r"""
#include <cassert>
#include <cstdio>
#include <vector>
#include <map>
#include <string>
#include "import_switch.hpp"
#include "core/save_window.hpp"
modmee::SaveWindow g_save_window;
#include "core/model_list.hpp"
int choice=3;int locate(int i){return i;}
modmee::models::Slot library[8];
int stageCode=0;
void stageLibrary(){} int progress(){return stageCode;}bool picker=false;
using DWORD=uint32_t;
struct LASTINPUTINFO { unsigned size; DWORD dwTime; };
bool GetLastInputInfo(LASTINPUTINFO* p){p->dwTime=1;return true;}
uint64_t ms=10000,deadline=0,magic=10;
uint64_t GetTickCount64(){return ms;}
DWORD GetTickCount(){return DWORD(ms);}
struct {bool open=false;} g_cc;
struct {bool on=false;} g_subj,g_cv,g_pe;
struct {bool held=false;} g_ccam;
struct BodySwap {enum {Off,On} st=Off;} g_bs;
struct Hook {void* cb; bool installed,busy;} *g_cvh=nullptr,*g_cvh2=nullptr;
void cv_frame_cb(){}
void* InterlockedCompareExchangePointer(void**p,void* to,void* from){
    auto old=*p;if(old==from)*p=to;return old;
}
std::vector<int> g_bs_tasks,g_bs_orphans;
std::map<uintptr_t,int> g_editor_peds;
bool g_bs_sv,g_bs_sq,g_npc_browse,g_bs_test,loading,blocked32[8]{};
bool gameFront(){return true;}
bool who_fresh(){return true;}
bool allowed(){return !loading;}
namespace row {bool lead(){return true;}bool quiet_world(){return true;}}
bool su_tryon_on(){return false;}
bool in_load(){return loading;}
bool coll_valid(int){return false;}
int g_pending=0,bank=3;
uint32_t importedKit=4,g_who_played=1,g_load_over_gen=0;
uintptr_t marked=0,player=100;
uintptr_t real_player_ptr(){return player;}
struct Player {bool valid()const{return true;} operator int()const{return 1;}};
Player real_player_ped(){return {};}
bool visible=true,g_story_editor_hide=false;
bool exists(Player){return true;}
namespace bsn {constexpr int IS_ENTITY_VISIBLE=0;}
int bs_q(int,Player){return visible;}
int story_alpha(Player){return 255;}
bool loadingShown=false,handedOff=false;
void cc_toggle(){assert(loadingShown);g_cc.open=false;}
void release(){}
struct {double until;uint32_t gen,who;int key;}g_story_open;
double g_now=0;struct {int editor_vk=116;}g_cfg;
bool editAfterLoad=true;
namespace visual{bool live(){return true;}}
namespace panel {
int tracks=0;
void track(bool front){assert(front);++tracks;}
void handedOff(){::handedOff=true;}
bool stop=false;
bool cancelled(){return stop;}
void hide(){}
void show(const std::string&){loadingShown=true;}
void report(const std::string&){}
bool dismissing(uint64_t){return false;}
}
const char* bs_unsafe(int,bool){return "";}
uintptr_t GetForegroundWindow(){return 10;}
void logf(const char*,...){}
std::string note;
void fail(const std::string& why){note=why;}
appearance::ImportSwitch importSwitch;
""" + target + r"""
bool take(){return importSwitch.accepts(target());}
std::vector<int> modes;
int result;
int entry(uint64_t,double,int mode,DWORD idle,bool(*transfer)(),uintptr_t* actor){
    assert((mode!=3)==transfer());
    if(mode==1)assert(idle==1);
    modes.push_back(mode);*actor=result==1?42:0;
    return result;
}
uint32_t viewerFrames(){return 42;}
int hostedStep(uint64_t a,double d,int m,DWORD idle,bool(*transfer)(),uintptr_t* actor,uint32_t(*frame)()){
    assert(frame()==42);return entry(a,d,m,idle,transfer,actor);
}
decltype(&hostedStep) viewStep=nullptr;
""" + tick + r"""
void arm(){
    assert(importSwitch.arm(target()));
    deadline=ms+100000;result=1;modes.clear();
    assert(!playtick(0.1));
}
void start(){
    arm();ms+=399;assert(!playtick(0.1));++ms;
    assert(playtick(0.1) && modes==std::vector<int>{1} && marked==42);
}
int main(){
    arm();++player;ms+=4000;assert(!playtick(.1) && !importSwitch.busy() && modes.empty());
    arm();ms=deadline;assert(!playtick(.1) && !importSwitch.busy() && modes.empty());
    arm();ms+=3000;importSwitch.cancel(); // re-arm before any idle tick
    start();result=2;
    assert(playtick(.1) && modes.back()==2 && !importSwitch.busy() && !marked);
    assert(handedOff);loadingShown=false;
    g_cc.open=true;visible=false;
    arm();assert(!g_cc.open);
    ms+=4000;assert(!playtick(.1)&&modes.empty());
    visible=true;g_story_editor_hide=true;ms+=4000;assert(!playtick(.1)&&modes.empty());
    g_story_editor_hide=false;assert(!playtick(.1));ms+=399;assert(!playtick(.1));
    panel::stop=true;assert(!playtick(.1)&&!importSwitch.busy()&&modes.empty());panel::stop=false;
    for(int fault=0;fault<10;++fault){
        start();
        if(fault==0)++player;
        if(fault==1)++g_load_over_gen;
        if(fault==2)++g_who_played;
        if(fault==3)++importedKit;
        if(fault==4)loading=true;
        if(fault==5)g_cc.open=true;
        if(fault==6)g_bs_sv=true;
        if(fault==7)ms=deadline;
        if(fault==8)importSwitch.cancel();
        if(fault==9)panel::stop=true;
        assert(playtick(.1) && modes.back()==3 && importSwitch.draining());
        panel::stop=loading=g_cc.open=g_bs_sv=false;
        result=-1;
        assert(playtick(.1) && modes.back()==3 && !importSwitch.busy());
        assert(!marked && g_editor_peds.empty() && !blocked32[bank]);
    }
    g_save_window.started(ms);ms+=61900;g_save_window.started(ms);
    assert(!g_save_window.soon(ms+55000));
    ms+=62000;g_save_window.started(ms);ms+=49000;arm();
    ms+=900;assert(!playtick(.1)&&modes.empty());
    ms+=12100;g_bs_sv=true;g_save_window.started(ms);
    assert(!playtick(.1)&&modes.empty());
    g_bs_sv=false;ms+=900;assert(!playtick(.1));
    ms+=400;result=-3;assert(playtick(.1)&&modes.size()==1);
    assert(!blocked32[bank] && choice==3 && note.find("Previous model")!=std::string::npos);
    assert(!g_save_window.soon(ms+65000));
    using namespace modmee::models;
    assert(picker && library[3].status(false)=="Retry");
    for(int i=0;i<=3;++i)assert(problem(-7-i,0).find(std::to_string(i)+" of 3")!=std::string::npos);
    assert(problem(-6,Timeout).find("0 of 3")!=std::string::npos);
    assert(problem(-6,Save).find("save")!=std::string::npos);
    assert(modmee::models::progress(Loading+2,false).find("2 / 3")!=std::string::npos);
    ms+=65000;viewStep=hostedStep;g_cv.on=true;g_ccam.held=true;
    start();result=-7;
    assert(playtick(.1)&&!importSwitch.busy()&&!blocked32[bank]&&library[bank].meshes==0);
    start();result=-8;auto seq=importSwitch.sequence();
    assert(playtick(.1)&&importSwitch.pending()&&choice==3&&importSwitch.sequence()==seq);
    assert(!playtick(.1));ms+=400;assert(playtick(.1)&&!importSwitch.busy()&&!blocked32[bank]);
    assert(panel::tracks>=3&&library[3].retry);
    start();g_bs_sv=true;result=-1;assert(playtick(.1)&&importSwitch.pending());
    g_bs_sv=false;assert(!playtick(.1));ms+=400;result=2;assert(playtick(.1)&&!importSwitch.busy());
    start();panel::stop=true;g_bs_sv=true;result=-1;assert(playtick(.1)&&!importSwitch.busy());
    panel::stop=g_bs_sv=false;
    for(int why:{int(Save),int(SceneChanged),int(CheckingReturn)}){
        start();stageCode=why;g_bs_sv=why==Save;result=-3;
        auto original=importSwitch.sequence();
        assert(playtick(.1)&&importSwitch.pending()&&importSwitch.sequence()==original);
        if(g_bs_sv){ms+=600;assert(!playtick(.1)&&importSwitch.pending());}
        g_bs_sv=false;assert(!playtick(.1));ms+=400;
        assert(playtick(.1)&&!importSwitch.busy()&&!blocked32[bank]&&library[bank].retry);
        assert(note==problem(-3,why)&&note.find("Retry")!=std::string::npos);
        start();result=2;assert(playtick(.1)&&!importSwitch.busy()&&library[bank].reason.empty());
    }
    stageCode=0;
    start();result=2;assert(playtick(.1)&&library[3].reason.empty());
    start();result=-4;assert(playtick(.1)&&blocked32[bank]&&!library[3].retry);
    assert(note.find("Retry")==std::string::npos);
    puts("PASS real import tick: re-arm clock, pending invalidation, timeout, successful transfer, visibility wait, cancel, ten abort/drain paths");
}
"""
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / "switch"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-I", src, "-x", "c++",
                    "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-", "-o", exe], input=code.encode(), check=True)
    subprocess.run([exe], check=True)
