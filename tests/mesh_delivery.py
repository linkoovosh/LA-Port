"""Replay the actual garment writer with three synthetic levels and interrupted delivery."""
from pathlib import Path
import subprocess, tempfile
src=Path(__file__).resolve().parents[1]/'source/src'
cloth=(src/'clothmesh.inc').read_text()
def part(a,b):
    i=cloth.index(a)
    return cloth[i:cloth.index(b,i)]
code=r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>
#include "core/mesh.hpp"
double g_now=10;
void logf(const char*,...){}
struct Level { uint8_t header[128]; uint64_t word; } levels[3]{};
int writes=0,fail=0,change=0,race=0;
bool fm_copy(void* out,uintptr_t at,size_t n) {
    memcpy(out,reinterpret_cast<void*>(at),n);
    return true;
}
bool fm_write(uintptr_t at,const uint8_t* data,size_t n) {
    ++writes;
    assert(n==8);
    if(writes==fail)return false;
    memcpy(reinterpret_cast<void*>(at),data,n);
    if(writes==change)*reinterpret_cast<uint64_t*>(at)=999;
    if(writes==race)levels[0].word=888;
    return true;
}
''' + part('enum { CM_ALL','// model X, Y, Z of one word') + part('uint64_t cm_fnv(', '// is this a clothing block') + part('struct CmShape {','void cm_shape(') + r'''
// Geometry generation itself is covered in appearance.cpp.
bool cm_words(const CmLod& l,const CmVals& v,std::vector<uint64_t>& out,uint8_t* h,CmShape& st,bool){
    out={l.orig[0]+(v[0]<-.01f ? 200u : 100u)};
    memcpy(h,l.hdr,128);
    st.moved=1;
    return true;
}
''' + part('// Puts words','// still what we left') + r'''
CmPiece start(){
    CmPiece p;
    p.kind=1;p.id=9;p.regions[0]=true;
    g_cm_ours.clear();g_cm_lost.clear();
    g_cm_v[9][0]=-.005f;
    writes=fail=change=race=0;
    for(int i=0;i<3;++i){
        levels[i].word=i+1;
        CmLod l;
        l.at=uintptr_t(&levels[i]);l.n=1;l.orig={levels[i].word};
        p.lods.push_back(l);
    }
    return p;
}
int main(){
    for(int n=1;n<=3;++n) {
        auto p=start();fail=n;
        cm_apply(p);
        assert(p.unsettled && !p.has_applied && g_cm_ours.empty());
        for(int i=0;i<3;++i)assert(levels[i].word==i+1);
        const auto count=writes;cm_apply(p);assert(count==writes);
        ++g_now;cm_apply(p);
        assert(p.has_applied && !p.unsettled && g_cm_ours.size()==3);
        for(int i=0;i<3;++i)assert(levels[i].word==101+i);
        g_cm_v[9][0]=-.02f;
        writes=0;fail=n;cm_apply(p);
        assert(!p.has_applied && g_cm_ours.size()==3);
        for(int i=0;i<3;++i)assert(levels[i].word==101+i);
        ++g_now;writes=fail=0;g_cm_v.clear();cm_apply(p);
        assert(p.has_applied && g_cm_ours.empty());
        for(int i=0;i<3;++i)assert(levels[i].word==i+1);
        p=start();change=n;cm_apply(p);
        assert(p.unsettled && g_cm_ours.empty());
        for(int i=0;i<3;++i)assert(levels[i].word==(i+1==n?999:i+1));
        p=start();levels[n-1].word=444;cm_apply(p);
        assert(!writes && p.unsettled && levels[n-1].word==444);
    }
    auto p=start();race=3;cm_apply(p);
    assert(!p.has_applied && levels[0].word==888 && levels[1].word==2 && levels[2].word==3);
    p=start();p.lods[2].orig.clear();cm_apply(p);
    assert(!writes && !p.has_applied);
    puts("PASS 3 detail levels, failure at each write, previous edit, retry, reset, partial readback, ownership loss and incomplete input");
}
'''
with tempfile.TemporaryDirectory() as d:
    test=Path(d)/'mesh'
    subprocess.run(['clang++','-std=c++20','-I',src,'-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all',
                    '-x','c++','-','-o',test],input=code,text=True,check=True)
    subprocess.run([test],check=True)
