// A local catalogue fixture. The registrar owns its own state and tags.
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <map>
#include <fstream>
#include <sstream>
#include <set>
#include <string>
#include <vector>
#include "core/ink_composition.hpp"
using U=uint32_t;
struct Item{U h,v;bool operator==(const Item&)const=default;};
using Rows=std::vector<Item>;
struct Piece{int cat=38;} piece;
constexpr U WD_BASE=0x44e21c90,first=0x27aeeb44,second=0x67071aa5,slot=0xd1f1b4d,dummy=0x331e200d;
std::map<U,U> places;
Piece* wd_find(U id){return places.count(id)||id==first||id==second||id==dummy?&piece:nullptr;}
U wd_slot(U h){return places.count(h)?places.at(h):slot;}
bool contains(const Rows& r,U h){return std::any_of(r.begin(),r.end(),[&](Item x){return x.h==h;});}
bool safe_read(uintptr_t p,void* q,size_t n){if(!p)return false;memcpy(q,(const void*)p,n);return true;}
bool rd(uintptr_t p,U& u){return safe_read(p,&u,sizeof u);}
void logf(const char*,...){}
namespace ai{
struct Cat{U cnt=0;};
struct Lock{bool held=true;};
struct {int st=0;}g_rm;
bool cat_read(Cat& c);
uintptr_t cat_find(const Cat&,U,void* =nullptr,bool=false);
bool seh_insert(const void*);
}
namespace vise{using NativeHandle=uintptr_t;}
namespace imp{bool build_ok(std::string&){return true;}}
namespace imported::visual{bool live(){return false;}}
namespace iu{bool g_job=false;Rows g_ready;}
struct{bool busy(){return false;}}importSwitch;
struct{bool open=true,cmp=false;}g_cc;
struct{bool on=false;}g_pe;
U g_cc_who=42,g_who_played=42;
struct{bool on=true,cross=false;U real_who=42;uintptr_t ptr=77;}g_subj;
struct{U ink_edit=second;bool current(){return true;}}g_wd_fitting;
bool g_bs_sv=false,g_bs_sq=false,g_game_cut=false,g_bs_on=false,g_wear_cross=false,g_wd_bake_saved=false;
bool in_load(){return false;}
uintptr_t ped_ptr_by_handle(uintptr_t p){return p;}
int g_wd_copy=0,g_wd_keep=0;
struct{std::map<int,Rows> kinds;bool has(int n){return kinds.count(n)>0;}}g_wear;
namespace inkpair{void expand(Rows&,bool);}
#include "ink_pair.inc"
namespace ai{
struct Data{inkpair::Record r;U state=WD_BASE;};
std::map<U,Data> db;
void fill(U h,U place,U a,U b=0) {
    auto& d=db[h];auto& r=d.r;r.e.id=h;r.e.state=(uintptr_t)&d.state;r.e.place=place;
    r.e.states=r.e.capacity=1;r.e.tags=(uintptr_t)r.tag;r.e.size=r.e.limit=1;
    r.tag[0]={inkpair::decoration,0,b?2u:1u,b?2u:1u,(uintptr_t)r.values};
    r.values[0]=a;r.values[1]=b;
}
bool cat_read(Cat& c){c.cnt=U(db.size());return true;}
uintptr_t cat_find(const Cat&,U h,void*,bool){return db.count(h)?(uintptr_t)&db.at(h).r.e:0;}
bool seh_insert(const void* raw){
    const auto& e=*static_cast<const inkpair::Entry*>(raw);
    const auto& tag=*(const inkpair::Tag*)e.tags;
    assert(tag.name==inkpair::decoration && tag.count==2 && !db.count(e.id));
    auto v=(const U*)tag.values;fill(e.id,e.place,v[0],v[1]);return true;
}
}
int main(int argc,char** argv){
    ai::fill(first,slot,0x1a72f06c);ai::fill(second,slot,0x4fd32fd6);
    Rows logical={{1,22},{first,WD_BASE},{second,WD_BASE},{3,7}};
    g_wear.kinds[38]={logical[1],logical[2]};
    auto preview=[&]{return inkpair::request(logical,&g_wd_copy);};
    auto player=[&]{return inkpair::request(logical,&g_wd_keep);};
    assert(player()==logical && preview()==logical); // unknown layout
    ai::fill(dummy,0x12926679,0xd01b891c,0xab113790);
    for(bool* busy:{&g_bs_sv,&g_bs_sq,&g_game_cut,&g_bs_on,&g_wear_cross,&g_wd_bake_saved,&g_pe.on,&g_subj.cross,&iu::g_job,&g_cc.cmp}){
        *busy=true;assert(preview()==logical);*busy=false;
    }
    g_wd_fitting.ink_edit=0;assert(preview()==logical);g_wd_fitting.ink_edit=second;
    auto raw=preview();assert(raw.size()==3 && ai::db.size()==4 && raw.front()==logical.front() && raw.back()==logical.back());
    assert(player()==logical);auto row=raw;inkpair::expand(row,false);assert(row==logical&&player()==logical);
    row=raw;inkpair::observed(row,78);assert(row==logical&&player()==logical);
    row=raw;inkpair::observed(row,77);assert(row==logical&&player()==raw);
    for(int i=0;i<500;++i){assert(preview()==raw&&player()==raw);assert(ai::db.size()==4);}
    g_wear.kinds[38].pop_back();assert(player()==logical);
    g_wear.kinds[38].push_back(logical[2]);assert(player()==raw);
    g_cc_who=g_who_played=1;assert(player()==logical);g_cc_who=g_who_played=42;
    const auto key=raw[1].h;
    auto& slotTag=ai::db.at(key).r.tag[0];
    slotTag.count=1;row=raw;inkpair::observed(row,77);assert(row==raw && player()==logical);
    slotTag.count=2;ai::db.at(key).r.values[1]++;row=raw;inkpair::observed(row,77);assert(row==raw && player()==logical);
    assert(ai::db.at(first).r.values[0]==0x1a72f06c && ai::db.at(second).r.values[0]==0x4fd32fd6);
    if(argc==2){
        std::ifstream src(argv[1]);assert(src.good());
        std::map<U,std::vector<U>> at;
        std::set<U> all;
        std::string line;
        ai::db.clear();
        while(std::getline(src,line)){
            std::istringstream fields(line);
            U id=0,place=0,a=0,b=0;
            fields>>std::hex>>id>>place>>a; fields>>b;
            assert(id&&place&&a&&all.insert(id).second);
            places[id]=place;at[place].push_back(id);ai::fill(id,place,a,b);
        }
        assert(all.size()==780);
        int ok=0,fallback=0;
        for(const auto& [place,ids]:at)for(auto a:ids)for(auto b:ids)if(a!=b){
            inkpair::ledger.clear();inkpair::registered=false;
            logical={{1,22},{a,WD_BASE},{b,WD_BASE},{3,7}};
            g_wd_fitting.ink_edit=b;
            g_wear.kinds[38]={logical[1],logical[2]};
            auto& left=ai::db.at(a).r;auto& right=ai::db.at(b).r;
            auto expected=left.tag[0].count==1 && right.tag[0].count==1 && left.values[0]!=right.values[0];
            const auto pair=preview();
            if(!expected){assert(pair==logical);++fallback;continue;}
            assert(pair.size()==3 && !all.count(pair[1].h) && player()==logical);
            const auto& rec=ai::db.at(pair[1].h).r;
            assert(rec.e.place==place && rec.tag[0].count==2);
            assert((rec.values[0]==left.values[0]&&rec.values[1]==right.values[0])||
                   (rec.values[1]==left.values[0]&&rec.values[0]==right.values[0]));
            auto v=pair;inkpair::observed(v,77);assert(v.size()==4 && contains(v,a)&&contains(v,b));
            assert(player()==pair);
            ai::db.erase(pair[1].h);
            ++ok;
        }
        printf("PASS host records %d ordered pairs, %d unchanged native requests\n",ok,fallback);
        assert(ok==10524 && fallback==388 && ai::db.size()==780);
    }
    puts("PASS paired native record fixture, ownership, 10 busy states, actor check, missing and changed presets, 500 transfers");
}
