"""The mouse pointer over the F5 editor stays visible beside a mod that turns the mouse into camera control (#111).

Such a mod puts its own window procedure in front of the active window of the game's process - with F5 open that is the
editor - and answers Windows' question for the pointer with "none". The production window procedure runs here in a small
Windows with such a mod in it; the mod below is written for this test from what the reported one does."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

root = Path(__file__).resolve().parents[1]
creator = (root / "source" / "src" / "creator.inc").read_text()
old = "cc_pointer_check" not in creator
a = creator.index("LRESULT CALLBACK cc_wndproc(HWND h, UINT m, WPARAM wp, LPARAM lp)\n{" if old else "// #111: a mod that turns the mouse")
proc = creator[a:creator.index("    CcWin& w = g_ccw;\n", a)]
answer = "    case WM_SETCURSOR:\n        SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)));\n        return TRUE;\n"
assert creator.count(answer) == 1
assert old or creator.count("    g_cc_behind = nullptr;\n    HWND wnd = CreateWindowExW(") == 1, "each new editor window starts without one in front"
# the procedure the editor's windows are registered with: since steady.inc one that keeps an error inside (tests/steady_threads.py)
safe = ("LRESULT CALLBACK cc_wnd_safe(HWND h, UINT m, WPARAM wp, LPARAM lp) { return cc_wndproc(h, m, wp, lp); }\n#define OURS cc_wnd_safe" if "cc_wnd_safe" in creator
        else "#define OURS cc_wndproc")
assert f"    wc.lpfnWndProc = &{'cc_wnd_safe' if 'cc_wnd_safe' in creator else 'cc_wndproc'};" in creator
code = r"""
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#define CALLBACK
#define TRUE 1
using UINT=unsigned;using WPARAM=uintptr_t;using LPARAM=intptr_t;using LRESULT=intptr_t;using LONG_PTR=intptr_t;using WORD=unsigned short;
struct Win;using HWND=Win*;using HCURSOR=const void*;
using WNDPROC=LRESULT(*)(HWND,UINT,WPARAM,LPARAM);
struct Win{WNDPROC proc;};
constexpr UINT WM_SETCURSOR=0x20,WM_MOUSEMOVE=0x200,WM_LBUTTONDOWN=0x201,WM_KEYDOWN=0x100,WM_KILLFOCUS=8,WM_ERASEBKGND=0x14,WM_MOUSEACTIVATE=0x21;
constexpr int HTCLIENT=1,HTCAPTION=2,GWLP_WNDPROC=-4,MA_NOACTIVATE=3;
WORD LOWORD(LPARAM v){return WORD(uintptr_t(v)&0xffff);}
const int arrow_picture=0;
const wchar_t* MAKEINTRESOURCEW(int id){return reinterpret_cast<const wchar_t*>(uintptr_t(id));}
HCURSOR LoadCursorW(void*,const wchar_t* id){return reinterpret_cast<uintptr_t>(id)==32512?&arrow_picture:nullptr;}
HCURSOR cursor=&arrow_picture;int gone=0;
HCURSOR SetCursor(HCURSOR c){auto was=cursor;cursor=c;gone+=!c;return was;}
HCURSOR GetCursor(){return cursor;}
LONG_PTR GetWindowLongPtrW(HWND h,int){return reinterpret_cast<LONG_PTR>(h->proc);}
LONG_PTR SetWindowLongPtrW(HWND h,int,LONG_PTR p){auto was=reinterpret_cast<LONG_PTR>(h->proc);h->proc=reinterpret_cast<WNDPROC>(p);return was;}
int depth=0;
LRESULT CallWindowProcW(WNDPROC p,HWND h,UINT m,WPARAM w,LPARAM l){
    if(++depth>50){puts("FAIL the window procedures call each other for ever");std::exit(1);}
    auto r=p(h,m,w,l);--depth;return r;}
LRESULT DefWindowProcW(HWND,UINT,WPARAM,LPARAM){return 0;}
struct{bool panel_pointer=true;}g_cfg;
struct{HWND catch_w=nullptr,marks_w=nullptr;}g_cgw;
LRESULT cg_catch(HWND,UINT,WPARAM,LPARAM){return 0;}
int logged=0;std::string line;
void logf(const char* f,...){char b[400];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);line=b;++logged;}
#ifdef OLD
WNDPROC g_cc_behind=nullptr;
#endif
std::map<UINT,int> ours,theirs;
@PROC@
    ++ours[m];
    switch(m){
@ANSWER@
    }
    return 0;
}
@SAFE@
// the other mod: takes a window once, hides the pointer while the world runs, passes everything else on
WNDPROC own=nullptr,own2=nullptr;bool world=true;HWND taken=nullptr;
LRESULT mod(HWND h,UINT m,WPARAM w,LPARAM l){
    ++theirs[m];
    if(m==WM_SETCURSOR&&LOWORD(l)==HTCLIENT&&world){SetCursor(nullptr);return 1;}
    return CallWindowProcW(own,h,m,w,l);
}
void take(HWND h){if(h->proc==&mod||taken==h)return;taken=h;own=h->proc;h->proc=&mod;}
LRESULT second(HWND h,UINT m,WPARAM w,LPARAM l){  // one more of its kind, loaded later
    if(m==WM_SETCURSOR){SetCursor(nullptr);return 1;}
    return CallWindowProcW(own2,h,m,w,l);
}
LRESULT send(HWND h,UINT m,WPARAM w=0,LPARAM l=0){depth=0;return CallWindowProcW(h->proc,h,m,w,l);}
void move(HWND h){send(h,WM_SETCURSOR,reinterpret_cast<WPARAM>(h),HTCLIENT|(LPARAM(WM_MOUSEMOVE)<<16));send(h,WM_MOUSEMOVE);}
int failed=0;
void check(bool ok,const char* what){printf("%s %s\n",ok?"PASS":"FAIL",what);failed+=!ok;}
int main(){
    Win w{&OURS};
    for(int i=0;i<100;++i)move(&w);
    check(cursor==&arrow_picture&&!gone&&w.proc==&OURS&&!logged,"no other mod: the arrow, nothing changed, nothing logged");

    take(&w);move(&w);
    check(cursor==&arrow_picture,"another mod hides the pointer: it is back with the first move");
    gone=0;
    for(int i=0;i<100;++i){take(&w);move(&w);}
    check(cursor==&arrow_picture&&!gone,"and is not hidden once in the next hundred (no flicker)");
    check(logged==1&&line.find("panel_pointer=0")!=std::string::npos,"one log line, with the way to switch it off");

    ours.clear(),theirs.clear();
    for(UINT m:{WM_LBUTTONDOWN,WM_KEYDOWN,WM_KILLFOCUS,WM_MOUSEMOVE})send(&w,m);
    check(ours[WM_LBUTTONDOWN]==1&&ours[WM_KEYDOWN]==1&&ours[WM_KILLFOCUS]==1&&ours[WM_MOUSEMOVE]==1,"clicks and keys reach the editor once each");
    check(theirs[WM_LBUTTONDOWN]==1&&theirs[WM_KEYDOWN]==1&&theirs[WM_KILLFOCUS]==1&&theirs[WM_MOUSEMOVE]==1,"and still pass through the other mod");
    send(&w,WM_SETCURSOR,0,HTCAPTION);
    check(theirs[WM_SETCURSOR]==1,"only the question for the editor's own area is answered in front of it");

    own2=w.proc;w.proc=&second;
    for(int i=0;i<100;++i)move(&w);
    check(cursor==&arrow_picture&&logged==1&&w.proc==&second,"a second such mod in front of ours: the arrow after every move, no taking turns");

    g_cfg.panel_pointer=false;w.proc=own2;move(&w);
    check(!cursor,"switched off while it runs: hidden again, as the other mod wants it");
    Win n{&OURS};g_cc_behind=nullptr;taken=nullptr;take(&n);move(&n);
    check(!cursor&&n.proc==&mod&&logged==1,"panel_pointer=0: as in 0.41.2, the window is left alone");
    g_cfg.panel_pointer=true;move(&n);
    check(cursor==&arrow_picture&&logged==2,"a new editor window is looked after again");

    Win q{&OURS};g_cc_behind=nullptr;taken=nullptr;take(&q);world=false;cursor=nullptr;move(&q);
    check(cursor==&arrow_picture&&q.proc==&mod&&logged==2,"the other mod in its own menu shows the pointer: nothing to do");
    cursor=nullptr;Win z{&OURS};send(&z,WM_MOUSEMOVE);
    check(cursor==&arrow_picture&&z.proc==&OURS&&logged==2,"a move the editor sends itself: no other mod is blamed");
    printf("%d failed\n",failed);
    return failed!=0;
}
"""
code = code.replace("@PROC@", proc).replace("@ANSWER@", answer).replace("@SAFE@", safe)
with TemporaryDirectory() as tmp:
    t = Path(tmp)
    (t / "pointer.cpp").write_text(code)
    subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] + (["-DOLD"] if old else []) +
                   [str(t / "pointer.cpp"), "-o", str(t / "pointer")], check=True)
    subprocess.run([str(t / "pointer")], check=True, timeout=20)
print("PASS the mouse pointer over the editor")
