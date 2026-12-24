"""Exercise production discovery, slot reuse and visibility across script ticks."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / "source/src"
plugin = (src / "plugin.cpp").read_text()
creator = (src / "creator.inc").read_text()
assert creator.count("g_lead_scan.tick();") == 1
assert creator.count("g_lead_scan.find(") == 2
assert creator.count("wself_unique(m,me,p,h)") == 2
code = r'''
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
namespace vise {
struct NativeHandle {
    uint64_t lo=0,hi=0;
    bool valid() const {return lo!=0;}
    bool operator==(const NativeHandle&) const = default;
};
}
using H=vise::NativeHandle;
''' + plugin[plugin.index("struct RawPool {"):plugin.index("static_assert(sizeof(RawPool)")] + r'''
struct Archetype {uint64_t pad[12], model;};
struct Ped {uint64_t pad[4]; uintptr_t arch; uint64_t tail[3];};
constexpr uint32_t n=16384;
constexpr uint64_t CC_DOLL_JASON=15;
uint64_t g_lucia_model=16;
uint32_t g_load_over_gen=0, states[n], other[n];
Archetype arch[n];
Ped peds[n];
RawPool raw{};
uintptr_t ptr=uintptr_t(&raw), g_base=uintptr_t(&ptr), RVA_PED_POOL=0;
bool g_load_screen=false,g_load_now=false,allow=true;
unsigned probes=0,bulk=0;
double g_now=0,clock_ms=0,cost=0;
double wd_ms(){return clock_ms;}
using SIZE_T=size_t;
int GetCurrentProcess(){return 1;}
bool short_read=false;
bool ReadProcessMemory(int,const void* at,void* dst,size_t size,size_t* got){
    if(!allow)return false;
    bulk+=size/4;
    *got=size-short_read;
    memcpy(dst,at,*got);
    return true;
}
''' + plugin[plugin.index("bool read_pool_states("):plugin.index("bool readable(",plugin.index("bool read_pool_states("))] + r'''
''' + plugin[plugin.index("struct TkLead {"):plugin.index("// Count device searches")] + r'''
struct { TkLead lead; } g_tkp;
template<class T>bool rd(uintptr_t at,T& out){
    if(at>=uintptr_t(peds)&&at<uintptr_t(peds+n)){++probes;clock_ms+=cost;}
    memcpy(&out,(void*)at,sizeof out);
    return true;
}
H entity_guid(uintptr_t p){return {p,states[(p-uintptr_t(peds))/sizeof(Ped)]};}
uintptr_t removed=0;
bool exists(H h){return h.lo!=removed;}
''' + plugin[plugin.index("template<class Visit>\nvoid visit_ped_pool"):plugin.index("uintptr_t ped_ptr_of(", plugin.index("void visit_ped_pool"))] + r'''
#include "lead_scan.inc"
int main(){
    auto& scan=g_lead_scan;
    raw.capacity=n; raw.mask=1; raw.slots=uintptr_t(states);
    raw.storage=uintptr_t(peds); raw.stride=sizeof(Ped);
    uint32_t one=0;
    assert(!read_pool_states(raw,n,&one,1) && !read_pool_states(raw,n-1,&one,2));
    assert(!read_pool_states(raw,0,nullptr,1) && !read_pool_states(raw,0,&one,0));
    auto bad=raw;bad.slots=UINTPTR_MAX-2;
    assert(!read_pool_states(bad,1,&one,1) && bulk==0);
    for(unsigned i=0;i<n;i++){
        states[i]=1;
        peds[i].arch=uintptr_t(arch+i);
        arch[i].model=22;
    }
    arch[0].model=arch[48].model=arch[n-1].model=LeadScan::lucia;
    arch[9].model=CC_DOLL_JASON;
    arch[97].model=g_lucia_model;
    H me=entity_guid(uintptr_t(peds));
    auto before=peds_of_model(LeadScan::lucia,me);
    assert(probes==n && before.size()==2);
    unsigned peak=0, ticks=0;
    auto step=[&]{
        probes=bulk=0;g_now+=.016;scan.tick();
        assert(probes<=48 && bulk<=2048);
        peak=std::max(peak,probes);
    };
    do{
        assert(scan.find(LeadScan::lucia,me).empty());
        step(); ++ticks; assert(ticks<=342);
    }while(!scan.ready);
    assert(ticks==342 && peak==48 && scan.find(LeadScan::lucia,me)==before);
    assert(g_tkp.lead.reads==342 && g_tkp.lead.passes==1 && !g_tkp.lead.failed);
    printf("PASS dense %u occupied slots, old peak %u model probes, new peak %u, %u ticks\n",n,n,peak,ticks);
    for(auto m:{CC_DOLL_JASON,g_lucia_model})
        assert(scan.find(m,me)==peds_of_model(m,me));
    step();
    assert(scan.cursor==48 && scan.find(LeadScan::lucia,me)==before);
    states[48]=3; // same model with a new generation
    assert(scan.find(LeadScan::lucia,me).size()==1);
    arch[n-1].model=44;
    assert(scan.find(LeadScan::lucia,me).empty());
    removed=uintptr_t(peds+9);
    assert(scan.find(CC_DOLL_JASON,me).empty());
    removed=0;
    ++g_load_over_gen;
    assert(scan.find(g_lucia_model,me).empty());
    step(); assert(!scan.ready && scan.cursor==48);
    raw.slots=uintptr_t(other);
    step(); assert(!scan.ready && scan.cursor==2048 && !probes);
    raw.capacity=0; step(); assert(!scan.cursor && !scan.ready);
    raw.capacity=n+1; step(); assert(!scan.cursor && !scan.ready);
    raw.capacity=32;raw.slots=uintptr_t(states);step();
    assert(scan.ready && scan.find(CC_DOLL_JASON,me).size()==1);
    step(); assert(!probes && !bulk);
    raw.stride+=8;assert(scan.find(CC_DOLL_JASON,me).empty());raw.stride-=8;
    g_load_screen=true; step();assert(!scan.ready);
    g_load_screen=false;cost=.14;step();assert(scan.cursor==2);
    allow=false;step();assert(!scan.ready && !scan.cursor);
    allow=true;cost=0;step();assert(scan.ready);
    g_now+=1;short_read=true;step();
    assert(!scan.ready && !scan.cursor && !probes && scan.published.empty());
    assert(g_tkp.lead.failed==2);
    short_read=false;g_load_now=true;step();assert(!scan.ready);
    g_load_now=false;raw.capacity=n;g_lucia_model=44;
    for(unsigned i=0;i<n;i++)states[i]=i%137==0 || i==n-1;
    ticks=0;
    do{step();++ticks;}while(!scan.ready && ticks<10);
    assert(scan.ready && ticks==8 && scan.find(g_lucia_model,me).size()==1);
    printf("PASS sparse %u slots in %u ticks, skip player, alternate models, stale handles, pool changes, loads, deadline and read failures\n",n,ticks);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/"leads"
    subprocess.run(["clang++","-std=c++20","-O1","-fsanitize=address,undefined",
                    "-I",str(src),"-x","c++","-","-o",exe],input=code,text=True,check=True)
    subprocess.run([exe],check=True)
