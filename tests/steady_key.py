"""Every press of F5 counts.

The mod asks once a tick whether the key is down. A press that began and ended between two ticks (a slow picture), one in a
tick in which Windows names no window as the one in front, and one while the game's script stood still were lost without a
word in the log: "F5 does nothing", "F5 does not close". The production key code runs here on a keyboard that behaves like
Windows'."""
from _steady_fixture import cut, faults, new, run, src

creator = (src / "creator.inc").read_text()
keys = cut(creator, "struct CcKey {\n", "\n// ---- the pad (owner 12-09")
front = cut(creator, "bool cc_front()\n", "CcPadHit cc_pad_tick(bool front")
hook = cut(creator, "HHOOK g_ty_hook = nullptr;\n", "// #111: a mod that turns the mouse")
tick = creator.index("void cc_tick()\n{")
press = cut(creator, "    const bool queued = g_story_open.take();\n", "    CcPadHit ph = cc_pad_tick(front);", tick)

program = faults + r"""
using HWND=int;using DWORD=uint32_t;using HHOOK=int*;using ULONGLONG=uint64_t;using WPARAM=uintptr_t;using LPARAM=intptr_t;using LRESULT=intptr_t;
#define CALLBACK
constexpr int VK_ESCAPE=27,VK_F5=116,VK_SHIFT=16,VK_LSHIFT=160,VK_RSHIFT=161,VK_CONTROL=17,VK_LCONTROL=162,VK_RCONTROL=163,HC_ACTION=0;
constexpr unsigned WM_KEYDOWN=0x100,WM_KEYUP=0x101,WM_SYSKEYDOWN=0x104;
struct KBDLLHOOKSTRUCT{DWORD vkCode,scanCode,flags,time;uintptr_t extra;};
LRESULT CallNextHookEx(void*,int,WPARAM,LPARAM){return 0;}
double g_now=100;
uint64_t clock_ms=100000;
uint64_t GetTickCount64(){return clock_ms;}
DWORD GetTickCount(){return static_cast<DWORD>(clock_ms);}
HWND front_window=1;                                       // 1 the game, 2 the F5 window, 3 another program, 0 none
HWND GetForegroundWindow(){return front_window;}
DWORD GetCurrentProcessId(){return 7;}
DWORD GetWindowThreadProcessId(HWND w,DWORD* pid){*pid=w==3?8:7;return w!=0;}
struct{bool down=false,since=false;}board;                 // Windows' own memory: held now, pressed since it was asked last
short GetAsyncKeyState(int vk){if(vk!=VK_F5)return 0;const short s=static_cast<short>((board.down?0x8000:0)|(board.since?1:0));board.since=false;return s;}
std::vector<std::string> lines;
void logf(const char* f,...){char b[700];va_list v;va_start(v,f);vsnprintf(b,sizeof b,f,v);va_end(v);lines.push_back(b);if(getenv("SHOW"))puts(b);}
struct{int editor_vk=VK_F5;bool f5_key_sure=true;}g_cfg;
struct{bool open=false;}g_cc;
struct{bool on=false;}g_subj;
bool g_bs_on=false;uint32_t g_load_over_gen=0,g_cc_who=1,g_who_played=1;bool who_fresh(){return true;}
struct{struct{int import_id=0;}v;}g_ccw;
std::atomic<uint64_t> g_panel_key{0},g_panel_asked{0};
int cc_type_char(int,bool,bool){return 0;}
void cc_ev(int,int){}
"""
if new:
    program += '#include "core/steady.hpp"\n'
program += keys + front + hook + r"""
void cc_tick(){
""" + press + r"""
    if(f5 && front)g_cc.open=!g_cc.open;
}
struct Game{
    bool runs=true;uint64_t next=0;int picture=16;
    void turn(){                                           // one millisecond
        ++clock_ms;
        if(clock_ms<next)return;
        next=clock_ms+static_cast<uint64_t>(picture);
        if(runs){g_now+=picture*.001;cc_tick();}
    }
    void go(int ms){for(int i=0;i<ms;++i)turn();}
    void key(bool down){
        if(down && !board.down)board.since=true;
        board.down=down;
        if(g_cc.open){g_ty_active=true;KBDLLHOOKSTRUCT k{VK_F5,0,0,GetTickCount(),0};cc_ty_ll(HC_ACTION,down?WM_KEYDOWN:WM_KEYUP,reinterpret_cast<LPARAM>(&k));}   // the F5 window hears it too
        else g_ty_active=false;
    }
    void press(int ms){key(true);go(ms);key(false);}
}game;
#define SAY(ok,...) do{if(!(ok)){printf("FAIL ");printf(__VA_ARGS__);puts("");return 1;}}while(0)
int slow(){             // five pictures a second, a key held for 140 ms (as the test kit does): the case of 23 Dec, 05:09
    game.picture=200;int lost=0;
    for(int i=0;i<200;++i){
        game.go(1000+i*37%200);const bool was=g_cc.open;
        game.press(140);game.go(500);
        lost+=g_cc.open==was;
    }
    SAY(!lost,"%d of 200 presses did nothing in a slow game",lost);
    puts("PASS none of 200 short presses is lost at five pictures a second");
    return 0;
}
int no_window(){        // the window in front is just going away
    game.go(1000);
    front_window=0;game.key(true);game.go(60);front_window=1;game.go(40);game.key(false);game.go(100);
    SAY(g_cc.open,"F5 pressed in a moment without a window in front did nothing");
    front_window=0;game.press(40);game.go(100);front_window=2;game.go(100);
    SAY(!g_cc.open,"F5 pressed in such a moment did not close");
    front_window=0;game.press(40);game.go(2000);front_window=1;game.go(100);
    SAY(!g_cc.open,"a press from two seconds ago opens it");
    SAY(std::any_of(lines.begin(),lines.end(),[](auto& l){return l.find("no window was in front")!=std::string::npos;}),"the log does not say why nothing happened");
    puts("PASS a press waits up to half a second for the window");
    return 0;
}
int other_program(){    // typed into a browser
    front_window=3;for(int i=0;i<20;++i){game.press(80);game.go(150);}
    front_window=1;game.go(1000);
    SAY(!g_cc.open,"F5 meant for another program opened the editor");
    game.key(true);game.go(100);front_window=3;game.go(50);game.key(false);game.go(500);
    SAY(g_cc.open,"the press before the switch counts");
    puts("PASS a press in another program stays there");
    return 0;
}
int usual(){            // nothing changes at an ordinary speed
    for(const int ms:{16,33,50}){
        game.picture=ms;
        for(int i=0;i<100;++i){const bool was=g_cc.open;game.press(60+i*7%200);game.go(60+i*13%300);SAY(g_cc.open!=was,"a press did not count, or counted twice");}
        const bool was=g_cc.open;game.press(70);game.go(90);game.press(70);game.go(90);SAY(g_cc.open==was,"a double press is open and close");
        game.press(3000);game.go(300);SAY(g_cc.open!=was,"held for three seconds it counts once");
    }
    puts("PASS at an ordinary speed each press counts exactly once, held or not");
    return 0;
}
int stopped(){          // the game's script stands still with F5 open, and F5 is pressed
    game.press(80);game.go(500);assert(g_cc.open);
    game.runs=false;game.go(1500);game.press(120);game.go(1500);
    SAY(g_cc.open,"nothing can close it while the script stands still");
    game.runs=true;game.go(100);
    SAY(!g_cc.open,"F5 pressed while the game's script stood still is forgotten: the window stays");
    game.go(3000);SAY(!g_cc.open,"it opens again by itself");
    game.runs=false;game.press(120);game.go(3000);game.runs=true;game.go(1000);
    SAY(!g_cc.open,"pressed in a stopped game with F5 closed it opens out of nowhere later");
    puts("PASS a close asked for in a stopped game is done when it runs again");
    return 0;
}
int old(){
    g_cfg.f5_key_sure=false;game.picture=200;int lost=0;
    for(int i=0;i<200;++i){game.go(1000+i*37%200);const bool was=g_cc.open;game.press(140);game.go(500);lost+=g_cc.open==was;}
    SAY(lost>20,"f5_key_sure=0 is not the old way");
    puts("PASS f5_key_sure=0 is the old way");
    return 0;
}
int main(int,char** v){
    const std::map<std::string,int(*)()> t={{"slow",slow},{"no_window",no_window},{"other_program",other_program},{"usual",usual},{"stopped",stopped},{"old",old}};
    return t.at(v[1])();
}
"""
run({"key": (program, [(n,) for n in ("slow", "no_window", "other_program", "usual", "stopped", "old")])})
