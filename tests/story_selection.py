"""Played body repair and selection persistence. Synthetic files in a temporary directory.
Compile production INI and whole-look readers/writers, own-look menu branches, WdPut
and repair. Native operations, Windows I/O and Jason's Back result are test inputs.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / 'source/src'
plugin = (src / 'plugin.cpp').read_text()
other = (src / 'other_look.inc').read_text()
editor = (src / 'creator.inc').read_text()
wear = (src / 'wear_ui.inc').read_text()


def section(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


def function(text, start):
    return section(text, start, '\n}\n') + '\n}\n'


fixture = (root / 'tests/story_visibility.cpp').read_text().split('int main()')[0]
# 0.41.2 (core/redress.hpp): the whole look's re-dress rule and the gate's own_target switch. Older trees have neither.
redress = ('#include "core/redress.hpp"\nbool g_leave_front=false;\nbool g_call_front=false;\nnamespace iris_live::pool { bool g_front=true; int g_drives=1; }\nstd::atomic<bool> g_gt_own_target{true};\n'
           if (src / 'core/redress.hpp').exists() else '')
state = section(fixture, 'struct { bool enabled=', 'struct BodySwap')
fixture = fixture.replace(state, r"""
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_set>
struct SpawnTask {};
struct IdOut {};
constexpr uint32_t INVALID_MODEL_ID=0, OL_JASON=PERSCHAR_JASON;
""" + redress + section(plugin, 'struct Config {', 'bool src_default()') + section(plugin, 'struct SteadyKey {', 'int wd_sex_of_model(') +
    section(other, 'struct OlState {', 'void ol_word_drop('))
fixture = fixture.replace(section(fixture, 'void ol_ask(', 'bool hv_on('), '')
fixture = fixture.replace(section(fixture, 'int cc_look_now()', 'bool story_collection_ok('), '')
fixture = fixture.replace('return c!=0;', 'return c!=0 && c!=0xffffffff;')
fixture = fixture.replace('uint32_t coll_new() { return 1; }', 'uint32_t coll_new() { return 2; }')
fixture = fixture.replace('return c==1 ? app : requested;', 'return requested;')
fixture = fixture.replace('bool coll_capture_appearance(uint32_t,Ped) { return true; }',
                          'bool coll_capture_appearance(uint32_t,Ped) { return false; }')
fixture = fixture[:fixture.index('struct WdPut {')]
code = fixture + r"""
#include "core/snapshot.hpp"
#define MM_BASE L"modmee"
#define MM_NAME "modmee"
const std::filesystem::path g_dir=".";
constexpr int MOVEFILE_REPLACE_EXISTING=1, GetFileExInfoStandard=0;
struct WIN32_FILE_ATTRIBUTE_DATA { int ftLastWriteTime=0; };
int g_cfg_time, g_apply_mode_cfg, g_custom_menu=-1;
double g_cfg_check;
std::atomic<bool> g_fast_checks{true};
bool ini_waits(size_t,char*,size_t);
std::set<int> g_nostick,g_stuck;
const char* DEFAULT_INI="enabled=0\n";
bool GetFileAttributesExW(const char* p,int,WIN32_FILE_ATTRIBUTE_DATA*){return std::filesystem::exists(p);}
int CompareFileTime(int*,int*){return 1;}
int GetLastError(){return 2;}
using DWORD=unsigned long;
constexpr DWORD ERROR_FILE_NOT_FOUND=2,ERROR_PATH_NOT_FOUND=3,ERROR_ACCESS_DENIED=5,ERROR_SHARING_VIOLATION=32,ERROR_LOCK_VIOLATION=33;
void Sleep(int){}
bool deny_replace=false;
bool MoveFileExW(const char* a,const char* b,int){return !deny_replace && std::rename(a,b)==0;}
bool DeleteFileW(const char* p){return std::remove(p)==0;}
FILE* _wfopen(const char* p,const wchar_t* mode){return fopen(p,*mode=='r'?"rb":"wb");}
constexpr int MOVEFILE_WRITE_THROUGH=8;
#include "snapshot_files.inc"
bool editor_key_parse(const std::string&,int&,std::string&){return false;}
void mm_tc_block(bool){}
void ol_word_drop(uint16_t&){}
bool ol_hold_make(){return true;}
uint64_t g_ol_real_model,g_ol_real_cloth_model,g_bc_head_next,g_full_model;
List g_ol_real_own,g_ol_real_own_cloth,g_ol_base_own;
bool g_ol_own_asked, g_ol_kick, g_ol_kick_real, g_ol_kick_force, g_ol_picked_in_subj;
bool g_ct_off = false;
bool g_wd_wear_any = true;
bool g_stack_clothes = true, g_solo_preview = false;
void ol_base_load(){}
std::string hv_status(){return {};}
Ped player_ped(){return me;}
void live_cancel(){}
uint32_t person_kit(uint64_t,const List&){return 0;}
void live_begin(bool,bool){assert(false);} // own look never starts a live pickup
void reset_layers(uint32_t){}
void cc_head_pick_end(){}
void cc_pick_hold(){}
const std::vector<uint64_t>& cc_people_hashes(){static std::vector<uint64_t> ids;return ids;}
std::vector<std::pair<std::string,std::string>> g_people;
namespace vise::game { uint64_t model_hash64(const char*){return 0;} }
void hollow_fix_set(int level,bool cut,bool both){story_body::g_hollow_fix=level;story_body::g_hollow_cut=cut;story_body::g_both_leads=both;}  // plugin.cpp (after story_body.inc)
""" + section(plugin, 'std::string trim(std::string s)', '// editor_key=') + \
    function(plugin, 'FILE* open_held(') + function(plugin, 'void load_cfg(bool force)') + \
    section(plugin, 'std::map<std::string, std::string> g_ini_wait;', 'void ini_set(const char* key, const std::string& value)\n{') + \
    function(plugin, 'void ini_set(const char* key, const std::string& value)\n{') + \
    section(plugin, '#include "people_adult.inc"', 'bool src_adult(') + \
    function(other, 'void ol_reset(uint32_t who)') + \
    section(other, 'bool ol_on() {', '// The person\'s pieces stay') + \
    function(other, 'void ol_load(uint32_t who)\n{') + function(other, 'void ol_back_failed()') + \
    section(other, 'void ol_ask(int kind,', '    g_ol.was_on =') + r"""
    assert(false); // only exercise own-look requests
}
void finish_back(bool ok){
    auto& o=g_ol;
""" + section(other, '        if (o.st == OlState::Back) {\n            logf', '        logf("whole look: the look of %s on=') + """
}
""" + section(plugin, 'bool bc_other() {', '\n') + """
void consume_own(){
""" + section(plugin, '    const int w = g_bc_want.exchange(-1);', '    if (!g_cfg.picked ||') + r"""
    assert(false);
}
""" + section(editor, 'bool cc_other() {', '\n') + \
    function(editor, 'int cc_look_now()\n{') + function(editor, 'void cc_pick_person(int k)\n{') + r"""
using Request=std::pair<uint64_t,uint64_t>;
bool corrupt, reject;
int applies;
void insert_items(uint32_t,const List& items,int* bad,std::string*,std::vector<uint32_t>*){
    ++asks;
    *bad=refused;
    requested=items;
    if(corrupt) requested.pop_back();
}
void wd_extra_refused(uint32_t){}
bool internal_request(uint32_t){return true;}
Request coll_request_id(uint32_t c){return {c,1};}
bool request_loaded(Request){return !waiting;}
bool tw_wait(Ped){return false;}
bool wd_preview_complete(const List& a,const List& b){return orig_sorted(a)==orig_sorted(b);}
bool apply_request(Ped p,Request){
    assert(exists(p) && !cut && !g_bs_sv && !g_bs_sq && !g_cc.open);
    ++applies;
    if(reject) return false;
    ++writes; ++g_story_dresses;
    if(!lost) worn=requested;
    return true;
}
#include "stream_backend_1021.inc"
#include "wardrobe_backend_1021.inc"
WdPut g_wd_keep;
struct { void request(uint32_t,uint32_t){} } g_orig_guard;
void gt_prime_body(uint32_t,const List&) {}
bool fs_head_visible(uintptr_t,uint32_t){return false;}
bool fc_story_ok(uint32_t,const std::vector<Item>&){return false;}  // Copy face: none here
#include "story_repair.inc"
using namespace story_body;
constexpr uint32_t L=PERSCHAR_LUCIA,J=PERSCHAR_JASON;
const List donor{{0xda41b1ae,base},{0x806b7d17,base},{0x2d338191,base}};
const List clothes{{0x18cd978d,base},{0xdc09f658,0x1e2f0834}};
std::string bytes(std::filesystem::path p){
    std::ifstream f(p,std::ios::binary);
    return {std::istreambuf_iterator<char>(f),{}};
}
void select_look(uint32_t w){
    if(w==L){
        ini_set("enabled","1"); ini_set("source_model","1234");
        ini_set("source_kit","42"); ini_set("head_model","55"); load_cfg(true);
        g_src_items=donor;
    }else{
        ol_reset(J); g_ol.model=ADULT_MODELS[0]; g_ol.label="fixture"; g_ol.items=donor;
        g_ol.own=story_restore(J,clothes,{}); g_ol.st=OlState::On;
        ol_save(); ol_load(J);
    }
    assert(cc_look_now()!=-1 && story_ok(w,donor));
}
bool selected_after_reload(uint32_t w){
    if(w==L){
        g_cfg={}; load_cfg(true);
        return g_cfg.enabled && g_cfg.src_model==0x1234 && g_cfg.head_model==0x55 && g_cfg.src_kit==0x42;
    }
    ol_load(L); ol_load(J);
    return ol_on() && g_ol.items==donor && g_ol.model==ADULT_MODELS[0] && g_ol.label=="fixture";
}
void process_menu(bool accepted=true){
    if(g_bc_want.load()!=-1){consume_own();load_cfg(true);}
    if(g_ol.st==OlState::Back) finish_back(accepted);
}
void advance(int steps=80){
    while(steps--){
        g_now+=0.25;
        process_menu();
        story_repair_tick();
    }
}
void start(uint32_t w){
    g_story_fix={}; g_gt_game.clear(); ++g_load_over_gen; g_story_manual=0;
    g_who_played=g_cc_who=w; model=w==L?g_lucia_model:CC_DOLL_JASON;
    g_now+=50; writes=applies=asks=0; waiting=refused=lost=reject=corrupt=false;
    select_look(w);
    worn=story_restore(w,clothes,{});
    std::erase_if(worn,[](Item i){return essential(place(i.h));});
    assert(stripped(w,worn));
    gt_note_game(w,worn,true); ++g_story_dresses;
}
"""

main = r"""
int main(){
    {
        const List source={{0xda41b1ae,1},{0x806b7d17,1},{0x2d338191,1},{11,1},{12,1},{13,1},{14,1}};
        assert(story_body::retains_model(source,source));
        for(int i=0;i<7;i++){
            auto live=source;
            live.erase(live.begin()+i);
            assert(story_body::retains_model(source,live)==(i>=3));
        }
    }
    for(auto w:{L,J}){
        start(w);
        auto path=w==L?g_dir/"modmee.ini":ol_file(J);
        auto saved=bytes(path);
        assert(!saved.empty());
        advance();
        const bool active=cc_look_now()!=-1, same=bytes(path)==saved, reload=selected_after_reload(w);
        printf("%s active=%d identical=%d reloaded=%d native=%d writes=%d\n",w==L?"Lucia":"Jason",
               active,same,reload,own(w,inspect(worn)),writes);
        fflush(stdout);
        if(!reload) continue;
        assert(active && same && own(w,inspect(worn)) && writes==1 && asks==1);
        assert(std::equal(clothes.rbegin(),clothes.rend(),worn.rbegin()));
        // A rejected Back is not a completed return. An actual menu return must persist.
        if(w==J){
            cc_pick_person(-1); process_menu(false);
            assert(ol_on() && selected_after_reload(w));
        }
        cc_pick_person(-1); process_menu();
        assert(cc_look_now()==-1 && !selected_after_reload(w));
        if(w==L) assert(!g_cfg.enabled && !g_cfg.head_model);
        else assert(!std::filesystem::exists(path));
        start(w); story_request(w); advance();
        assert(cc_look_now()==-1 && !selected_after_reload(w) && own(w,inspect(worn)));
        for(int fault=0;fault<6;++fault){
            start(w);
            switch(fault){
                case 0: refused=true; break;
                case 1: lost=true; break;
                case 2: reject=true; break;
                case 3: corrupt=true; break;
                case 4: worn.push_back({0,0}); break;
                case 5: waiting=true; break;
            }
            advance(240);
            assert(stripped(w,worn) && writes==int(lost) && applies==int(lost||reject));
            assert(asks<=1 && bytes(path)==saved && selected_after_reload(w));
            assert(g_story_fix.armed && !g_story_fix.put.st);
            // Recovery on a new generation remains possible.
            waiting=refused=lost=reject=corrupt=false; ++g_load_over_gen;
            if(fault==4) worn.pop_back();
            advance(); assert(own(w,inspect(worn)) && writes==1+int(fault==1));
        }
        start(w); cut=true; advance(); cut=false; g_bs_sq=1; advance(); g_bs_sq=0;
        g_cc.open=true; advance(); g_cc.open=false; g_gt_pend=1; advance(); g_gt_pend=-1;
        assert(!asks && !writes && selected_after_reload(w));
        waiting=true; advance(12); assert(g_story_fix.put.st);
        worn=donor; waiting=false; advance();
        assert(!writes && !g_story_fix.put.st && worn==donor);
        start(w); waiting=true; advance(12); assert(g_story_fix.put.st);
        ++g_load_over_gen; waiting=false; worn=donor; advance();
        assert(!writes && worn==donor);
        start(w); waiting=true; advance(12); assert(g_story_fix.put.st);
        waiting=false; g_who_played=g_cc_who=w==L?J:L; model=w==L?CC_DOLL_JASON:g_lucia_model;
        worn=story_restore(g_who_played,clothes,{}); advance();
        assert(!writes && selected_after_reload(w));
        start(w); waiting=true; advance(12); assert(g_story_fix.put.st);
        if(w==L){ini_set("source_model","6789"); load_cfg(true);}
        else {g_ol.model=ADULT_MODELS[1];ol_save();}
        waiting=false; advance(1);
        assert(!writes && !g_story_fix.put.st);
        advance();
        if(w==L){load_cfg(true);assert(g_cfg.enabled && g_cfg.src_model==0x6789);}
        else {ol_load(J);assert(ol_on() && g_ol.model==ADULT_MODELS[1]);}
        start(w); waiting=true; advance(12); assert(g_story_fix.put.st);
        cc_pick_person(-1); process_menu(); waiting=false; advance(1);
        assert(!writes && !g_story_fix.put.st);
        advance(); assert(!selected_after_reload(w) && cc_look_now()==-1);
        // A changed garment variant while loading invalidates the queued collection.
        start(w); waiting=true; advance(12); assert(g_story_fix.put.st);
        worn.back().v=0x123; waiting=false; advance(1);
        assert(!writes && !g_story_fix.put.st);
        advance(); assert(writes==1 && worn.back().v==0x123 && selected_after_reload(w));
        // A valid donor in place of the requested native body must still be rejected.
        start(w); waiting=true; advance(12); assert(g_story_fix.put.st);
        requested=donor; waiting=false; advance();
        assert(!applies && asks==1 && selected_after_reload(w));
        puts("PASS native fallback, menu/repair, refusal, readback, save, cut, editor, switch, reload and change");
    }
    for(auto failure:{0,1,2}){
        start(J);
        if(failure==0) g_ol.items.push_back({zt::CHILD_ITEMS[0],base});
        if(failure==1) g_ol.own.clear();
        if(failure==2) g_ol.model=CHILD_MODELS[0];
        if(failure==1){
            const auto saved=bytes(ol_file(J));
            assert(!ol_save() && bytes(ol_file(J))==saved);
            std::ofstream(ol_file(J))<<"model 123\nitem ab cd\n"; // legacy missing recovery
        } else assert(ol_save());
        ol_load(J); assert(!ol_on());
        advance(); ol_load(J); assert(!ol_on() && own(J,inspect(worn)));
    }
    puts("PASS rejected whole-look files stay inactive");
}
"""


def run(program):
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / 'selection'
        subprocess.run(['clang++', '-std=c++20', '-O1', '-fsanitize=address,undefined',
                        '-I', src, '-x', 'c++', '-', '-o', exe], input=program,
                       cwd=tmp, text=True, check=True)
        result = subprocess.run([exe], cwd=tmp, text=True, stdout=subprocess.PIPE)
        print(result.stdout, end='')
        result.check_returncode()
        return result.stdout


if __name__ == '__main__':
    output = run(code + main)
    assert output.count('active=1 identical=1 reloaded=1 native=1 writes=1') == 2
