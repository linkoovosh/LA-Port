#include "core/ink_composition.hpp"
#include <cassert>
#include <cstdio>
#include <sstream>
#include <fstream>
#include <set>
#include <random>
using namespace modmee::ink;
struct Row {uint32_t h,v;bool operator==(const Row&)const=default;};
int main(int argc,char** argv) {
    std::vector<Design> selected={{0x27aeeb44,0xd1f1b4d,{0x1a72f06c}},{0x67071aa5,0xd1f1b4d,{0x4fd32fd6}},
      {0x76e451a0,0xbef4a1e0,{0x23dedcbe}},{0x02a95f3b,0x399fb475,{0xcc436d7f}},{0xcdf66351,0xbba335b4,{0xf8651c24}}};
    auto plan=compose(selected);
    assert(plan.size()==4);
    auto g=*std::find_if(plan.begin(),plan.end(),[](auto& p){return p.ids.size()==2;});
    assert(g.place==0xd1f1b4d && g.presets==std::vector<uint32_t>({0x1a72f06c,0x4fd32fd6}));
    const uint32_t base=0x44e21c90;
    std::vector<Row> before={{1,7},{2,9}};
    for(auto& d:selected)before.push_back({d.id,base});
    auto v=before;
    assert(encode(v,g,base)&&v.size()==6&&v[2].h==g.key());
    assert(!encode(v,g,base));
    auto corrupt=v;corrupt[2].v=0;assert(!decode(corrupt,g,base));
    corrupt=v;corrupt.push_back(v[2]);assert(!decode(corrupt,g,base));
    corrupt=v;corrupt.push_back(before[2]);assert(!decode(corrupt,g,base));
    assert(decode(v,g,base)&&v==before);
    assert(!decode(v,g,base));
    v.erase(v.begin()+3);assert(!encode(v,g,base));
    v=before;v[2].v=123;assert(!encode(v,g,base));
    v=before;v[2]=v[3];assert(!encode(v,g,base));
    v=before;v.push_back({g.key(),base});assert(!encode(v,g,base));
    selected.push_back(selected[0]);assert(compose(selected).empty());
    selected.back()={10,5,{0}};assert(compose(selected).empty());
    printf("PASS five designs, four entries, unchanged clothes, exact reverse mapping, collisions and removal\n");
    if(argc!=2)return 0;
    std::ifstream f(argv[1]);assert(f.good());selected.clear();
    std::string line;
    while(std::getline(f,line)){
        std::istringstream in(line);Design d;
        in>>std::hex>>d.id>>d.place;
        uint32_t x;while(in>>x)d.presets.push_back(x);
        selected.push_back(d);
    }
    plan=compose(selected);
    std::set<uint32_t> keys,unique;
    size_t pairs=0;
    for(auto& group:plan) {
        assert(keys.insert(group.key()).second);
        for(auto h:group.ids)assert(unique.insert(h).second);
        for(auto& a:selected)if(a.place==group.place)for(auto& b:selected)if(b.place==group.place&&a.id!=b.id){
            auto p=compose({a,b});assert(p.size()==1);
            assert(compose({b,a})==p);
            std::vector<Row> row={{1,2},{a.id,base},{b.id,base},{3,4}};
            assert(encode(row,p[0],base)&&row.size()==3&&decode(row,p[0],base)&&row.size()==4);
            assert(row.front().h==1&&row.back().h==3);
            ++pairs;
        }
    }
    assert(selected.size()==780&&unique.size()==780&&plan.size()==109);
    std::mt19937 rng(73);
    for(int n=0;n<100;++n) {std::shuffle(selected.begin(),selected.end(),rng);assert(compose(selected)==plan);}
    printf("PASS reference plan only, %zu ids in %zu placements, %zu ordered pairs, 100 shuffles\n",selected.size(),plan.size(),pairs);
}
