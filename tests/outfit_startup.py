"""Which image is the game: on real mapped memory with synthetic headers and code. A wrong or changed one is refused."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1]/'source/src'
plugin = (src/'plugin.cpp').read_text()

def part(first, after):
    i = plugin.index(first)
    return plugin[i:plugin.index(after,i)]

code = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <sys/mman.h>
''' + part('struct Site {','const Site S_OUTFIT_REQUEST') + part('constexpr uint32_t IMAGE_SIZE_1021','\n') + r'''
enum class Stage {Init, WaitModel, Broken};
Stage g_stage=Stage::Init;
uintptr_t g_base=0;
double g_now=0;
int choices=0,reports=0,clears=0,walks=0;
bool g_pool_ok=false;
std::string said;
bool in_load(){return false;}
void choice_tick(){++choices;}
#define STEADY_VITAL(name,...) do{__VA_ARGS__}while(0)   // steady.inc: a part of its own (tests/steady_tick.py)
void cc_local_report(){++reports;}
void hh_clear_targets(){++clears;}
template<class... A> void logf(const char* f,A... a){char b[900];snprintf(b,sizeof b,f,a...);said+=b;said+="\n";}
void logf(const char* f){said+=f;said+="\n";}
using DWORD=unsigned;
enum {MEM_COMMIT=0x1000,MEM_FREE=0x10000,PAGE_GUARD=0x100,PAGE_NOACCESS=1,PAGE_READONLY=2,PAGE_READWRITE=4,PAGE_EXECUTE=0x10,PAGE_EXECUTE_READ=0x20,
      PAGE_EXECUTE_READWRITE=0x40,PAGE_EXECUTE_WRITECOPY=0x80};
struct MEMORY_BASIC_INFORMATION { const void* BaseAddress; const void* AllocationBase; size_t RegionSize; DWORD State,Protect; };
struct Region { uintptr_t at; size_t size; DWORD protect; uintptr_t whole; };
std::vector<Region> regions;   // in address order; the process between them is free
bool VirtualQuery(const void* p,MEMORY_BASIC_INFORMATION* out,size_t) {
    const uintptr_t a=uintptr_t(p);
    ++walks;
    for(const auto& r:regions){
        if(a<r.at){*out={p,nullptr,r.at-a,MEM_FREE,PAGE_NOACCESS};return true;}
        if(a<r.at+r.size){*out={(void*)r.at,(void*)r.whole,r.size,MEM_COMMIT,r.protect};return true;}
    }
    return false;
}
bool readable(uintptr_t a,size_t n){
    MEMORY_BASIC_INFORMATION m{};
    return n && VirtualQuery((void*)a,&m,sizeof m) && m.State==MEM_COMMIT && !(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)) && a+n<=uintptr_t(m.BaseAddress)+m.RegionSize;
}
bool safe_read(uintptr_t a,void* out,size_t n){
    const int keep=walks;
    const bool ok=readable(a,n);
    walks=keep;
    if(ok)memcpy(out,(void*)a,n);
    return ok;
}
template<class T> bool rd(uintptr_t a,T& v){return safe_read(a,&v,sizeof v);}
#define VISE_ABI_MINOR 8
enum {VISE_OK=0};
struct vise_target_image_info_v1 {uint32_t size,coff_timestamp;uint64_t base_address,image_size;};
struct Api {int abi_major=1,abi_minor=10;};
struct Host {
    Api api;uintptr_t named=0;
    explicit operator bool() const {return true;}
    const Api* get() const {return &api;}
    int target_image(vise_target_image_info_v1* i) const {if(!named)return -6;i->base_address=named;i->image_size=IMAGE_SIZE_1021;return VISE_OK;}
} g_host;
#define __try try
#define __except(x) catch(...)
''' + part('enum class PoolResult','// Natives helpers') + r'''
void tick(){
    g_now+=.05;
''' + part('    if (g_stage==Stage::Broken && !g_pool_ok)','    tk_lap("hotkeys, commands");') + part(
    '    if (g_stage == Stage::Init) {\n        if (!find_image())','        g_req_ok =') + part(
    '        if (!g_pool_ok) {\n            logf("outfit pool','        load_shape();') + r'''
        g_stage=Stage::WaitModel;
    }
}
void run_to(double t){while(g_now<t)tick();}

uintptr_t arena=0;
void put(uintptr_t at,const std::vector<uint8_t>& b){memcpy((void*)at,b.data(),b.size());}
// an image of the game: header, code, data. A runner maps the code to run; a copy opened to look things up in is data.
void image(uintptr_t b,DWORD code,uint32_t size=IMAGE_SIZE_1021,bool header=true){
    if(header){
        put(b,{'M','Z'});
        *(int32_t*)(b+0x3C)=0x100;
        put(b+0x100,{'P','E',0,0});
        *(uint32_t*)(b+0x100+24+56)=size;
    }
    for(const Site* s:{&S_OUTFIT_LOOKUP,&S_LOCK_ENTER,&S_LOCK_LEAVE})put(b+s->rva,s->bytes);
    regions.push_back({b,0x1000,PAGE_READONLY,b});
    regions.push_back({b+0x1000,0x4F00000,code,b});
    regions.push_back({b+0x4F01000,size-0x4F01000,PAGE_READWRITE,b});
}
void other_dll(uintptr_t b,uint32_t size){  // a big program library that is not the game
    put(b,{'M','Z'});
    *(int32_t*)(b+0x3C)=0x100;
    put(b+0x100,{'P','E',0,0});
    *(uint32_t*)(b+0x100+24+56)=size;
    regions.push_back({b,0x1000,PAGE_READONLY,b});
    regions.push_back({b+0x1000,0x20000,PAGE_EXECUTE_READ,b});
}
void started(uintptr_t at,int how){
    assert(g_stage==Stage::WaitModel && g_pool_ok && g_base==at && g_image_how==how && !reports && !clears);
    const int before=choices;tick();
    assert(choices==before+1 && !*pool_hint() && g_pool_found.empty());
}
void refused(uintptr_t at,const char* note,const char* found){
    assert(g_stage==Stage::Init && !choices && !reports);
    run_to(21);tick();tick();
    assert(g_stage==Stage::Broken && !g_pool_ok && !choices && reports==1 && clears>=1);
    assert(g_base==at && !strcmp(pool_note(),note) && !*pool_hint()==!strstr(note,"mismatch"));
    assert(g_pool_found.find(found)!=std::string::npos && said.find(g_pool_found)!=std::string::npos);
    assert(said.find("LARP_")==std::string::npos);   // no advice to switch a runner's optimization off
}
int main(int,char** argv){
    const std::string test=argv[1];
    arena=uintptr_t(mmap(nullptr,1u<<30,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0));
    assert(arena!=uintptr_t(MAP_FAILED));
    arena=(arena+0xFFFF)&~uintptr_t(0xFFFF);
    const uintptr_t copy=arena+0x100000, game=arena+0x10000000, big=arena+0x20000000, runner=arena+0x1F000000;
    if(test=="header"){                       // an older VISE names no image
        image(game,PAGE_EXECUTE_READ);
        tick();started(game,1);
    }else if(test=="late"){                   // ... and the game is mapped after the mod started
        run_to(4);assert(g_stage==Stage::Init && !choices && !reports);
        image(game,PAGE_EXECUTE_READ);
        run_to(6);started(game,1);
    }else if(test=="code"){                   // a runner that wipes the header
        image(game,PAGE_EXECUTE_READ,IMAGE_SIZE_1021,false);
        tick();started(game,2);
    }else if(test=="vise"){                   // VISE names it: nothing else is asked about
        g_host.named=game;
        image(game,PAGE_EXECUTE_READ);other_dll(big,300u<<20);
        tick();
        assert(walks<=12);
        started(game,4);
    }else if(test=="copy"){                   // a second copy as data, found first (ViceHook 0.27.0, #108)
        image(copy,PAGE_READONLY);image(game,PAGE_EXECUTE_READ);
        tick();started(game,1);
    }else if(test=="copy_alone"){             // the copy is there before the game is
        image(copy,PAGE_READONLY);
        run_to(3);assert(g_stage==Stage::Init && !g_base);
        image(game,PAGE_EXECUTE_READ);
        run_to(6);started(game,1);
    }else if(test=="lock"){                   // the runner's own lock (#117, #105, #119, #124)
        image(game,PAGE_EXECUTE_READ);
        regions.push_back({runner,0x1000,PAGE_EXECUTE_READ,runner});
        auto b=S_LOCK_ENTER.bytes;
        const int32_t distance=int32_t(int64_t(runner)-int64_t(game+S_LOCK_ENTER.rva+5));
        b[0]=0xE9;memcpy(&b[1],&distance,4);for(int i=5;i<12;++i)b[i]=0xCC;
        put(game+S_LOCK_ENTER.rva,b);
        tick();started(game,1);
    }else if(test=="lock_hook"){              // an ordinary hook on the same function (#129): five bytes, nothing filled in
        g_host.named=game;image(game,PAGE_EXECUTE_READ);
        regions.push_back({runner,0x1000,PAGE_EXECUTE_READ,runner});
        auto b=S_LOCK_ENTER.bytes;
        const int32_t distance=int32_t(int64_t(runner)-int64_t(game+S_LOCK_ENTER.rva+5));
        b[0]=0xE9;memcpy(&b[1],&distance,4);
        put(game+S_LOCK_ENTER.rva,b);
        tick();started(game,4);
    }else if(test=="changed" || test=="changed_named"){  // unknown code: refused, and told as it is in the game's image
        image(game,PAGE_EXECUTE_READ);
        other_dll(big,300u<<20);              // the biggest image is another program library (#115)
        if(test=="changed_named")g_host.named=game;
        *(uint8_t*)(game+S_OUTFIT_LOOKUP.rva)^=1;
        const int before=walks;
        run_to(10);
        // whole frames went into this search on every tick before: at most twice a second, or not at all
        if(g_host.named)assert(walks-before<=200*6);else assert(walks-before<=20*14+5*14);
        if(g_host.named)refused(game,"lookup mismatch","game+02772490 has 0e b7 c1");
        else refused(big,"lookup unreadable","game+02772490 cannot be read");
    }else if(test=="leave"){
        g_host.named=game;image(game,PAGE_EXECUTE_READ);
        *(uint8_t*)(game+S_LOCK_LEAVE.rva+3)=0xCC;
        run_to(1);refused(game,"leave mismatch","game+04d9dab0 has 48 8b 01 cc 49");
        assert(!strstr(pool_hint(),"lock_leave_front"));   // any other change: the setting would not help
    }else if(test=="front_off" || test=="front_on"){   // another mod's function in front of lock-leave (#127)
        g_host.named=game;image(game,PAGE_EXECUTE_READ);
        regions.push_back({runner,0x1000,PAGE_EXECUTE_READ,runner});
        auto b=S_LOCK_LEAVE.bytes;
        const int32_t distance=int32_t(int64_t(runner)-int64_t(game+S_LOCK_LEAVE.rva+5));
        b[0]=0xE9;memcpy(&b[1],&distance,4);b[5]=0xCC;
        put(game+S_LOCK_LEAVE.rva,b);
        g_leave_front=test=="front_on";
        if(g_leave_front){tick();started(game,4);}
        else{
            run_to(1);refused(game,"leave mismatch","game+04d9dab0 has e9 ");
            assert(strstr(pool_hint(),"lock_leave_front=1") && said.find(pool_hint())!=std::string::npos);
        }
    }else if(test=="recovers"){               // a runner still at work on the page: no verdict before 20 s
        g_host.named=game;image(game,PAGE_EXECUTE_READ);
        const auto own=S_LOCK_ENTER.bytes;auto half=own;half[0]=0xE9;
        put(game+S_LOCK_ENTER.rva,half);
        run_to(7);assert(g_stage==Stage::Init && !reports);
        put(game+S_LOCK_ENTER.rva,own);
        tick();started(game,4);
    }else assert(false);
    printf("PASS %s\n",test.c_str());
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'startup'
    subprocess.run(['clang++','-std=c++20','-O1','-Wall','-Werror','-Wno-format-security','-Wno-unused-function','-Wno-unused-variable','-fsanitize=address,undefined','-x','c++','-','-o',exe],
                   input=code,text=True,check=True)
    for case in ('header','late','code','vise','copy','copy_alone','lock','lock_hook','changed','changed_named','leave','front_off','front_on','recovers'):
        subprocess.run([exe,case],check=True)
