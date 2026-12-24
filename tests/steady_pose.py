"""One fault in one part of the bone pass must not take the other parts with it.

The game calls Modmee inside its own pose routine, on its own threads. Height, face sliders, bounce, clothes fit and the rest
run there one after the other. Up to 0.42.2 one fault in any of them switched all of them off. Most parts bind again within a
second; the face did not: the sliders were gone until the next look change, and a part that kept failing took them away again
each time. The production pass, the production stops of the face and its production binding run here with real faults."""
from _steady_fixture import cut, faults, new, run, src

pose, jobs, sculpt = ((src / f).read_text() for f in ("posehook.inc", "jiggle.inc", "sculpt.inc"))
steady = '#include "core/fault.hpp"\n#include "core/steady.hpp"\n#include "steady.inc"\n' if new else ""
start = "void st_pose_together(uintptr_t skel)" if new else "void st_pose_cb(uintptr_t skel)"
production = cut(pose, start, "void st_hook_attach()\n{") + cut(jobs, "void hl_copyjob_cb(uintptr_t job)\n{", "struct HlJobHook {")
face_stop = cut(sculpt, "void fs_fault()  // an offset went wrong", "\n}\n") + "\n}\n"
face_bind = cut(sculpt, "    static uintptr_t last_skel = 0;\n    static double next_look = 0;", "    if (g_fs_proof_at > 0 && g_now >= g_fs_proof_at) {")

program = faults + r"""
using HMODULE=void*;using LPCSTR=const char*;
constexpr int MAX_PATH=260;
constexpr unsigned GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS=4,GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT=2;
bool GetModuleHandleExA(unsigned,LPCSTR,HMODULE* m){*m=reinterpret_cast<void*>(0x10000);return true;}
unsigned GetModuleFileNameA(HMODULE,char* p,unsigned n){return static_cast<unsigned>(snprintf(p,n,"C:\\GTA\\mods\\modmee_core.dll"));}
double g_now=100;
uint64_t clock_ms=1000000;
uint64_t GetTickCount64(){return clock_ms;}
uintptr_t g_base=0;constexpr uintptr_t IMAGE_SIZE_1021=0x1000;
std::mutex log_mx;
std::vector<std::string> lines;
std::thread::id tick_thread;
void logf(const char* f,...){
    if(std::this_thread::get_id()!=tick_thread){puts("FAIL the log is written from one of the game's threads");exit(1);}
    char b[900];va_list v;va_start(v,f);vsnprintf(b,sizeof b,f,v);va_end(v);std::lock_guard<std::mutex> lk(log_mx);lines.push_back(b);if(getenv("SHOW"))puts(b);}
struct{const char* last="start";}g_tkp;
struct{bool fault_guard=true;}g_cfg;
""" + steady + r"""
// The parts. Each works only while it is bound to the body, as the real ones; `bad` fails, `how` says how.
enum{Hold,Lift,Face,Bounce,Fit,Model,Rig,Copy,CopyCloth,Job,JobCloth,Parts};
const char* const names[Parts]={"held pose","standing height","face sliders","bounce","clothes fit","imported model","body points","copy job","copy cloth","pose job","pose cloth"};
std::atomic<int> bad{-1};
enum How{Read,Error,Code};
std::atomic<int> how{Read};
std::atomic<uint32_t> ran[Parts],failed{0};
std::atomic<bool> bound[Parts];
bool lasting=false;                      // it fails as often as it is bound, not once
void part(int p){
    if(!bound[p].load())return;
    if(bad.load()==p){
        if(!lasting)bad.store(-1);
        failed.fetch_add(1);
        if(how==Read)bad_read(0x2468);
        if(how==Error)raise_code(0xE06D7363u);       // what a C++ error is to Windows
        raise_code(0xC0000409u);
    }
    ran[p].fetch_add(1);
}
namespace editor_pose{void pose(uintptr_t){part(Hold);}void stop(){bound[Hold]=false;}}
void hl_pose(uintptr_t){part(Lift);}
void hl_copyjob(uintptr_t){part(Copy);}
void hl_posejob(uintptr_t){part(Job);}
void hl_fault(){bound[Lift]=bound[Copy]=bound[Job]=false;}
void jg_pose(uintptr_t){part(Bounce);}void jg_fault(){bound[Bounce]=false;}
void cf_pose(uintptr_t){part(Fit);}void cf_fault(){bound[Fit]=false;}
namespace model_pose{void afterFit(uintptr_t){part(Model);}void clothCopy(uintptr_t){part(CopyCloth);}void clothPose(uintptr_t){part(JobCloth);}}
namespace rig{void pose(uintptr_t){part(Rig);}void stop(){bound[Rig]=false;}}
// the face: its own stop and its own binding, cut out of sculpt.inc
struct FsSet{uintptr_t skel=0x5000;bool pending=false;}the_face;
std::atomic<FsSet*> g_fs_live{nullptr};
struct FsExtra{std::atomic<FsSet*> live{nullptr};}g_fs_x[3];
struct StSkel{uintptr_t obj=0;};
uintptr_t body=0x5000;
uintptr_t player_ptr(){return 1;}
bool st_open(uintptr_t,StSkel& s){s.obj=body;return true;}
bool fs_current(const FsSet& f,const StSkel& s){return f.skel==s.obj;}
bool fs_any(){return true;}                // the player moved a face slider
bool g_fs_dirty=true,g_fs_failed=false;double g_fs_partial_since=0;int g_fs_missing=0;
int face_binds=0;
void fs_bind(bool){++face_binds;the_face.skel=body;g_fs_live=&the_face;}
void fs_pose(uintptr_t){bound[Face]=g_fs_live.load()!=nullptr;part(Face);}
""" + face_stop + r"""
void face_tick()
{
""" + face_bind + r"""
}
""" + production + r"""
// One game second: 60 pictures, the parts' ticks once in it (height, bounce and fit look for their body every second).
void picture(){st_pose_cb(body);hl_copyjob_cb(body);hl_posejob_cb(body);}
void second(int pictures=60){
    for(int i=0;i<pictures;++i){
        clock_ms+=1000/pictures;g_now+=1./pictures;
""" + ("        pose_parts_tick();\n" if new else "") + r"""
        face_tick();
        if(!i)for(int p=0;p<Parts;++p)if(p!=Face)bound[p]=true;
        picture();
    }
}
void clear(){for(auto& r:ran)r=0;failed=0;lines.clear();}
bool said(const char* a,const char* b=""){for(auto& l:lines)if(l.find(a)!=std::string::npos && l.find(b)!=std::string::npos)return true;return false;}
#define SAY(ok,...) do{if(!(ok)){printf("FAIL ");printf(__VA_ARGS__);puts("");return 1;}}while(0)

int one(){              // the bounce reads one bad address, once, while the player has a face shaped with the sliders
    second();clear();
    bad=Bounce;second();
    SAY(failed==1,"the test did not fail as it should");
    for(int s=0;s<60;++s)second();
    const uint32_t want=61*60;
    SAY(ran[Face]==want,"one bad read in the BOUNCE and the player's FACE is back to the game's own: the sliders worked in %u of %u passes of the next minute",ran[Face].load(),want);
    for(int p=0;p<Parts;++p)if(p!=Bounce)SAY(ran[p]==want,"%s missed %u of %u passes",names[p],want-ran[p].load(),want);
    SAY(ran[Bounce]>=want-70,"the bounce did not come back: %u of %u",ran[Bounce].load(),want);
    puts("PASS one bad read in the bounce: only the bounce stops, for a moment");
    return 0;
}
// The standing height and the two jobs are one thing: the jobs read what the pass noted, so they share a stop.
bool together(int p,int q){const auto height=[](int x){return x==Lift || x==Copy || x==Job;};return height(p) && height(q);}
int each(){             // every part in turn, with a bad read, a C++ error and a fault no other guard would take
    for(int h=0;h<3;++h)for(int p=0;p<Parts;++p){
        for(int s=0;s<70;++s)second(4);      // a minute without a fault in between
        clear();how=h;bad=p;
        second();second();
        SAY(failed==1,"%s was not reached",names[p]);
        for(int q=0;q<Parts;++q)if(q!=p && !together(p,q))SAY(ran[q]==120,"a fault in %s stopped %s as well (%u of 120 passes left)",names[p],names[q],ran[q].load());
        SAY(ran[p]>=50,"%s did not come back after one fault (%u of 120)",names[p],ran[p].load());
        SAY(lines.size()==1,"%zu lines in the log",lines.size());
    }
    puts("PASS a fault in one of eleven parts stops only that part, whatever kind of fault it is, and is written down once");
    return 0;
}
int keeps(){            // the clothes fit fails every time it is bound: ten minutes of it
    second();clear();
    bad=Fit;lasting=true;
    for(int s=0;s<600;++s)second(20);
    const uint32_t want=600*20;
    SAY(ran[Face]==want,"a clothes fit that keeps failing takes the face with it: the sliders worked in %u of %u passes of ten minutes",ran[Face].load(),want);
    SAY(failed<=18,"%u faults in ten minutes: every one costs a report of the runner",failed.load());
    SAY(said("clothes fit","it stays off until the game is started again"),"the log does not say that it stays off");
    SAY(lines.size()<=9,"%zu lines in the log for one trouble",lines.size());
    printf("PASS a part that keeps failing is given up after %u faults, the others never stop\n",failed.load());
    return 0;
}
int threads(){          // the game poses many people at the same time on several threads
    second();clear();
    std::atomic<bool> stop{false};
    std::vector<std::thread> game;
    std::atomic<uint32_t> passes{0};
    for(int i=0;i<6;++i)game.emplace_back([&]{while(!stop){picture();passes.fetch_add(1);}});
    lasting=true;
    for(int s=0;s<400;++s){
        bad=s%2?int(Bounce):-1;
        clock_ms+=50;g_now+=.05;
""" + ("        pose_parts_tick();\n" if new else "") + r"""
        face_tick();
        if(!(s%20))for(int p=0;p<Parts;++p)if(p!=Face)bound[p]=true;
        std::this_thread::sleep_for(std::chrono::microseconds(300));
    }
    stop=true;for(auto& t:game)t.join();
    SAY(failed>0,"nothing failed");
    SAY(ran[Face]+60>=passes,"the face missed %u of %u passes",passes.load()-ran[Face].load(),passes.load());
    puts("PASS six threads at once: the face is in every pass while the bounce fails");
    return 0;
}
int old(){              // fault_guard=0 is 0.42.2: one stop for all
    g_cfg.fault_guard=false;
""" + ("    g_pose_apart=false;\n" if new else "") + r"""
    second();clear();
    bad=Bounce;st_pose_cb(body);
    SAY(!g_fs_live.load() && !bound[Lift] && !bound[Fit] && !bound[Hold] && !bound[Rig],"the old way is not the old way");
    puts("PASS fault_guard=0: one stop for all parts, as in 0.42.2");
    return 0;
}
int main(int n,char** v){
    setvbuf(stdout,nullptr,_IONBF,0);
    seh_on();tick_thread=std::this_thread::get_id();
    const std::string w=n>1?v[1]:"";
    if(w=="one")return one();if(w=="each")return each();if(w=="keeps")return keeps();if(w=="threads")return threads();if(w=="old")return old();
    return 2;
}
"""
run({"steady_pose": (program, [["one"], ["each"], ["keeps"], ["threads"], ["old"]])})
print("PASS a fault in one part of the bone pass stays in that part")
