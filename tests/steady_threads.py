"""An error in one of Modmee's own threads must not end the game.

The script hosts guard the mod's tick, nobody guards a thread the mod starts itself: Windows ends the process at the first
error that leaves it. Modmee has a thread for the F5 window (it draws everything the player sees and has the window
procedure), one for the controller, two that search memory, one that takes the card pictures and one that reads a helper
program's answers. Each runs here as the production code starts it, on a stand-in for Windows that ends "the game" as
Windows would."""
import re
from _steady_fixture import cut, faults, new, run, src

creator, faces, studio, imports, pictures = ((src / f).read_text() for f in ("creator.inc", "facemesh.inc", "garment_studio.inc", "import_ui.inc", "thumbcap.cpp"))
steady = '#include "core/fault.hpp"\n#include "core/steady.hpp"\n#include "steady.inc"\n' if new else ""

windows = faults + r"""
using HMODULE=void*;using HANDLE=void*;using HWND=struct Wnd*;using LPCSTR=const char*;using DWORD=unsigned;using LPVOID=void*;using UINT=unsigned;
using WPARAM=uintptr_t;using LPARAM=intptr_t;using LRESULT=intptr_t;using HHOOK=void*;using ULONGLONG=uint64_t;
#define WINAPI
#define CALLBACK
constexpr DWORD INFINITE=~0u;constexpr UINT WM_NULL=0,WM_MOUSEMOVE=0x200;constexpr int MAX_PATH=260;
constexpr unsigned GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS=4,GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT=2;
bool GetModuleHandleExA(unsigned,LPCSTR,HMODULE* m){*m=reinterpret_cast<void*>(0x10000);return true;}
unsigned GetModuleFileNameA(HMODULE,char* p,unsigned n){return static_cast<unsigned>(snprintf(p,n,"C:\\GTA\\mods\\modmee_core.dll"));}
uint64_t GetTickCount64(){return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
void Sleep(unsigned ms){std::this_thread::sleep_for(std::chrono::milliseconds(ms));}
double g_now=100;uintptr_t g_base=0;constexpr uintptr_t IMAGE_SIZE_1021=0x1000;
std::mutex log_mx;std::vector<std::string> lines;
void logf(const char* f,...){char b[900];va_list v;va_start(v,f);vsnprintf(b,sizeof b,f,v);va_end(v);std::lock_guard<std::mutex> lk(log_mx);lines.push_back(b);if(getenv("SHOW"))puts(b);}
bool said(const char* a,const char* b=""){std::lock_guard<std::mutex> lk(log_mx);for(auto& l:lines)if(l.find(a)!=std::string::npos && l.find(b)!=std::string::npos)return true;return false;}
struct{const char* last="start";}g_tkp;
struct{bool fault_guard=true;}g_cfg;
#define SAY(ok,...) do{if(!(ok)){printf("FAIL ");printf(__VA_ARGS__);puts("");exit(1);}}while(0)
// An error leaves a thread: the process is over.
std::atomic<bool> game_over{false};
template<class F>void outermost(F&& f){try{f();}catch(...){game_over=true;}}
struct Running{std::thread t;};
HANDLE CreateThread(void*,size_t,DWORD(*f)(void*),void* p,DWORD,DWORD*){auto* r=new Running;r->t=std::thread([=]{outermost([&]{f(p);});});return r;}
DWORD WaitForSingleObject(HANDLE h,DWORD){if(auto* r=static_cast<Running*>(h);r->t.joinable())r->t.join();return 0;}
bool CloseHandle(HANDLE h){delete static_cast<Running*>(h);return true;}
template<class F>bool soon(F&& f,int ms=4000){for(int i=0;i<ms;++i){if(f())return true;Sleep(1);}return false;}
void alive(const char* what){if(game_over){printf("FAIL %s: the game closes\n",what);exit(1);}}
// No memory left, on order: the n-th request from now on in this thread.
thread_local int no_memory_in=0;
"""
memory = r"""
void* operator new(size_t n){if(no_memory_in && !--no_memory_in)throw std::bad_alloc();if(void* p=malloc(n))return p;throw std::bad_alloc();}
void operator delete(void* p)noexcept{free(p);}
void operator delete(void* p,size_t)noexcept{free(p);}
"""

# ---- the F5 window -------------------------------------------------------------------------------------------------
procedure = re.search(r"wc\.lpfnWndProc = &(\w+);", creator).group(1)
guard = cut(creator, "std::atomic<bool> g_ui_broken{false};", "DWORD WINAPI cc_ui_thread(void*)") if new else ""
runner = cut(creator, "DWORD WINAPI cc_ui_run(void*)", "void cc_ui_start()") if new else ""
startstop = cut(creator, "void cc_ui_start()\n{", "// ---- measuring what each control moves")
watch = cut(creator, "void cc_ui_watch()\n{", "\n}\n") + "\n}\n" if new else "void cc_ui_watch(){}\n"
leave = "if(g_ui_broken.load())break;" if new and "if (g_ui_broken.load())\n            break;" in creator else ""
window = windows + steady + r"""
struct Wnd{int pixels=0;};
struct{HANDLE th=nullptr;std::atomic<bool> quit{false};std::atomic<float> panel_ratio{0};}g_ccui;
std::atomic<HWND> g_cc_wnd{nullptr};
HHOOK g_ty_hook=nullptr;std::atomic<bool> g_ty_active{false};
struct{bool open=false;}g_cc;
std::atomic<int> hooks{0},windows_open{0},drawn{0},freed{0},made{0};
HHOOK SetHook(){++hooks;return &hooks;}
bool UnhookWindowsHookEx(HHOOK){--hooks;return true;}
bool DestroyWindow(HWND w){if(w){--windows_open;delete w;}return true;}
void su_free(){++freed;}
void tb_init(){}
bool PostMessageW(HWND,UINT,WPARAM,LPARAM){return true;}
LRESULT DefWindowProcW(HWND,UINT,WPARAM,LPARAM){return 7;}
int forced=0;
void cc_force_close(const char*){++forced;g_cc.open=false;}
std::atomic<int> bad_draws{0},bad_moves{0},moves{0};
std::mutex view_mx;
LRESULT CALLBACK cc_wndproc(HWND,UINT m,WPARAM,LPARAM)
{
    if(m!=WM_MOUSEMOVE)return 0;
    std::lock_guard<std::mutex> lk(view_mx);
    if(bad_moves>0){--bad_moves;bad_read(0x40);}
    return ++moves;
}
void draw(HWND w)
{
    std::lock_guard<std::mutex> lk(view_mx);
    if(bad_draws>0){--bad_draws;bad_read(0x88);}
    ++w->pixels,++drawn;
}
""" + guard + r"""
// The production thread's frame: its window, the loop (messages through the registered procedure, then a picture), the end.
DWORD WINAPI cc_ui_thread(void*)
{
    HWND w=new Wnd;++windows_open;++made;
    g_cc_wnd=w;
    g_ty_hook=SetHook();g_ty_active=true;g_ccui.panel_ratio=1;
    while(!g_ccui.quit.load()){
        Sleep(1);
        """ + procedure + r"""(w,WM_MOUSEMOVE,0,0);
        """ + leave + r"""
        draw(w);
    }
    if(g_ty_hook)UnhookWindowsHookEx(g_ty_hook);
    g_ty_hook=nullptr,g_ty_active=false;
    g_cc_wnd=nullptr;
    su_free();
    DestroyWindow(w);
    return 0;
}
""" + runner + startstop + watch + r"""
void tick(){cc_ui_watch();Sleep(1);}
void f5(){g_cc.open=!g_cc.open;if(g_cc.open)cc_ui_start();}
bool draws(){const int d=drawn;return soon([&]{tick();return drawn>d+3;});}
int main(int n,char** v)
{
    setvbuf(stdout,nullptr,_IONBF,0);seh_on();
    const std::string w=n>1?v[1]:"";
    g_cfg.fault_guard=w!="old";       // read when the thread starts
    f5();SAY(draws(),"no window");
    if(w=="draw" || w=="message"){
        (w=="draw"?bad_draws:bad_moves)=1;
        SAY(soon([&]{return (w=="draw"?bad_draws:bad_moves)==0;}),"the fault was not reached");
        Sleep(20);
        alive(w=="draw"?"one bad read while the F5 window is drawn":"one bad read while the mouse moves over the F5 window");
        SAY(draws(),"the window did not come back");
        SAY(g_cc.open && !forced,"F5 closed although one fault is nothing");
        SAY(made==2 && windows_open==1 && hooks==1,"%d windows and %d keyboard hooks are left of %d",windows_open.load(),hooks.load(),made.load());
        SAY(said("error in the F5 window","memory at "),"the log does not say what went wrong");
        SAY(said("opened again (1 of 3)"),"the log does not say that the window is back");
        cc_ui_stop();
        SAY(!windows_open && !hooks && freed==2,"%d windows, %d hooks left at the end",windows_open.load(),hooks.load());
        printf("PASS one fault %s: the window is opened again, the game goes on\n",w=="draw"?"while the window is drawn":"in its window procedure");
        return 0;
    }
    if(w=="lasting"){                // every picture of this page fails: no endless row of windows
        bad_draws=1000000;
        SAY(soon([&]{tick();return game_over || !g_cc.open;}),"F5 stays open although its window cannot be drawn");
        alive("a page that cannot be drawn");
        SAY(made==4 && !windows_open && !hooks && forced==1,"%d windows were opened, %d are left",made.load(),windows_open.load());
        bad_draws=0;tick();
        f5();SAY(draws() && g_cc.open,"F5 does not open any more afterwards");
        bad_draws=1;SAY(soon([&]{return bad_draws==0;}) && draws(),"the count did not begin anew");
        cc_ui_stop();
        puts("PASS a page that cannot be drawn: three tries, then F5 closes and gives everything back; the next press opens it");
        return 0;
    }
    if(w=="closed"){                 // the fault comes when F5 is just closed: nothing opens by itself
        f5();bad_draws=1;SAY(soon([&]{return bad_draws==0;}),"not reached");
        Sleep(20);alive("one bad read while the F5 window goes away");
        for(int i=0;i<30;++i)tick();
        SAY(made==1 && !g_ccui.th,"a window was opened although F5 is closed");
        f5();SAY(draws() && made==2,"F5 does not open any more");
        cc_ui_stop();
        puts("PASS a fault at the end of F5: the next press opens a new window");
        return 0;
    }
    if(w=="old"){
        bad_draws=1;SAY(soon([&]{return game_over.load();}),"fault_guard=0 is not the old way");
        cc_ui_stop();
        puts("PASS fault_guard=0: as in 0.42.2, the error leaves the thread");
        return 0;
    }
    return 2;
}
"""

# ---- the controller, the two searches ------------------------------------------------------------------------------
pad_name = re.search(r"g_cpad\.th = CreateThread\(nullptr, 0, &(\w+), nullptr, 0, nullptr\);", creator).group(1)
pad_run = cut(creator, "DWORD WINAPI cc_pad_run(LPVOID)", "\n}\n") + "\n}\n" if new else ""
start_find = cut(faces, "g_fmf.th = CreateThread(", "nullptr, 0, nullptr);") + "nullptr, 0, nullptr);"
start_walk = cut(faces, "g_fmw.th = CreateThread(", "nullptr, 0, nullptr);") + "nullptr, 0, nullptr);"
searches = windows + steady + memory + r"""
namespace CcPad{enum{Missing,Found};}
struct{HANDLE th=nullptr;std::atomic<uint32_t> xb{0};std::atomic<int> rx{0},ry{0};std::atomic<int> xs{0};}g_cpad;
std::atomic<int> mode{0};
DWORD WINAPI cc_pad_thread(LPVOID){g_cpad.xb=0x1000;g_cpad.rx=900;g_cpad.ry=-900;g_cpad.xs=CcPad::Found;if(mode)bad_read(0x10);return 0;}
""" + pad_run + r"""
struct{HANDLE th=nullptr;std::atomic<int> state{0};std::vector<std::string> found,ranges;}g_fmf;
struct{HANDLE th=nullptr;std::atomic<int> state{0};std::vector<std::string> hits,notes;}g_fmw;
DWORD WINAPI fm_find_thread(void*){for(int i=0;i<9;++i){if(mode && i==5)no_memory_in=1;g_fmf.found.push_back(std::string(60,'x'));}g_fmf.state=2;return 0;}
DWORD WINAPI fm_walk_thread(void*){for(int i=0;i<9;++i){if(mode && i==5)no_memory_in=1;g_fmw.hits.push_back(std::string(60,'x'));}g_fmw.state=2;return 0;}
void find(){""" + start_find + r"""}
void walk(){""" + start_walk + r"""}
template<class S>void join(S& s){WaitForSingleObject(s.th,INFINITE);CloseHandle(s.th);s.th=nullptr;}
int main()
{
    setvbuf(stdout,nullptr,_IONBF,0);seh_on();
    g_cpad.th=CreateThread(nullptr,0,&""" + pad_name + r""",nullptr,0,nullptr);join(g_cpad);
    SAY(g_cpad.xb==0x1000 && g_cpad.xs==CcPad::Found,"the controller is not read");
    find();join(g_fmf);walk();join(g_fmw);
    SAY(g_fmf.state==2 && g_fmf.found.size()==9 && g_fmw.state==2 && g_fmw.hits.size()==9,"the searches do not work");
    mode=1;
    g_cpad.th=CreateThread(nullptr,0,&""" + pad_name + r""",nullptr,0,nullptr);join(g_cpad);
    alive("one bad read in the controller's thread");
    SAY(!g_cpad.xb && !g_cpad.rx && !g_cpad.ry && g_cpad.xs==CcPad::Missing,"a button or a stick stays pressed after the controller's thread has gone");
    g_fmf.state=1;g_fmf.found.clear();find();join(g_fmf);
    alive("no memory left in the search for the head");
    SAY(g_fmf.state==2 && g_fmf.found.empty(),"the search for the head never ends for the ones who wait for it");
    g_fmw.state=1;g_fmw.hits.clear();walk();join(g_fmw);
    alive("no memory left in the search through a person");
    SAY(g_fmw.state==2 && g_fmw.hits.empty(),"the search through a person never ends");
    SAY(said("the controller's thread") && said("the search for the head") && said("the search through a person's data"),"the log does not name them");
    puts("PASS the controller's thread and the two memory searches: an error ends their work, not the game");
    return 0;
}
"""

# ---- the helper programs' answers ----------------------------------------------------------------------------------
first = "void read_lines(" if new else "void reader("
reader_studio = cut(studio, first + "Runner* r)", "void stop(bool kill)")
reader_import = cut(imports, first + "Job* j)", "std::string slug(const std::wstring& stem)")
readers = windows + steady + memory + r"""
std::string pipe_text;size_t pipe_at=0;int fail_at=-1;
bool ReadFile(HANDLE,char* b,DWORD n,DWORD* got,void*)
{
    const size_t k=std::min<size_t>(std::min<size_t>(n,7),pipe_text.size()-pipe_at);
    memcpy(b,pipe_text.data()+pipe_at,k);pipe_at+=k;*got=static_cast<DWORD>(k);
    if(fail_at>=0 && pipe_at>=static_cast<size_t>(fail_at)){no_memory_in=1;fail_at=-1;}
    return k!=0;
}
struct Models{bool bad=false;void line(const std::string&){}};
struct Common{HANDLE rd=nullptr;std::mutex mu;int pct=0;std::string step,ok,fail,tail;bool eof=false;};
namespace gstudio{struct Runner:Common{Models models;};
""" + reader_studio + r"""}
namespace iu{struct Job:Common{};
""" + reader_import + r"""}
template<class J>void go(J& j,void(*f)(J*),bool bad)
{
    pipe_text="PROGRESS 40 a step with a long name so that it needs memory of its own\nOK C:/a/long/path/to/the/file/that/was/made/by/the/helper.bin\n";
    pipe_at=0;fail_at=bad?90:-1;
    std::thread t([&]{outermost([&]{f(&j);});});t.join();
}
int main()
{
    setvbuf(stdout,nullptr,_IONBF,0);seh_on();
    {gstudio::Runner r;go(r,gstudio::reader,false);SAY(r.eof && r.pct==40 && r.ok.size()>30 && r.fail.empty(),"Garment Studio's answers are not read");}
    {iu::Job j;go(j,iu::reader,false);SAY(j.eof && j.pct==40 && j.ok.size()>30 && j.fail.empty(),"the converter's answers are not read");}
    {gstudio::Runner r;go(r,gstudio::reader,true);alive("no memory left while the garment helper's answer is read");
     SAY(r.eof && !r.fail.empty(),"the page waits for ever for an answer that cannot be read");}
    {iu::Job j;go(j,iu::reader,true);alive("no memory left while the converter's answer is read");SAY(j.eof && !j.fail.empty(),"the import waits for ever");}
    puts("PASS a helper's answer that cannot be read ends that job, not the game");
    return 0;
}
"""

# ---- the card pictures ---------------------------------------------------------------------------------------------
work = cut(pictures, "uint32_t g_at_id = 0;" if new else "void work()\n{", "}  // namespace\n\n// The game thread: ask for pictures")
poll = cut(pictures, 'extern "C" int mm_tc_poll_n(', 'extern "C" int mm_tc_poll(')
cards = windows + r"""
constexpr DWORD WAIT_OBJECT_0=0;enum{WM_COV_SHOW=1,WM_COV_HIDE};constexpr ULONGLONG TC_IDLE_MS=100000;constexpr int DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2=-4;
void SetThreadDpiAwarenessContext(int){}
bool IsWindow(HWND){return true;}bool IsIconic(HWND){return false;}bool ResetEvent(HANDLE){return true;}bool PostMessageW(HWND,UINT,WPARAM,LPARAM){return true;}
namespace winrt{enum class apartment_type{multi_threaded};void init_apartment(apartment_type){}void uninit_apartment(){}
struct hresult_error{int code()const{return 0;}};}
struct Crop{float cx,cy,half;std::wstring path,path2;};
""" + cut(pictures, "struct Ask {", "int64_t qpc_100ns()") + r"""
std::mutex g_mx;std::condition_variable g_cv;std::deque<Ask> g_q;std::unordered_map<uint32_t,Answer> g_ans;
bool g_quit=false,g_block=false;int g_way=1;
uint32_t g_cov_ask=0;bool g_cov_want=false;std::atomic<int> g_cov_tail_ms{0};int g_cov_st=0;std::string g_cov_why;float g_cov_ms=0;
struct Wgc{bool session=true;ULONGLONG used=0;void close(){session=false;}int frames_after(int64_t,int,int){return 1;}
    bool grab(const Ask& a,std::vector<std::vector<uint8_t>>& px,uint32_t& mask,float& ms,std::string&){px.resize(a.crops.size());mask=(1u<<a.crops.size())-1;ms=1;return true;}}g_wgc;
struct{std::atomic<HWND> w{nullptr};HANDLE shown=nullptr;std::atomic<bool> ok{false},vis{false};}g_cov;
std::atomic<int> bad_files{0},bad_covers{0},written{0};
bool cov_up(const Ask&,std::string&){if(bad_covers>0){--bad_covers;throw std::bad_alloc();}return false;}
bool screen_grab(const Ask&,std::vector<std::vector<uint8_t>>&,uint32_t&,std::string&){return false;}
bool write_png(const std::wstring&,const std::vector<uint8_t>&,int,std::string&){if(bad_files>0){--bad_files;bad_read(0x20);}++written;return true;}
void copy_to(const std::wstring&,const std::wstring&){}
""" + work + poll + r"""
uint32_t next_id=0;
uint32_t ask(int kind=0){std::lock_guard<std::mutex> lk(g_mx);if(g_quit)return 0;Ask a;a.kind=kind;if(kind)a.gen=++g_cov_ask,g_cov_want=true,g_cov_st=1;else a.id=++next_id,g_ans[a.id]=Answer{};
    a.crops.push_back({0,0,1,L"a",L""});g_q.push_back(std::move(a));g_cv.notify_one();return kind?g_cov_ask:next_id;}
int answer(uint32_t id,std::string* why=nullptr){char b[200]="";int st=0;soon([&]{st=mm_tc_poll_n(id,b,sizeof b,nullptr,nullptr,nullptr);return game_over || st==1 || st==-1;});if(why)*why=b;return st;}
int main()
{
    setvbuf(stdout,nullptr,_IONBF,0);seh_on();
    std::thread t([]{outermost([]{work();});});
    SAY(answer(ask())==1,"no picture");
    bad_files=1;std::string why;const int st=answer(ask(),&why);
    if(game_over){t.join();alive("one bad read while a card's picture is written");}
    SAY(st==-1 && why.find("error")!=std::string::npos,"the page waits for ever for a picture that failed (%d)",st);
    SAY(answer(ask())==1,"no pictures any more after one error");
    bad_covers=1;ask(1);
    SAY(soon([&]{std::lock_guard<std::mutex> lk(g_mx);return game_over || g_cov_st==-1;}),"a cover that failed is waited for");
    alive("no memory left for the cover");
    SAY(answer(ask())==1,"no pictures after a cover that failed");
    bad_files=1000;
    for(int i=0;i<20;++i)if(const uint32_t id=ask())answer(id);
    SAY(1000-bad_files<=5,"%d errors: every one costs a report of the runner",1000-bad_files.load());
    t.join();
    alive("pictures that keep failing");
    puts("PASS a picture that fails is answered; after five the cards do without new pictures, the game goes on");
    return 0;
}
"""
cards = cards.replace("#include <chrono>", "#include <chrono>\n#include <condition_variable>\n#include <unordered_map>", 1)

run({"steady_window": (window, [["draw"], ["message"], ["lasting"], ["closed"], ["old"]]), "steady_searches": searches, "steady_readers": readers, "steady_cards": cards})
print("PASS an error in one of Modmee's own threads ends that piece of work, not the game")
