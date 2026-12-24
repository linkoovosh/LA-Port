"""Replay closed-editor script work, without a real game, keyboard or controller."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / "source/src"
plugin = (src / "plugin.cpp").read_text()
creator = (src / "creator.inc").read_text()

def part(s, left, right):
    i=s.index(left)
    return s[i:s.index(right,i)]

def program(p,c):
    start="bool script_table_readable(" if "bool script_table_readable(" in p else "uintptr_t program_at("
    return (part(p,start,"bool task_pin(") + part(p,"struct ProgStat {","std::string prog_text()") +
            part(c,"void cc_gone_tick()", "if (let_go < 0)") +
            "++restore;return;} ++editor; }\n" +
            part(c,"void cc_menu_controls()", "bool ok = true;") + "++controls; }\n")

for lap in ("script program","body layers","menu controls","ViceNet"):
    assert f'tk_lap("{lap}")' in plugin
assert 'tk_lap("start + ViceNet")' not in plugin
assert 'cc_gone_tick();' in creator
assert 'if (g_cc.open) {\n        cc_cam_tick();' in creator

common = r"""
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
constexpr uint64_t PED_TASK_TYPE_HASH=0x11223344;
struct Table {uintptr_t module;uint64_t pad;uint32_t begin,end;};
static_assert(sizeof(Table)==24);
uint8_t tls[0x1500]{},ctx[128]{},vt[64]{},prog[384]{},mod[64]{},records[136*16]{};
Table entries[2]{};
template<class T>void put(uintptr_t a,T x){memcpy((void*)a,&x,sizeof x);}
uintptr_t first=0,g_base=0;
int tlsReads=0;
int lookups=0,hashReads=0,restore=0,editor=0,controls=0,slotId=5;
double g_now=0;
template<class T>bool rd(uintptr_t a,T& out){
    if(a<0x10000)return false;
    if(a>=uintptr_t(records)&&a<uintptr_t(records)+sizeof(records))++hashReads;
    memcpy(&out,(void*)a,sizeof out);return true;
}
uintptr_t tls_block(int i){++tlsReads;return i==slotId?uintptr_t(tls):0;}
bool in_image(uintptr_t ptr){return g_base && (ptr==uintptr_t(vt)||ptr==uintptr_t(ctx));}
uintptr_t call_getter(uintptr_t,uintptr_t){++lookups;return uintptr_t(prog);}
struct CcDoll{enum{Off,On}st=Off;struct {bool valid()const{return false;}}h;}g_doll;
struct {bool open=false;}g_cc;
bool g_cc_gone_on=true,g_import_panel=false;
std::vector<int> g_cc_gone;
struct {bool pad=true,pad_lock=true;}g_cfg;
struct Page{int heartbeat,menu_open;};
struct {Page*page=nullptr;bool held=false;int closing=0;}g_cpad;
void cc_pad_release(){g_cpad.held=false;}
void init(uintptr_t address){
    first=address;
    put(uintptr_t(tls)+0x1478,uintptr_t(ctx));
    put(uintptr_t(ctx)+0x40,uintptr_t(mod));put(uintptr_t(ctx)+0x48,uintptr_t(mod));
    put(uintptr_t(ctx),uintptr_t(vt));put(uintptr_t(vt)+32,uintptr_t(ctx));
    put(uintptr_t(prog)+0x144,uint32_t(2));put(uintptr_t(prog)+0x148,first);
    put(first,Table{uintptr_t(mod),0,10,20});put(first+24,Table{uintptr_t(mod),0,20,36});
    put(uintptr_t(mod)+0x30,uintptr_t(records));
    put(uintptr_t(records)+136*14+16,PED_TASK_TYPE_HASH);
}
"""
mocks=r"""
using SIZE_T=size_t;
int GetCurrentProcess(){return 0;}
bool fail=false,partial=false;
int copies=0;
bool ReadProcessMemory(int,const void* p,void* dest,size_t n,size_t* got){
    ++copies;assert(n==24);
    if(fail)return false;
    assert(uintptr_t(p)==first);
    *got=n-partial;memcpy(dest,p,*got);return true;
}
void InterlockedIncrement(int* p){++*p;}
void InterlockedExchange(int* p,int v){*p=v;}
"""
main=r"""
int main(){
    init(uintptr_t(entries));
    // Before find_image succeeds, no script can be validated, even if a
    // plausible context is present. Never sweep unrelated TLS slots here.
    for(int i=0;i<3;++i)prog_note();
    int coldSlot=9;
    assert(!task_token(PED_TASK_TYPE_HASH,coldSlot) && coldSlot==-1);
    printf("pre-image TLS reads %d, getters %d, table reads %d\n",tlsReads,lookups,copies);
    fflush(stdout);
    assert(!tlsReads && !lookups && !copies && !g_prog_can && g_progs.empty());
    g_base=uintptr_t(vt);
    // Cold table has the requested task only in the second row.
    prog_note(); assert(g_prog_can); lookups=copies=hashReads=0;
    for(int i=0;i<729;++i){
        g_now+=.016;
        prog_note();cc_menu_controls();cc_gone_tick();
        assert(g_prog_can);
    }
    assert(lookups==729 && copies==729 && hashReads==729);
    const int before=tlsReads;
    g_base=0;prog_note();
    assert(!g_prog_can && tlsReads==before && copies==729);
    g_base=uintptr_t(vt);prog_note();assert(g_prog_can);
    assert(!controls && !restore && !editor);
    g_cc_gone.push_back(1);cc_gone_tick();assert(restore==1);
    g_cc_gone.clear();cc_gone_tick();assert(restore==1);
    g_cc.open=true;cc_menu_controls();cc_gone_tick();assert(controls==1&&editor==1);
    g_cc.open=false;cc_menu_controls();assert(controls==1);
    int slot=-1;
    slotId=13;assert(task_token(PED_TASK_TYPE_HASH,slot)==34&&slot==13);
    // Same program and table pointer, module records recycled.
    put(uintptr_t(records)+136*14+16,uint64_t(0));
    prog_note();assert(!g_prog_can);
    put(uintptr_t(records)+136*3+16,PED_TASK_TYPE_HASH);
    assert(task_token(PED_TASK_TYPE_HASH,slot)==13);
    partial=true;prog_note();assert(!g_prog_can && !task_token(PED_TASK_TYPE_HASH,slot));
    partial=false;fail=true;prog_note();assert(!g_prog_can);
    fail=false;slotId=2;prog_note();assert(g_prog_can);
    put(uintptr_t(prog)+0x144,uint32_t(65));prog_note();assert(!g_prog_can);
    put(uintptr_t(prog)+0x144,uint32_t(0));prog_note();assert(!g_prog_can);
    put(uintptr_t(prog)+0x144,uint32_t(2));put(uintptr_t(prog)+0x148,UINTPTR_MAX-8);
    assert(!task_token(PED_TASK_TYPE_HASH,slot));
    puts("PASS 729 idle ticks, one 24-byte script read per tick, zero menu claims, cleanup, slot changes, reused tasks and short reads");
}
"""
if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        exe=Path(work)/"idle"
        code=common+mocks+program(plugin,creator)+main
        subprocess.run(["clang++","-std=c++20","-O1","-fsanitize=address,undefined","-fno-sanitize-recover=all","-x","c++","-","-o",str(exe)],input=code,text=True,check=True)
        subprocess.run([exe],check=True)
