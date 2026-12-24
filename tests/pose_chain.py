"""Modmee's pose hook where VISE's own already is, run as real machine code.

VISE (since 0.8.0) jumps to its own code from the game's pose routine once another mod poses somebody through it. Up to
0.41.2 Modmee then gave up: face sliders, body height, bounce and clothes fit off for the whole session, and a line in the
log every second (31,443 of them in one player's).

The routine here is a real one with the game's first bytes, VISE's hook is written the way its jump_hook.cpp does it, and
the production installer goes over it. Then the routine is called. Run python3 tests/pose_chain.py.
Every other mod's jump, and the six other hooks: tests/steady_hooks.py. Here hook_chain=0, which must stay as this was before it.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import platform
import subprocess

if platform.machine() not in ('x86_64', 'AMD64'):
    raise SystemExit('needs an x86-64 machine: the stub is x86-64 code')
src = Path(__file__).resolve().parents[1]/'source/src'
plugin, hook, naked = ((src/name).read_text() for name in ('plugin.cpp', 'posehook.inc', 'item_defs.inc'))


def part(text, first, after):
    i = text.index(first)
    return text[i:text.index(after, i)]


code = r'''
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>
#include <sys/mman.h>
#include "core/steady.hpp"
using DWORD=unsigned; using DWORD64=uint64_t; using LONG=int; using LONG64=long long; using HMODULE=void*; using LPCSTR=const char*;
enum{GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS=4,GET_MODULE_HANDLE_EX_FLAG_PIN=1};
void GetModuleHandleExA(DWORD,LPCSTR,HMODULE*){}
void InterlockedExchange64(volatile LONG64* at,LONG64 v){*at=v;}
struct RUNTIME_FUNCTION{DWORD BeginAddress,EndAddress,UnwindData;};
enum{MEM_COMMIT=0x1000,MEM_RESERVE=0x2000,MEM_FREE=0x10000,PAGE_GUARD=0x100,PAGE_NOACCESS=1,PAGE_READONLY=2,PAGE_EXECUTE=0x10,
     PAGE_EXECUTE_READ=0x20,PAGE_EXECUTE_READWRITE=0x40,PAGE_EXECUTE_WRITECOPY=0x80};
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
bool memory=true;
void* VirtualAlloc(void* at,size_t n,DWORD,DWORD){
    if(!memory)return nullptr;
    void* p=mmap(at,n,ALL,MAP_PRIVATE|MAP_ANONYMOUS|(at?MAP_FIXED_NOREPLACE:0),-1,0);
    return p==MAP_FAILED?nullptr:p;
}
void FlushInstructionCache(int,void*,size_t){}
int GetCurrentProcess(){return 0;}
bool RtlAddFunctionTable(RUNTIME_FUNCTION* f,DWORD,DWORD64 base){return f->EndAddress>f->BeginAddress && base+f->UnwindData>base;}
std::map<std::string,std::string> environment;
void SetEnvironmentVariableA(const char* k,const char* v){environment[k]=v;}
DWORD GetEnvironmentVariableA(const char* k,char* v,size_t n){
    const auto i=environment.find(k);
    if(i==environment.end()||i->second.size()>=n)return 0;
    memcpy(v,i->second.c_str(),i->second.size()+1);return DWORD(i->second.size());
}
#define _strtoui64 strtoull
std::string said;
void logf(const char* f,...){char b[400];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);said=b;}
uintptr_t g_base=0;
double g_now=0;
struct {bool pose_front=true,hook_chain=false;} g_cfg;
void steady_where(uint64_t,char* out,size_t){*out=0;}
bool mapped(uintptr_t a,size_t n){for(const auto& r:maps())if(a>=r.from && a+n<=r.to)return true;return false;}
bool safe_read(uintptr_t a,void* out,size_t n){if(!mapped(a,n))return false;memcpy(out,(const void*)a,n);return true;}
bool readable(uintptr_t a,size_t n){return mapped(a,n);}
''' + part(plugin, 'struct Site {', 'const Site S_OUTFIT_REQUEST') + part(plugin, 'constexpr uint32_t IMAGE_SIZE_1021', '\n') + '\n' + part(
    plugin, 'enum class PoolResult', '// Capture only the first failure') + '#include "entry.inc"\n' + part(
    hook, 'const Site S_SKEL_UPDATE', 'const Site S_SKEL_WORLD_POS') + part(hook, 'constexpr uint64_t ST_HOOK_MAGIC', '// Writes n bytes over code') + r'''
int busy_tries=0;       // how often a thread stands inside the bytes
std::vector<uint8_t> slipped_in;  // what somebody else writes just before our write
int st_patch_code(uintptr_t target,const uint8_t* bytes,size_t n,size_t guard,const uint8_t* was=nullptr){
    assert(guard==n);
    if(busy_tries>0){--busy_tries;return -2;}
    if(!slipped_in.empty()){memcpy((void*)target,slipped_in.data(),slipped_in.size());slipped_in.clear();}
    if(was && memcmp((void*)target,was,n)!=0)return -4;
    memcpy((void*)target,bytes,n);return 7;
}
''' + part(hook, '// Earlier cores registered', '\n\nvoid st_hook_attach();') + part(naked, 'const Site NK_ITEMDEF_FIND', '\n') + r'''
#define WIN __attribute__((ms_abi))
// ---- the game's routine: its first 19 bytes, then "++skeleton[0]; return 1000 + skeleton[0]", then its own way out ----
const uint8_t rest[]={0x8b,0x01,0xff,0xc0,0x89,0x01,0x05,0xe8,0x03,0x00,0x00,0x48,0x81,0xc4,0x28,0x01,0x00,0x00,
                      0x5b,0x5d,0x5f,0x5e,0x41,0x5c,0x41,0x5d,0x41,0x5e,0x41,0x5f,0xc3};
std::vector<const char*> order;
int (WIN *vise_original)(int*)=nullptr;
WIN int vise_detour(int* skel){order.push_back("vise");return vise_original(skel);}
WIN void ours(uintptr_t skel){order.push_back("modmee");assert(reinterpret_cast<int*>(skel)[0]==reinterpret_cast<int*>(skel)[1]+1);}
uintptr_t pose(){return g_base+S_SKEL_POSE.rva;}
void put(const Site& s){memcpy((void*)(g_base+s.rva),s.bytes.data(),s.bytes.size());}
void game(){  // a fresh start of the game
    put(S_SKEL_UPDATE);put(S_SKEL_POSE);memcpy((void*)(pose()+19),rest,sizeof rest);
    g_hook=nullptr;environment.clear();order.clear();said.clear();vise_original=nullptr;busy_tries=0;memory=true;slipped_in.clear();
}
std::vector<uint8_t> bytes(size_t n=19){const auto* p=(const uint8_t*)pose();return {p,p+n};}
void* near_page(){const uintptr_t p=pose();for(uintptr_t a=(p+(1u<<28))&~0xFFFFull;;a+=0x10000)if(void* m=mmap((void*)a,4096,ALL,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);m!=MAP_FAILED)return m;}
void absolute(uint8_t* at,uintptr_t to){const uint8_t j[6]={0xff,0x25,0,0,0,0};memcpy(at,j,6);memcpy(at+6,&to,8);}
std::vector<uint8_t> vise_jump(uintptr_t to){std::vector<uint8_t> j(5,0xE9);const int32_t d=int32_t(int64_t(to)-int64_t(pose()+5));memcpy(j.data()+1,&d,4);return j;}
std::vector<uint8_t> vise_stub(){  // VISE's stub and trampoline; returns the jump it writes over the routine
    auto* stub=(uint8_t*)near_page();
    absolute(stub,uintptr_t(&vise_detour));
    memcpy(stub+32,(void*)pose(),6);absolute(stub+38,pose()+6);
    vise_original=reinterpret_cast<int(WIN*)(int*)>(stub+32);
    return vise_jump(uintptr_t(stub));
}
void vise(){const auto j=vise_stub();memcpy((void*)pose(),j.data(),j.size());}
int call(){
    int skel[2]={4,4};
    order.clear();
    const int r=reinterpret_cast<int(WIN*)(int*)>(pose())(skel);
    assert(skel[0]==5 && r==1005);  // it ran exactly once, and its answer comes back
    return r;
}
bool ran(std::vector<std::string> what){return std::vector<std::string>(order.begin(),order.end())==what;}
int main(){
    // the game's image is not in memory here: only its two pages with the routines are touched
    void* image=mmap(nullptr,IMAGE_SIZE_1021,ALL,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
    assert(image!=MAP_FAILED);
    g_base=uintptr_t(image);
    // alone: as in 0.41.2, all 19 bytes
    game();call();assert(ran({}));
    assert(st_hook_install().empty());
    assert(bytes()[0]==0xFF && bytes()[1]==0x25 && bytes()[18]==0x90);
    call();assert(ran({}));
    g_hook->cb=reinterpret_cast<void*>(&ours);
    call();assert(ran({"modmee"}));
    assert(g_hook->busy==0);
    // VISE was there first
    game();vise();call();assert(ran({"vise"}));
    const auto theirs=bytes();
    assert(!site_ok(S_SKEL_POSE));
    assert(st_hook_install().empty());
    assert(said.find("in front of VISE")!=std::string::npos);
    assert(bytes()[0]==0xE9 && std::equal(theirs.begin()+5,theirs.end(),bytes().begin()+5));  // VISE goes on at byte 6
    call();assert(ran({"vise"}));
    g_hook->cb=reinterpret_cast<void*>(&ours);
    for(int i=0;i<1000;++i){call();assert(ran({"vise","modmee"}));}
    assert(g_hook->busy==0 && st_hook_install().empty());
    // pose_front=0: as 0.41.2, VISE's hook is left alone
    game();vise();g_cfg.pose_front=false;
    {const auto left=bytes();assert(st_hook_install()=="the pose routine is not what this build expects" && bytes()==left && !g_hook);}
    call();assert(ran({"vise"}));
    game();assert(st_hook_install().empty());g_cfg.pose_front=true;  // ... and without VISE's nothing changes
    game();vise();assert(st_hook_install().empty());
    // VISE stops while ours is in front: it finds other bytes than its own and leaves them, its code stays: the chain runs on
    {const auto ours_in=bytes();const auto j=vise_jump(uintptr_t(g_hook->stub));assert(std::equal(j.begin(),j.end(),ours_in.begin()));}
    g_hook->cb=reinterpret_cast<void*>(&ours);call();assert(ran({"vise","modmee"}));
    // a second core in the same run of the game takes the hook over
    StHook* first=g_hook;g_hook->cb=nullptr;g_hook=nullptr;
    assert(st_hook_install().empty() && g_hook==first && said.find("earlier core")!=std::string::npos);
    call();assert(ran({"vise"}));
    // ours was built but not yet in place when VISE came
    game();busy_tries=20;
    assert(st_hook_install()=="a thread stayed inside the routine's first bytes");
    assert(bytes()==S_SKEL_POSE.bytes);
    vise();assert(st_hook_install().empty());
    g_hook->cb=reinterpret_cast<void*>(&ours);call();assert(ran({"vise","modmee"}));
    // ... or came in the very moment of the write: nothing is written over it, the next try goes in front of it
    game();slipped_in=vise_stub();
    assert(st_hook_install()=="the routine changed at that moment");
    call();assert(ran({"vise"}));
    assert(st_hook_install().empty());
    g_hook->cb=reinterpret_cast<void*>(&ours);call();assert(ran({"vise","modmee"}));
    // no memory in reach: VISE's hook stays as it was
    game();vise();memory=false;
    const auto before=bytes();
    assert(st_hook_install()=="no memory for the stub" && bytes()==before && !g_hook);
    call();assert(ran({"vise"}));
    // anything else is refused and left alone: other changed bytes, a jump into the game or into data or nowhere
    int refused=0;
    const auto refuse=[&](std::vector<uint8_t> b){
        memcpy((void*)pose(),b.data(),b.size());
        assert(st_hook_install()=="the pose routine is not what this build expects" && bytes(b.size())==b && !g_hook);
        ++refused;
    };
    game();vise();
    const auto good=bytes();
    for(int i=5;i<19;++i){auto b=good;b[size_t(i)]^=0x11;refuse(b);}
    for(int i=0;i<19;++i){auto b=S_SKEL_POSE.bytes;b[size_t(i)]^=0x11;refuse(b);}
    void* data=near_page();mprotect(data,4096,PROT_READ|PROT_WRITE);
    void* gone=near_page();munmap(gone,4096);
    for(uintptr_t to:{g_base,g_base+0x100000,pose()+64,uintptr_t(data),uintptr_t(gone)}){
        auto b=S_SKEL_POSE.bytes;const auto j=vise_jump(to);std::copy(j.begin(),j.end(),b.begin());refuse(b);
    }
    game();assert(st_hook_install().empty());
    // the item lookup, which VISE 0.9.5 hooks the same way: Modmee only calls it
    put(NK_ITEMDEF_FIND);
    assert(site_ok(NK_ITEMDEF_FIND) && !site_fronted(NK_ITEMDEF_FIND));
    const uintptr_t lookup=g_base+NK_ITEMDEF_FIND.rva;
    auto* stub=(uint8_t*)near_page();absolute(stub,uintptr_t(&vise_detour));
    const int32_t d=int32_t(int64_t(uintptr_t(stub))-int64_t(lookup+5));
    *(uint8_t*)lookup=0xE9;memcpy((void*)(lookup+1),&d,4);
    uintptr_t to=0;
    assert(!site_ok(NK_ITEMDEF_FIND) && site_fronted(NK_ITEMDEF_FIND,&to) && to==uintptr_t(stub));
    *(uint8_t*)(lookup+9)^=1;
    assert(!site_fronted(NK_ITEMDEF_FIND));
    printf("PASS the pose hook alone, in front of VISE's, after a late one, over a reload; %d other changes refused\n",refused);
}
'''
with TemporaryDirectory() as folder:
    exe = Path(folder)/'chain'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-Wall', '-Wno-unused-function', '-Wno-int-to-pointer-cast', '-Wno-unused-const-variable',
                    '-I', src, '-x', 'c++', '-', '-o', exe], input=code, text=True, check=True)
    subprocess.run([exe], check=True)
text = ' '.join(naked.split())
assert 'site_ok(NK_ITEMDEF_FIND) || site_fronted(NK_ITEMDEF_FIND)' in text
print('PASS items are still known with VISE 0.9.5 in front of the game\'s item lookup')
