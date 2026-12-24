"""How often the game is held still for a write into its code: when it starts, when F5 opens, at the first standing lift.

Every hold stops some 200 threads of the game; one took 35 to 65 ms in the runs of 23 December. The first F5 held it twice in
one picture (110 to 144 ms), the first lift three times (102 and 161 ms), the start three times one after the other.

The production writer and the installers run here on a made-up process: threads that can stand inside the bytes, a list of
threads that can fail, and the game's image as empty memory with the expected first bytes. Run python3 tests/one_hold.py.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import sys

src = Path(__file__).resolve().parents[1]/'source/src'
read = lambda name: (src/name).read_text() if (src/name).exists() else ''
plugin, hook, gate, hair, view, lift, start = (read(n) for n in ('plugin.cpp', 'posehook.inc', 'dressgate.inc', 'hairhit.inc',
                                                                  'creator.inc', 'jiggle.inc', 'hooks_start.inc'))


def part(text, first, after, until_end=False):
    i = text.index(first)
    j = text.index(after, i)
    return text[i:j + (len(after) if until_end else 0)]


new = 'std::string cv_hooks_install()' in view
if new:  # what almost every player gets: nothing is written for the camera while the game loads, until that was seen to go well in the game
    assert 'bool early_hooks = false;' in plugin and '"early_hooks=0\\n"' in plugin
entry = '\n' + read('core/steady.hpp').replace('#pragma once', '') + read('entry.inc') if read('entry.inc') else ''  # beside other mods' hooks
code = r'''
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <sys/mman.h>
using DWORD=unsigned; using DWORD64=uint64_t; using LONG=int; using ULONG=unsigned; using HANDLE=void*; using ACCESS_MASK=unsigned;
using HMODULE=void*; using BOOL=int; using LONGLONG=long long;
#define NTAPI
#define TRUE 1
#define FALSE 0
#define INVALID_HANDLE_VALUE reinterpret_cast<HANDLE>(intptr_t(-1))
#define _strtoui64 strtoull
struct RUNTIME_FUNCTION{DWORD BeginAddress,EndAddress,UnwindData;};
struct LARGE_INTEGER{LONGLONG QuadPart;};
enum:DWORD{MEM_COMMIT=0x1000,MEM_RESERVE=0x2000,MEM_FREE=0x10000,PAGE_EXECUTE_READWRITE=0x40,TH32CS_SNAPTHREAD=4,
     THREAD_SUSPEND_RESUME=2,THREAD_GET_CONTEXT=8,THREAD_QUERY_LIMITED_INFORMATION=0x800,CONTEXT_CONTROL=1};
struct MEMORY_BASIC_INFORMATION{const void* BaseAddress;const void* AllocationBase;size_t RegionSize;DWORD State,Protect;};
struct CONTEXT{DWORD ContextFlags;DWORD64 Rip;};
struct THREADENTRY32{DWORD dwSize,th32ThreadID,th32OwnerProcessID;};
// ---- the process: 210 threads of ours, number 1 is the one that writes; 4000 threads of other programs ----
constexpr DWORD ME=1,THREADS=210,OTHERS=4000,PID=77;
std::map<DWORD,uintptr_t> stands;     // where a thread is
std::map<DWORD,int> stays;            // for how many holds it stays there
std::set<uintptr_t> open_handles; uintptr_t next_handle=1000; std::map<uintptr_t,DWORD> of;
std::set<DWORD> held; int holds=0,most_held=0; size_t list_steps=0,list_calls=0;
int own_list=1;                       // NtGetNextThread: 1 works, 0 is missing, -1 breaks off after 50 threads
HANDLE handle(DWORD id){open_handles.insert(++next_handle);of[next_handle]=id;return HANDLE(next_handle);}
int CloseHandle(HANDLE h){assert(open_handles.erase(uintptr_t(h))==1);return 1;}
DWORD GetThreadId(HANDLE h){return of.at(uintptr_t(h));}
HANDLE GetCurrentProcess(){return HANDLE(-1);}
DWORD GetCurrentProcessId(){return PID;} DWORD GetCurrentThreadId(){return ME;}
HANDLE CreateToolhelp32Snapshot(DWORD,DWORD){++list_calls;return handle(0);}
size_t at_entry=0;
int entry(THREADENTRY32* e){++list_steps;if(at_entry>=THREADS+OTHERS)return 0;const auto i=at_entry++;
    *e={sizeof *e,i%20==0 && i/20<THREADS?DWORD(i/20+1):DWORD(100000+i),i%20==0 && i/20<THREADS?PID:DWORD(5)};return 1;}
int Thread32First(HANDLE,THREADENTRY32* e){at_entry=0;return entry(e);} int Thread32Next(HANDLE,THREADENTRY32* e){return entry(e);}
HANDLE OpenThread(DWORD,int,DWORD id){return handle(id);}
LONG next_thread(HANDLE,HANDLE last,ACCESS_MASK,ULONG,ULONG,HANDLE* out){
    ++list_steps;const DWORD id=last?of.at(uintptr_t(last))+1:1;
    if(own_list<0 && id>50)return LONG(0xC0000022);
    if(id>THREADS)return LONG(0x8000001A);
    *out=handle(id);return 0;}
HMODULE GetModuleHandleW(const wchar_t*){return HMODULE(1);}
void* GetProcAddress(HMODULE,const char* n){return !strcmp(n,"NtGetNextThread") && own_list?reinterpret_cast<void*>(&next_thread):nullptr;}
DWORD SuspendThread(HANDLE h){if(held.empty())++holds;const DWORD id=of.at(uintptr_t(h));assert(id!=ME);assert(held.insert(id).second);most_held=std::max(most_held,int(held.size()));return 0;}
DWORD ResumeThread(HANDLE h){const DWORD id=of.at(uintptr_t(h));assert(held.erase(id)==1);if(auto i=stays.find(id);i!=stays.end() && --i->second<=0)stands.erase(id),stays.erase(i);return 1;}
int GetThreadContext(HANDLE h,CONTEXT* c){const auto i=stands.find(of.at(uintptr_t(h)));c->Rip=i==stands.end()?0x1000:i->second;return 1;}
bool writable=true;
bool broken=false;   // an error while the game is held
int VirtualProtect(void*,size_t,DWORD,DWORD* old){assert(!held.empty());if(broken)throw 1;*old=32;return writable;}
void QueryPerformanceCounter(LARGE_INTEGER* c){static LONGLONG n=0;c->QuadPart=++n;} void QueryPerformanceFrequency(LARGE_INTEGER* f){f->QuadPart=1000;}
size_t VirtualQuery(const void*,MEMORY_BASIC_INFORMATION*,size_t){return 0;}
bool no_memory_while_held(){return held.empty();}
void* VirtualAlloc(void*,size_t n,DWORD,DWORD){assert(no_memory_while_held());void* p=mmap(nullptr,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);return p==MAP_FAILED?nullptr:p;}
void FlushInstructionCache(HANDLE,void*,size_t){}
bool RtlAddFunctionTable(RUNTIME_FUNCTION*,DWORD,DWORD64){return true;}
void* InterlockedExchangePointer(void* volatile* p,void* v){void* old=*p;*p=v;return old;}
std::map<std::string,std::string> environment;
void SetEnvironmentVariableA(const char* k,const char* v){environment[k]=v;}
DWORD GetEnvironmentVariableA(const char* k,char* v,size_t n){const auto i=environment.find(k);if(i==environment.end()||i->second.size()>=n)return 0;
    memcpy(v,i->second.c_str(),i->second.size()+1);return DWORD(i->second.size());}
std::vector<std::string> lines;
void logf(const char* f,...){assert(held.empty());char b[600];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);lines.push_back(b);}
int count(const char* what){int n=0;for(const auto& l:lines)n+=l.find(what)!=l.npos;return n;}
uintptr_t g_base=0;
struct {bool pose_front=true,hooks_together=true,early_hooks=false,dress_gate=true,hook_chain=true;} g_cfg;
bool g_gt_sites=true;
bool safe_read(uintptr_t a,void* out,size_t n){if(a<0x10000)return false;memcpy(out,(const void*)a,n);return true;}
bool readable(uintptr_t a,size_t){return a>=0x10000;}
''' + part(plugin, 'struct Site {', 'const Site S_OUTFIT_REQUEST') + r'''
constexpr uint32_t IMAGE_SIZE=0x08000000;
bool site_ok(const Site& s){return !memcmp((const void*)(g_base+s.rva),s.bytes.data(),s.bytes.size());}
bool site_fronted(const Site&,uintptr_t*){return false;}
bool runs_code(uintptr_t,size_t){return true;}
void steady_where(uint64_t,char* out,size_t n){snprintf(out,n,"another mod");}
using LPCSTR=const char*;using LONG64=long long;
constexpr DWORD GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS=4,GET_MODULE_HANDLE_EX_FLAG_PIN=1;
int GetModuleHandleExA(DWORD,LPCSTR,HMODULE*){return 1;}
LONG64 InterlockedExchange64(volatile LONG64* p,LONG64 v){const LONG64 old=*p;*p=v;return old;}
double g_now=1;
constexpr uint32_t IMAGE_SIZE_1021=IMAGE_SIZE;
''' + entry + part(hook, 'const Site S_SKEL_UPDATE', 'const Site S_SKEL_WORLD_POS') + r'''
void hl_copyjob_cb(uintptr_t){} void hl_posejob_cb(uintptr_t){} void cv_frame_cb(uintptr_t){}
struct Views{std::atomic<int> on{0};} g_cv;
#define PERSCHAR_LUCIA 1u
#define PERSCHAR_JASON 2u
std::filesystem::path saved_folder;
std::filesystem::path cc_char_file_of(uint32_t who){return saved_folder/(who==PERSCHAR_LUCIA?"lucia.txt":"jason.txt");}
''' + part(hook, 'constexpr uint64_t ST_HOOK_MAGIC', '\n\nvoid st_hook_attach();') + part(
    gate, 'const Site S_APPLY_OUTFIT', '\n', True) + part(gate, 'constexpr size_t GT_PATCH_LEN', 'void gt_cb(GtRegs* r);') + part(
    hair, 'const Site S_HAIR_CAP', '#include "hairbound.inc"') + part(view, 'struct CvHook {', 'CvHook* g_cvh = nullptr;', True) + part(
    view, 'CvHook* cv_hook_find()', 'void cv_hook_release()') + part(lift, 'struct HlJobHook {', 'bool hl_jh_ready()') + start + r'''
void fresh(bool used_before){
    if(!g_base)g_base=(uintptr_t)mmap(nullptr,IMAGE_SIZE,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
    for(const Site* s:std::initializer_list<const Site*>{&S_SKEL_UPDATE,&S_SKEL_POSE,&S_APPLY_OUTFIT,&S_HAIR_CAP,&S_HAIR_SPH,&S_CAM_FINAL_SET,&S_CAM_TO_VIEW,&g_hl_jh[0].site,&g_hl_jh[1].site})
        memcpy((void*)(g_base+s->rva),s->bytes.data(),s->bytes.size());
    if(used_before)fclose(fopen((saved_folder/"jason.txt").c_str(),"w"));
}
bool in(const Site& s){const auto* p=(const uint8_t*)(g_base+s.rva);return p[0]==0xFF && p[1]==0x25;}
void the_start(){   // as gt_tick and hh_tick ask, one after the other
    START
    assert(gt_hook_install().empty());
    assert(hh_hook_install(g_hh_hook,S_HAIR_CAP,HH_PATCH_LEN,"MODMEE_HAIR_HOOK").empty());
    assert(hh_hook_install(g_hh_hook2,S_HAIR_SPH,HH_PATCH_LEN2,"MODMEE_HAIR_HOOK2").empty());
    assert(in(S_APPLY_OUTFIT) && in(S_HAIR_CAP) && in(S_HAIR_SPH));
}
std::string open_f5(){return VIEW;}
void first_lift(){  // as hl_set asks
    LIFT
    assert(st_hook_install().empty() && hl_jh_install().empty());
    assert(in(S_SKEL_POSE) && in(g_hl_jh[0].site) && in(g_hl_jh[1].site));
}
int since(int& at){const int n=holds-at;at=holds;return n;}
#define SAY(...) (printf(__VA_ARGS__),fflush(stdout))
int main(int argc,char** argv){
    const std::string what=argv[1];saved_folder=argv[2];int at=0;
    if(what=="count"){   // the usual day: how often is the game held?
        fresh(true);
        the_start();const int a=since(at);
        assert(!in(S_CAM_FINAL_SET) && !in(S_CAM_TO_VIEW) && "a saved character changes nothing at the start");
        assert(open_f5().empty() && in(S_CAM_FINAL_SET) && in(S_CAM_TO_VIEW));const int b=since(at);
        first_lift();const int c=since(at);
        SAY("holds: start %d, F5 opens %d, first lift %d; steps to list threads %zu\n",a,b,c,list_steps);
        assert(most_held==int(THREADS)-1);
        assert(a==1 && "the start holds the game once");
        assert(b==1 && "the first F5 holds the game once for both places of its camera");
        assert(c==1 && "the first lift holds the game once");
        assert(list_steps==3*(THREADS+1) && "only our own threads are walked through");
        the_start();assert(open_f5().empty());first_lift();assert(since(at)==0);   // everything is in: no hold again
    }
    #if NEW
    if(what=="early"){   // early_hooks=1 and F5 was used before: its two places go in at the start, F5 opens without a hold
        fresh(true);g_cfg.early_hooks=true;the_start();assert(since(at)==1 && in(S_CAM_FINAL_SET) && in(S_CAM_TO_VIEW));
        assert(count("editor view: made ready at the start (F5 was used before): yes")==1);assert(open_f5().empty());assert(since(at)==0);
    }
    if(what=="first"){   // early_hooks=1, never used F5: nothing for the camera at the start, one hold when it opens
        fresh(false);g_cfg.early_hooks=true;the_start();assert(since(at)==1 && !in(S_CAM_FINAL_SET) && !in(S_CAM_TO_VIEW) && !g_cvh && !g_cvh2);
        assert(open_f5().empty() && in(S_CAM_FINAL_SET) && in(S_CAM_TO_VIEW));assert(since(at)==1);
    }
    if(what=="off"){     // hooks_together=0: as 0.42.2, one hold each, and the list of the whole PC
        fresh(true);g_cfg.hooks_together=false;the_start();assert(since(at)==3 && !g_cvh);
        assert(open_f5().empty());assert(since(at)==2);first_lift();assert(since(at)==3);
        assert(list_calls==8 && list_steps==8*(THREADS+OTHERS+1));
    }
    if(what=="inside"){  // a thread stands in one of the places for two holds: only that place waits, the others are in after the first
        fresh(true);g_cfg.early_hooks=true;stands[9]=g_base+S_HAIR_CAP.rva+5;stays[9]=2;hooks_at_start();
        assert(since(at)==3 && in(S_APPLY_OUTFIT) && in(S_HAIR_CAP) && in(S_CAM_TO_VIEW));
        assert(count("1 of 5 places written")==1 && count("4 of 5 places written")==1);
        the_start();assert(since(at)==0);
        // guard: the camera's place is 14 bytes, its 15th byte belongs to the instruction the jump cuts
        stands[9]=g_base+g_hl_jh[1].site.rva;stays[9]=100;hl_hooks_together();   // it stays: given up after three, said by the installer
        assert(since(at)==3 && in(S_SKEL_POSE) && in(g_hl_jh[0].site) && !in(g_hl_jh[1].site));
        assert(st_hook_install().empty());assert(hl_jh_install()=="pose job: a thread stayed inside the routine's first bytes" && since(at)==20);
        stands.clear();stays.clear();assert(hl_jh_install().empty() && since(at)==1 && in(g_hl_jh[1].site));
    }
    if(what=="guard"){   // the byte behind the camera's jump counts too
        fresh(false);stands[4]=g_base+S_CAM_FINAL_SET.rva+14;stays[4]=1;assert(open_f5().empty());assert(since(at)==2 && in(S_CAM_FINAL_SET) && in(S_CAM_TO_VIEW));
    }
    if(what=="list"){    // the list of our own threads breaks off or is missing: the older one, and no handle is lost
        fresh(true);own_list=-1;the_start();assert(since(at)==1 && list_calls==1 && most_held==int(THREADS)-1);
        first_lift();assert(since(at)==1 && list_calls==2);
    }
    if(what=="none"){fresh(true);own_list=0;the_start();assert(since(at)==1 && list_calls==1);}
    if(what=="changed"){ // another mod changed one of the places: that one is refused, the others go in together
        fresh(true);g_cfg.early_hooks=true;*(uint8_t*)(g_base+S_CAM_FINAL_SET.rva)=0xE9;hooks_at_start();
        assert(since(at)==1 && in(S_APPLY_OUTFIT) && in(S_HAIR_SPH) && !in(S_CAM_TO_VIEW));
        assert(!open_f5().empty());assert(since(at)==0);   // and F5 says why, as before
    }
    if(what=="error"){   // something goes wrong while the game is held: every thread runs again, no handle is lost
        fresh(true);broken=true;bool out=false;try{hooks_at_start();}catch(int){out=true;}
        assert(out && since(at)==1 && held.empty() && open_handles.empty() && !g_gt_hook->installed);
        broken=false;assert(gt_hook_install().empty() && in(S_APPLY_OUTFIT));
    }
    if(what=="locked"){  // the code cannot be made writable: said once, nothing is booked as in place
        fresh(true);writable=false;hooks_at_start();assert(since(at)==1 && !g_gt_hook->installed);
        assert(gt_hook_install()=="could not make the code writable");assert(open_f5()=="could not make the code writable");
    }
    #endif
    assert(held.empty() && open_handles.empty());
    SAY("%s ok\n",what.c_str());
}
'''
for old_new, (before, now) in {'START': ('', 'hooks_at_start();'), 'LIFT': ('', 'hl_hooks_together();'),
                               'VIEW': ('[]{const auto w=cv_hook_install();return w.empty()?cv_hook2_install():w;}()', 'cv_hooks_install()')}.items():
    code = code.replace('    ' + old_new + '\n', '    ' + (now if new else before) + '\n').replace('return ' + old_new + ';', 'return ' + (now if new else before) + ';')

with TemporaryDirectory() as folder:
    exe = str(Path(folder)/'one_hold')
    subprocess.run(['clang++', '-std=c++20', '-O1', '-g', '-w', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-fms-extensions',
                    f'-DNEW={int(new)}', '-x', 'c++', '-', '-o', exe], input=code, text=True, check=True)
    for what in ('count', 'early', 'first', 'off', 'inside', 'guard', 'list', 'none', 'changed', 'error', 'locked')[:None if new else 1]:
        saved = Path(folder)/what
        saved.mkdir()
        done = subprocess.run([exe, what, str(saved)], capture_output=True, text=True, timeout=60)
        sys.stdout.write(done.stdout)
        if done.returncode:
            sys.exit(f'{what}: {done.stderr[:1500]}')
