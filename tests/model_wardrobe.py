"""Replay a paired primary-only wardrobe against the live survey and exclusivity code."""
from pathlib import Path
import subprocess
import tempfile

src = (Path(__file__).resolve().parents[1]/"source/src/characters/atlas.inc").read_text()
def section(start, end):
    i = src.index(start)
    return src[i:src.index(end, i)]

cpp = r"""
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
void logf(const char*,...){}
struct RawPool {uintptr_t storage,slots;uint32_t stride,capacity,mask;};
uintptr_t g_base=0,trigger=0;
const uintptr_t RVA_PED_POOL=0;
uint32_t *mutate=nullptr;
bool safe_read(uintptr_t p,void* dst,size_t size){
    if(!p)return false;
    if(trigger==p&&mutate){++*mutate;mutate=nullptr;}
    memcpy(dst,(void*)p,size);return true;
}
template<typename T> bool rd(uintptr_t p,T& dst){return safe_read(p,&dst,sizeof dst);}
struct Target{uintptr_t player,ped,dh;};
struct Desc {bool block=false;bool read(uintptr_t){return false;}bool shares(const Desc&)const{return false;}};
struct Match {uintptr_t sg=42,sh=43,params=44;Desc desc;};
""" + section("struct Generation {","struct Target {") + section("struct Lists {","struct Event {") + section("bool otherGroup(","unsigned select(") + r"""
struct Block{
    uintptr_t pad[3]{};
    Lists h{};
    uintptr_t primary[19*10]{},secondary[19*12]{},pieces[19*34]{};
    void set(unsigned n,bool full){
        h.componentCapacity=h.componentSize=h.primaryCapacity=h.primarySize=n;
        h.first=uintptr_t(primary);h.pieces=uintptr_t(pieces);
        h.secondaryCapacity=h.secondarySize=full?n:0;
        h.second=full?uintptr_t(secondary):0;
    }
};
static_assert(sizeof(Lists)==56);
int main(){
    uintptr_t peds[270][32]{},dh[3][100]{};
    uint32_t slots[270]{};
    RawPool pool{uintptr_t(peds),uintptr_t(slots),256,270,0xffff};
    auto base=uintptr_t(&pool);g_base=uintptr_t(&base);
    slots[1]=0xffff;slots[219]=0x5ffff;slots[269]=0x9ffff;
    peds[1][5]=uintptr_t(dh[0]);peds[219][5]=uintptr_t(dh[1]);peds[269][5]=uintptr_t(dh[2]);
    Target x{uintptr_t(peds[1]),uintptr_t(peds[269]),peds[269][5]};
    Block player,a,b;
    player.set(10,true);a.set(13,false);b.set(19,false);
    a.h.w60=7;b.h.w56=1065353216;b.h.w60=8455;
    dh[0][42]=uintptr_t(&player);dh[1][42]=uintptr_t(&a);dh[1][43]=uintptr_t(&b);
    auto scan=[&](){return exclusive(x,Match{},101);};
    auto check=[&](bool ok){assert(survey(x.player)==ok);assert(scan()==ok);};
    check(true);
    uintptr_t meshes[]{4001,4002,4003};
    RetiredKit retired{121,meshes,42};
    auto clean=[&](){return survey(x.player,&retired);};
    assert(clean());
    retired.handler=peds[219][5];assert(!clean());retired.handler=42;
    for(auto obj:{&a,&b,&player}){
        for(unsigned i=0;i<obj->h.componentSize;i++){
            auto& kit=obj->pieces[34*i+2];
            kit=121;assert(!clean());kit=0;
            for(int j=0;j<3;j++){
                auto& m=obj->primary[10*i+3*j];
                m=meshes[j];assert(!clean());m=0;
                if(obj==&player){
                    auto& second=obj->secondary[12*i+3*j];
                    second=meshes[j];assert(!clean());second=0;
                }
            }
        }
    }
    trigger=uintptr_t(&a.primary[0]);mutate=&a.h.w60;assert(!clean()&&!mutate);--a.h.w60;
    assert(clean());
    puts("PASS retired handler, private kit, mesh collisions and list mutation across both views");
    assert(a.h.problem()&&b.h.problem()&&!pendingSide(peds[219][5],0x150,a.h));
    assert(!survey(uintptr_t(peds[219])));
    auto orig=x.player;x.player=uintptr_t(peds[219]);assert(!scan());x.player=orig;
    for(auto obj:{&a,&b}){
        auto& h=obj->h;
        auto saved=h;
        for(auto p:{&h.secondaryCapacity,&h.secondarySize,&h.componentSize,&h.primaryCapacity,&h.primarySize}){
            ++*p;check(false);h=saved;
        }
        h.second=uintptr_t(obj->secondary);check(false);h=saved;
        h.first=0;check(false);h=saved;
        h.first=h.pieces;check(false);h=saved;
        for(unsigned i=0;i<h.primarySize;i++)for(unsigned j=0;j<3;j++){
            auto& group=obj->primary[i*10+j*3+1];
            group=42;assert(!scan());group=0;
        }
        trigger=uintptr_t(&b.primary[18*10+6]);mutate=&h.w60;assert(!scan()&&!mutate);h=saved;
    }
    b.set(19,true);check(false);
    a.set(13,true);check(true);
    b.secondary[18*12+7]=42;assert(!scan());b.secondary[18*12+7]=0;
    a.set(13,false);b.set(19,false);
    dh[1][43]=uintptr_t(&a);check(false);
    dh[1][43]=0;check(true);
    dh[1][42]=0;dh[1][43]=uintptr_t(&b);check(false);
    dh[1][42]=uintptr_t(&a);check(true);
    PrimaryPair pair{};assert(pair.allow(peds[219][5],0x150,uintptr_t(&a),a.h));
    assert(!pair.stable(peds[219][5]));
    assert(pair.allow(peds[219][5],0x158,uintptr_t(&b),b.h));
    assert(pair.stable(peds[219][5]));
    dh[1][43]=0;assert(!pair.stable(peds[219][5]));
    puts("PASS 13/19 pair, all 96 primary LOD conflicts, secondary conflict, player, mutation, partial headers and missing sides");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/"wardrobe"
    subprocess.run(["clang++","-std=c++20","-O1","-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all","-x","c++","-","-o",exe],
                   input=cpp.encode(),check=True)
    subprocess.run([exe],check=True)
