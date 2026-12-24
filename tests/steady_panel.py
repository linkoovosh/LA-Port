"""The F5 window must not stand before the game when nobody reads it any more.

It has a thread of its own: it stays in front and takes the keyboard back every 15 ms also while the game does not run the mod
(a loading screen, a cutscene that holds the script, a script host that dropped the mod). F5, Esc and the X are read by the
mod's tick only, so nothing closed it then, which looks like a frozen game. The production lines that decide whether the
window is shown run here with a tick that stops."""
from _steady_fixture import cut, faults, new, run, src

creator = (src / "creator.inc").read_text()
thread = creator.index("DWORD WINAPI cc_ui_thread(void*)")
a = creator.index("        const HWND fg = GetForegroundWindow();\n", thread)
b = creator.index("\n", creator.index("        const bool want = v.open && game", a))
decide = creator[a:b]
before = cut(creator, "    steady::PanelGuard guard;\n", "    while (!g_ccui.quit.load())", thread) if new else ""

program = faults + r"""
using HWND=int;
HWND front=1;
constexpr HWND game=1,wnd=2;
HWND GetForegroundWindow(){return front;}
uint64_t clock_ms=5000000;
uint64_t GetTickCount64(){return clock_ms;}
std::atomic<uint64_t> g_tick_beat{0},g_editor_beat{0},g_panel_asked{0};
std::atomic<bool> g_panel_loading{false};
struct{bool panel_guard=true;}g_cfg;
std::vector<std::string> lines;
void logf(const char* f,...){char b[700];va_list v;va_start(v,f);vsnprintf(b,sizeof b,f,v);va_end(v);lines.push_back(b);if(getenv("SHOW"))puts(b);}
"""
if new:
    program += '#include "core/steady.hpp"\n'
program += r"""
struct View{bool open=false;int import_id=0;};
bool ticking=true,editor=true,wanted=false;      // the game runs the mod; the tick reaches the editor
struct Window{                                   // the panel's thread: one turn every 15 ms
    View v;
""" + before + r"""
    void turn(){
        clock_ms+=15;
        if(ticking){g_tick_beat=clock_ms;if(editor){g_editor_beat=clock_ms;g_panel_loading=false;}}
""" + decide + r"""
        wanted=want;
    }
    uint64_t until(bool shown,uint64_t most){const uint64_t t=clock_ms;while(wanted!=shown && clock_ms-t<most)turn();return clock_ms-t;}
    void go(uint64_t ms){for(const uint64_t end=clock_ms+ms;clock_ms<end;)turn();}
};
void press(){g_panel_asked=clock_ms;}            // F5, Esc or the X, as the window itself hears it
#define SAY(ok,text) do{if(!(ok)){printf("FAIL %s\n",text);return 1;}}while(0)
int dead(){          // the mod is not called any more, the player presses F5
    Window w;w.v.open=true;w.go(3000);assert(wanted);
    front=wnd;ticking=false;
    w.go(2000);SAY(wanted,"two quiet seconds are not yet a stopped game");
    press();const uint64_t ms=w.until(false,60000);
    SAY(!wanted,"the F5 window stays in front of the game for good: F5, Esc and its X are read by nobody");
    SAY(ms<=1200,"it takes too long until the window goes away");
    w.go(600000);SAY(!wanted && lines.size()==1,"it comes back by itself, or fills the log");
    puts("PASS a press nobody answers puts the F5 window away after a second");
    return 0;
}
int silent(){        // nobody presses anything
    Window w;w.v.open=true;w.go(3000);ticking=false;
    const uint64_t ms=w.until(false,60000);
    SAY(!wanted,"the F5 window stays in front of a game that stands still");
    SAY(ms>=7000 && ms<=9000,"not after about eight seconds");
    ticking=true;const uint64_t back=w.until(true,60000);
    SAY(wanted && back<1000,"it does not come back when the game runs the mod again");
    SAY(lines.size()==2,"one line for each: gone, back");
    puts("PASS without a press it goes after eight seconds, and comes back");
    return 0;
}
int loading(){       // a loading screen: the tick runs, the editor's part of it does not
    Window w;w.v.open=true;w.go(3000);
    editor=false;g_panel_loading=true;w.go(100);editor=true;w.go(500);SAY(wanted,"a tenth of a second of black makes the window flicker");
    editor=false;g_panel_loading=true;
    const uint64_t ms=w.until(false,60000);
    SAY(!wanted,"the F5 window stands before a loading screen, and nothing closes it there");
    SAY(ms<=500,"too long before a loading screen");
    w.go(40000);editor=true;SAY(w.until(true,60000)<1000,"it does not come back after the load");
    puts("PASS a loading screen puts the window away until its input is read again");
    return 0;
}
int closed_meanwhile(){   // F5 was pressed while the game stood still: the tick closes the editor first, the window never flashes up
    Window w;w.v.open=true;w.go(3000);ticking=false;press();w.until(false,60000);SAY(!wanted,"it stays");
    ticking=true;w.turn();w.turn();w.v.open=false;
    for(int i=0;i<100;++i){w.turn();SAY(!wanted,"the window flashes up although it was closed");}
    w.v.open=true;w.turn();SAY(wanted,"opened anew it does not come at once");
    puts("PASS closed meanwhile it does not flash up; opened anew it is there at once");
    return 0;
}
int running(){       // a game that runs, however slow, is never disturbed
    Window w;w.v.open=true;w.go(1000);
    for(int i=0;i<2000;++i){
        if(i%7==0)press();                       // Esc in a search box, a second press of the X ...
        ticking=i%60<2;                          // 900 ms between two pictures
        w.turn();SAY(wanted,"a slow picture makes the window go away");
    }
    w.v.import_id=7;editor=false;ticking=true;   // the import page reads its keys itself, without cc_tick
    for(int i=0;i<2000;++i){if(i%7==0)press();w.turn();SAY(wanted,"the import page goes away");}
    front=3;w.turn();SAY(!wanted,"another program is in front");
    puts("PASS a slow game and the import page keep their window");
    return 0;
}
int old(){
    g_cfg.panel_guard=false;
    Window w;w.v.open=true;w.go(3000);ticking=false;press();w.go(60000);SAY(wanted,"panel_guard=0 is not the old way");
    puts("PASS panel_guard=0 is the old way");
    return 0;
}
int main(int,char** v){
    const std::map<std::string,int(*)()> t={{"dead",dead},{"silent",silent},{"loading",loading},{"closed_meanwhile",closed_meanwhile},{"running",running},{"old",old}};
    return t.at(v[1])();
}
"""
run({"panel": (program, [(n,) for n in ("dead", "silent", "loading", "closed_meanwhile", "running", "old")])})
