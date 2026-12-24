"""What it costs to ask whether memory is there.

A skeleton is opened every tick while F5 shows somebody and while a standing lift is on, four matrices are checked every tick
while a size is held. All of them lie in the game's heap, one region of gigabytes, and VirtualQuery finds the end of a region
page by page: 1.3 to 2.4 ms for one question in the runs of 23 December, in every tick.

Here the production check runs on real memory of this machine (process_vm_readv answers for ReadProcessMemory: no fault, a
short answer at a hole). VirtualQuery is counted in the pages it would have to walk. Run python3 tests/fast_checks.py.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import sys

src = Path(__file__).resolve().parents[1]/'source/src'
plugin, hook = ((src/n).read_text() for n in ('plugin.cpp', 'posehook.inc'))


def part(text, first, after):
    i = text.index(first)
    return text[i:text.index(after, i)]


new = 'std::atomic<bool> g_fast_checks' in plugin
code = r'''
#include <atomic>
#include <cassert>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <sys/mman.h>
#include <sys/uio.h>
#include <unistd.h>
using DWORD=unsigned; using HANDLE=void*; using SIZE_T=size_t;
enum:DWORD{MEM_COMMIT=0x1000,PAGE_GUARD=0x100,PAGE_NOACCESS=1};
struct MEMORY_BASIC_INFORMATION{void* BaseAddress;size_t RegionSize;DWORD State,Protect;};
size_t walked=0,asked=0,reads=0;
struct Region{uintptr_t from;size_t bytes;DWORD state,protect;};
std::vector<Region> regions;
size_t VirtualQuery(const void* p,MEMORY_BASIC_INFORMATION* m,size_t){
    ++asked;const auto a=uintptr_t(p);
    for(const auto& r:regions)if(a>=r.from && a<r.from+r.bytes){*m={(void*)(a&~4095ull),r.from+r.bytes-(a&~4095ull),r.state,r.protect};walked+=m->RegionSize>>12;return 1;}
    *m={(void*)(a&~4095ull),4096,0x10000,PAGE_NOACCESS};return 1;
}
HANDLE GetCurrentProcess(){return nullptr;}
int ReadProcessMemory(HANDLE,const void* from,void* to,SIZE_T n,SIZE_T* got){
    ++reads;iovec l{to,n},r{const_cast<void*>(from),n};const auto done=process_vm_readv(getpid(),&l,1,&r,1,0);
    *got=done<0?0:size_t(done);return done==ssize_t(n);
}
''' + ("std::atomic<bool> g_unused;\n" + part(plugin, 'std::atomic<bool> g_fast_checks', '// VirtualQuery can walk a large resident region just') if new else '') + part(
    plugin, 'bool readable(uintptr_t a, size_t n)\n', 'bool in_image(') + r'''
uintptr_t vtable[64];
bool in_image(uintptr_t a){return a==uintptr_t(vtable) || a==0x5000;}
uintptr_t object_of=0;
uintptr_t call_getter(uintptr_t,uintptr_t){return object_of;}
template<class T> bool rd(uintptr_t a,T& v){memcpy(&v,(void*)a,sizeof v);return true;}
''' + part(hook, 'struct StSkel {', 'struct alignas(16) StV4 {') + r'''
int main(){
    constexpr size_t HEAP=size_t(4)<<30;   // the game's heap: one region of 4 GB, only touched where something stands
    auto* heap=(uint8_t*)mmap(nullptr,HEAP,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
    assert(heap!=MAP_FAILED);regions.push_back({uintptr_t(heap),HEAP,MEM_COMMIT,4});
    // somebody with 470 posed bones (the played characters have about that many), as the game keeps it
    auto* skeleton=heap+(size_t(1)<<20)+0x340;auto* buffer=heap+(size_t(3)<<20)+0x7e0;auto* person=heap+0x1000;
    *(uintptr_t*)skeleton=uintptr_t(buffer);*(uintptr_t*)(skeleton+8)=uintptr_t(heap)+0x9000;*(uint32_t*)(skeleton+0x14)=12;
    *(uint32_t*)(skeleton+0x1D0)=400;*(uint32_t*)(skeleton+0x1D4)=470;*(int32_t*)(skeleton+0x1D8)=470;
    *(uintptr_t*)person=uintptr_t(vtable);vtable[0xA8/8]=0x5000;object_of=uintptr_t(skeleton);
    StSkel s;assert(st_open(uintptr_t(person),s) && s.n==470 && s.count==470);
    printf("one skeleton opened: %zu questions to VirtualQuery, %zu pages walked, %zu small reads\n",asked,walked,reads);fflush(stdout);
    assert(walked<256 && "a skeleton is opened every tick: the check may not walk the game's heap");
    assert(reads<=13);
    #if NEW
    // the same answers as before for every kind of range, with not one access violation
    signal(SIGSEGV,[](int){_exit(9);});
    auto* map=(uint8_t*)mmap(nullptr,8*4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    mprotect(map+3*4096,4096,PROT_NONE);munmap(map+6*4096,4096);
    const auto m=uintptr_t(map);
    regions.insert(regions.end(),{{m,3*4096,MEM_COMMIT,4},{m+3*4096,4096,MEM_COMMIT,PAGE_NOACCESS},{m+4*4096,2*4096,MEM_COMMIT,4},{m+7*4096,4096,MEM_COMMIT,2}});
    const struct{uintptr_t a;size_t n;bool there;}rows[]={{m,1,true},{m,3*4096,true},{m,3*4096+1,false},{m+3*4096-1,1,true},{m+3*4096-1,2,false},
        {m+3*4096,16,false},{m+4*4096,8192,true},{m+4*4096+5,8192,false},{m+6*4096,8,false},{m+7*4096+4095,1,true},{0,16,false},{0xFFFF,4,false},
        {m,0,false},{UINTPTR_MAX-3,16,false},{UINTPTR_MAX-15,16,false},{0x10000,8,false}};
    for(const auto& r:rows)for(bool fast:{true,false}){
        g_fast_checks=fast;const size_t before=asked;
        if(readable(r.a,r.n)!=r.there){printf("%zx %zu fast %d: not %d\n",size_t(r.a-m),r.n,fast,r.there);return 1;}
        assert(!fast || asked==before);
    }
    // two regions side by side: all of it is there. The region query said no here (it only knows the first one)
    regions.insert(regions.begin(),{m,4096,MEM_COMMIT,2});
    g_fast_checks=true;assert(readable(m+100,8000));g_fast_checks=false;assert(!readable(m+100,8000));
    // fast_checks=0: as 0.42.2
    walked=0;assert(st_open(uintptr_t(person),s));assert(walked>1000000);
    #endif
    puts("ok");
}
'''
with TemporaryDirectory() as folder:
    exe = str(Path(folder)/'fast_checks')
    subprocess.run(['clang++', '-std=c++20', '-O1', '-w', '-fsanitize=undefined', '-fno-sanitize-recover=all', f'-DNEW={int(new)}', '-x', 'c++', '-', '-o', exe],
                   input=code, text=True, check=True)
    sys.exit(subprocess.run([exe], timeout=60).returncode)
