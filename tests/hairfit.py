"""Exercise the actual catalogue, active-choice query and random hair pool."""
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

src=Path(__file__).resolve().parents[1]/'source/src'
def fragment(file,start,end):
    t=(src/file).read_text()
    i=t.index(start)
    return t[i:t.index(end,i)]

code=r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <vector>
#include "wardrobe.inc"
#include "hairfit.inc"
struct Item { uint32_t h; };
struct WearSet {
    std::map<int,std::vector<Item>> kinds;
    bool has(int k)const{return kinds.count(k)!=0;}
} test;
WearSet& wd_cur(){return test;}
std::vector<Item> g_wd_seen;
int body=1;
int wd_body_sex(){return body;}
int wd_clothing_body(){assert(false && "Hair must use its own body lookup");return 0;}
bool wd_in_kind(int k,uint32_t h){
    for(auto p:wd::PIECES)if(p.h==h)return k==p.cat;
    return false;
}
std::vector<uint16_t> wd_kind_list(int k){
    std::vector<uint16_t> a;
    for(uint16_t i=0;i<std::size(wd::PIECES);++i)if(wd::PIECES[i].cat==k)a.push_back(i);
    return a;
}
bool wd_usable(const wd::Piece&){return true;}
const wd::Piece* wd_find(uint32_t h){
    for(const auto& p:wd::PIECES)if(p.h==h)return &p;
    return nullptr;
}
"""
code+=fragment('wear.inc','bool wd_fits(const wd::Piece&','struct WearSet')
code+=fragment('wear.inc','bool wd_garment(int k)','// modmee.ini wear_any')
code+=fragment('wear_ui.inc','uint32_t wd_worn_choice(','void wd_clothes_filter_row(')
code+=fragment('creator.inc','std::vector<uint16_t> su_rand_pool(','// kind k of the set')
code+=r"""
int main(){
    constexpr uint32_t mullet=0x30d31103, buzz=0xfbbf3287, choppy=0x5063c02a, cap=0xe7cf39d5;
    constexpr auto& t=hairfit::styles;
    for(size_t i=1;i<std::size(t);++i)assert(t[i-1].item<t[i].item);
    assert(hairfit::style(0).body==0 && !hairfit::randomStyle(0xffffffffu,1,true));
    for(auto p:wd::PIECES) {
        assert(wd_fits(p,0));
        if(p.h==mullet || p.h==buzz) assert(!wd_fits(p,1) && wd_fits(p,2));
        if(p.h==choppy)assert(wd_fits(p,1) && !wd_fits(p,2));
        if(p.cat!=31)for(int b=1;b<=2;++b)assert(wd_fits(p,b)==(!p.sex || b+p.sex==3));
    }
    g_wd_seen={{mullet},{cap}};
    assert(wd_hair_alternative(mullet,0,true)<0);
    assert(wd_hair_alternative(choppy,1,true)<0);
    assert(wd::PIECES[wd_hair_alternative(mullet,1,true)].h==choppy);
    assert(wd::PIECES[wd_hair_alternative(buzz,1,false)].h==0x1d013211);
    for(auto p:t)for(bool hasHat:{true,false}){
        int alt=wd_hair_alternative(p.item,3-p.body,hasHat);
        if(alt<0)continue;
        auto proposed=hairfit::style(wd::PIECES[alt].h);
        assert(proposed.family==p.family && proposed.body==3-p.body);
    }
    for(body=1;body<=2;body++){
        test.kinds.clear();
        auto with=su_rand_pool(31);
        assert(!with.empty());
        bool seen=false;
        for(auto i:with) {
            auto h=wd::PIECES[i].h;
            assert(hairfit::style(h).body==body && hairfit::style(h).hat && h!=mullet && h!=buzz);
            seen|=h==choppy;
        }
        assert(seen==(body==1));
        test.kinds[17]={};
        auto free=su_rand_pool(31);
        assert(free.size()>with.size());
        for(auto i:free)assert(hairfit::style(wd::PIECES[i].h).body==body);
        test.kinds[17]={{cap}}; test.kinds[31]={{choppy}};
        assert(su_rand_pool(31)==with && wd_worn_choice(test,31)==choppy);
        printf("PASS body %d, %zu styles, %zu with hat variant, all manual styles retained\n",body,free.size(),with.size());
    }
}
"""
with TemporaryDirectory() as d:
    exe=Path(d)/'hairfit'
    subprocess.run(['clang++','-std=c++20','-O2','-I',str(src),'-x','c++','-','-o',str(exe)],input=code.encode(),check=True)
    subprocess.run([str(exe)],check=True)
