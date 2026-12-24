"""How often are the rows of F5 built, and is what stands on the screen always right?

The real tick of the open menu (creator.inc: the closed branch, the events, the keys, the publish step, the loading
curtain) runs on a simulated clock at 48 pictures a second, with stand-ins for the game and for what a row does. Up to
0.42.2 the rows were built twice in every tick and once more for every movement of the mouse.

    python3 tests/rows_once.py [another tree]
"""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(sys.argv[1] if len(sys.argv) > 1 else Path(__file__).resolve().parents[1]).resolve()
src = root / 'source/src'
editor = (src / 'creator.inc').read_text()
curtain = (src / 'ui1.inc').read_text()
new = 'cc_rows_rest(' in editor


def part(text, first, after, start=0):
    i = text.index(first, start)
    return text[i:text.index(after, i)]


publish = part(editor, '#include "rows_rest.inc"' if new else 'void cc_publish()\n', '// (12-11 07:20 UTC, the owner: "seems to bug out')
closed = part(editor, '    if (!g_cc.open) {\n        g_focus_slot = 0;', '    auto row_ok = ')
events = part(editor, '        else if (e.type == 18)\n            cc_who_ask(e.a);', '    bool up = cc_key(VK_UP')
keys = part(editor, '    bool up = cc_key(VK_UP', '    if (g_hc_keys.dirty && g_now - g_hc_keys.at > 0.8')
stick = part(editor, '        if (ph.turn != 0)  // the right stick', '        // B2 (owner 12-11 06:48): the colour wheel takes')
end = editor.index('}\n// Called only after the owning script check')
last = editor[editor.rindex('\n', 0, end - 1) + 1:end]
assert 'cc_publish' in last, last

code = r'''
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>
#include "core/view.hpp"
#include "core/preview.hpp"
#if __has_include("core/rows_pace.hpp")
#include "core/rows_pace.hpp"
#endif
using HWND=void*;
enum {VK_F5=0x74,VK_UP=0x26,VK_DOWN=0x28,VK_LEFT=0x25,VK_RIGHT=0x27,VK_RETURN=0x0D,VK_ESCAPE=0x1B,VK_DELETE=0x2E,VK_PRIOR=0x21,VK_NEXT=0x22,
      VK_HOME=0x24,VK_TAB=9,VK_INSERT=0x2D,VK_APPS=0x5D,VK_F2=0x71,VK_F3=0x72,VK_F6=0x75,VK_MENU=0x12,VK_CONTROL=0x11,WM_NULL=0};
std::set<int> down;
short GetAsyncKeyState(int k){return down.count(k)?short(0x8001):short(0);}
int PostMessageW(HWND,int,int,int){return 1;}
void logf(const char*,...){}
void tk_lap(const char*){}
double g_now=100;
struct Item{uint32_t h=0,v=0;};
struct WearSet{};
struct {bool rows_once=ONCE,f5_reveal=false,ui3=true;} g_cfg;
constexpr uint32_t PERSCHAR_LUCIA=1,PERSCHAR_JASON=2;
uint32_t g_cc_who=1,g_who_played=1;
''' + part(editor, 'enum CcPage {', '\n') + r'''
constexpr int P_MODELS=-22,P_WHO=-30,P_SETTINGS=-20,P_OUTFITS=-21;
''' + part(editor, 'enum CcAct {', 'struct CcState {') + part(editor, 'struct CcState {', 'struct CcKey {') + part(editor, 'struct CcKey {', '// During an unresolved story switch') + r'''
struct {uint32_t was=0,mute=0;double a_at=-1,used=-1,kb=-1;} g_cpad;
''' + part(editor, 'struct CcPadHit {', '// "RB+RIGHT"') + r'''
std::atomic<HWND> g_cc_wnd{nullptr};
struct {std::mutex mx;CcView view;std::vector<CcEv> ev;} g_ccui;
struct {int view=2;float head=0,dist=1;} g_ccam;
float turned=0;
void cc_view_touched(){}
void cc_cam_view(int v){g_ccam.view=v;}
void cc_cam_turn(float h,float){turned+=h;}
void cc_cam_zoom(float s){g_ccam.dist*=std::pow(.88f,s);g_ccam.view=-1;}
struct {bool st=false;} g_ccm;
struct {int n=0;} g_slot_edit;
struct {bool on=false,dirty=false,base_ok=true;int session=0,look_apply=0;} g_pe;
struct {bool on=true,cross=false;} g_subj;
struct {std::string label;} g_npc;
struct CcDoll{enum {Off,On}st=On;bool model=false,veiled=false,want=false;uint32_t want_who=0,who=1;uintptr_t ptr=1;} g_doll;
bool g_npc_browse=false,g_wear_cross=false,g_su_reselect=false,cc_file_blocked=false,g_ui3_more=false;
int g_ui3_slot_more=0,g_ui3_outfit_more=0,g_focus_slot=0;
uint32_t g_wd_gen=1,g_tb_gen=1;
int g_wd_sel[5]={0,1,2,3,4};
std::string g_cc_note;
namespace variants{struct Browser{enum P{Closed,Preview};};struct{Browser::P page=Browser::Closed;}ui;}
namespace finder_ui{int quietPage=-99,quietRow=-1;struct{bool active=false;}box;void draw(CcView&){}
bool input(const CcView&,const std::vector<CcEv>&,bool,const CcPadHit&,CcKey&,CcKey&,CcKey&,CcKey&){return false;}}
struct {bool focus=false;} g_ink_groups;
struct {int act=0;double until=0;} g_su_conf;
bool tb_busy(){return false;}
bool tb_capture_blocked(){return true;}
void tb_tick(const CcView&){}
void tb_fill(CcView&){}
modmee::Preview<WearSet,Item> g_sup;
struct Tried{double at;int piece;};
std::vector<Tried> tried;
bool cc_is_wd(int p){return p<=P_WD && p>P_WD-5;}
int cc_wd_index(int p){return P_WD-p;}
bool wd_arg_ok(int a){return a>=0;}
int wd_arg_kind(int){return 1;}
bool wd_stack(int){return false;}
bool wd_additive(int){return false;}
bool su_cross_page(){return false;}
bool subj_body_ready(){return true;}
int step_now=4;                      // what the copy of the character is at (4: ready)
int su_load_step(){return step_now;}
int framed=0;                        // the page's framing of the camera looks once in every tick
void cc_auto_frame(){++framed;}
void cc_pick_hold_tick(){}
void su_open_on_worn(CcView&){}
void cc_ui3_numbers(CcView&){}
void cc_try_marks(CcView&){}
void cc_ui3_esc(CcView&){}
void cc_slider_keys(CcView&){}
bool su_conf_pending(const CcRow&){return false;}
bool su_row_deletable(const CcRow&){return false;}
bool cc_people_edit(){return false;}
namespace body_preset{bool browsing=false;bool storyKey(int){return false;}}
enum {CPY_ALL};int cpy_mode(){return CPY_ALL;}const char* const CPY_WHAT[]={""};
struct Setting{std::string desc;};std::vector<Setting> su_settings(){return {};}
void cc_who_ask(int){}
void su_kind_pick(int){}
// the rows of a clothes page: what is worn, and a line that changes by itself
int worn=0,by_itself=0;
int builds=0;
void rows_now(CcView& v){
    v.rows.clear();
    v.open=g_cc.open;v.ui3=true;v.who=1;v.view_session=7;v.tab=3;v.cam=g_ccam.view;
    v.note=g_cc_note;
    for(int i=0;i<PIECES;++i){
        CcRow r;
        r.kind=6;r.act=A_WD_PIECE;r.arg=i;r.key=uint32_t(1000+i);r.text="Piece "+std::to_string(i);r.on=i==worn;r.value=r.on?"on now":"";
        v.rows.push_back(r);
    }
    CcRow r;r.kind=4;r.text="Pictures: "+std::to_string(by_itself);v.rows.push_back(r);
    g_cc.sel=std::clamp(g_cc.sel,0,PIECES-1);
    v.sel=g_cc.sel;
}
void cc_build(CcView& v){++builds;rows_now(v);}
void cc_press(const CcRow& r,int){worn=r.arg;++g_wd_gen;g_cc_note=r.text+" is on.";}
bool su_preview_click(const CcView&,int){return false;}
// a piece rested on for 0.3 s is tried on (the real phases of core/preview.hpp)
void su_preview_layers(const CcView& v){
    const auto& r=v.rows[size_t(v.sel)];
    WearSet w;
    const auto what=g_sup.transition({decltype(g_sup)::Command::Focus,{g_cc_who,false,false},g_cc.page,r.arg,v.sel,g_now,true,false,r.on,false});
    if(what==decltype(g_sup)::Effect::Begin || what==decltype(g_sup)::Effect::Replace){
        g_sup.preview(w,{},false,false);
        tried.push_back({g_now,r.arg});
        g_cc_note="Trying on "+r.text;
    }else if(what!=decltype(g_sup)::Effect::None)g_sup.finish();   // another page: what was tried on goes back
}
''' + part(curtain, 'struct SuLoad {', '// ---- the Character page') + publish + r'''
CcKey g_story_key;
CcPadHit pad;
void cc_toggle(){g_cc.open=!g_cc.open;g_cc.cmp=false;cc_publish();}   // (its last step, as the real one's)
void tick(){
    static CcKey kup,kdn,kl,kr,kent,kdel,kesc,kpu,kpd,khome,ktab;
    const bool front=true;
    CcPadHit ph=pad;pad={};
    if(cc_key(VK_F5,g_story_key,false))cc_toggle();
    std::vector<CcEv> evs;
    evs.swap(g_ccui.ev);
''' + closed + r'''
    auto row_ok=[&](int i){return i>=0 && i<int(now.rows.size());};
    bool nameAction=false;
    const bool evBack=false;
    for(const CcEv& e:evs){
        if(!e.matches_row(now))continue;
        if(false){}
''' + events + keys + '    if (front && !g_ccm.st && !g_cc.cmp) {\n' + stick + '    }\n' + r'''
    if((up||dn) && !now.rows.empty())g_cc.sel=std::clamp(g_cc.sel+(dn?1:-1),0,PIECES-1);
    if(en && row_ok(g_cc.sel))cc_press(now.rows[size_t(g_cc.sel)],-1);
    (void)lf;(void)rt;(void)bk;(void)del;(void)pu;(void)pd;(void)home;(void)tab;(void)star;(void)f2;(void)copy;(void)copyFace;(void)paste;(void)page_was;(void)sel_was;
''' + last + r'''}
int failed=0;
void check(bool ok,const char* f,...){
    if(ok)return;
    ++failed;
    va_list a;va_start(a,f);printf("FAIL ");vprintf(f,a);printf("\n");va_end(a);
}
uint32_t seen=0;int shown=0;                  // how many different menus went to the screen
double wrong=0,worst=0;                       // since when the screen shows something else than a fresh list would; the longest time
bool right(){
    CcView v;
    const auto sel=g_cc.sel;
    rows_now(v);
    g_cc.sel=sel;
    const auto& p=g_ccui.view;
    return p.open==v.open && p.sel==v.sel && p.note==v.note && p.cam==v.cam && p.rows.size()==v.rows.size() &&
           std::equal(p.rows.begin(),p.rows.end(),v.rows.begin(),[](const CcRow& a,const CcRow& b){return a.text==b.text && a.on==b.on && a.act==b.act && a.arg==b.arg;});
}
void one(bool look=true){
    g_now+=1/48.;
    tick();
    if(g_ccui.view.ver!=seen)seen=g_ccui.view.ver,++shown;
    if(!look)return;
    if(right())wrong=0;
    else{if(!wrong)wrong=g_now;worst=std::max(worst,g_now-wrong);}
}
CcEv event(int type,int a=0,float f=0){CcEv e{};e.type=type;e.a=a;e.f=f;e.bind(g_ccui.view);return e;}
int count(int ticks,bool look=false){const int was=builds;for(int i=0;i<ticks;++i)one(look);return builds-was;}
int main(){
    count(5);
    int was=builds;
    down={VK_F5};
    one();
    printf("opening: %d builds in its tick\n",builds-was);
    check(builds-was<=OPEN,"opening F5 built the rows %d times in one tick (at most %d)",builds-was,OPEN);
    check(g_ccui.view.open && right(),"F5 is open and right after its first tick");
    down={};count(30);
    // Enter was held already when F5 is pressed: it does nothing until it is let go and pressed anew
    down={VK_F5};one();down={};count(5);
    g_cc.sel=9;
    down={VK_RETURN};count(5);
    down={VK_F5,VK_RETURN};one();
    down={VK_RETURN};count(30);
    check(g_ccui.view.open && worn==0,"Enter held while F5 opened does nothing");
    down={};one();down={VK_RETURN};one();
    check(worn==9 && right(),"let go and pressed anew it does");
    down={};one();one();
    g_cc.page=P_WD-3;one();one();
    // nothing is touched for five seconds
    count(48);
    int n=count(240,false);
    printf("untouched: %d builds in 240 ticks (5 s)\n",n);
    check(n<=IDLE,"untouched for 5 s: the rows were built %d times (at most %d)",n,IDLE);
    // the character is turned with the mouse, four movements in every tick
    was=builds;
    turned=0;
    for(int i=0;i<96;++i){for(int k=0;k<4;++k)g_ccui.ev.push_back(event(20,0,.001f));one(false);}
    n=builds-was;
    printf("turned with the mouse: %d builds in 96 ticks (2 s), %.1f degrees\n",n,-turned);
    check(n<=TURN,"turned with the mouse for 2 s: the rows were built %d times (at most %d)",n,TURN);
    check(std::fabs(turned+.001f*180*4*96)<.05f,"every movement of the mouse turned the character: %.2f",turned);
    // the pad's stick
    turned=0;
    for(int i=0;i<48;++i){pad.turn=.01f;one(false);}
    check(std::fabs(turned+.01f*140*48)<.05f,"the pad's stick turned the character in every tick: %.2f",turned);
    // the wheel: the view button is no longer lit
    g_ccam.view=2;one();one();
    g_ccui.ev.push_back(event(22,0,1));one();one();
    check(g_ccui.view.cam==-1,"the wheel put out the view button in the next tick");
    // a click: on the screen at the end of the same tick
    was=builds;
    g_ccui.ev.push_back(event(4,40,-1));
    one();
    n=builds-was;
    printf("a click: %d builds in its tick\n",n);
    check(n<=CLICK,"a click built the rows %d times (at most %d)",n,CLICK);
    check(worn==40 && right(),"what was clicked is on the screen in the same tick");
    // two clicks and a movement in one tick
    g_ccui.ev.push_back(event(4,50,-1));g_ccui.ev.push_back(event(20,0,.01f));
    one();
    check(worn==50 && right(),"a click and a movement in one tick: on the screen in the same tick");
    // keys: a short press in between two builds, on the screen in the same tick; held: repeats; let go: quiet again
    count(7);
    int sel=g_cc.sel;
    down={VK_DOWN};one();
    check(g_cc.sel==sel+1 && right(),"Down: the next row, on the screen in the same tick");
    down={};one();one();
    down={VK_DOWN};one();
    check(g_cc.sel==sel+2 && right(),"Down again: pressed anew");
    for(int i=0;i<48;++i)one();
    const int held=g_cc.sel-sel-2;
    check(held>=6 && held<=9,"Down held for a second: %d rows",held);
    down={};one();
    count(60);
    n=count(48);
    check(n<=IDLE/5+1,"after the keys were let go: %d builds in a second",n);
    down={VK_RETURN};one();
    check(worn==g_cc.sel && right(),"Enter on the chosen row, on the screen in the same tick");
    down={};one();
    // a line that changes by itself, now and then
    worst=wrong=0;
    for(int i=0;i<480;++i){if(i%31==0)++by_itself;one();}
    printf("a line that changes by itself: at most %.3f s late\n",worst);
    check(worst<=.1+1/48.+1e-6,"a line that changes by itself was %.3f s late",worst);
    // what stands in the sign: the next tick
    count(7);
    g_cc_note="Loaded.";one();
    check(right(),"a note of the mod itself is on the screen in the next tick");
    count(7);
    worn=3;++g_wd_gen;one();
    check(right(),"a change of the wardrobe is on the screen in the next tick");
    // rested on a piece for 0.3 s: tried on in the first tick after that
    count(60);
    tried.clear();
    g_cc.sel=30;one();
    double t=g_now;
    count(40);
    check(tried.size()==1 && tried[0].piece==30 && tried[0].at-t>=.3-1e-9 && tried[0].at-t<.3+1/48.+1e-6,"tried on %.3f s after the row was chosen",tried.empty()?-1:tried[0].at-t);
    check(g_ccui.view.note.rfind("Trying on",0)==0,"and the note says so");
    // the curtain while a character comes in: 3 s of work, then it lifts after 0.35 s of calm
    count(60);
    step_now=1;one();
    check(g_ccui.view.load==1,"the curtain is up in the next tick");
    shown=0;t=g_now;
    for(int i=0;i<144;++i){if(i==40)step_now=2;if(i==100)step_now=3;one(false);}
    printf("the curtain: %d different menus in 3 s\n",shown);
    check(shown<=CURTAIN,"the curtain made %d new menus to paint in 3 s (at most %d)",shown,CURTAIN);
    check(g_ccui.view.load==3,"the curtain shows step 3");
    step_now=4;one();t=g_now;
    while(g_ccui.view.load && g_now-t<2)one(false);
    check(g_now-t>=.35-1e-9 && g_now-t<=.35+1/48.+1e-6,"the curtain lifted after %.3f s of calm",g_now-t);
    // closed and opened again: the first key after it counts
    down={VK_F5};one();down={};one();
    check(!g_ccui.view.open,"F5 closes");
    was=builds;count(48);
    check(builds==was,"closed: nothing is built");
    g_cc.sel=20;
    down={VK_F5};one();down={};one();one();
    sel=g_cc.sel;
    down={VK_DOWN};one();down={};one();
    check(g_cc.sel==sel+1 && right(),"the first key after opening counts");
    // every tick looks after the camera's framing, whether the rows are built or not
    was=framed;count(48);
    check(framed-was>=48,"the framing of the camera was looked at %d times in 48 ticks",framed-was);
    if(failed)return printf("%d failed\n",failed),1;
    puts("PASS");
}
'''


def run(name, once, limits, pieces=60):
    defs = [f'-D{k}={v}' for k, v in dict(limits, ONCE='true' if once else 'false', PIECES=pieces).items()]
    exe = Path(tmp) / name
    subprocess.run(['clang++', '-std=c++20', '-O1', '-g1', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', '-Wno-unused',
                    '-I', str(src), *defs, '-x', 'c++', '-', '-o', exe], input=text, text=True, check=True)
    r = subprocess.run([exe], text=True, capture_output=True, timeout=300)
    print(name + ':\n  ' + '\n  '.join((r.stdout + r.stderr[-2500:]).splitlines()))
    return r.returncode == 0


text = code if new else code.replace('rows_once=ONCE', 'unused=ONCE')
ok = True
with tempfile.TemporaryDirectory() as tmp:
    # new: at most ten builds a second. The bars for the old way are what it did: twice in every tick, once more per event.
    ok &= run('as delivered', True, dict(OPEN=1, IDLE=51, TURN=22, CLICK=2, CURTAIN=10))
    if new:
        ok &= run('rows_once=0', False, dict(OPEN=3, IDLE=480, TURN=576, CLICK=3, CURTAIN=200))
if not ok:
    raise SystemExit('the rows of F5 are built too often, or the screen was wrong')
