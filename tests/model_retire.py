"""Part 2 GUESS (modmee.ini remove_now=1): the core's retire path against fake mapped slot modules.

Compiles the real findModule and retireSlot text from imported.inc with stand-ins for the Windows loader calls
(GetModuleHandleExW / GetProcAddress / FreeLibrary) and for models/slots.hpp copies(). No game, no real modules.
"""
from pathlib import Path
import re
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / 'source/src'
s = (src / 'imported.inc').read_text()
types = '\n'.join(re.search(r'^' + re.escape(k) + r'.*$', s, re.M).group(0)
                  for k in ('using Transfer=', 'using Step=', 'constexpr uint64_t magic='))
find = s[s.index('template<class Accept> bool findModule('):s.index('bool attach(){')]
start = s.index('using Retire=int(*)(uint64_t,int);')
end = s.index('\n', s.index('[[maybe_unused]] const bool retireHook'))
retire = s[start:end + 1]

cpp = r'''
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "characters/slot_kits.inc"
using DWORD=unsigned long;using BOOL=int;
using FARPROC=void(*)();
namespace vise{using NativeHandle=uint64_t;}
using H=vise::NativeHandle;
''' + types + r'''
struct Fake{std::wstring leaf;int slot=-1;uint32_t kit=0;bool mapped=true,exportRetire=true,live=true,retired=false,inUse=false;int refs=0,asked=0,retires=0;};
std::vector<Fake> mods;
using HMODULE=Fake*;
bool listOk=true;
std::vector<std::string> logs;
void logf(const char* f,...){char b[512];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);logs.push_back(b);}
struct {bool remove_now=true;} g_cfg;
int playing=-1;
bool slotInUse(int n){return n==playing;}
bool take(H,H,uintptr_t,uintptr_t,uint32_t){return false;}
DWORD GetCurrentProcessId(){return 4242;}
BOOL GetModuleHandleExW(DWORD,const wchar_t* leaf,HMODULE* out){
    for(auto& m:mods)if(m.mapped&&m.leaf==leaf){++m.refs;*out=&m;return 1;}
    *out=nullptr;return 0;
}
BOOL FreeLibrary(HMODULE h){assert(h&&h->refs>0);--h->refs;return 1;}
template<int I> int step(uint64_t mg,double,int,DWORD,Transfer,uintptr_t* p){
    auto& m=mods.at(I);
    if(mg!=magic||!m.live||m.retired)return -2;  // VISE shut it down / it retired: no log, every entry inert
    *p=m.kit;return 0;
}
template<int I> int retireExport(uint64_t mg,int mode){
    auto& m=mods.at(I);
    if(mg!=magic||(mode!=0&&mode!=1))return -2;
    if(m.retired||!m.live)return 1;
    if(m.inUse)return -4;
    if(mode==0){++m.asked;return 0;}
    m.retired=true;++m.retires;return 1;
}
template<int... I> constexpr auto steps(std::integer_sequence<int,I...>){return std::vector<Step>{&step<I>...};}
template<int... I> constexpr auto retires(std::integer_sequence<int,I...>){return std::vector<int(*)(uint64_t,int)>{&retireExport<I>...};}
const auto stepFns=steps(std::make_integer_sequence<int,16>{});
const auto retireFns=retires(std::make_integer_sequence<int,16>{});
FARPROC GetProcAddress(HMODULE h,const char* name){
    const int i=int(h-mods.data());
    if(std::string(name)=="modmee_character_step")return reinterpret_cast<FARPROC>(stepFns.at(i));
    if(std::string(name)=="modmee_character_retire_v1"&&h->exportRetire)return reinterpret_cast<FARPROC>(retireFns.at(i));
    return nullptr;
}
namespace mgs::models::slots {
// As models/slots.hpp copies(): the plain name first, then the VISE hot copies in module-list order.
template<class Each> bool copies(int n,Each each){
    for(auto& m:mods)if(m.mapped&&m.slot==n&&m.leaf.find(L".4242.asi")==std::wstring::npos)each(m.leaf);
    if(!listOk)return false;
    for(auto& m:mods)if(m.mapped&&m.slot==n&&m.leaf.find(L".4242.asi")!=std::wstring::npos)each(m.leaf);
    return true;
}
inline bool (*retire)(int n,bool now)=nullptr;
}
''' + find + retire + r'''
Fake& add(int slot,const std::wstring& tail,bool live=true,bool exportRetire=true,uint32_t kit=0){
    Fake m;m.leaf=L"modmee_character_"+std::to_wstring(slot)+tail;m.slot=slot;m.live=live;m.exportRetire=exportRetire;
    m.kit=kit?kit:kit32[slot];mods.push_back(m);return mods.back();
}
std::wstring found(int slot){
    std::wstring leaf;HMODULE held=nullptr;
    const bool ok=findModule(slot,[&](HMODULE h,Step,uintptr_t p,const std::wstring& l){assert(p==kit32[slot]);held=h;leaf=l;});
    if(held)FreeLibrary(held);  // the core keeps it (heldModule) until release()
    assert(ok==!leaf.empty());
    return leaf;
}
int main(){
    mods.reserve(16);  // fixed addresses: GetProcAddress maps a handle to its export by index
    assert(mgs::models::slots::retire==&retireSlot);
    // Slot 2: VISE shut down the plain copy, an older hot copy retired, a newer hot copy runs (and one with a wrong kit).
    add(2,L".asi",false);
    add(2,L".9.4242.asi").retired=true;
    add(2,L".5.4242.asi",true,true,0x1234u);
    add(2,L".2.4242.asi");
    assert(found(2)==L"modmee_character_2.2.4242.asi");
    assert(retireSlot(2,false)&&!mods[3].retired&&mods[3].asked==1);  // asking changes nothing
    // The wrong-kit copy also runs and has the export: it retires too (it is a copy of this slot's file).
    assert(retireSlot(2,true)&&mods[3].retired&&mods[2].retired&&mods[3].retires==1);
    assert(found(2).empty());  // every copy now answers step -2: the core never connects to a retired module
    assert(retireSlot(2,true)&&mods[3].retires==1);  // again: nothing left to retire, still free
    bool logged=false;
    for(auto& l:logs)logged|=l=="MODEL slot 2 copy modmee_character_2.2.4242.asi retire: 1";
    assert(logged);
    // Slot 3: an old module (no export) that still runs: only a restart frees it; nothing is retired.
    add(3,L".asi",true,false);
    assert(!retireSlot(3,false)&&!retireSlot(3,true)&&found(3)==L"modmee_character_3.asi");
    // Slot 4: an old module VISE already shut down holds nothing; the new hot copy retires.
    add(4,L".asi",false,false);
    add(4,L".3.4242.asi");
    assert(retireSlot(4,true)&&mods.back().retired);
    // Slot 5: one copy is in use (its character stands in the world): refused, and the free copy keeps running.
    add(5,L".asi");
    add(5,L".4.4242.asi").inUse=true;
    assert(!retireSlot(5,false)&&!retireSlot(5,true));
    assert(!mods[mods.size()-2].retired&&mods[mods.size()-2].retires==0&&found(5)==L"modmee_character_5.asi");
    // Slot 6: the switch off, the slot being played, a bad index or an unreadable module list: never.
    add(6,L".asi");
    g_cfg.remove_now=false;assert(!retireSlot(6,true)&&!mods.back().retired);g_cfg.remove_now=true;
    playing=6;assert(!retireSlot(6,false)&&!retireSlot(6,true)&&!mods.back().retired&&mods.back().asked==0);playing=-1;
    assert(!retireSlot(-1,true)&&!retireSlot(8,true));
    listOk=false;assert(!retireSlot(6,true));listOk=true;
    assert(retireSlot(6,true)&&mods.back().retired);
    // Slot 7: nothing mapped at all: nothing holds it.
    assert(retireSlot(7,false)&&retireSlot(7,true)&&found(7).empty());
    for(auto& m:mods)assert(m.refs==0);  // every reference taken is given back
    puts("PASS retire path: retired and shut-down copies skipped by findModule, newest live copy found, all copies asked first, "
         "old live module/in-use copy/switch off/slot played/unreadable list refused, references balanced");
}
'''
with tempfile.TemporaryDirectory() as d:
    out = Path(d) / 'retire'
    subprocess.run(['clang++', '-std=c++20', '-I', src, '-fsanitize=address,undefined', '-x', 'c++', '-', '-o', out],
                   input=cpp.encode(), cwd=d, check=True)
    subprocess.run([out], cwd=d, check=True)
