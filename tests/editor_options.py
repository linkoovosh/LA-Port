"""RC2 replay of the failed-look close and recovery point with synthetic actors."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root/'source/src'
editor = (src/'creator.inc').read_text()
features=(src/'editor_tools.inc').read_text()
plugin=(src/'plugin.cpp').read_text()
assert plugin.index('if (g_stage==Stage::Broken && !g_pool_ok)') < plugin.index('STEADY_VITAL("hotkeys", choice_tick();')
assert plugin.index('cc_failed_look();') < plugin.index('if (g_stage == Stage::Init) {',plugin.index('cc_failed_look();'))
code=r'''
#include "core/editor_options.hpp"
#include <cassert>
#include <string>
#include <mutex>
#include <cstdio>
constexpr uint32_t PERSCHAR_LUCIA=1,PERSCHAR_JASON=2;
struct {bool open=true,loaded=true,cmp=false;int page=5;} g_cc;
struct {bool on=false;} g_pe,g_subj,g_su_surp;
struct {int st=0;} g_ch;
struct {std::mutex mx;std::vector<int> ev{1,2};} g_ccui;
bool g_bs_on=false,g_game_cut=false,g_load_screen=false,g_load_now=false,g_story_editor_hide=false;
double g_unfz_at=-1;
bool cc_file_blocked=false,g_pool_ok=true,g_wd_changed_in_subj=false;
uint32_t g_cc_who=1,g_who_played=1,g_load_over_gen=7;
struct CcDoll{enum{Off,On};int st=On;bool want=false;uint32_t model=0,want_who=0;}g_doll;
struct CcSnap{bool entire=false,wd=true;uint32_t wowner=0;int pick=0;std::string what;};
int pick=42,closed=0,released=0,cancelled=0,wait=0,visible=1;
bool valid=true;
int g_cc_undo_key;
std::vector<CcSnap> g_cc_undo;
std::string g_cc_note;
constexpr int P_SAVED=5;
bool ch_hold(){return g_ch.st!=0;}
bool who_fresh(){return true;} bool su_look_busy(bool){return false;}
bool lc_unconfirmed(){return false;} bool fc_pending(){return false;} int cc_look_now(){return -1;}
struct Me{bool valid()const{return true;}};
Me real_player_ped(){return {};} bool exists(Me){return true;} int cc_q(uint64_t,Me){return visible;}
int capture(Me){return 7;}bool story_ok(uint32_t,int){return valid;}
CcSnap cc_snap_take(){return {false,true,g_cc_who,pick,{}};}
void cc_mark(int){g_cc_undo.push_back(cc_snap_take());}
void full_snapshot(CcSnap& s){s.entire=true;}
void cc_snap_put(const CcSnap& s,bool save){assert(save&&s.wowner==g_cc_who);pick=s.pick;}
void su_prev_back(const char*){} void su_surprise_cancel(){++cancelled;}void lc_cancel(){}
void cc_toggle(){if(!wait){++closed;g_cc.open=false;g_ch.st=1;}}
void logf(const char*,...){}
void cc_doll_tick(){assert(!g_cc.open&&!ch_hold());++released;g_doll.st=CcDoll::Off;}
void cc_gone_tick(){} void cc_lost_tick(){} void cc_orphan_tick(){}
''' + features[features.index('struct EditorEntry {'):features.index('namespace body_preset {')] + editor[editor.index('void cc_failed_look()'):editor.index('void cc_shutdown()\n{')] + r'''
int main(){
    wait=1;cc_failed_look();assert(!closed&&!released);
    wait=0;cc_failed_look();assert(closed==1&&released==1&&g_ccui.ev.empty());
    for(int i=0;i<500;++i)cc_failed_look();
    assert(closed==1&&released==1);
    cc_remember_entry();
    pick=55;valid=false;cc_remember_entry();
    valid=true;visible=0;cc_remember_entry();
    visible=1;g_subj.on=true;cc_remember_entry();g_subj.on=false;
    g_cc.open=true;cc_restore_entry();assert(pick==42 && g_cc_undo.back().pick==55);
    g_cc_who=g_who_played=2;pick=99;cc_restore_entry();assert(pick==99);
    g_cc_who=g_who_played=1;++g_load_over_gen;cc_restore_entry();assert(pick==99);
    modmee::editor::Recent history;
    for(int i=0;i<1000;++i)history.add(i);
    history.add(987);history.add(0);
    assert(history.items.size()==64&&history.items.front()==987&&!history.has(935));
    for (unsigned mask=0;mask<128;++mask) {
        modmee::editor::Options o;
        for(int i=0;i<7;++i) if(mask&(1<<i))o.toggle(i);
        assert(o.keepLook()==(mask!=0)&&o.allLocked()==(mask==127));
        for(int i=0;i<7;++i) assert(o.locked(i)==bool(mask&(1<<i)));
    }
    puts("PASS failed look close, waiting owner, 500 idle ticks, checked restore and undo, hidden, invalid and switched actors, recents, 128 lock combinations");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'options'
    subprocess.run(['clang++','-std=c++20','-fsanitize=address,undefined','-I',str(src),'-x','c++','-','-o',str(exe)],text=True,input=code,check=True)
    subprocess.run([exe],check=True)
