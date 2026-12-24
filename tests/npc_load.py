"""#113: a person saved in the editor can be loaded again, whatever outfit number their file holds.

The game gives a person's pieces only while the outfit they come from is in memory. Up to 0.41.2 someone picked from the
list was saved with the pieces of their record beside the outfit of the editor's fresh copy, and someone in another
person's look with no outfit at all: the game refused pieces and the load ended without a word.
"""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
fixture=(root/'tests/npc_variants.py').read_text()
exec(fixture[:fixture.index('with tempfile.TemporaryDirectory() as d:')])
code=code[:code.index('int main(')]
code+=r'''
// Tells the same things about 0.41.2, which has neither the reason nor the search.
auto reason=[](auto& u)->std::string{ if constexpr(requires{u.why;}) return u.why; else return ""; };
auto reads=[](auto& u)->int{ if constexpr(requires{u.find;}) return int(u.find.tried); else return 0; };
int failures=0;
#define TELL(ok,...) do{++checks; if(!(ok)){++failures;printf("FAILED: ");printf(__VA_ARGS__);puts("");}}while(0)
void clear(){
    ui=Browser{};g_pe={};g_doll={};g_npc=CcNpc{};pool.clear();memory.clear();home.clear();owners.clear();
    g_cc.page=P_PEOPLE;loaded=true;refuse=incomplete=unstable=false;most=0;streaming=.4;g_now+=100;
}
// The person as sharing_npc.inc `current` writes them: one list of pieces, no appearance read.
L saved(uint32_t kit,unsigned v){
    L x=sample(v);
    x.kit=kit;x.appearance.clear();x.hair.clear();x.hairRead=false;x.size=0;
    return x;
}
struct Run {Result r=Result::Waiting;double took=0;bool usable=false;};
// Load to the end, the way creator.inc calls prepare(): the copy starts in the clothes of the outfit it is made in.
Run load(const L& x,unsigned wearing=0){
    Run out;
    CHECK(start(x));
    setup();
    copy=sample(wearing);
    copy.kit=g_npc.worn_kit?g_npc.worn_kit:5;
    if(g_npc.worn_kit)hold_outfit(21,g_npc.worn_kit);
    g_doll.at=g_now;
    const double from=g_now;
    while(out.r==Result::Waiting && g_now-from<200){g_now+=.05;out.r=prepare(g_doll);}
    out.took=g_now-from;
    if(out.r!=Result::Ready){if(coll_valid(g_doll.coll))coll_release(g_doll.coll);return out;}   // as creator.inc does
    g_doll.st=CcDoll::On;g_pe.on=true;g_pe.session=17;g_pe.model=copy.model;
    attach();apply_controls();g_pe.base_ok=true;
    g_now+=2;tick();
    out.usable=ui.checked && ui.equipped;
    return out;
}
int main(){
    setvbuf(stdout,nullptr,_IONBF,0);
    kits={{5,false},{99,true},{101,false},{102,false},{103,false}};list.n=kits.size();
    g_cc.open=true;
    // 1. From the list: the record's pieces are from outfit 102, the file says 5 (the fresh copy's).
    clear();
    for(auto h:{3u,4u})home[h]={21,102};
    auto r=load(saved(5,3),7);
    TELL(r.r==Result::Ready && r.usable,"the file names outfit 5, the clothes are from 102: not loaded (%.1f s, \"%s\")",r.took,reason(ui).c_str());
    if(r.r==Result::Ready){
        CHECK(copy.outfit==saved(5,3).outfit && r.took<10);
        CHECK(ui.target.kit==102 && g_pe.kit==102 && g_npc.worn_kit==102);      // told right from now on, for the world too
        L kept;CHECK(L::decode(g_pe.variant,kept) && kept.kit==102);
        CHECK(memory.count({21,102}) && !memory.count({21,99}) && !memory.count({21,101}) && most<=3);
        printf("wrong outfit number: loaded in %.1f s after %d outfits, at most %zu in memory\n",r.took,reads(ui),most);
    }
    // 2. The same with a number the model no longer lists, and with none.
    for(auto kit:{0u,777u}){
        clear();
        for(auto h:{3u,4u})home[h]={21,103};
        r=load(saved(kit,3),7);
        TELL(r.r==Result::Ready && r.usable,"outfit %u: not loaded (%.1f s)",kit,r.took);
    }
    // 3. In somebody's look: the pieces are another model's (20), known to the shipped table.
    clear();
    for(auto h:{1u,2u,3u})home[h]={20,99},owners[h]=20;
    r=load(saved(0,3),7);
    TELL(r.r==Result::Ready && r.usable,"in the look of another person: not loaded (%.1f s)",r.took);
    // 4. Clothes from two outfits at once.
    clear();
    home[3]={21,101};home[4]={21,103};
    r=load(saved(5,3),7);
    TELL(r.r==Result::Ready && r.usable,"clothes from two outfits: not loaded (%.1f s)",r.took);
    if(r.r==Result::Ready)CHECK(memory.count({21,101}) && memory.count({21,103}) && !memory.count({21,102}));
    // 5. A record holds both reads in one list: a piece only the appearance read has does not end the load.
    clear();
    {
        auto x=saved(99,3);
        x.outfit.push_back({9,1});                   // e.g. brows: in the appearance read of the body only
        g_now+=1;
        CHECK(start(x));setup();copy=sample(7);
        g_doll.at=g_now;
        Result now=Result::Waiting;
        for(double from=g_now;now==Result::Waiting && g_now-from<60;){
            g_now+=.05;
            now=prepare(g_doll);
            if(contains(copy.outfit,9)){std::erase_if(copy.outfit,[](auto i){return i.h==9;});copy.appearance={{1,3},{9,1}};}
        }
        TELL(now==Result::Ready,"a piece of the appearance read alone: not loaded");
    }
    // 6. A piece the game hides on the dressed body: loaded, and told.
    clear();
    {
        auto x=saved(99,3);
        for(uint32_t h=20;h<40;++h)x.outfit.push_back({h,1});
        CHECK(start(x));setup();copy=sample(7);
        g_doll.at=g_now;
        Result now=Result::Waiting;
        double from=g_now;
        while(now==Result::Waiting && g_now-from<60){
            g_now+=.05;
            now=prepare(g_doll);
            std::erase_if(copy.outfit,[](auto i){return i.h==25;});
        }
        TELL(now==Result::Ready,"the game hides one of 24 pieces: not loaded");
        if(now==Result::Ready){
            g_doll.st=CcDoll::On;g_pe.on=true;g_pe.session=17;g_pe.model=21;attach();apply_controls();g_pe.base_ok=true;g_now+=2;tick();
            CHECK(ui.equipped);
            CcView v;rows(v);
            CHECK(std::any_of(v.rows.begin(),v.rows.end(),[](auto& row){return row.name.find("left 1 of the saved pieces off")!=std::string::npos;}));
            copy.outfit[0].h=copy.appearance[0].h=77;g_now+=2;tick();CHECK(!ui.equipped);   // another body is never taken for them
        }
    }
    // 7. Clothes no outfit brings back: an end, the reason told, nothing left in memory or half built.
    clear();
    home[3]={21,4444};
    r=load(saved(5,3),7);
    TELL(r.r==Result::Failed && r.took<30 && reason(ui).find("1 of the 4")!=std::string::npos,"refused for good: %.1f s, reason \"%s\"",r.took,reason(ui).c_str());
    CHECK(pool.empty());
    g_doll={};tick();
    TELL(g_cc_note.find("1 of the 4")!=std::string::npos,"the player reads \"%s\"",g_cc_note.c_str());
    // 8. An outfit that never comes in is passed over; a loading screen ends the search.
    clear();
    streaming=1e9;home[3]={21,102};
    r=load(saved(5,3),7);
    TELL(r.r==Result::Failed && r.took<80,"nothing comes into memory: %.1f s",r.took);
    clear();
    home[3]={21,103};
    CHECK(start(saved(5,3)));setup();copy=sample(7);g_doll.at=g_now;
    g_now+=1;CHECK(prepare(g_doll)==Result::Waiting);
    ++g_load_over_gen;CHECK(prepare(g_doll)==Result::Failed);
    TELL(reason(ui).find("loading screen")!=std::string::npos,"a loading screen: reason \"%s\"",reason(ui).c_str());
    if(failures){printf("%d of %d checks failed\n",failures,checks);return 1;}
    printf("PASS saved people load again: wrong, unknown and missing outfit, another person's look, two outfits, hidden piece, honest end (%d checks)\n",checks);
}
'''
# A record of a person tells the outfit from now on; one from before reads as before.
record=r'''
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
namespace fs=std::filesystem;
struct Item {uint32_t h=0,v=0;bool operator==(const Item&) const=default;};
fs::path g_dir=".";
#define swprintf(b,n,f,m) swprintf(b,n,L"modmee_person_%016llx.txt",m)
FILE* _wfopen(const char* f,const wchar_t* mode){return fopen(f,mode[0]=='r'?"rb":"wb");}
bool src_adult(const std::vector<Item>&,uintptr_t,uint64_t,std::string&,float){return true;}
bool contains(const std::vector<Item>& v,uint32_t h){for(auto i:v)if(i.h==h)return true;return false;}
'''+part(plugin,'struct PersonRead {','// People the adult check refused when everyone was read')+part(plugin,'bool person_load(uint64_t model, PersonRead& r','uint64_t g_src_active = 0;')+r'''
struct {uintptr_t ptr=0;} dummy;
bool is_body_mesh(uint32_t h){return h==2;}
namespace zt {constexpr uint32_t HEADS[]={1};}
template<size_t N> bool in(const uint32_t (&a)[N],uint32_t h){for(auto x:a)if(x==h)return true;return false;}
'''+part(editor,'struct CcNpc {','bool g_npc_browse = false;')+r'''
int main(){
    PersonRead r{21,1.7f,1.f,{{1,0},{2,0},{3,4}},{{7,.5f}},true,102},back;
    person_save(r);
    assert(person_load(21,back) && back.kit==102 && back.items==r.items && back.sure);
    FILE* f=fopen(person_file(21).c_str(),"wb");
    fputs("person 0000000000000015 1.700000 1.000000\nitem 00000001 00000000\nitem 00000002 00000000\nitem 00000003 00000004\nsure 1\n",f);
    fclose(f);
    assert(person_load(21,back) && back.kit==0 && back.items==r.items && back.sure);
    // Their own clothes and the outfit these are from go together.
    g_npc.worn=r.items;g_npc.fresh={{1,0},{2,0},{8,1}};g_npc.fresh_kit=5;
    g_npc.worn_kit=102;assert(npc_own()==r.items && npc_own_kit()==102);
    g_npc.worn_kit=0;assert(npc_own_kit()==5);
    g_npc.worn_kit=102;g_npc.worn[0].h=9;assert(npc_own()==g_npc.fresh && npc_own_kit()==5);   // another body on them: the fresh copy's own
    puts("PASS a person's record keeps the outfit; older records read as before");
}
'''
with tempfile.TemporaryDirectory() as d:
    bad=[]
    for name,text in (('load',code),('record',record)):
        exe=Path(d)/name
        built=subprocess.run(['clang++','-std=c++20','-fsanitize=address,undefined','-fno-sanitize-recover=all','-Wno-macro-redefined',
                              '-I',src,'-x','c++','-','-o',exe],input=text,text=True)
        if built.returncode or subprocess.run([exe],cwd=d).returncode: bad.append(name)
    assert not bad,bad
assert "g_npc.worn = r.items, g_npc.worn_kit = r.kit" in editor
