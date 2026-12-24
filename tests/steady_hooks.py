"""Modmee's hooks beside other mods on the same routines, run as real machine code.

Seven routines of the game carry a jump to a stub of Modmee: the skeleton pose, two jobs that move hair and lashes with a
taller body, dressing, skin and two hair tests. Other mods hook some of them as well (Kerosene the first three, the mod of #127 the
first and a routine Modmee calls), each with its own way of writing a jump. Up to 0.42.2 only VISE's jump at the first one was
known; with any other the part of Modmee that needs the routine did nothing for the whole session.

The routines here have the game's first bytes, the other mods' hooks are written as in their public source, and the production
installers go over them. Then the routine is called. Run python3 tests/steady_hooks.py.
"""
import platform
from _steady_fixture import cut, faults, new, run, src

if platform.machine() not in ("x86_64", "AMD64"):
    raise SystemExit("needs an x86-64 machine: the stubs are x86-64 code")
plugin, pose, jobs, dress, skin, hair = ((src / f).read_text() for f in ("plugin.cpp", "posehook.inc", "jiggle.inc", "dressgate.inc", "skin.inc", "hairhit.inc"))


def line(text, start):
    return cut(text, start, "\n") + "\n"


program = faults + r"""
#include <filesystem>
#include <sys/mman.h>
#include <unistd.h>
#define WIN __attribute__((ms_abi))
using DWORD=unsigned;using DWORD64=uint64_t;using LONG=int;using LONG64=long long;using HMODULE=void*;using LPCSTR=const char*;
struct RUNTIME_FUNCTION{DWORD BeginAddress,EndAddress,UnwindData;};
enum{MEM_COMMIT=0x1000,MEM_RESERVE=0x2000,MEM_FREE=0x10000,PAGE_GUARD=0x100,PAGE_NOACCESS=1,PAGE_READONLY=2,PAGE_READWRITE=4,PAGE_EXECUTE=0x10,
     PAGE_EXECUTE_READ=0x20,PAGE_EXECUTE_READWRITE=0x40,PAGE_EXECUTE_WRITECOPY=0x80,
     GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS=4,GET_MODULE_HANDLE_EX_FLAG_PIN=1};
struct MEMORY_BASIC_INFORMATION{const void* BaseAddress;const void* AllocationBase;size_t RegionSize;DWORD State,Protect;};
#define ALL (PROT_READ|PROT_WRITE|PROT_EXEC)
struct Range{uintptr_t from,to;bool code;};
std::vector<Range> maps(){  // what is mapped now
    std::vector<Range> v;FILE* f=fopen("/proc/self/maps","r");char line[600];
    while(fgets(line,sizeof line,f)){unsigned long a,b;char p[8];if(sscanf(line,"%lx-%lx %7s",&a,&b,p)==3)v.push_back({a,b,p[2]=='x'});}
    fclose(f);return v;
}
size_t VirtualQuery(const void* p,MEMORY_BASIC_INFORMATION* out,size_t){
    const auto a=uintptr_t(p);uintptr_t low=0,high=uintptr_t(1)<<47;
    for(const auto& r:maps()){
        if(a>=r.from && a<r.to){*out={(void*)(a&~4095ull),(void*)r.from,r.to-(a&~4095ull),MEM_COMMIT,DWORD(r.code?PAGE_EXECUTE_READWRITE:4)};return 1;}
        if(r.to<=a)low=std::max(low,r.to);else high=std::min(high,r.from);
    }
    if(a>=high)return 0;
    *out={(void*)(a&~4095ull),nullptr,high-(a&~4095ull),MEM_FREE,1};
    return 1;
}
void* VirtualAlloc(void* at,size_t n,DWORD,DWORD){
    void* p=mmap(at,n,ALL,MAP_PRIVATE|MAP_ANONYMOUS|(at?MAP_FIXED_NOREPLACE:0),-1,0);
    return p==MAP_FAILED?nullptr:p;
}
void FlushInstructionCache(int,void*,size_t){}
int GetCurrentProcess(){return 0;}
bool RtlAddFunctionTable(RUNTIME_FUNCTION* f,DWORD,DWORD64 base){return f->EndAddress>f->BeginAddress && base+f->UnwindData>base;}
int pinned=0;
bool GetModuleHandleExA(DWORD how,LPCSTR,HMODULE*){pinned+=how==(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN);return true;}
LONG64 InterlockedExchange64(volatile LONG64* at,LONG64 v){return __atomic_exchange_n(at,v,__ATOMIC_SEQ_CST);}
void* InterlockedExchangePointer(void* volatile* at,void* v){return __atomic_exchange_n(at,v,__ATOMIC_SEQ_CST);}
std::map<std::string,std::string> environment;
void SetEnvironmentVariableA(const char* k,const char* v){environment[k]=v;}
DWORD GetEnvironmentVariableA(const char* k,char* v,size_t n){
    const auto i=environment.find(k);
    if(i==environment.end()||i->second.size()>=n)return 0;
    memcpy(v,i->second.c_str(),i->second.size()+1);return DWORD(i->second.size());
}
#define _strtoui64 strtoull
std::vector<std::string> said;
void logf(const char* f,...){char b[600];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);said.push_back(b);}
bool told(const char* what){for(const auto& s:said)if(s.find(what)!=std::string::npos)return true;return false;}
uintptr_t g_base=0;
double g_now=100;
struct {bool pose_front=true,hook_chain=true,dress_gate=true,hooks_together=true,early_hooks=false;} g_cfg;
bool mapped(uintptr_t a,size_t n){for(const auto& r:maps())if(a>=r.from && a+n<=r.to)return true;return false;}
bool safe_read(uintptr_t a,void* out,size_t n){if(!mapped(a,n))return false;memcpy(out,(const void*)a,n);return true;}
bool readable(uintptr_t a,size_t n){return mapped(a,n);}
template<class T> bool rd(uintptr_t a,T& v){return safe_read(a,&v,sizeof v);}
void steady_where(uint64_t at,char* out,size_t n){snprintf(out,n,at>=g_base&&at<g_base+0x1000?"game":"other_mod.dll+0x%llx",(unsigned long long)(at&0xFFF));}
int busy_tries=0;       // how often a thread stands inside the bytes
int writes=0;
int st_patch_code(uintptr_t target,const uint8_t* bytes,size_t n,size_t guard,const uint8_t* was=nullptr){
    if(guard!=n)abort();
    if(busy_tries>0){--busy_tries;return -2;}
    if(was && memcmp((void*)target,was,n)!=0)return -4;
    memcpy((void*)target,bytes,n);++writes;return 7;
}
""" + ('#include "core/steady.hpp"\n' if new else "")
program += cut(plugin, "struct Site {", "const Site S_OUTFIT_REQUEST") + line(plugin, "constexpr uint32_t IMAGE_SIZE_1021")
program += cut(plugin, "enum class PoolResult", "// Capture only the first failure")
program += '#define int32(x) x\n'
if new:
    program += "#define NEW 1\n" + '#include "entry.inc"\n'
else:
    program += "#define NEW 0\nbool g_call_front=false;\n"
# the pose hook
program += cut(pose, "const Site S_SKEL_UPDATE", "const Site S_SKEL_WORLD_POS") + cut(pose, "constexpr uint64_t ST_HOOK_MAGIC", "// Writes n bytes over code")
if "struct StWrite {" in pose:  # several places with one hold
    program += r"""
void st_patch_hold(StWrite* w,size_t count){for(size_t k=0;k<count;++k)if(w[k].result==-2)w[k].result=st_patch_code(w[k].target,w[k].bytes,w[k].n,w[k].guard,w[k].check?w[k].was:nullptr);}
void hooks_at_start();
""" + cut(pose, "// Writes them all;", "int st_patch_code(uintptr_t target")
program += cut(pose, "// Earlier cores registered", "\n\nvoid st_hook_attach();")
# the two jobs
program += "\nvoid hl_copyjob_cb(uintptr_t){}\nvoid hl_posejob_cb(uintptr_t){}\n" + cut(jobs, "struct HlJobHook {", "bool hl_jh_ready()")
# dressing
program += line(dress, "const Site S_APPLY_OUTFIT") + cut(dress, "constexpr size_t GT_PATCH_LEN", "void gt_cb(GtRegs* r);")
program += r"""
bool g_gt_on=false;
bool gt_sites_ok(){return true;}
bool g_gt_sites=false;const Site* g_gt_site_bad=nullptr;
const Site S_ARCHETYPE_FROM_HASH{0x01000000,{0x31,0xC0,0xC3}};     // here: xor eax,eax; ret
uintptr_t g_gt_arch_jason=0,g_gt_arch_lucia=0,g_gt_arch_lucia2=0;uint64_t g_lucia_model=0;
uintptr_t real_player_ptr(){return 0;}
WIN void mine(void*);
void gt_hook_attach(){if(g_gt_hook&&g_gt_hook->installed)g_gt_hook->cb=reinterpret_cast<void*>(&mine);}
void gt_hook_detach(){}
void dress_tick(){
""" + cut(dress, "    static bool tried = false;", "    if (g_gt_inside) {") + "}\n"
# skin
program += line(skin, "const Site S_SK_SORT") + skin[skin.index("\n", skin.index("const Site S_SK_SORT")) + 1:skin.index("const Site S_SK_FIND")]
program += cut(skin, "constexpr uint64_t SK_HOOK_MAGIC", "// ---- the tone per model") + cut(skin, "void sk_emit(", "std::string sk_hook_install()")
program += "void sk_sort_cb(uint64_t* r){mine(r);}\n" + cut(skin, "std::string sk_hook_install()", '#include "skin_definition.inc"')
# hair
program += cut(hair, "const Site S_HAIR_CAP", '#include "hairbound.inc"')
program += r"""
namespace hairbound{constexpr size_t bytes=64;}
constexpr unsigned HH_WORKERS=400;
uint8_t* g_hh_pool=nullptr;bool g_hh_walk=false;
const Site S_HC_LOOK_GET{0,{}},S_HC_WALK_A{0,{}},S_HC_WALK_B{0,{}};
void hh_hook_attach(){for(HhHook* h:{g_hh_hook,g_hh_hook2})if(h&&h->installed)h->cb=reinterpret_cast<void*>(&mine);}
""" + cut(hair, "bool g_hh_tried = false;", "    if (!g_hh_pool) return;\n    // Publish only") + "}\n"
if (src / "hooks_start.inc").exists():  # the real one; the camera's two places are not part of this test
    program += r"""
constexpr uint32_t PERSCHAR_LUCIA=1,PERSCHAR_JASON=2;
std::string cc_char_file_of(uint32_t){return "/nowhere/at/all";}
std::string cv_hook_plan(StWrite&){return "";}
std::string cv_hook2_plan(StWrite&){return "";}
void cv_hook_done(const StWrite&){}
void cv_hook2_done(const StWrite&){}
""" + (src / "hooks_start.inc").read_text()
if new:
    program += "void pose_parts_tick(){}\n" + cut(hair, "void hooks_watch()", "\n}\n") + "\n}\n"
program += r"""
// ---- the game's routines: their first bytes, then "++rcx[0]; return 1000 + rcx[0]", then their own way out ----
using Bytes=std::vector<uint8_t>;
Bytes operator+(Bytes a,const Bytes& b){a.insert(a.end(),b.begin(),b.end());return a;}
const Bytes body={0x8b,0x01,0xff,0xc0,0x89,0x01,0x05,0xe8,0x03,0x00,0x00},pops={0x5b,0x5d,0x5f,0x5e,0x41,0x5c,0x41,0x5d,0x41,0x5e,0x41,0x5f,0xc3};
struct Routine{const char* name;const Site* site;size_t whole_five;Bytes rest;};
const Routine routines[]={
    {"skeleton pose",&S_SKEL_POSE,6,body+Bytes{0x48,0x81,0xc4,0x28,0x01,0x00,0x00}+pops},
    {"copy job",&g_hl_jh[0].site,6,body+Bytes{0x48,0x83,0xc4,0x38}+pops},
    {"pose job",&g_hl_jh[1].site,5,body+Bytes{0x48,0x83,0xc4,0x30,0x5b,0x5f,0x5e,0x41,0x5e,0x41,0x5f,0xc3}},
    {"dress",&S_APPLY_OUTFIT,6,body+Bytes{0x48,0x81,0xc4,0x08,0x01,0x00,0x00}+pops},
    {"skin",&S_SK_SORT,6,body+Bytes{0x48,0x81,0xc4,0x78,0x07,0x00,0x00}+pops},
    {"hair capsule",&S_HAIR_CAP,8,body+Bytes{0xc5,0xf8,0x28,0x7c,0x24,0x50,0x48,0x83,0xc4,0x68,0x5b,0x5d,0x5f,0x5e,0xc3}},
    {"hair sphere",&S_HAIR_SPH,11,body+Bytes{0xc5,0xf8,0x28,0x7c,0x24,0x70,0x48,0x81,0xc4,0x88,0x00,0x00,0x00,0x5b,0x5d,0x5f,0x5e,0xc3}},
};
constexpr int ROUTINES=7;
int others=0,ours=0;
WIN void mine(void*){++ours;}
int (WIN *original[ROUTINES])(int*)={};
template<int I> WIN int detour(int* p){++others;return original[I](p);}
using Detour=int(WIN*)(int*);
const Detour detours[ROUTINES]={detour<0>,detour<1>,detour<2>,detour<3>,detour<4>,detour<5>,detour<6>};
uintptr_t start(int i){return g_base+routines[i].site->rva;}
size_t whole(int i){return routines[i].site->bytes.size();}
Bytes now(int i){const auto* p=(const uint8_t*)start(i);return {p,p+whole(i)};}
void put(const Site& s){memcpy((void*)(g_base+s.rva),s.bytes.data(),s.bytes.size());}
void* near_page(uintptr_t p){for(uintptr_t a=(p+(1u<<28))&~0xFFFFull;;a+=0x10000)if(void* m=mmap((void*)a,4096,ALL,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);m!=MAP_FAILED)return m;}
void absolute(uint8_t* at,uintptr_t to){const uint8_t j[6]={0xff,0x25,0,0,0,0};memcpy(at,j,6);memcpy(at+6,&to,8);}
void close_by(uint8_t* at,uintptr_t to){at[0]=0xE9;const int32_t d=int32_t(int64_t(to)-int64_t(uintptr_t(at)+5));memcpy(at+1,&d,4);}
void core(){  // a new core of Modmee: it knows nothing of the stubs but what the environment says
    g_hook=nullptr;g_hl_jh[0].h=g_hl_jh[1].h=nullptr;g_gt_hook=nullptr;g_gt_on=false;g_skh=nullptr;g_hh_hook=g_hh_hook2=nullptr;g_hh_tried=false;g_hh_pool=nullptr;
#if NEW
    g_entry_again.clear();g_call_front=g_cfg.hook_chain;g_hh_later={};
#endif
}
void game(){  // a fresh start of the game
    put(S_SKEL_UPDATE);put(S_ARCHETYPE_FROM_HASH);
    for(int i=0;i<ROUTINES;++i){put(*routines[i].site);memcpy((void*)(start(i)+whole(i)),routines[i].rest.data(),routines[i].rest.size());}
    core();environment.clear();said.clear();busy_tries=0;
}
// ---- the other mods, each with its own way of writing a jump ----
struct Hooked{int i;uint8_t was[24];};
void trampoline(uint8_t* at,int i,size_t n){  // the first N bytes of the routine, then on into it
    const auto* from=(const uint8_t*)start(i);
    if(from[0]==0xFF&&from[1]==0x25){  // MinHook copies a jump through memory as it is and points it at the same address
        at[0]=0xFF;at[1]=0x25;int32_t d;memcpy(&d,from+2,4);
        const int64_t away=int64_t(start(i))+6+d-int64_t(uintptr_t(at)+6);d=int32_t(away);if(d!=away)abort();memcpy(at+2,&d,4);
    }else if(from[0]==0xE9){int32_t d;memcpy(&d,from+1,4);absolute(at,start(i)+5+int64_t(d));}
    else{memcpy(at,from,n);absolute(at+n,start(i)+n);}
    original[i]=reinterpret_cast<Detour>(at);
}
Hooked minhook(int i){  // MinHook, VISE: five bytes, the rest stays
    Hooked h{i,{}};memcpy(h.was,(void*)start(i),whole(i));
    auto* page=(uint8_t*)near_page(start(i));absolute(page,uintptr_t(detours[i]));trampoline(page+64,i,routines[i].whole_five);
    close_by((uint8_t*)start(i),uintptr_t(page));return h;
}
Hooked mod127(int i){  // the mod of #127: five bytes, the rest of the instructions it displaced filled with CC
    auto h=minhook(i);
    for(size_t k=5;k<routines[i].whole_five;++k)((uint8_t*)start(i))[k]=0xCC;
    return h;
}
Hooked villain(int i){  // Villain Wear's way: five bytes, the whole start filled with 90
    Hooked h{i,{}};memcpy(h.was,(void*)start(i),whole(i));
    auto* page=(uint8_t*)near_page(start(i));absolute(page,uintptr_t(detours[i]));trampoline(page+64,i,whole(i));
    memset((void*)start(i),0x90,whole(i));close_by((uint8_t*)start(i),uintptr_t(page));return h;
}
Hooked kerosene(int i){  // Kerosene: fourteen bytes, the rest of the start filled with 90
    Hooked h{i,{}};memcpy(h.was,(void*)start(i),whole(i));
    auto* page=(uint8_t*)near_page(start(i));trampoline(page,i,whole(i));
    memset((void*)start(i),0x90,whole(i));absolute((uint8_t*)start(i),uintptr_t(detours[i]));return h;
}
struct Way{const char* name;Hooked(*hook)(int);};
const Way ways[]={{"MinHook's jump",minhook},{"the jump of the mod in #127",mod127},{"Villain Wear's jump",villain},{"Kerosene's jump",kerosene}};
// ---- Modmee ----
std::string install(int i){
    switch(i){
    case 0:return st_hook_install();
    case 1:case 2:return hl_jh_install();
    case 3:return gt_hook_install();
    case 4:return sk_hook_install();
    case 5:return hh_hook_install(g_hh_hook,S_HAIR_CAP,HH_PATCH_LEN,"MODMEE_HAIR_HOOK");
    default:return hh_hook_install(g_hh_hook2,S_HAIR_SPH,HH_PATCH_LEN2,"MODMEE_HAIR_HOOK2");
    }
}
void answer(int i,bool on=true){  // the core's own callback in the stub, or none
    void* const cb=on?reinterpret_cast<void*>(&mine):nullptr;
    void* volatile* at=i==0?g_hook?&g_hook->cb:nullptr:i<3?g_hl_jh[i-1].h?&g_hl_jh[i-1].h->cb:nullptr:i==3?g_gt_hook?&g_gt_hook->cb:nullptr:
        i==4?g_skh?&g_skh->cb:nullptr:i==5?g_hh_hook?&g_hh_hook->cb:nullptr:g_hh_hook2?&g_hh_hook2->cb:nullptr;
    if(at)*at=cb;
}
// The game calls the routine: it must run exactly once and its answer must come back. "" or what was wrong.
std::string call(int i,int want_others,int want_ours){
    alignas(16) int box[64]={4};others=ours=0;
    const int r=reinterpret_cast<Detour>(start(i))(box);
    char b[160]="";
    if(box[0]!=5||r!=1005)snprintf(b,sizeof b,"the game's routine ran %d times and answered %d",box[0]-4,r);
    else if(others!=want_others)snprintf(b,sizeof b,"the other mod ran %d times instead of %d",others,want_others);
    else if(ours!=want_ours)snprintf(b,sizeof b,"Modmee's part ran %d times instead of %d",ours,want_ours);
    return b;
}
int wrong=0;
void check(bool ok,const char* routine,const char* what,const std::string& more={}){
    if(ok)return;
    ++wrong;printf("FAIL %s, %s%s%s\n",routine,what,more.empty()?"":": ",more.c_str());
}
// The seconds go by. 0.42.2 asked for the pose hook again now and then and for no other; here it may ask for all of them.
void later(int i){
    g_now+=3;
#if NEW
    hooks_watch();
#endif
    install(i);
}
int beside(){
    for(const Way& w:ways)for(int i=0;i<ROUTINES;++i){
        game();w.hook(i);
        const auto theirs=now(i);const int pins=pinned;
        const std::string why=install(i);answer(i);
        check(why.empty(),routines[i].name,w.name,"refused - "+why);
        if(!why.empty()){const auto bad=call(i,1,0);check(bad.empty()&&now(i)==theirs,routines[i].name,w.name,"and left broken: "+bad);continue;}
        std::string bad;
        for(int k=0;k<200&&bad.empty();++k)bad=call(i,1,1);
        check(bad.empty(),routines[i].name,w.name,bad);
        const size_t mine_len=theirs[0]==0xE9?5:14;
        const auto after=now(i);
        check(std::equal(theirs.begin()+long(mine_len),theirs.end(),after.begin()+long(mine_len)),routines[i].name,w.name,"more bytes changed than the other jump takes");
        check(install(i).empty() && now(i)==after,routines[i].name,w.name,"written a second time");
        answer(i,false);bad=call(i,1,0);check(bad.empty(),routines[i].name,w.name,"without a core: "+bad);
        if(NEW)check(pinned>pins && told("other_mod.dll"),routines[i].name,w.name,"the log does not say whose jump it is, or that mod could go away under it");
    }
    if(!wrong)printf("PASS four ways of writing a jump at seven routines: both mods run, each exactly once\n");
    return wrong?1:0;
}
int called(){  // the mod of #127 hooks a second routine, which Modmee only calls
    game();mod127(0);
    {
        auto* page=(uint8_t*)near_page(g_base+S_SKEL_UPDATE.rva);absolute(page,uintptr_t(detours[0]));
        close_by((uint8_t*)(g_base+S_SKEL_UPDATE.rva),uintptr_t(page));((uint8_t*)(g_base+S_SKEL_UPDATE.rva))[5]=0xCC;
    }
    const std::string why=install(0);answer(0);
    check(why.empty(),"skeleton pose","with the mod of #127","refused - "+why);
    const auto bad=call(0,1,why.empty());check(bad.empty(),"skeleton pose","with the mod of #127",bad);
    check(site_ok(S_SKEL_UPDATE),"skeleton update","with the mod of #127","Modmee does not call it any more");
    // a jump into the game itself, into nothing, or other bytes behind it: still not trusted
    int no=0;
    for(const uintptr_t to:{g_base+0x5000,uintptr_t(0x10000)+g_base-0x7000000}){close_by((uint8_t*)(g_base+S_SKEL_UPDATE.rva),to);no+=!site_ok(S_SKEL_UPDATE);}
    put(S_SKEL_UPDATE);((uint8_t*)(g_base+S_SKEL_UPDATE.rva))[9]^=1;no+=!site_ok(S_SKEL_UPDATE);
    check(no==3,"skeleton update","a change nobody knows","taken as good");
    if(!wrong)puts("PASS face, height, bounce and clothes fit work beside the mod of #127");
    return wrong?1:0;
}
int after(){  // Modmee first, the other mod comes later
    for(int i=0;i<ROUTINES;++i){
        game();const std::string why=install(i);answer(i);check(why.empty(),routines[i].name,"alone",why);
        auto bad=call(i,0,1);check(bad.empty(),routines[i].name,"alone",bad);
        minhook(i);bad=call(i,1,1);check(bad.empty(),routines[i].name,"MinHook later",bad);
        const auto left=now(i);
        for(int k=0;k<4;++k)later(i);
        const std::string again=install(i);
        check(again.empty(),routines[i].name,"MinHook later","Modmee calls its own hook dead - "+again);
        check(now(i)==left,routines[i].name,"MinHook later","something was written over the other mod");
        bad=call(i,1,1);check(bad.empty(),routines[i].name,"MinHook later",bad);
        answer(i,false);core();const std::string second=install(i);answer(i);
        check(second.empty(),routines[i].name,"MinHook later, then a new core of Modmee",second);
    }
    if(!wrong)puts("PASS a mod that comes later goes in front, both run, and Modmee knows its own hook is still there");
    return wrong?1:0;
}
int taken_out(){  // MinHook writes the bytes back that it found, whatever stands there now
    for(int i=0;i<ROUTINES;++i){
        game();const Hooked h=minhook(i);
        const std::string why=install(i);answer(i);
        if(!why.empty()){check(false,routines[i].name,"taken out","refused - "+why);continue;}
        auto bad=call(i,1,1);check(bad.empty(),routines[i].name,"beside MinHook",bad);
        for(int round=0;round<3;++round){
            memcpy((void*)start(i),h.was,5);
            bad=call(i,0,0);check(bad.empty(),routines[i].name,"the other mod goes",bad);
            later(i);answer(i);
            bad=call(i,0,1);check(bad.empty(),routines[i].name,"after the other mod went",bad);
            if(!bad.empty())break;
        }
        if(NEW){memcpy((void*)start(i),routines[i].site->bytes.data(),whole(i));const int w=writes;later(i);later(i);check(writes==w,routines[i].name,"taken out a fourth time","still written");}
    }
    if(!wrong)puts("PASS a mod that goes takes Modmee's jump along: it is back within three seconds, three times at most");
    return wrong?1:0;
}
int comes_back(){  // the other mod is switched off and on again: MinHook keeps its old way into the routine, behind its five bytes
    for(int i=0;i<ROUTINES;++i){
        game();const Hooked h=minhook(i);Bytes jump=now(i);
        if(!install(i).empty()){check(false,routines[i].name,"switched off and on","refused");continue;}
        answer(i);memcpy((void*)start(i),h.was,5);later(i);answer(i);
        memcpy((void*)start(i),jump.data(),5);
        alignas(16) int box[64]={4};others=ours=0;
        const int r=reinterpret_cast<Detour>(start(i))(box);   // with fourteen bytes of ours there this would run into an address
        check(box[0]==5&&r==1005&&others==1,routines[i].name,"switched off and on","the game's routine did not run as it should");
        const auto left=now(i);later(i);later(i);
        check(now(i)==left,routines[i].name,"switched off and on","written over it: the two would call each other for ever");
    }
    if(!wrong)puts("PASS a mod that is switched off and on again finds the routine as it left it");
    return wrong?1:0;
}
int reload(){  // a new core of Modmee in the same run of the game
    for(const Way& w:ways)for(int i=0;i<ROUTINES;++i){
        game();w.hook(i);if(!install(i).empty()){check(false,routines[i].name,w.name,"refused");continue;}
        const auto left=now(i);answer(i,false);core();
        const std::string why=install(i);answer(i);
        check(why.empty()&&now(i)==left,routines[i].name,w.name,"a new core does not find its hook - "+why);
        const auto bad=call(i,1,1);check(bad.empty(),routines[i].name,w.name,"new core: "+bad);
    }
    if(!wrong)puts("PASS a new core takes over its stub, also in front of another mod's");
    return wrong?1:0;
}
int refuse(){  // what nobody knows is left alone
    int n=0;
    for(int i=0;i<ROUTINES;++i){
        const auto no=[&](Bytes b,const char* what){
            game();memcpy((void*)start(i),b.data(),b.size());
            const std::string why=install(i);
            check(!why.empty() && now(i)==b,routines[i].name,what,"written over it");++n;
        };
        const Bytes own=routines[i].site->bytes;
        for(size_t k=0;k<own.size();++k){auto b=own;b[k]^=0x11;no(b,"a changed byte");}
        for(const Way& w:ways){game();w.hook(i);const auto theirs=now(i);for(size_t k=w.hook==kerosene?14:5;k<own.size();++k){auto b=theirs;b[k]^=0x11;if(b[k]==0xCC||b[k]==0x90)continue;no(b,"a jump and a changed byte");}}
        auto* data=near_page(start(i));mprotect(data,4096,PROT_READ|PROT_WRITE);
        for(const uintptr_t to:{g_base,g_base+0x100000,start(i)+64,uintptr_t(data)}){
            auto b=own;memcpy((void*)start(i),b.data(),b.size());close_by((uint8_t*)start(i),to);no(now(i),"a jump that leads nowhere good");
            memcpy((void*)start(i),own.data(),own.size());absolute((uint8_t*)start(i),to);no(now(i),"a jump that leads nowhere good");
        }
    }
    // another Modmee's stub at the pose routine: two in a row would move everything twice
    game();
    {
        auto* page=(uint8_t*)near_page(start(0));memcpy(page,"MODMEEH1",8);absolute(page+0x100,uintptr_t(detours[0]));trampoline(page+0x200,0,19);
        memset((void*)start(0),0x90,19);absolute((uint8_t*)start(0),uintptr_t(page+0x100));
        const auto left=now(0);const std::string why=install(0);
        check(!why.empty()&&now(0)==left,"skeleton pose","a second Modmee","gone in front of it");++n;
        if(NEW)check(why.find("second copy of Modmee")!=std::string::npos,"skeleton pose","a second Modmee","not said: "+why);
    }
    if(!wrong)printf("PASS %d other changes refused and left as they were\n",n);
    return wrong?1:0;
}
int held(){  // a thread stands in the routine when the hook is written: a matter of the moment, not of the session
    game();busy_tries=1000;dress_tick();busy_tries=0;
    check(!g_gt_on,"dress","held","written although a thread stood in it");
    for(int k=0;k<8;++k){g_now+=1;dress_tick();}
    answer(3);const auto bad=call(3,0,1);check(g_gt_on&&bad.empty(),"dress","a thread stood in it at the start","off for the whole session");
    game();busy_tries=1000;hh_tick();busy_tries=0;
    for(int k=0;k<8;++k){g_now+=1;hh_tick();}
    for(int i:{5,6}){const auto b=call(i,0,1);check(b.empty(),routines[i].name,"a thread stood in it at the start","off for the whole session");}
#if NEW
    game();EntryLater l;int tries=0;l.failed(entry_why(-2));for(int k=0;k<200;++k){g_now+=1;if(l.due()){++tries;l.failed(entry_why(-2));}}
    check(tries==5,"any","held for ever","not five more tries");
    l={};l.failed("the dress routine is not what this build expects");g_now+=100;check(!l.due(),"any","another game version","tried again");
#endif
    if(!wrong)puts("PASS a hook that could not be written at that moment is tried again, five times at most");
    return wrong?1:0;
}
int old(){
    g_cfg.hook_chain=false;
    for(const Way& w:ways)for(int i=0;i<ROUTINES;++i){
        game();w.hook(i);const auto theirs=now(i);const std::string why=install(i);
        const bool vise=i==0&&w.hook==minhook;
        check(vise?why.empty():!why.empty()&&now(i)==theirs,routines[i].name,w.name,"hook_chain=0 is not the old way: "+why);
    }
    game();install(0);answer(0);put(S_SKEL_POSE);later(0);check(call(0,0,0).empty(),"skeleton pose","taken out","hook_chain=0 is not the old way");
    if(!wrong)puts("PASS hook_chain=0 is the old way");
    return wrong?1:0;
}
int main(int,char** v){
    // the game's image is not in memory here: only the pages with the routines are touched
    void* image=mmap(nullptr,IMAGE_SIZE_1021,ALL,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
    if(image==MAP_FAILED)return 2;
    g_base=uintptr_t(image);
    const std::map<std::string,int(*)()> t={{"beside",beside},{"called",called},{"after",after},{"taken_out",taken_out},{"comes_back",comes_back},
                                            {"reload",reload},{"refuse",refuse},{"held",held},{"old",old}};
    return t.at(v[1])();
}
"""
run({"hooks": (program, [(n,) for n in ("beside", "called", "after", "taken_out", "comes_back", "reload", "refuse", "held", "old")])}, ("-Wno-parentheses", "-fno-sanitize=function"))  # that check reads in front of the code it calls
