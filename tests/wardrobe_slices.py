"""Compile the production wardrobe pipeline against synthetic slot and outfit readers."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / 'source/src'


def part(file, first, after):
    text = (src / file).read_text()
    i = text.index(first)
    return text[i:text.index(after, i)]


code = r'''
#include <sstream>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "zrox_tables.hpp"
#include "people_slots.inc"
#include "core/favorites.hpp"
#include "core/kept_rows.hpp"
''' + part('plugin.cpp','struct Item {','bool g_pool_ok') + part(
    'plugin.cpp','template <size_t N>\nbool in(', 'bool is_known_identity('
) + part('plugin.cpp','#include "people_adult.inc"','bool complete_look_legs(') + r'''
#include "face_copy.inc"
bool held=false,busy=false,forced=false;
size_t releases=0;
uint32_t current=0;
enum Fault { Healthy, AllIncomplete, StockIncomplete, ExtrasIncomplete, Early, Groups, Fields, NoSlots,
             RefreshGroup, RefreshField, RefreshGood, Move, RefreshZero, RefreshIndex, Prefix };
int fault=Healthy;
bool missedKit=false,missedExtra=false;
bool synthetic(uint32_t h){return h>=0x60000000 && h<0x60010000;}
uint32_t coll_new(){assert(!held);held=!busy;return held?1:0;}
bool coll_valid(uint32_t c){return c==1;}
bool coll_insert(uint32_t c,uint32_t h,uint32_t){assert(c==1 && held); current=h;return true;}
std::vector<Item> coll_items(uint32_t c,bool* complete=nullptr){
    assert(c==1 && held && complete);
    const bool extra=synthetic(current);
    bool& missed=extra?missedExtra:missedKit;
    bool fail=fault==AllIncomplete || fault==Prefix || (fault==Early && !missed) ||
              (fault==StockIncomplete && !extra) || (fault==ExtrasIncomplete && extra);
    missed=true;
    *complete=!fail;
    if(fail && fault!=Prefix)return {};
    return {{current,1}};
}
void coll_release(uint32_t c){assert(c==1 && held);held=false;++releases;}
struct {bool favorite_rows=true, one_budget=true;} g_cfg;
double tick_spent(){return 0;}  // (tests/long_ticks.py has the shared budget)
double tick_room(double want,double,bool){return want;}
int appear_sub(uint32_t){return -1;}
void logf(const char*,...){}
void tk_lap(const char*){}
double ms(){
    return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
double wd_ms(){static double t=0;return forced ? (t+=.005) : ms();}
''' + part('wear.inc','#include "wardrobe.inc"','double wd_ms()') + part(
    'wear.inc','void wd_kits_tick(', 'void wd_slots_tick('
) + r'''
// Synthetic provider. The product still reads its own ready flag, metadata,
// groups and dense records. Never dereference the symbolic addresses.
constexpr uintptr_t g_base=0x10000, table=0x20000, records=0x30000;
uintptr_t groupsBase=0x40000;
uint32_t groupCount=1800;
uint8_t providerReady=1;
bool safe_read(uintptr_t addr,uint8_t* g,size_t bytes){
    assert(bytes==0xd0 && addr>=groupsBase);
    uint32_t group=uint32_t((addr-groupsBase)/0xd0);
    assert(group<groupCount);
    if(fault==NoSlots || (fault==Groups && group>=400) || (fault==RefreshGroup && group==900))return false;
    memset(g,0,bytes);
    for(uint32_t i=0;i<16;++i){
        uint32_t idx=group*16+i;
        uint32_t h=idx<std::size(wd::PIECES) ? wd::PIECES[idx].h : 0x60000000+idx;
        if(fault==RefreshIndex && idx==9000)idx=groupCount*16;
        memcpy(g+16+i*12,&h,4);
        memcpy(g+20+i*12,&idx,4);
    }
    return true;
}
template<class T> bool rd(uintptr_t addr,T& slot){
    if(addr==g_base+0x0AB566C0)slot=T(table);
    else if(addr==table+12)slot=T(groupCount*16);
    else if(addr==table+16)slot=T(records);
    else if(addr==table+24)slot=T(groupCount);
    else if(addr==table+32)slot=T(groupsBase);
    else if(addr==table+40)slot=T(providerReady);
    else {
        uint32_t idx=uint32_t((addr-records-0x18)/0x58);
        assert(idx<groupCount*16);
        if((fault==Fields && idx>=std::size(wd::PIECES)) || (fault==RefreshField && idx==9000))return false;
        if(fault==RefreshZero && idx==9000){slot=0;return true;}
        if((fault==RefreshGroup || fault==RefreshField || fault==RefreshGood || fault==Move ||
            fault==RefreshZero || fault==RefreshIndex) && !idx){slot=T(999999);return true;}
        slot=T(1000+(idx<std::size(wd::PIECES) ? wd::PIECES[idx].cat : idx%20));
    }
    return true;
}
''' + part('wear.inc','void wd_slots_tick(', '// The game takes a put-on') + part(
    'wear.inc','bool wd_usable(', '// fits the body:'
) + part('wear.inc','const char* const WD_SHORT[]', 'static_assert(std::size(WD_SHORT)') + part(
    'wear_ui.inc','std::string wd_lower(', '// the body in the editor'
) + r'''
std::vector<std::pair<std::string,std::string>> g_people;
namespace vise::game { uint64_t model_hash64(const char* s){return std::stoull(s);} }
int cc_tag(const std::string&){return 0;}
int cc_sex(const std::string&,int){return 1;}
bool dv2_on(){return true;}
int dv2_kind(uint32_t h){return wd_kind_of(h);}
// No favorites here: the rows are those of the tables and of the game alone (tests/kept_rows.py has the rest).
std::filesystem::path g_dir="no such folder";
using WdFavorites=modmee::wardrobe::Favorites;
WdFavorites g_wd_favorites;
bool wd_load_favorites(){return true;}
bool publish_file(const std::filesystem::path&,bool,auto,auto){assert(false);return false;}
struct PersonRead{};
bool person_load(uint64_t,PersonRead&){assert(false);return false;}
''' + part('wear_ui.inc','const char* const WD_ONE[]', '// ---- lookfilter:') + r'''
struct { bool loaded=true, open=false; } g_cc;
bool g_load_screen=false, g_who_played=true;
bool real_player_ptr(){return true;}
void step(){
''' + part('creator.inc','    if ((!g_wd_slots_done || !g_wd_extra_done || g_wd_refresh)', '    // Resolve once on outfit/lead changes') + r'''
}
int g_image_how=1;
bool g_pool_ok=true,g_req_ok=true,g_shape_ok=true,g_wear_ok=true,g_spawn_ok=true,cc_file_blocked=false;
std::string tk_game_summary;
const char* CORE_VERSION="test";
const char* cc_image_match(){return "same";}
const char* pool_note(){return "ok";}
const char* pool_hint(){return "";}
std::string g_pool_found;
struct {void report(std::ostringstream&)const{}} g_layer_trace; // no wardrobe session in the index fixture
std::string diagnostic(){
''' + part('editor_tools.inc','    std::ostringstream out;', '    const auto text=out.str();') + r'''
    return out.str();
}
int main(int argc,char** argv){
    if(argc>2 && std::string(argv[1])=="fault")fault=std::stoi(argv[2]);
    forced=argc>1;
    g_cc.open=argc>2;
    for(auto m:pp::MODELS) g_people.emplace_back(std::to_string(m),"Person");
    std::vector<double> times;
    providerReady=0;
    for(int i=0;i<5;++i)step();
    assert(!g_wd_slots_done && !g_wd_extra_done && !releases && !g_wd_unavailable);
    providerReady=1;
    while(!g_wd_extra_done && !g_wd_unavailable){
        busy=times.size()%47==0;
        auto t=ms();
        auto old=releases;
        step();
        times.push_back(ms()-t);
        assert(!held && times.size()<50000);
        if(busy)assert(releases==old);
        if(!g_wd_extra_done)assert(g_wd_extra.empty() && g_wd_extra_kind.empty() && g_wd_extra_of.empty() && g_wd_states.empty());
        if(g_wd_kind_slots.empty())assert(g_wd_slot_kind.empty());
    }
    g_pool_ok=false;
    auto refusal=diagnostic();
    assert(refusal.find("VISE target base compared with candidate: same")!=refusal.npos &&
           refusal.find("wardrobe ready 0")!=refusal.npos && refusal.find("Library unmapped")==refusal.npos);
    g_pool_ok=true;
    const auto report=diagnostic();
    const bool stopped=fault==AllIncomplete || fault==Prefix || fault==NoSlots;
    const bool partial=fault==ExtrasIncomplete || fault==StockIncomplete || fault==Groups || fault==Fields;
    assert((report.find("wardrobe ready 1")!=report.npos)==(!partial && !stopped));
    assert((report.find("Wardrobe partial")!=report.npos)==partial);
    assert((report.find("Wardrobe unavailable")!=report.npos)==stopped);
    if(fault)printf("mode=%d releases=%zu\n%s",fault,releases,report.c_str());
    if(stopped){
        assert(g_wd_unavailable && !g_wd_extra_done && g_wd_extra.empty() && g_wd_item_piece.empty());
        for(const auto& p:wd::PIECES)assert(!wd_usable(p));
        wd_refresh_equipped({{0x70000000u,1}});assert(!g_wd_refresh);
        if(fault==NoSlots)assert(!g_wd_slots_done && !releases);
        else assert(g_wd_kit_incomplete==6311 && g_wd_library.incomplete==23127);
        auto old=releases;for(int i=0;i<400;++i)step();assert(old==releases && !held);
        return 0;
    }
    assert(g_wd_kind_slots.size()==WD_N);
    auto& lib=g_wd_library;
    const size_t expected=g_wd_read+lib.next+g_wd_kit_retried+lib.retried;
    assert(lib.next==lib.accepted.size()+lib.incomplete);
    if(fault==Early)assert(g_wd_kit_retried && lib.retried && !lib.incomplete && !g_wd_kit_incomplete);
    if(fault==StockIncomplete)assert(g_wd_kit_incomplete==6311 && lib.accepted.size()==22489);
    if(fault==ExtrasIncomplete)assert(lib.incomplete==22489 && lib.accepted.size()==638);
    if(fault==Groups)assert(g_wd_group_fail==1400);
    if(fault==Fields)assert(g_wd_slot_fail==22489);
    size_t styles=0,custom=0;
    for(auto& x:g_wd_extra){styles+=bool(x.stock);custom+=synthetic(x.h);}
    assert(styles==(fault==StockIncomplete?0:866));
    assert(custom==(fault==Groups?89:fault==ExtrasIncomplete || fault==Fields?0:22489));
    assert(g_wd_read==std::size(wd::PIECES) && releases==expected);
    assert(wd_extra(WD_LUCIA_HAIR) && g_wd_extra_kind.size()==WD_N);
    uint64_t hash=1;
    size_t count=0;
    for(size_t k=0;k<WD_N;++k)for(auto i:g_wd_extra_kind[k]){
        const auto& x=g_wd_extra.at(i);
        assert(x.kind==int(k) && (x.stock || wd_extra(x.h)==&x));
        hash=hash*331+x.h;hash=hash*331+x.v;hash=hash*331+k;
        for(unsigned char c:x.label)hash=hash*331+c;
        ++count;
    }
    assert(count==g_wd_extra.size());
    for(int i=0;i<400;++i)step();
    assert(releases==expected && count==g_wd_extra.size());
    if(partial)return 0;
    assert(count==24109);
    const auto before=g_wd_slot;
    const auto h=wd::PIECES[0].h;
    for(int test:{RefreshGroup,RefreshField,RefreshZero,RefreshIndex,Move,RefreshGood}){
        fault=test;
        wd_refresh_equipped({{0x70000000u+unsigned(test),1}});
        step();
        assert(g_wd_refresh && g_wd_slot.at(h)==before.at(h));
        if(test==Move){groupsBase+=0x10000;fault=Healthy;}
        int steps=0;
        while(g_wd_refresh){step();assert(++steps<2000);}
        assert(releases==expected && count==g_wd_extra.size());
        if(test==RefreshGood)assert(g_wd_slot.at(h)==999999 && !g_wd_refresh_failed);
        else assert(g_wd_slot==before && g_wd_refresh_failed==(test!=Move));
    }
    const auto latest=g_wd_slot;
    fault=Healthy;
    wd_refresh_equipped({{0x70000000u,1}});
    step();providerReady=0;step();
    assert(!g_wd_refresh && g_wd_refresh_failed && g_wd_slot==latest);
    providerReady=1;
    wd_refresh_equipped({{0x70000001u,1}});
    assert(g_wd_refresh);
    int ticks=0;
    while(g_wd_refresh){step();assert(++ticks<2000 && g_wd_extra_done && count==g_wd_extra.size());}
    std::sort(times.begin(),times.end());
    printf("%zu rows %llx | %zu ticks p99 %.3f peak %.3f ms\n",count,(unsigned long long)hash,
           times.size(),times[times.size()*99/100],times.back());
}
'''

with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'wardrobe'
    subprocess.run(['clang++','-std=c++20','-O2','-I',src,'-x','c++','-','-o',exe],input=code,text=True,check=True)
    results = []
    for mode in ([], ['forced'], ['forced','open']):
        result = subprocess.check_output([exe,*mode],text=True)
        print(' '.join(mode) or 'real clock',result.strip())
        results.append(result.partition('|')[0])
    assert len(set(results)) == 1, results
    for fault in (1,2,3,4,5,6,7,14):
        result = subprocess.check_output([exe,'fault',str(fault)],text=True)
        print(result.strip())
        if fault==4:
            assert result.splitlines()[-1].partition('|')[0]==results[0]
    print('PASS delayed provider, transient, partial, failed, nonempty incomplete, moved and interrupted slots')
    print('PASS identical rows and order across gameplay, forced yields and editor slices')
