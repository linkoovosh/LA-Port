"""Compile Modmee's wardrobe discovery, search and sidebar code with an offline outfit API."""
import subprocess
import tempfile
from pathlib import Path

src = Path(__file__).resolve().parents[1] / "source/src"


def part(file, start, end):
    text = (src / file).read_text()
    a = text.index(start)
    return text[a:text.index(end, a)]


code = r'''
#include <algorithm>
#include <cassert>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "zrox_tables.hpp"
#include "core/favorites.hpp"
extern bool g_wd_wear_any;  // wear.inc (wear_any)
''' + part('plugin.cpp', 'struct Item {', 'bool g_pool_ok') + part(
    'plugin.cpp', 'template <size_t N>\nbool in(', 'bool is_known_identity('
) + '#include "face_copy.inc"\n' + part('wear.inc', '#include "wardrobe.inc"', 'double wd_ms()') + part(
    'wear.inc', '#include "people_pieces.inc"', '// The game takes a put-on'
) + part('wear.inc', 'constexpr int WD_XARG', '// fits the body:') + part(
    'wear.inc', 'struct WdPage {', 'static_assert(std::size(WD_SHORT)') + r'''
std::unordered_map<uint32_t,uint32_t> g_wd_slot;
std::unordered_map<uint32_t,int> g_wd_slot_kind;
std::vector<std::vector<uint32_t>> g_wd_kind_slots(WD_N);
int appear_sub(uint32_t h){return h==19 ? 20 : -1;}
''' + part('wear.inc', 'uint32_t wd_slot(uint32_t h)', '// the catalog piece a worn') + part(
    'wear.inc', 'void wd_more_places()', 'void wd_places_build('
) + part('wear.inc', 'int wd_kind_by_page(', '// A hair style the game') + r'''
bool busy=false, held=false, reject=false;
size_t releases=0;
uint32_t current=0;
std::unordered_set<uint32_t> probes;
uint32_t coll_new(){assert(!held); held=!busy; return held?1:0;}
bool coll_valid(uint32_t c){return c==1;}
bool coll_insert(uint32_t c,uint32_t h,uint32_t v){
    assert(held && c==1 && v==WD_BASE && probes.insert(h).second);
    current=h;
    return !reject || h!=2;
}
std::vector<Item> coll_items(uint32_t c,bool* complete=nullptr){if(complete)*complete=true;
    assert(held && c==1);
    if(reject && current==3) return {};
    if(reject && current==4) return {{5,WD_BASE}};
    if(reject && current==5) return {{5,WD_BASE},{6,WD_BASE}};
    return {{current,WD_BASE}};
}
void coll_release(uint32_t c){assert(c==1 && held); held=false; ++releases;}
void logf(const char*,...){}
#include "wardrobe_more.inc"
std::string wd_lower(std::string);
int wd_body_sex(){return 1;}
#include "stock_rows.inc"
''' + part('wear_ui.inc', 'std::string wd_lower(', '// the body in the editor') + r'''
''' + part('wear_ui.inc', 'struct WdExtraBuild {', '// Publication and read health') + r'''
static int remaining;
double test_clock(){return --remaining <= 0 ? 1.0 : 0.0;}
void build_search(){
    WdExtraBuild build;
    build.reserve();
    assert(g_wd_extra.empty() && g_wd_extra_of.empty());
    g_wd_extra_done=false;
    int yields=0;
    while(true) {
        remaining=37;
        if(build.finish({test_clock,1.0})) break;
        assert(!g_wd_extra_done && g_wd_extra.empty() && g_wd_extra_of.empty() && !held);
        assert(++yields < 100000);
    }
    assert(yields>0);
    build.publish();
    assert(g_wd_extra_done);
    for (const auto& bucket:g_wd_extra_kind) {
        auto reference=bucket;
        std::sort(reference.begin(),reference.end());
        std::stable_sort(reference.begin(),reference.end(),[](auto a,auto b){
            const auto& x=g_wd_extra[a]; const auto& y=g_wd_extra[b];
            if(x.featured!=y.featured) return x.featured && (!y.featured || x.featured<y.featured);
            if(bool(x.model)!=bool(y.model)) return x.model!=0;
            return x.label<y.label;
        });
        assert(reference==bucket);
    }
    printf("PASS private rows and stable order after %d forced yields\n",yields);
}
struct {bool on=false;} g_pe;
bool wd_garment(int);
bool wd_extra_usable(uint32_t);
int wd_clothing_body();
''' + part('wear.inc', 'inline bool wd_fits_sex(', '// is a worn piece') + part(
    'wear.inc', 'bool wd_usable(', '// What a body wears with the set'
) + part('wear_ui.inc', 'const std::vector<uint16_t>& wd_kind_list(', "// ---- People's own pieces") + part(
    'wear_ui.inc', '// the kinds of a page', '// A main character'
) + r'''
int tabs(int page, int kind, int sex){
    const auto list=wd_page_kinds(page,sex);
    return std::count(list.begin(),list.end(),kind);
}
double g_now=10;
''' + part('wear.inc','struct WdOff {','void wd_extra_refused(') + part('wear.inc','bool wd_extra_usable(', '// A row of a wardrobe list') + r'''
uint32_t g_cc_who=11;
int simulated_body=1;
int wd_main_sex(uint32_t){return simulated_body;}
int wd_clothing_body(){return simulated_body;}
''' + part('wear.inc','bool wd_garment(int k)','// Only fill unoccupied, compatible clothing slots.') + r'''
enum { A_NONE=0, A_WD_JUMP=1, A_WD_KIND, A_WD_DEFAULT, A_WD_NONE, A_WD_PIECE };
bool g_hc_game_list=false, g_wd_keep_search=false;
int g_wd_sel[WD_NPAGES]{};
struct {int top=0; std::string search;} g_cc;
int wd_ui_sex(){return 1;}
void choose(int act,int arg,int chip=-1){
    switch(act){
''' + part('wear_ui.inc', '    case A_WD_JUMP:', '    case A_WD_ALL:') + r'''
    }
}
bool g_npc_browse=false;
struct { bool ui3=false; } g_cfg;  // ui3 (12-19): cc_ui3_on reads the switch; 0.40 layout here
struct CcRow {
    int arg=-1, pic=0;
    std::string count;
    int gx=0, tag=0, wk=0;
    uint32_t key=0;
    std::string var,sub; int act=A_NONE; bool on=false,garment_pick=false;
};
struct View {std::vector<CcRow> rows; std::string keys; int card_style=1;};
struct InkLocation {std::string terms;};
InkLocation su_ink_location(uint32_t,int){return {};}
bool g_grid_retry=false,g_wear_cross=false;
bool wd_hidden_fit(uint32_t){return false;}
void arrange_cards(std::vector<CcRow>&,size_t,int){}
void cc_row(View& v,int,const std::string&,int act=0,int arg=-1,const std::string& count={},bool=false){
    v.rows.push_back({act==A_WD_JUMP ? arg : -1,0,count});
}
std::vector<Item> g_wd_seen;
bool contains(const std::vector<Item>& items,uint32_t h){return wd_item_in(items,h);}
bool hc_kind_on(int){return false;}
bool cr_default_on(const WearSet&,int){return false;}
std::string cr_default_word(){return "Default";}
constexpr int SU_GRID_COLS=3;
int g_su_col0=0;
void su_wd_cards(View&,int,const std::vector<uint16_t>&,const std::vector<uint32_t>&,size_t,const std::vector<Item>*){}
''' + part('wear_ui.inc','bool hc_wheel_only(', '\n') + r'''
using WdFavorites=modmee::wardrobe::Favorites;
WdFavorites g_wd_favorites;
#include "core/editor_options.hpp"
modmee::editor::Recent g_wd_recent;
bool g_wd_recent_only=false;
bool g_wd_favorites_only=false;
''' + part('wardrobe_favorites.inc','uint64_t wd_favorite_key(', 'void wd_toggle_favorite(') + r'''
std::vector<uint32_t> search(int page,int k,int sex,const std::string& text,View& v){
    const auto kinds=wd_page_kinds(page,sex);
    const std::string kn=WD_SHORT[k];
    g_cc.search=text;
    const WearSet w;
    const bool decided=false, none=false, wheel=hc_wheel_only(k);
    const std::vector<Item>* selection=nullptr;  // This search fixture opens with no picks.
''' + part(
    'wear_ui.inc', '    const WdSearch q(g_cc.search);', '    char b[128];'
) + r'''
    // Run both result layouts, including any early return from the presets list.
    auto render=[&](){
''' + part('wear_ui.inc','    char b[128];\n    snprintf(b, sizeof b, "%zu %s", n,', '\n}\n// a change: the copy follows') + r'''
    };
    render();
    std::vector<uint32_t> found;
    if(lucia_hair) found.push_back(lucia_hair->h);
    for(auto i:rows) found.push_back(wd_arg_item(i).h);
    for(auto i:xrows) found.push_back(wd_arg_item(WD_XARG+int(i)).h);
    assert(found.size()==n && xn==xrows.size());
    return found;
}
constexpr int CC_UNNAMED=7;
int FS_N=36;
std::vector<int> g_cc_groups={2,CC_UNNAMED,5};
''' + part('creator.inc', 'enum CcPage {', 'constexpr int A_WHO_CARD') + part(
    'creator.inc', 'constexpr int P_SETTINGS =', 'bool cc_fs_scale('
) + r'''
void pages(bool npc, int anchor){
    g_pe.on=npc;
    const auto p=cc_pages();
    assert(std::count(p.begin(),p.end(),P_BODY)==1 && cc_tab_of(P_BODY)==cc_tab_of(anchor)+1);
    assert((std::find(p.begin(),p.end(),P_FACE)!=p.end())==(!npc && FS_N>0));
    for(size_t i=0;i<p.size();++i) assert(cc_page_of(i)==p[i] && cc_tab_of(p[i])==int(i));
}
int main(){
    assert(!tabs(3,5,1) && tabs(3,5,2)==1);
    pages(false,P_FACE);
    FS_N=0; pages(false,P_PEOPLE);
    g_npc_browse=true;
    assert((cc_pages()==std::vector<int>{P_WHO,P_PEOPLE}));
    pages(true,P_PELOOK);
    const uint32_t feature[]={0xC69879C5,0xF253EF95,0xB6F2DA7A,0x73A62CB1,0xE97FE5F6,0xEF7EB545,0x86D1EAAD};
    auto& lib=g_wd_library;
    while(!wd_library_tick(25)) assert(lib.next && lib.next%25==0);
    assert(lib.accepted.size()==lib.pending.size() && releases==lib.next && !held);
    build_search();
    View v;
    size_t exact=0;
    int pageOf[WD_N]{};
    for(int page=0;page<WD_NPAGES;++page)
        for(auto k:WD_PAGES[page].kinds) pageOf[k]=page;
    for(auto& p:wd::PIECES){
        char id[11];
        snprintf(id,sizeof id,"0x%08X",p.h);
        v.rows.clear();
        if(search(pageOf[p.cat],p.cat,0,id,v)==std::vector<uint32_t>{p.h}) ++exact;
    }
    printf("Exact catalogue ID matches: %zu/%zu\n",exact,std::size(wd::PIECES));
    assert(exact==std::size(wd::PIECES));
    for(const auto& x:g_wd_extra){
        char id[11];
        snprintf(id,sizeof id,"0X%08x",x.h);
        v.rows.clear();
        assert(search(pageOf[x.kind],x.kind,0,id,v)==std::vector<uint32_t>{x.h});
    }
    printf("PASS %zu discovered IDs and selection arguments\n",g_wd_extra.size());
    g_pe.on=false;
    {
        auto& f=g_wd_favorites;
        const auto* p=wd_find(0x0300020b);
        f.items.insert(wd_favorite_key(int(p-wd::PIECES)));
        g_wd_favorites_only=true;
        assert(search(3,1,1,"",v)==std::vector<uint32_t>{p->h});
        assert(search(3,1,1,"landscape hawaiian",v)==std::vector<uint32_t>{p->h});
        assert(search(3,1,1,"red hawaiian",v).empty());
        assert(search(3,0,1,"",v).empty() && v.rows.back().arg>=0);
        const auto* x=wd_extra(feature[0]);
        assert(x);
        f.items.insert(wd_favorite_key(WD_XARG+int(x-g_wd_extra.data())));
        assert(search(4,19,1,"",v)==std::vector<uint32_t>{feature[0]});
        f.items.clear(); g_wd_favorites_only=false;
        g_wd_recent_only=true;
        assert(search(3,1,1,"",v).empty());
        g_wd_recent.add(wd_favorite_key(int(p-wd::PIECES)));
        assert(search(3,1,1,"landscape",v)==std::vector<uint32_t>{p->h});
        assert(search(3,0,1,"",v).empty() && v.rows.back().arg>=0);
        g_wd_recent_only=false;
        puts("PASS filtered favorites, cross-category jumps, reversed words and donor pieces");
    }
    v.rows.clear();
    assert(search(4,17,1,"0xC69879C5",v).empty());
    assert(v.rows.back().arg>=0 && v.rows.back().count=="1 piece");
    choose(A_WD_JUMP,v.rows.back().arg);
    assert(g_wd_sel[4]==19 && g_wd_keep_search);
    assert(search(4,19,1,"c69879c5",v)==std::vector<uint32_t>{feature[0]});
    const auto fox=search(4,19,1,"Chase Fox",v);
    assert(std::find(fox.begin(),fox.end(),feature[0])!=fox.end());
    assert(search(3,0,1,"A14F843D",v).empty());
    assert(search(3,0,2,"a14f843d",v)==std::vector<uint32_t>{0xA14F843D});
    assert(search(3,0,2,"0xA14F843Dj",v).empty());
    assert(search(3,0,2,"0x1A14F843D",v).empty());
    for(const char* query:{"Mascot","FURRY","fox","animal"}){
        const auto results=search(4,19,1,query,v);
        assert(results==std::vector<uint32_t>(std::begin(feature),std::end(feature)));
    }
    printf("PASS seven featured searches in order, player and NPC pages. Offline pool accepted %zu full masks, %zu face covers, %zu head wraps, %zu pigments\n",
           lib.counts[0],lib.counts[1],lib.counts[2],lib.counts[3]);
    lib={}; probes.clear(); releases=0; g_wd_slot.clear();
    uint32_t blocked[]={0,0x764295ABu,zt::CHILD_ITEMS[0],zt::HEADS[0],zt::BARE_LAYERS[0],zt::PUBIC[0],
                        zt::BODY_UPPER[0],zt::BODY_LOWER[0],pp::PIECES[0].h,wd::PIECES[0].h,7};
    g_wd_item_piece[7]=1;
    for(auto h:blocked) g_wd_slot[h]=WD_BAND;
    g_wd_slot[feature[0]]=WD_PIGMENT;
    g_wd_slot[feature[1]]=WD_MASK;
    for(uint32_t h=1;h<=6;h++) g_wd_slot[h]=WD_WRAP;
    g_wd_slot[8]=0xDEAD;
    busy=true;
    assert(!wd_library_tick(2) && lib.next==0 && !held && !releases);
    busy=false; reject=true;
    assert(!wd_library_tick(2) && lib.next==2 && releases==2);
    busy=true;
    assert(!wd_library_tick(2) && lib.next==2 && !held && releases==2);
    busy=false;
    assert(wd_library_tick(10000) && wd_library_tick(5));
    assert(releases==lib.next && probes.size()==lib.next && !held);
    for(auto h:blocked) assert(!probes.count(h));
    assert(!probes.count(8) && !probes.count(feature[0]) && probes.count(feature[1]));
    std::unordered_set<uint32_t> kept;
    for(const auto& e: lib.accepted) assert(kept.insert(e.h).second);
    assert(kept.count(1) && kept.count(6) && lib.accepted.size()+4==lib.next);
    for(uint32_t h=2;h<=5;h++) assert(probes.count(h) && !kept.count(h));
    puts("PASS live conflicts, duplicate/owner/child/body exclusions, collection busy, partial refusal and release");
    lib={}; probes.clear(); releases=0; g_wd_slot.clear();
    g_wd_extra.clear(); g_wd_extra_of.clear(); g_wd_mask_ids.clear();
    g_wd_slot_kind={{11,31},{12,15},{13,36},{14,4},{15,WD_N},{0x596DBAB8u,29}};
    wd_more_places();
    g_wd_slot={{11,11},{12,12},{13,13},{14,14},{15,15},{16,0xA0D27180u},
               {17,0x485EE834u},{18,0x9AB1C4DEu},{19,13},{WD_LUCIA_HAIR,11},{0x7FE398DAu,0xCB9390D3u},
               {zt::BODY_UPPER[0],14},{pp::PIECES[0].h,11}};
    for(uint32_t j=0;j<2500;++j) g_wd_slot[0x100000+j]=11;
    bool grew=false;
    for(int ticks=0;;++ticks){
        remaining=31;
        const bool complete=wd_library_tick(100,{test_clock,1.0});
        assert(!held && releases==lib.next && ticks<5000);
        if(complete) break;
        if(!grew && lib.resume) {
            g_wd_slot[0x125001]=12;
            g_wd_slot.rehash(10000);
            grew=true;
        }
    }
    assert(grew && probes.count(0x125001));
    build_search();
    assert(!probes.count(WD_LUCIA_HAIR) && !probes.count(pp::PIECES[0].h));
    assert(!probes.count(14) && !probes.count(15) && releases==lib.next);
    assert(wd_extra(11)->kind==31 && wd_extra(12)->kind==15 && wd_extra(13)->kind==36);
    assert(wd_extra(16)->kind==27 && wd_extra(17)->kind==5 && wd_extra(18)->kind==38);
    assert(wd_extra(19)->kind==38 && wd_extra(0x408405AAu)->kind==29);
    assert(wd_extra(0x7FE398DAu)->kind==30 && wd_extra(0x7FE398DAu)->low.find("fox tail")!=std::string::npos);
    assert(g_wd_extra_kind[31].size()==2501 && !g_wd_mask_ids.count(11));
    assert(wd_extra(0xC69879C5u)->low.find("chase fox")!=std::string::npos);
    puts("PASS live wardrobe categories, protected slots, costume labels and large lists");
    // No shop vest for this body, but a discovered vest has no body restriction.
    assert(tabs(3,5,1)==1 && tabs(3,5,2)==1 && tabs(3,5,0)==1);
    // Simulate a build with no usable shop kits. Only qualifying extras count.
    g_wd_read=std::size(wd::PIECES);
    assert(search(3,0,2,"a14f843d",v).empty());
    assert(tabs(3,30,1)==1 && tabs(3,27,2)==1 && !tabs(3,4,0));
    g_wd_extra.at(g_wd_extra_of.at(17)).sex=1;
    assert(!tabs(3,5,1) && tabs(3,5,2)==1 && tabs(3,5,0)==1);
    for(auto xi:g_wd_extra_kind[19]) g_wd_extra[xi].sex=1;
    for(auto xi:g_wd_extra_kind[32]) g_wd_extra[xi].sex=1;
    g_pe.on=false;
    assert(tabs(4,19,1)==1 && tabs(0,32,1)==1);
    const auto hair=wd_page_kinds(0,1);
    const int colour=int(std::find(hair.begin(),hair.end(),32)-hair.begin());
    const auto pigment=g_wd_extra.at(g_wd_extra_kind[32].front()).h;
    char id[11]; snprintf(id,sizeof id,"0x%08x",pigment);
    v.rows.clear();
    assert(search(0,31,1,id,v).empty());
    assert(v.rows.back().arg==colour && v.rows.back().count=="1 piece");
    assert(search(0,32,1,id,v)==std::vector<uint32_t>{pigment});
    choose(A_WD_KIND,colour);
    assert(g_wd_sel[0]==32 && !g_hc_game_list);
    choose(A_WD_JUMP,colour);
    assert(g_wd_sel[0]==32 && g_wd_keep_search && g_hc_game_list);
    auto& style=g_wd_extra.at(g_wd_extra_of.at(11));
    style.low="sample cut";
    int jumps=0;
    for(const char* query:{"0x0000000B","0000000b","Sample CUT"}){
        v.rows.clear();
        assert(search(0,32,1,query,v).empty());
        const auto& row=v.rows.back();
        if(row.arg<0) continue;
        assert(row.count=="1 piece");
        choose(A_WD_JUMP,row.arg);
        assert(g_wd_sel[0]==31 && g_wd_keep_search && g_cc.search==query);
        assert(search(0,31,1,g_cc.search,v)==std::vector<uint32_t>{11});
        ++jumps;
    }
    printf("Preset searches reaching the matching hairstyle: %d/3\n",jumps);
    fflush(stdout);
    assert(jumps==3);
    style.sex=1;
    const char* noJump[]={"Sample cut","No such cut","",id};
    for(const char* query:noJump){
        v.rows.clear();
        search(0,32,1,query,v);
        assert(std::none_of(v.rows.begin(),v.rows.end(),[](const auto& r){return r.arg>=0;}));
    }
    g_hc_game_list=false;
    g_pe.on=true;
    assert(search(0,32,1,id,v).empty());
    choose(A_WD_JUMP,0);
    assert(!g_hc_game_list);
    assert(tabs(4,19,1)==1 && !tabs(0,32,1) && tabs(0,32,2)==1);
    puts("PASS extra-only tabs, body filters, masks, player presets and NPCs");
    g_wd_slot.clear(); g_wd_extra.clear(); g_wd_extra_of.clear();
    g_wd_kits.clear();g_wd_kits.resize(std::size(wd::PIECES));
    const auto* shirt=wd_find(0x0300020bu);
    g_wd_kits[shirt-wd::PIECES].items={shirt->h};
    g_wd_slot[shirt->h]=11;
    WdStockBuild progress;
    assert(wd_stock_step(progress,{},g_wd_extra,g_wd_extra_of,g_wd_states));
    assert(g_wd_extra.size()==2);
    auto a=wd_arg_item(WD_XARG),b=wd_arg_item(WD_XARG+1);
    assert(a.h==shirt->h && b.h==a.h && a.v==0x3e73c25e && b.v==0xd0e9dcbf);
    assert(wd_state_change(a,b) && wd_state_change(b,wd_catalog_item(a.h)));
    assert(wd_marked({b},b) && !wd_marked({a},b));
    assert(wd_favorite_key(WD_XARG)!=wd_favorite_key(WD_XARG+1));
    puts("PASS compatible styles, absent slots skipped, precise worn state and independent stars");
}
'''

with tempfile.TemporaryDirectory() as tmp:
    test = Path(tmp) / 'library.cpp'
    test.write_text(code)
    exe = Path(tmp) / 'library'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-fsanitize=address,undefined',
                    '-I', src, test, '-o', exe], check=True)
    subprocess.run([exe], check=True, cwd=tmp)
