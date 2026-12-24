"""Actual pose writer and binder on synthetic held and freshly animated skeletons."""
import sys, tempfile, subprocess
from pathlib import Path
here=Path(__file__).resolve().parent
src=(Path(sys.argv[1]) if len(sys.argv)>1 else here.parent)/'source/src'
def part(file,begin,end):
    data=(src/file).read_text()
    i=data.index(begin)
    return data[i:data.index(end,i)]
new='struct CfIdentity' in (src/'fit.inc').read_text()
host=r'''
#include <cstdio>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <string>
#include "core/body_finish.hpp"
double g_now=10;
bool g_bs_on=false,g_load_now=false;
struct {bool on=false,cross=false,tick=false;uintptr_t ptr=0;} g_subj;
int played=0;
uintptr_t player_ptr(){return played+1;}
void logf(const char*,...){}
template<class T>bool rd(uintptr_t p,T& x){memcpy(&x,(void*)p,sizeof x);return true;}
bool safe_read(uintptr_t p,void* x,size_t n){memcpy(x,(void*)p,n);return true;}
''' + part('sculpt.inc','bool pose_base(','void fs_adjust(') + r'''
struct Buffer {float local[256][12]{},world[257][12]{};int16_t map[256]{};} buf[3];
struct Skel {uintptr_t ptr; char pad[0x1d4-sizeof(uintptr_t)]{};int count=256,n=256;} sk[3];
struct StSkel {uintptr_t obj=0,buf=0;unsigned count=256;int n=256;
 uintptr_t slot_tab(){return buf+513*48;}};
bool st_open(uintptr_t p,StSkel& s){
    if(!p||p>3)return false;
    s.obj=uintptr_t(&sk[p-1]);s.buf=sk[p-1].ptr;return true;
}
'''
fixture=(here/'appearance.cpp').read_text()
i=fixture.index('void update(uintptr_t){}')
host+=fixture[i:fixture.index('return -1;\n}',i)+len('return -1;\n}')]
host+=r'''
finish::Settings settings[2];
int epoch[3]={1,1,1},load=1;
bool safe=true;
int other=1;
#ifdef NEW
bool current(const CfIdentity& id){return id.lo==uint64_t(epoch[id.actor-1]);}
CfIdentity key(int i){
    if(i<0)return {};
    CfIdentity k;k.owner=i;k.actor=i+1;k.lo=epoch[i];k.hi=91+i;k.load=load;k.current=current;return k;
}
#endif
void tick(){
    g_now+=.05;
    g_finish=settings[played];g_finish_allowed=true;
#ifdef NEW
    cf_frame(key(played),key(other),settings[1-played],!safe);
#else
    g_cf_dirty=true;cf_tick();
#endif
}
void pose(int i){cf_pose(uintptr_t(&sk[i]));}
void fresh(int i){
    auto& b=buf[i];b={};sk[i].ptr=uintptr_t(&b);
    for(int j=0;j<256;++j){
        b.map[j]=j;b.local[j][4]=.12f;b.local[j][5]=.16f;
        for(int a=8;a<=10;++a)b.local[j][a]=1;
    }
}
bool near(float x,float y){return fabs(x-y)<1e-5;}
int check(int i){
    int misses=0;
    for(int j=0;j<int(std::size(CF_BONES));++j){
        auto b=CF_BONES[j];const auto& s=settings[i];auto v=buf[i].local[j];
        float want=b.field>=0?s.v[b.field]*.01f:1;
        if(!near(v[9],want)||!near(v[10],want))++misses;
        assert(v[8]==1);
    }
    if(!misses)for(int j=0;j<int(std::size(CF_BONES));++j){
        auto b=CF_BONES[j];
        if(b.grp>=0)assert(near(buf[i].local[j][5],.16f+settings[i].offset(b.name,b.grp)));
    }
    for(int j=std::size(CF_BONES);j<256;++j)assert(buf[i].local[j][9]==1&&buf[i].local[j][5]==.16f);
    return misses;
}
#ifdef NEW
#include "companion_world.inc"
#endif
int main(){
    for(int i=0;i<3;++i)fresh(i);
    assert(settings[0].parse("121 128 82 114 91 88 117 105 99 83 2 0 0 0 0",false));
    assert(settings[1].parse("85 89 119 103 112 97 128 84 116 52 4 0 0 0 0",true));
    tick();pose(0);assert(!check(0));
    // A new animation after switching erases held scale but not ordinary c controls.
    played=1;other=0;fresh(0);tick();pose(1);pose(0);
    int missed=check(0);printf("Lucia companion missing %d/11 body helpers after switch\n",missed);
    if(missed)return 19;
    for(int n=0;n<200;++n){
        played=1-played;other=1-played;
        if(n%3==0)fresh(played);
        if(n%4==0)fresh(other);
        tick();for(int k=0;k<25;++k){pose(0);pose(1);}
        assert(!check(0)&&!check(1));
    }
    auto before=settings[other];
    settings[other]={};tick();pose(other);assert(!check(other));
    settings[other]=before;tick();pose(other);assert(!check(other));
    safe=false;tick();fresh(0);fresh(1);pose(0);pose(1);
    assert(check(0)==11&&check(1)==11);
    safe=true;tick();pose(0);pose(1);assert(!check(0)&&!check(1));
    ++epoch[other];fresh(other);pose(other);assert(check(other)==11);
    other=-1;tick();pose(0);pose(2);assert(check(0)==11);
    other=0;tick();pose(0);assert(!check(0));
    ++load;fresh(0);fresh(1);tick();pose(0);pose(1);assert(!check(0)&&!check(1));
    const int b=st_bone_id("bm_l_butt");
    std::swap(buf[0].map[b],buf[0].map[255]);buf[0].local[b][9]=1;pose(0);
    assert(buf[0].local[b][9]==1&&buf[0].local[255][9]==1);
    fresh(0);tick();pose(0);assert(!check(0));
    settings[0].v[finish::Fit]=0;tick();pose(0);assert(!check(0));
#ifdef NEW
    settings[0].v[finish::Fit]=83;
    world();
#endif
    puts("PASS 200 switches, 10000 held poses, independent scales, release, undo, guard, reuse, reload and remap");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'companion'
    subprocess.run(['clang++','-std=c++20','-fsanitize=address,undefined','-fno-sanitize-recover=all',
        '-I',str(src),'-I',str(here),'-DNEW' if new else '-DOLD','-x','c++','-','-o',exe],input=host,text=True,check=True)
    sys.exit(subprocess.run([exe],cwd=tmp).returncode)
