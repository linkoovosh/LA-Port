"""Replay the shipped F5 picker, body request, story guard, character I/O
and undo stack. Synthetic actors, native requests, UI and filesystem only."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root/'source/src'
editor = (src/'creator.inc').read_text()
plugin = (src/'plugin.cpp').read_text()
catalog = (src/'wear.inc').read_text()
wear = (src/'wear_ui.inc').read_text()
other = (src/'other_look.inc').read_text()
outfits = (src/'outfitlib.inc').read_text()
gate = (src/'dressgate.inc').read_text()
features = (src/'editor_tools.inc').read_text()
fits = (src/'gtafits_ui.inc').read_text()


def part(text, start, stop):
    pos = text.index(start)
    return text[pos:text.index(stop, pos)]


def fn(text, start):
    return part(text, start, '\n}\n') + '\n}\n'


fixture = (root/'tests/story_visibility.cpp').read_text().split('int main()')[0]
fixture = fixture.replace('bool wd_piece_of_item(uint32_t) { return false; }','const Item* wd_piece_of_item(uint32_t) { return nullptr; }')
fixture = fixture.replace('struct WdExact {};','struct WdExact {uint32_t who=0,gen=0,load=0;double at=0;uintptr_t actor=0;List items,before;};')
fixture = fixture.replace('body_meshes=true;', 'save_worker=false,body_meshes=true,look_stays=true,skin_owner=true,dress_gate=true,custom_looks=true,look_clothes=true,copy_any_sex=false,copy_height=false,body_keep=true,body_back=true,f5_session_yield=false,glasses=true,skip_noise=false,source_clothes=false,refused_outfit=true;int body_align=1,skin_match=1,skin_match_gain=100;unsigned source_kit=0;std::set<unsigned> skip,remove,look_drop;')
fixture = fixture.replace('List items; uint64_t model=0;', 'List items,settled,own,own_cloth; uint64_t model=0,cloth_model=0; bool loaded=true,kill=false;struct {uintptr_t actor; unsigned load; List source;} played;')
fixture = fixture.replace('uint32_t real_who=0;', '''uint32_t real_who=0,who=0;
    void changed(){assert(false);} bool tick=true,cross=false,look_in=true; double since=1;''')
fixture = fixture.replace('Off, Apply, On','Off, Apply, On, Hold')
fixture = fixture.replace('bool open=false;', 'bool open=false,cmp=false; int page=0,sel=0,top=0;std::string search;')
fixture = fixture.replace('c!=0;', 'c!=0 && c!=0xffffffff;')
fixture = fixture.replace('return c==1 ? app : requested;', 'return requested;')
fixture = fixture.replace('return bs_same(p,me);', 'return bs_same(p,me)||p.lo==3;')
fixture = fixture.replace('int cc_look_now()', 'int cc_look_now(); void cc_pick_person(int k);int unused_look()')
fixture = fixture.replace('void cc_pick_person(int)', 'void unused_pick(int)')
code = fixture[:fixture.index('struct WdPut {')] + r"""
#include <filesystem>
#include "core/regional.hpp"
regional::State g_regions{};
#include "core/document.hpp"
#include "core/body_finish.hpp"
namespace finish=modmee::finish;
finish::Settings g_finish;
#include "core/editor_options.hpp"
namespace trialwear {void keepBoth(){} void keep(){}}
namespace inktest { bool active(){return false;} }
bool lab_close_hold(const List&){return false;}
bool olib_row_act(int){return false;}
std::vector<std::pair<uint32_t,float>> g_jason_dofs;
constexpr int TRUE=1,MOVEFILE_WRITE_THROUGH=2;
int GetTickCount64(){return 12345;}
bool CopyFileW(const char* a,const char* b,int){return std::filesystem::copy_file(a,b);}
#include <cstring>
#include <unordered_map>
#include <cmath>
#include <fstream>
using Request=std::pair<uint64_t,uint64_t>;
bool reject, corrupt, drop_once, resident_now=true, switching;
bool bs_native_switching(){return switching;}
bool shower_active(uint32_t){return false;}
void insert_items(uint32_t,const List& items,int* bad,std::string*,std::vector<uint32_t>*){
    ++asks; *bad=refused; requested=items;
    if(corrupt) requested.back().v++;
}
void wd_extra_refused(uint32_t){}
bool internal_request(uint32_t){return true;}
Request coll_request_id(uint32_t){return {1,2};}
bool request_loaded(Request){return !waiting;}
bool tw_wait(Ped){return false;}
bool apply_request(Ped p,Request){
    assert(exists(p) && (g_subj.on ? p.lo==3 : p.lo==1));
    if(reject)return false;
    ++writes;
    if(!lost)worn=requested;
    if(drop_once){worn.pop_back();drop_once=false;}
    return true;
}
#include "stream_backend_1021.inc"
// The direct rebuild uses the actual catalogue, independent of streamed slots.
#include "wardrobe.inc"
#include <unordered_set>
#include "wheel.inc"
""" + part(catalog,'constexpr int WD_N =','const wd::Piece* wd_find(') + fn(catalog,'const wd::Piece* wd_find(') + part(catalog,'bool wd_garment(int k)', '// The same garment') + r"""
struct WdKit {std::vector<uint32_t> items;};
std::vector<WdKit> g_wd_kits;
#include "stock_states.inc"
#include "outfit_parts.hpp"
""" + part(wear,'bool wd_preview_complete(', '// A piece of the set that is not') + r"""
WdPut g_wd_copy,g_wd_keep;
void ava_read1614(const WdPut*,uint32_t,const char*,const List*){}
""" + fixture[fixture.index('struct { void request('):] + r"""
#include "core/file_lane.hpp"
modmee::FileLane g_disk;
constexpr int MOVEFILE_REPLACE_EXISTING=1;
bool can_move=true, g_cc_dirty=false;
bool whole_loading=false;
bool lc_unconfirmed(){return whole_loading;}
double g_cc_save_at=0;
std::filesystem::path cc_char_file(){return "live.txt";}
bool MoveFileExW(const char* a,const char* b,int){return can_move && std::rename(a,b)==0;}
FILE* _wfopen(const char* p,const wchar_t* mode){return fopen(p,*mode=='r'?"rb":"wb");}
using DWORD=unsigned long;
constexpr DWORD ERROR_FILE_NOT_FOUND=2,ERROR_ACCESS_DENIED=5,ERROR_SHARING_VIOLATION=32,ERROR_LOCK_VIOLATION=33,ERROR_FILE_EXISTS=80,ERROR_ALREADY_EXISTS=183;
DWORD GetLastError(){return ERROR_FILE_NOT_FOUND;}
FILE* open_held(const std::filesystem::path& p){return fopen(p.c_str(),"rb");}  // tests/settings_file.py runs the real one
void cc_cmp(bool){}  // Compare: tests/profile_safe.py
bool cc_ui3_on(){return false;}
const std::filesystem::path g_dir=".";
float src_stature(uintptr_t){return 0;}
""" + part(plugin,'constexpr float SRC_MIN_STATURE', '// People the adult check refused') + fn(plugin,'bool person_load(') + r"""
bool not_offered(uint64_t){return false;}
#include "face_copy.inc"  // WearSet::face (Copy face); no face is copied in this test
bool fc_pending(){return false;} void fc_cancel(const char*,bool=false){} void fc_next_gen(){}
bool wd_face_place(uint32_t){return false;}
struct WearSet {
    std::map<int,List> kinds,was,base; List tattoo_off; facecopy::Face face;
    bool empty() const{return kinds.empty() && was.empty() && !face.on();}
    bool has(int k)const{return kinds.count(k);}
    void forget(int k){if(k==38)tattoo_off.clear();kinds.erase(k);}
}g_wear,g_wear_alt;
std::string trim(std::string s);
""" + part(editor,'struct CpyFrom {','uint32_t g_full_edit') + r"""
List g_game_open_tattoo_off;
bool g_wear_cross,g_cc_retry_all,g_fs_dirty,g_cf_dirty,g_jg_dirty;
float g_cc_size,g_fs_v[1],g_jg_v[1],g_cf_v[1];
int g_cc_warmth,g_cc_wet,g_cc_marks,g_cc_skin,g_cc_zone[3];
uint32_t g_cc_head,g_full_edit;
uint64_t g_full_model,g_bc_head_next,g_src_active,g_head_active;
std::unordered_map<uint32_t,float> g_cc_over;
constexpr int FS_N=1, JG_N=1, CF_N=1;
struct Ctrl {const char* key="shape";float def=0,lo=-1,hi=1;} FS_CTLS[1],JG_CTLS[1],CF_CTLS[1];
constexpr float CC_MIN_CTL=-.5f, CC_MAX_CTL=1.5f,CC_MIN_SIZE=.942f,CC_MAX_SIZE=1.25f,FIT_HI=1.f;
int fs_find(const char*){return 0;}int jg_find(const char*){return 0;}
struct HcSpec{}g_cc_hair;
struct CmVals{};
std::map<uint64_t,CmVals> g_cm_v;
void hc_write(FILE*){} void cm_write(FILE*){} void wd_write_both(FILE*,const WearSet&){} const WearSet& su_wear_for_file(){return g_wear;}
constexpr uint32_t WD_BASE=0x44e21c90;
bool wd_item_in(const List&,unsigned);
""" + fn(catalog,'bool wd_read_line(') + r"""
bool cm_read_line(const char*){return false;} bool hc_read_line(const char*){return false;}
struct Controls{std::set<unsigned> manual;};
Controls* f5_controls(uint64_t){return nullptr;}
void ol_marks_again(int){} void cc_touch(){} void tb_stop(const char*){} void su_surprise_cancel(){}
bool orig_pe_on(){return false;}
void orig_cancel(unsigned){} void orig_ask(unsigned){} WearSet& wd_cur(){return g_wear;}
bool g_wd_changed_in_subj=false;
std::map<int,List> g_game_open_set;
unsigned g_game_open_who,g_game_open_edit;
uint64_t g_game_open_full;
std::map<int,List> g_game_open_clothes;
""" + part(editor,'bool full_look_edited()', 'bool g_wd_changed_in_subj =') + r"""
bool su_undo_wd_take(std::map<int,List>&,uint32_t& owner,bool&,List*){owner=g_cc_who;return false;}
void su_undo_wd_put(const std::map<int,List>&,uint32_t,bool,const List&){}
void ini_set(const char*,const std::string& v){g_cfg.head_model=strtoull(v.c_str(),nullptr,16);}
std::vector<std::pair<std::string,std::string>> g_people;
std::vector<uint64_t> ids;
const auto& cc_people_hashes(){return ids;}
namespace vise::game {
uint64_t model_hash64(const char* s){for(size_t i=0;i<ids.size();i++)if(g_people[i].first==s)return ids[i];return 0;}
}
void cc_head_pick_end(){}
int picked=-9;
void cc_pick_person(int k){picked=k;}
bool cc_other(){return g_cc_who==PERSCHAR_JASON;}
bool head_on(){return g_cfg.head_model && g_cfg.head_model != g_cfg.src_model;}
uintptr_t actor=456;
uintptr_t player_ptr(){return g_subj.on?actor:real_player_ptr();}
Ped player_ped(){return g_subj.on ? Ped{3,4}:me;}
bool g_game_cut,g_ol_kick,g_ol_kick_real,g_wd_slots_done=true;
struct {bool on=false; uint64_t target=0; unsigned who=0;}g_lc;
bool su_tryon_on(){return false;}
struct {bool mir=false,veiled=false;}g_doll;
bool in_load(){return false;}
bool activity_holds_target(unsigned){return false;}
""" + fn(editor,'bool full_pending(uint32_t who)\n{') + fn(editor,'bool full_pick(uint32_t who, uint64_t model)\n{') + r"""
uint32_t played_character(){return g_who_played;}
int hold_outfit(uint64_t){return resident_now?2:0;}
std::vector<std::pair<uint32_t,float>> g_lucia_dofs;
void people_load(){}
struct PTag{int skin;};
PTag tags[16];
const PTag* cc_tag(std::string name){
    for(size_t i=0;i<ids.size();++i)if(g_people[i].first==name)return tags+i;
    return nullptr;
}
std::string cc_person_tags(int){return "";}
int sex;
int wd_sex_of_model(uint64_t m){return m==ids[5]?3-sex:sex;}
bool cc_people_edit(){return g_pe.on;}
struct CcRow{int kind=0,act=0,arg=0;std::string text,value;bool on=false;int wk=-1;uint64_t transaction=0;uint32_t key=0,outfitFp=0;bool garment_pick=false;int dye_rgb=-1;uint32_t dye_item=0;bool naming=false;};
struct CcView{uint64_t view_session=0;std::vector<CcRow> rows;std::string keys; int tab=0,npc_session=0;uint32_t npc_controls_who=0,preset_who=0;int who=0;uint32_t dye_session=0;};
#include "core/menu.hpp"
using CcEv = editor_input::Event;
constexpr int P_PEOPLE=-2;
void cc_slot_wardrobe(int);
std::filesystem::path cc_slot_file(int){return "slot.txt";}
""" + fn(plugin,'std::string trim(std::string s)') + fn(editor,'std::string cc_lower(') + \
    part(editor,'enum CcAct {','struct CcState {') + fn(editor,'void cc_row(CcView& v, int kind,') + \
    part(editor,'struct CcName {','bool g_cc_ctl_v2') + fn(editor,'int cc_look_now()\n{') + \
    fn(editor,'std::string cc_look_name()\n{') + fn(editor,'int cc_head_now()') + fn(editor,'std::string cc_head_name()\n{') + \
    part(editor,'namespace body_preset {','void cc_load()') + \
    'constexpr unsigned WD_BASE_HISTORY=0x44e21c90u;\n'+part(catalog,'bool wd_restore_cut(', 'bool wd_salon_cut(' if 'bool wd_salon_cut(' in catalog else 'Item wd_salon_cut(').replace('WD_BASE','WD_BASE_HISTORY')+part(editor,'struct CutHistory {','CcSnap g_cc_cmp_keep') + fn(editor,'void cc_slot_load(int n)') + r"""
List wd_merge(const List& w,const WearSet&,bool=false){assert(false);return w;}
namespace hairwear {
constexpr uint32_t choppy=0x5063c02a;
bool played(uint32_t){return false;}
bool active(uint32_t,const WearSet& w){assert(!w.has(31));return false;}
List merge(uint32_t,const List& a,const WearSet& w,bool bare){assert(!w.has(31));return wd_merge(a,w);}
bool trim(uint32_t,List&,const WearSet& w){assert(!w.has(31));return false;}
}
const WearSet& gt_main_set(uint32_t){return g_wear;}
""" + fn(wear,'std::vector<Item> wd_on_main(') + r"""
// Run both whole-look composers through the actual wardrobe overlay.
// Only the full-pick branch is relevant in this fixture.
void wd_sex_sync(){}
int skin_mark(uint32_t){return 0;}
void marks_note(const char*,const std::string&){}
bool ol_clothing(uint32_t h){return h==0x77448899;}
bool ol_cross(){return false;}
constexpr auto OL_JASON=PERSCHAR_JASON;
void bn_ready_into(List&,int){assert(false);}
void bn_keep_into(List&,const List&,std::string*,int){}
bool g_ol_bare;
List g_ol_dress,clothes;
const List& person_cloth(uint64_t){return clothes;}
List gt_game_cloth(uint32_t){return {};}
bool g_load_screen,g_load_now,g_gt_test,g_wheel_picked,g_src_force,g_ol_kick_force;
uint64_t g_ol_real_model;
story_body::WornLook g_played_look;
void gt_whole_hair(uint32_t,const List&,List&){}  // No catalogue in this fixture. See barber_swaps.py.
List retain_layers(uint32_t,List,const List&,const List* = nullptr);
constexpr unsigned GT_MAX=255;
std::vector<int> g_wd_kind_slots{1};
int wd_main_sex(uint32_t){return sex;}
struct {
    bool edited=false,style=false;
    bool same(uint32_t w,uintptr_t p,uint32_t gen)const{return w==g_who_played && p==real_player_ptr() && gen==g_load_over_gen;}
    int close=0;
""" + part(gate,'    void commit(uint32_t w, uintptr_t p, uint32_t gen, bool clothing', "    // The editor's outfit is a single change") + r"""
    bool keep(uint32_t,uintptr_t,uint32_t)const{return !edited;}
} g_game_layers;
""" + fn(gate,'bool game_layers(uint32_t who)\n{') + fn(gate,'const char* gt_why_not(') + r"""
bool gt_preview_piece(Item){return false;}
""" + part(gate,'struct ShowerOutfit {','ShowerOutfit g_shower;') + fn(gate,'bool keep_whole_layers(') + fn(gate,'std::vector<Item> retain_layers(') + r"""
std::string g_custom_text;
constexpr unsigned SRC_NOISE_LAYER=7,SRC_GLASSES=8;
bool src_never(uint32_t){return false;}
bool is_body_mesh(uint32_t h){return story_body::place(h)==story_body::upper||story_body::place(h)==story_body::lower;}
""" + part(plugin,'std::vector<Item> want_from_plain(', '    const bool cross = src_cross()') + r"""
    assert(false);
}
""" + part(plugin,'std::vector<Item> want_from(const std::vector<Item>& lucia) {', '\n') + '\n' + fn(other,'std::vector<Item> ol_want(') + r"""
#include "local_colours.inc"
#include "male_colours.inc"  // bodysteal skin match: BN_SKIN
""" + fn((src/'skin.inc').read_text(),'const UnColour* sk_sample(') + r"""
#include "body_presets.inc"
struct CcDoll{Ped h{3,4};uint32_t who=0;bool crossed=false;};
// The body picker closes a settled copy. No garment hover is outstanding.
// Its unchanged preset must already have suppressed an exact handoff.
struct {
    uint32_t next=0;
    bool current(const CcDoll&) const {return false;}
    void restore(const CcDoll&,List&) const {}
} g_wd_covers;
bool wd_awaiting_read(){return false;}
struct {
    bool current(const CcDoll&) const {return false;}
    bool still_worn(const List&) const {assert(false);return false;}
} g_wd_accessory_history;
bool wd_prepare_close(uint32_t,List&,List&){assert(false);return false;}
bool wd_played_copy(const CcDoll&){return false;}
bool wd_previous_preview(const CcDoll&,const List&){return false;}
bool wd_wrist_pending(const CcDoll&){return false;}
const List* wd_shirt_target(const CcDoll&,const List&){return nullptr;}
bool wd_cap_pending(const CcDoll&){return false;}
void wd_apply_wrist(List&){assert(false);}void wd_apply_cap_undo(List&,const List&){assert(false);}
WearSet* g_wd_bake_saved=nullptr;
uint32_t g_wd_copy_gen,g_wd_cancel_gen;
""" + part(wear,'std::vector<Item> wd_close_outfit(', '    auto diff =') + r"""
    assert(false); // only settled copies here
}
""" + fn(wear,'std::vector<Item> wd_close_list(') + r"""
uint32_t g_src_head;
double g_wd_keep_kick;
void orig_match_close(const WdExact&){}
""" + fn(wear,'void wd_exact_note(uint32_t who, std::vector<Item> items)\n{') + r"""
namespace inktest { List closing(const CcDoll& d){return wd_close_list(d);} }
struct {
    unsigned kit=0,load=0;
    uintptr_t actor=0;
    bool clothes=false,tracked=false;
    std::map<int,List> picks;
    bool same_appearance() const {return true;}
} g_cc_opening_outfit;
bool wd_item_in(const List& a,unsigned h){return contains(a,h);}
// Asked only when the copy refused a pick (saved_outfits.py).
bool wd_in_kind(int,unsigned){assert(false);return false;}
bool su_outfit_kind(int);
bool wd_bare_for(unsigned){return false;}
List wd_places(uint32_t){assert(false);}
bool wd_share_place(const List&,const List&){assert(false);}
""" + fn(editor,'void wd_close_player(const CcDoll& d)\n{') + r"""
facecopy::Face g_game_open_face;
bool wd_played_copy(const decltype(g_doll)&){return g_subj.on && !g_subj.cross && g_subj.real_who==g_cc_who;}
int g_wd_copy_settled=0;
void gt_note_pick(WearSet& w,int k,unsigned){w.base[k]={{123,WD_BASE}};}
""" + fn(wear,'void wd_changed(') + part(catalog,'struct WdPage {','constexpr int WD_NPAGES') + \
    part(outfits,'constexpr int SU_OUTFIT_PAGES','constexpr int A_OUTFIT_PAGE') + fn(outfits,'bool su_outfit_kind(') + \
    part(editor,'void su_mark_outfit(', 'void su_outfit_load(') + r"""
struct {unsigned who=0;}g_wd_yield;
void choose_after_sleep(unsigned){}
bool g_game_open_fit=false;
bool wd_hair_fitted(){return false;}
""" + fn(gate,'void commit_outfit(uint32_t who)') + r"""
void close_visit(uint32_t real){
    const bool relook=false,gone=false;
    g_cc.open=false;
""" + part(editor,'                if (!relook && !gone && g_subj.who == real && g_cc_who == real && g_wd_changed_in_subj', '                // Note 7i') + r"""
    g_subj.on=false;
}
void saved_wardrobe(){
    for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA})for(int same:{0,1}){
        g_cc_who=g_who_played=g_game_open_who=g_subj.real_who=g_subj.who=who;
        g_cc.open=g_subj.on=true;g_subj.cross=g_wear_cross=false;
        g_gt_on=true;g_game_layers={};g_wd_changed_in_subj=false;clear_outfit_pick();
        sex=who==PERSCHAR_JASON?2:1;
        g_wd_copy_settled=1;
        g_game_open_full=g_full_model=0;g_wear={};
        const unsigned shirt=who==PERSCHAR_JASON?0x6be78b02u:0xc2896a70u;
        std::ofstream("slot.txt")<<"wear 0 "<<std::hex<<shirt<<":44e21c90\n";
        if(same)g_wear.kinds[0]={{shirt,WD_BASE}};
        g_game_open_set=g_wear.kinds;g_game_open_clothes=wardrobe_clothes();
        assert(game_layers(who));
        // Match a double activation as well as a fresh selection.
        for(int i=0;i<2;++i){
            cc_slot_load(1);
            assert(g_wear.has(0)&&g_wear.kinds.at(0).front().h==shirt);
            assert(g_outfit_pick.current(who) && g_outfit_pick.includes(0) && !g_outfit_pick.includes(31));
            assert(!g_wd_copy_settled && contains(g_wear.base.at(0),123));
        }
        close_visit(who);
        assert(g_game_layers.edited && !game_layers(who));
        // Repeating a saved style must not take ownership of native clothes.
        g_cc.open=g_subj.on=true;g_wd_changed_in_subj=false;clear_outfit_pick();
        g_game_layers={};g_wear={};
        g_wear.kinds[38]={{0x384ff72eu,WD_BASE}};
        g_game_open_set=g_wear.kinds;g_game_open_clothes=wardrobe_clothes();
        std::ofstream("slot.txt")<<"wear 38 384ff72e:44e21c90\n";
        cc_slot_load(1);
        assert(g_style_pick.current(who) && !g_outfit_pick.current(who));
        close_visit(who);
        assert(g_game_layers.style && game_layers(who));
        // An empty replacement must invalidate a prior selection in this visit.
        g_cc.open=g_subj.on=true;g_wd_changed_in_subj=false;clear_outfit_pick();
        g_game_layers={};g_wear={};g_game_open_set.clear();g_game_open_clothes.clear();
        cc_slot_load(1);
        assert(g_style_pick.current(who));
        std::ofstream("slot.txt")<<"skin 9\n";
        cc_slot_load(1);
        assert(g_wear.kinds.empty() && !g_style_pick.current(who));
        close_visit(who);
        assert(!g_game_layers.style && game_layers(who));
        // A rejected load must not grant a fresh wardrobe edit.
        g_cc.open=g_subj.on=true;g_wd_changed_in_subj=false;clear_outfit_pick();
        g_game_layers={};g_game_open_set=g_wear.kinds;g_game_open_clothes=wardrobe_clothes();
        std::ofstream("slot.txt")<<"# Modmee profile 2\nwear 0 00000001:00000001\n";
        cc_slot_load(1);
        assert(!g_wd_changed_in_subj && !g_outfit_pick.current(who) && !g_style_pick.current(who) && g_wear.kinds==g_game_open_set);
        close_visit(who);
        assert(game_layers(who));
    }
    puts("PASS full saved character wardrobe at F5 close, changed and reselected, both leads");
}
// Load from saved character with one section selected, through the shipped section loader.
saved_part::Options g_section;
saved_part::Options& cc_options(){return g_section;}
bool cc_saved_ready(){return true;}
struct WdExtra{uint32_t h=0,v=0;int kind=0;};
std::vector<WdExtra> g_wd_extra;
constexpr int WD_XARG=1<<20;
const WdExtra* wd_extra(uint32_t){return nullptr;}
int wd_clothing_body(){return sex;}
int wd_garment_arg(int arg,int){return arg;}  // the saved cut fits this body
int wd_arg_kind(int a){return wd::PIECES[a].cat;}
Item wd_arg_item(int a){return {wd::PIECES[a].h,WD_BASE};}
void wd_note_was(WearSet&,int){}  // no game outfit has been read in this fixture
""" + fn(catalog,'inline Item wd_catalog_item(') + fn(features,'void cc_start_step(') + \
    fn(features,'bool cc_prepare_items(') + fn(features,'void cc_load_part(int n)') + r"""
void saved_sections(){
    Item shirt{};
    for(const auto& p:wd::PIECES)if(p.cat==0){shirt=wd_catalog_item(p.h);break;}
    const Item ink{0x384ff72eu,WD_BASE};
    assert(shirt.h && wd_find(shirt.h)->cat==0);
    for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA})for(int section:{int(saved_part::Clothes),int(saved_part::Cosmetics)}){
        g_cc_who=g_who_played=g_game_open_who=g_subj.real_who=g_subj.who=who;
        g_cc.open=g_subj.on=true;g_subj.cross=g_wear_cross=false;
        g_gt_on=true;g_game_layers={};g_wd_changed_in_subj=false;clear_outfit_pick();
        sex=who==PERSCHAR_JASON?2:1;
        g_wd_copy_settled=1;
        g_game_open_full=g_full_model=0;g_wear={};
        // The section's saved pick is already in the character file while the
        // game shows another outfit. Selecting it again is the only change.
        const bool clothes=section==saved_part::Clothes;
        const int k=clothes?0:38;
        const Item item=clothes?shirt:ink;
        g_wear.kinds[k]={item};
        g_game_open_set=g_wear.kinds;g_game_open_tattoo_off=g_wear.tattoo_off;g_game_open_clothes=wardrobe_clothes();
        char row[64];
        snprintf(row,sizeof row,"wear %d %08x:%08x\n",k,item.h,item.v);
        std::ofstream("slot.txt")<<row;
        assert(game_layers(who));
        g_section.part=section;
        for(int i=0;i<2;++i){
            cc_load_part(1);
            assert(g_wd_changed_in_subj && g_wear.kinds==g_game_open_set && g_wear.tattoo_off.empty());
        }
        close_visit(who);
        if(clothes)assert(g_game_layers.edited && !game_layers(who));
        else assert(g_game_layers.style && !g_game_layers.edited && game_layers(who));
    }
    g_section={};
    puts("PASS saved character Clothes and Cosmetics sections reselected at F5 close, both leads");
}
// GTAFits Try on selected, through the shipped review picks and try-on transaction.
bool wd_replace_conflicts(WearSet&,int,Item){return false;}  // no other garment in these sets
""" + fn(editor,'void su_put(WearSet& w, int k, std::vector<Item> v)') + r"""
constexpr int P_WD=-7;
namespace sharing { bool guard(){return true;} }
// The catalogue has been read, every kit is present and each piece fits the lead.
bool g_wd_unavailable=false;
bool wd_kits_ready(){return true;}
bool wd_usable(const wd::Piece&){return true;}
bool wd_fits(const wd::Piece&,int){return true;}
bool wd_hidden_fit(uint32_t){return false;}
// Layered outfits and separate layers do not occur in these sets.
bool wd_outer_eligible(Item){return false;}
bool wd_separate_layers(int,Item,int,Item){return false;}
""" + fn(catalog,'uint64_t wd_blocked_layers(const WearSet& w)') + r"""
namespace gf { List wd_places(uint32_t h){return {{h,WD_BASE}};} }  // one place per piece; the outer stub stays unused
#include "gtafits.hpp"
""" + part(wear,'template <class Picks>\nvoid wd_drop_stand_in(','// Resolve explicit choices') + part(fits,'namespace gf {','void jump(') + part(fits,'bool compatible()','bool rows(CcView& v)') + r"""}
void gtafits_tryon(){
    for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA})for(int back:{0,1}){
        g_cc_who=g_who_played=g_game_open_who=g_subj.real_who=g_subj.who=who;
        g_cc.open=g_subj.on=true;g_subj.cross=g_wear_cross=false;g_cc.page=P_WD-3;
        g_gt_on=true;g_game_layers={};g_wd_changed_in_subj=false;clear_outfit_pick();
        sex=who==PERSCHAR_JASON?2:1;
        g_wd_copy_settled=1;
        g_game_open_full=g_full_model=0;g_wear={};
        const int lead=who==PERSCHAR_JASON?1:2;
        int arg=-1,other=-1;
        for(int i=0;i<int(std::size(wd::PIECES));++i){
            const auto& p=wd::PIECES[i];
            if(p.cat!=0||!p.name||(p.sex&&p.sex!=lead))continue;
            if(arg<0)arg=i;else{other=i;break;}
        }
        assert(arg>=0 && other>=0 && wd::PIECES[arg].h!=wd::PIECES[other].h);
        // The outfit's piece is already in the editor's set while the game
        // shows another outfit. With back, another shirt was tried first.
        g_wear.kinds[0]={wd_arg_item(arg)};
        g_wear.kinds[38]={{0x384ff72eu,WD_BASE}};
        g_game_open_set=g_wear.kinds;g_game_open_tattoo_off=g_wear.tattoo_off;g_game_open_clothes=wardrobe_clothes();
        assert(game_layers(who));
        if(back){g_wear.kinds[0]={wd_arg_item(other)};wd_changed("Shirt changed.");}
        gf::ui={};gf::ui.open=true;gf::ui.detail="3015";
        gf::ui.outfit={"3015","Fixture",lead,{{gf::fullName(wd::PIECES[arg]),wd::PIECES[arg].h}}};
        gf::match();
        assert(gf::ui.lead==lead && gf::count()==1 && gf::ui.picks[0].arg==arg);
        gf::apply();
        assert(g_wear.kinds==g_game_open_set);
        close_visit(who);
        assert(g_game_layers.edited && !g_game_layers.style && !game_layers(who));
        // Only the chosen category is claimed, not the rest of the set.
        assert(g_outfit_pick.includes(0) && !g_outfit_pick.includes(38) && !g_style_pick.kinds);
    }
    gf::ui={};g_cc.page=0;
    puts("PASS GTAFits pieces already in the set tried on at F5 close, both leads");
}
namespace bp=body_preset;
using namespace story_body;
List parts(int n){
    return {{zt::HEADS[n],base},{zt::BODY_UPPER[n],base},{zt::BODY_LOWER[n],base}};
}
void file(int i,List items,float height=1.77f){
    PersonRead r; r.model=ids[i]; r.stature=height; r.items=items;
    r.dofs={{0x722b3991u,.65f},{0x334633c1u,.99f},{999,1.f}};
    person_save(r);
}
void step(int n=1){
    while(n--){g_now+=.2;bp::tick();}
}
List without(List v){
    std::erase_if(v,[](Item i){return place(i.h)==upper||place(i.h)==lower;});
    return v;
}
void pick(int k){
    bp::press(A_BP_PICK,k);step(5);
    if(!bp::session.verified())fprintf(stderr,"preview %d failed %s\n",k,g_cc_note.c_str());
    assert(bp::session.verified());
}
void apply(int k){pick(k);bp::press(A_BP_APPLY,k);assert(!bp::preview.body);}
// A look chosen again (GTAFits Try on of a piece already in the set, while the game shows other clothes) still goes on at
// the F5 close after a body preset is applied, or previewed and cancelled, before the close. A body moves the set's
// revision but changes no clothes. Without Try on, or with look_stays=0, the close leaves the game's clothes.
void tryon_then_body(){
    for(uint32_t who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(int then:{0,1,2,3}){  // 0 apply, 1 preview and cancel, 2 apply without Try on, 3 as 0 with look_stays=0
        bp::forget();g_cc_undo.clear();g_cc_redo.clear();g_ol={};g_cfg={};g_cfg.look_stays=then!=3;
        g_cc_who=g_who_played=g_subj.real_who=g_subj.who=who;
        const bool j=who==PERSCHAR_JASON;
        sex=j?2:1;
        model=j?CC_DOLL_JASON:g_lucia_model;
        g_cc.open=g_subj.on=true;g_subj.cross=g_wear_cross=false;
        g_ol.who=who;g_ol_kick=j;
        g_head_active=0;
        worn=rebuild(who,{{1,base}},[](unsigned){return false;});
        g_src_head=inspect(worn).h.h;
        if(j){
            for(auto& i:worn){
                if(place(i.h)==face)i.v=0x6fa34840;
                if(place(i.h)==hair)i.v=0x2324;
            }
        }else worn.push_back({0xc3705dc9u,0x2324});
        worn.push_back({0xdc09f658,0x123});
        worn.push_back({0x77448899,0x8899});
        g_full_model=0;g_game_open_who=who;g_game_open_full=g_full_model;g_game_open_edit=g_full_edit;
        g_cc.page=P_WD-3;
        g_gt_on=true;g_game_layers={};g_wd_changed_in_subj=false;clear_outfit_pick();
        g_wd_copy_settled=1;
        g_wear={};
        const int lead=j?1:2;
        int arg=-1;
        for(int i=0;i<int(std::size(wd::PIECES));++i){
            const auto& p=wd::PIECES[i];
            if(p.cat==0&&p.name&&(!p.sex||p.sex==lead)){arg=i;break;}
        }
        assert(arg>=0);
        g_wear.kinds[0]={wd_arg_item(arg)};
        g_game_open_set=g_wear.kinds;g_game_open_tattoo_off=g_wear.tattoo_off;g_game_open_clothes=wardrobe_clothes();
        assert(game_layers(who));
        if(then!=2){
            gf::ui={};gf::ui.open=true;gf::ui.detail="3015";
            gf::ui.outfit={"3015","Fixture",lead,{{gf::fullName(wd::PIECES[arg]),wd::PIECES[arg].h}}};
            gf::match();gf::apply();
            assert(g_wear.kinds==g_game_open_set && g_outfit_pick.current(who));
            gf::ui={};
        }
        const auto gen=g_wd_gen;
        bp::open();CcView v;bp::rows(v);
        if(then==1){
            pick(2);bp::press(A_BP_CANCEL,0);step(8);
            assert(!bp::preview.body && !bp::saved.body);
        }else{
            apply(2);
            assert(bp::saved.body==ids[2]);
        }
        assert(g_wd_gen!=gen && g_wear.kinds==g_game_open_set && g_outfit_pick.current(who)==(then<2));
        close_visit(who);
        assert(g_game_layers.edited==(then<2));
        bp::forget();g_cfg={};g_cc.open=g_subj.on=false;g_cc.page=0;
    }
    puts("PASS a look tried on again still goes on at the F5 close after a body preset is applied or previewed, both leads; look_stays=0 as 0.42.3");
}
int main(){
    std::filesystem::create_directory("modmee_people");
    for(int i=0;i<8;i++){
        ids.push_back(i==6?CHILD_MODELS[0]:ADULT_MODELS[i]);
        g_people.push_back({"test"+std::to_string(i),"Person"+std::to_string(i)});
        tags[i].skin=i==1?2:1;
        file(i,parts(i));
    }
    file(7,parts(7),1.1f);
    int routes=0,dropped=0,protected_cases=0,missed=0;
    for(uint32_t who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(int mode:{0,1,2}){
        bp::forget();g_cc_undo.clear();g_cc_redo.clear();g_ol={};g_cfg={};
        g_cc_who=g_who_played=g_subj.real_who=g_subj.who=who;
        const bool j=who==PERSCHAR_JASON;
        sex=j?2:1;
        model=j?CC_DOLL_JASON:g_lucia_model;
        g_cc.open=g_subj.on=true;
        g_ol.who=who;g_ol_kick=j&&!mode;
        g_head_active=0;
        if(mode && j){g_ol.st=OlState::On;g_ol.model=ids[mode-1];g_ol.items=parts(mode-1);}
        if(mode && !j){
            g_cfg.enabled=true;g_cfg.src_model=g_src_active=ids[0];g_src_items=parts(0);
            if(mode==2){g_cfg.head_model=g_head_active=ids[1];g_src_items[0]=parts(1)[0];}
        }
        worn=mode?(j?g_ol.items:g_src_items):rebuild(who,{{1,base}},[](unsigned){return false;});
        g_src_head=inspect(worn).h.h;
        if(mode)for(unsigned n=1;n<=6;++n)worn.push_back({0xfab00000u+n,base});
        if(j&&!mode){
            for(auto& i:worn){
                if(place(i.h)==face)i.v=0x6fa34840;
                if(place(i.h)==hair)i.v=0x2324;
            }
        }else worn.push_back({j?0x6324c736u:0xc3705dc9u,0x2324});
        worn.push_back({0xdc09f658,0x123});
        worn.push_back({0x77448899,0x8899});
        const List start=worn;
        g_gt_on=false; // gate unavailable, still enabled in config
        auto open_look=[&]{
            g_full_model=mode?(j?g_ol.model:g_cfg.src_model):0;
            g_game_open_who=who;g_game_open_full=g_full_model;g_game_open_edit=g_full_edit;
        };
        open_look();
        {
            const int other=j?-2:-3,own=j?-3:-2;
            const auto key=bp::storyKey(other);
            g_cc.search=j?"LuCiA":"JaSoN";
            CcView rows;
            assert(bp::lead_rows(rows,900)==1 && rows.rows.back().act==900 && rows.rows.back().arg==3-sex);
            rows={};assert(bp::lead_rows(rows,0)==1 && rows.rows.back().arg==other);
            g_cc.search.clear();rows={};assert(bp::lead_rows(rows,0)==2);
            bp::open();
            bp::press(A_BP_PICK,other);assert(!bp::preview.body);
            g_cfg.copy_any_sex=true;
            bp::leave();pick(other);
            const auto expected=bp::storyPair(key);
            assert(inspect(worn).u==expected.u && inspect(worn).l==expected.l);
            assert(story_ok(who,worn) && without(start)==without(worn));
            assert(!bp::active.worn(j?PERSCHAR_LUCIA:PERSCHAR_JASON,worn));
            for(auto bad:{start,worn}){
                bad.push_back(expected.u);assert(!bp::active.worn(who,bad));
            }
            auto wrong=worn;
            for(auto& item:wrong)if(item==expected.l)++item.v;
            assert(!bp::active.worn(who,wrong));
            wrong=worn;wrong.push_back({j?0x144e6ee3u:0x1ffa54dcu,base});
            assert(!bp::active.worn(who,wrong));
            bp::press(A_BP_APPLY,own);assert(!bp::saved.body);
            bp::press(A_BP_CANCEL,0);step(8);assert(worn==start);
            apply(other);assert(bp::saved.body==key && bp::closing(start,false)==worn);
            assert(bp::parse(("bodypreset "+std::string(j?"072b3ff4":"d058819f")+" 0 0 "+
                    (j?"fffffffffffffffe":"fffffffffffffffd")).c_str()).body==key);
            pick(own);bp::press(A_BP_APPLY,-1);step(6);assert(inspect(worn).u==bp::storyPair(bp::storyKey(own)).u);
            if(mode){bp::press(A_BP_BASE,0);step(8);}
            assert(worn==start);
            bp::forget();g_cc_undo.clear();g_cc_redo.clear();g_cfg.copy_any_sex=false;
            puts("PASS story picker, search, cross-body preview, rejection, cancel, apply, close and restore");
        }
        g_fs_v[0]=.25f;g_cc_over={{999,.3f}};g_cc_skin=22;g_cc_warmth=-13;
        bp::open();CcView v;bp::rows(v);
        assert(bp::catalog.size()==5 && bp::catalog.front()==(mode==2 ? 1 : 0));
        assert(bp::gaps.at(bp::catalog.front())==bp::noEstimate);
        auto seed=[](Item i,int zone,int n){
            UN_SKIN.push_back({i.h,i.v,zone,n,n-10,n-20});
        };
        for(int i=0;i<5;i++){
            seed(parts(i)[0],2,150);
            seed(parts(i)[1],1,i==3?150:100);
            if(i!=4) seed(parts(i)[2],0,110);
        }
        if(!mode) seed(inspect(start).u,1,150);
        std::sort(UN_SKIN.begin(),UN_SKIN.end(),[](auto a,auto b){return a.item<b.item;});
        bp::open();v={};bp::rows(v);
        assert(bp::catalog.front()==3 && bp::gaps[3]==0 && bp::gaps[4]==bp::noEstimate);
        assert(std::string(bp::tone(8)).starts_with("Close") && std::string(bp::tone(9)).starts_with("Colour differs"));
        bp::open();UN_SKIN.clear();v={};bp::rows(v);
        assert(bp::catalog.front()==(mode==2?1:0));
        g_cc.search="person3";v={};bp::rows(v);
        assert(v.rows.back().act==A_BP_PICK && v.rows.back().arg==3);
        waiting=true;bp::press(A_BP_PICK,2);step(2);assert(bp::job.put.st);
        bp::press(A_BP_PICK,3);step(2);
        v={};bp::rows(v);
        const int loadingRow=std::find_if(v.rows.begin(),v.rows.end(),[](auto r){return r.act==A_BP_APPLY;})-v.rows.begin();
        CcEv late{4,loadingRow};late.tab=v.tab;late.preset_who=who;late.act=A_BP_APPLY;late.arg=3;
        late.transaction=v.rows.at(loadingRow).transaction;
        assert(late.matches_row(v));
        waiting=false;step(5);
        assert(bp::session.verified() && bp::active.id.body==ids[3] && bp::closing(worn).empty());
        v={};bp::rows(v);assert(v.preset_who==who);
        assert(!late.matches_row(v)); // a click on Loading must not keep a later result
        const int row=std::find_if(v.rows.begin(),v.rows.end(),[](auto r){return r.kind==0;})-v.rows.begin();
        assert(v.rows.at(row).act==A_BP_APPLY && v.rows[row].arg==3);
        CcEv ev{4,row};ev.tab=v.tab;ev.preset_who=who;ev.act=A_BP_APPLY;ev.arg=3;
        ev.transaction=v.rows[row].transaction;
        assert(ev.transaction && ev.matches_row(v));
        ++v.rows[row].transaction;assert(!ev.matches_row(v));
        --v.rows[row].transaction;assert(ev.matches_row(v));
        v.rows[row].arg=2;assert(!ev.matches_row(v));
        v.rows[row].arg=3;v.preset_who=0;assert(!ev.matches_row(v));
        bp::press(A_BP_APPLY,2);assert(!bp::saved.body && bp::session.verified());
        bp::press(A_BP_CANCEL,0);step(6);assert(worn==start && g_cc_undo.empty());
        // A different copy can have an identical outfit after confirmation.
        pick(3);
        ++actor;
        bp::press(A_BP_APPLY,3);
        assert(!bp::saved.body && !bp::preview.body && g_cc_undo.empty());
        step(7);assert(worn==start);
        for(int fault=0;fault<9;fault++){
            reject=fault==0;corrupt=fault==1;refused=fault==2;resident_now=fault!=3;
            lost=fault==4;waiting=fault==5;
            bp::press(A_BP_PICK,3);step();
            if(fault==6)++g_load_over_gen;
            if(fault==7)++actor;
            if(fault==8)++g_wd_gen;
            step(57);
            assert(worn==start && !bp::saved.body && !bp::preview.body);
            lost=waiting=refused=reject=corrupt=false;resident_now=true;
        }
        switching=true;bp::press(A_BP_PICK,2);step(3);switching=false;
        assert(!bp::preview.body && worn==start);
        drop_once=true;bp::press(A_BP_PICK,2);step(12);
        assert(!bp::preview.body && worn==start && g_cc_note.find("restored")!=std::string::npos);
        file(3,{{zt::CHILD_ITEMS[0],base},parts(3)[1],parts(3)[2]});
        bp::press(A_BP_PICK,3);step(3);assert(worn==start&&!bp::preview.body);file(3,parts(3));
        if(mode){
            const int h=mode-1;file(h,parts(h),1.1f);
            bp::press(A_BP_PICK,2);step(4);assert(worn==start&&!bp::preview.body);file(h,parts(h));
        }
        for(int problem=0;problem<4;++problem){
            auto broken=parts(3);
            if(problem==3)broken.push_back(broken[1]);
            else broken.erase(broken.begin()+problem);
            broken.push_back({0x77444444,base});
            file(3,broken);bp::press(A_BP_PICK,3);step(4);
            assert(worn==start&&!bp::preview.body&&!bp::saved.body);
        }
        file(3,parts(3));
        apply(2);const auto first=worn;
        assert(story_ok(who,worn) && without(worn)==without(start) && bp::saved.body==ids[2]);
        assert(wd_on_main(start,who)==worn);
        assert(bp::before_look(who,worn)==(mode?worn:start));
        if(mode){
            auto& source=j?g_ol.items:g_src_items;
            const List old=source;
            source=start;clothes={start.back()};
            assert((j?ol_want(worn):want_from(worn))==worn);
            auto overlay=bp::active;bp::active={};
            assert((j?ol_want(worn):want_from(worn))==start);
            bp::active=overlay;source=old;
        }
        auto bad=worn;bad.back()={zt::CHILD_ITEMS[0],base};assert(!story_ok(who,bad));
        bad=worn;bad.push_back(parts(4)[1]);assert(!story_ok(who,bad));
        bad=worn;for(auto& i:bad)if(place(i.h)==head)i=parts(4)[0];assert(!story_ok(who,bad));
        bp::Shape baseValues{{0x722b3991u,.1f},{0x334633c1u,.2f},{999,.3f}};
        auto shaped=*bp::shape(&baseValues,who);
        assert(shaped[0].second==.65f && shaped[1]==baseValues[1] && shaped[2]==baseValues[2]);
        apply(3);assert(without(worn)==without(first)&&g_cc_undo.size()==2);
        const auto second=worn;
        cc_undo(false);step(6);assert(first==worn);cc_undo(true);step(6);assert(second==worn);
        cc_save_to("slot.txt",true); cc_save_to("live.txt",false);assert(std::filesystem::exists("slot.txt") && std::filesystem::exists("live.txt"));
        can_move=false;
        g_cc_skin=51;
        const auto generation=g_character_revision[j];
        g_cc_dirty=true;
        whole_loading=true;
        cc_save();
        assert(g_cc_dirty && g_character_revision[j]==generation && cc_pending_files.empty());
        assert(!cc_save_to("slot.txt",true));
        whole_loading=false;
        cc_save();
        assert(g_cc_dirty && g_character_revision[j]==generation && g_cc_save_at>g_now);
        assert(cc_pending_files.count("live.txt") && !cc_pending_files.count("slot.txt"));
        modmee::Document unchanged;
        assert(unchanged.read(fopen("live.txt","rb"),WD_N));
        assert(std::find(unchanged.lines.begin(),unchanged.lines.end(),"skin 22")!=unchanged.lines.end());
        assert(std::find(cc_pending_files.at("live.txt").lines.begin(),cc_pending_files.at("live.txt").lines.end(),"skin 51")!=cc_pending_files.at("live.txt").lines.end());
        can_move=true;
        g_cc_skin=22;
        cc_save();
        assert(!g_cc_dirty && g_character_revision[j]==generation+1 && !cc_pending_files.count("live.txt"));
        std::ofstream("slot.txt")<<"# Modmee profile 2\nsize 1.0\nskin 1\n";
        const auto beforeChoice=body_preset::saved;
        modmee::Document section;
        assert(section.parse("size 1.03\nskin -7\nface shape 0.7\nc 000003e7 0.4\nwalkstyle 17\nfull_look 8888\n",WD_N));
        std::string unused;
        const auto beforeWalk=g_walk_pick;
        const auto fullBefore=g_full_model;
        g_finish.v[finish::ThighL]=j?119:85;
        g_finish.v[finish::Tier]=finish::Athletic;
        g_finish.v[finish::Tan]=50;
        const auto finishBefore=g_finish;
        assert(cc_save_to("finish-test.txt",true));
        g_finish={};
        std::string finishName;
        assert(cc_load_from("finish-test.txt",&finishName) && g_finish==finishBefore);
        const auto priorSnapshot=cc_snap_take();
        cc_apply_profile(section,&unused,saved_part::Face);
        assert(g_fs_v[0]==.7f && g_cc_skin==22 && g_cc_size==priorSnapshot.size && g_cc_over==priorSnapshot.over);
        assert(g_walk_pick==beforeWalk && body_preset::saved==beforeChoice && g_full_model==fullBefore);
        cc_apply_profile(section,&unused,saved_part::Hair);
        assert(g_fs_v[0]==.7f && g_cc_skin==22 && g_cc_over==priorSnapshot.over && body_preset::saved==beforeChoice);
        assert(g_finish==finishBefore);
        cc_apply_profile(section,&unused,saved_part::Body);
        assert(g_finish==finish::Settings{});
        assert(g_fs_v[0]==.7f && g_cc_skin==-7 && g_cc_size==1.03f && g_cc_over.at(999)==.4f);
        assert(g_walk_pick==beforeWalk && g_full_model==fullBefore);
        cc_snap_put(priorSnapshot,true);
        assert(g_finish==finishBefore);
        g_finish={};
        assert(g_cc_skin==22 && body_preset::saved==beforeChoice);
        const auto undoBefore=g_cc_undo.size();
        cc_slot_load(1);
        assert(g_cc_skin==22 && g_cc_undo.size()==undoBefore && g_cc_note.find("Incomplete")!=std::string::npos);
        assert(cc_save_to("slot.txt",true));
        file(3,parts(3),1.f);
        const auto count=g_cc_undo.size();cc_slot_load(1);
        assert(count==g_cc_undo.size() && g_cc_note.find("unavailable")!=std::string::npos);
        file(3,parts(3));
        apply(-1);assert(inspect(worn).u.h==(j?0xb9bab173u:0x492eee75u)&&without(worn)==without(start));
        cc_slot_load(1);step(6);assert(worn==second && bp::saved.body==ids[3]);
        bp::leave();g_subj.on=g_cc.open=false;worn=start;
        can_move=false;
        assert(!cc_save_to("live.txt",false));
        std::ofstream("other.txt")<<"skin 19\n";
        assert(cc_load_from("other.txt",nullptr) && g_cc_skin==19);
        assert(cc_load_from("live.txt",nullptr) && g_cc_skin==22);
        can_move=true;
        assert(cc_save_to("live.txt",false));step(7);
        assert(worn==second && story_ok(who,worn) && g_fs_v[0]==.25f && g_cc_over.at(999)==.3f && g_cc_skin==22 && g_cc_warmth==-13);
        std::ofstream("old.txt")<<"skin 9\n";
        std::string l;cc_load_from("old.txt",&l);step(7);
        assert(!bp::saved.body && worn==start && g_cc_skin==9);
        // A different whole look may come up before a saved slot's source
        // has finished loading. No preset may transfer across these heads.
        bp::forget();
        const auto oldCfg=g_cfg;
        const auto oldOl=g_ol;
        const auto oldSource=g_src_items;
        if(j){g_ol.st=OlState::On;g_ol.items=parts(4);g_ol.model=ids[4];g_ol_kick=false;}
        else{g_cfg.enabled=true;g_cfg.src_model=g_src_active=ids[4];g_cfg.head_model=g_head_active=0;g_src_items=parts(4);}
        worn=parts(4);picked=-9;
        const auto prior=writes;
        cc_slot_load(1);step(8);
        assert(picked==(!mode?-1:j?mode-1:0) && worn==parts(4) && writes==prior);
        if(mode==2&&!j)assert(g_bc_head_next==ids[1]);
        g_cfg=oldCfg;g_ol=oldOl;g_src_items=oldSource;
        g_src_active=g_cfg.src_model;g_head_active=g_cfg.head_model;
        worn=start;step(8);assert(worn==second);
        cc_load_from("old.txt",&l);step(7);assert(worn==start);
        // A settled but shortened mirror loses exact layers in the old
        // Lucia close path when game_layers is false. Jason never used it.
        const List extras{{0x630f688d,0xface},{0x2001a770,0xcafe},{0x18cd978d,0xbaad}};
        List real=start;
        real.insert(real.end(),extras.begin(),extras.end());
        for(int op=0;op<4;++op){
            g_cc.open=g_subj.on=true; ++g_subj.since;
            open_look();
            worn=real;worn.resize(worn.size()-extras.size());
            bp::open();v={};bp::rows(v);
            if(op==1){pick(2);bp::press(A_BP_CANCEL,0);}
            if(op==2)apply(2);
            if(op==3)apply(3);
            const int before=writes;
            g_wd_copy_gen=g_wd_gen;
            const auto shortCopy=wd_close_list({{3,4},who});
            assert(shortCopy.size()>=8 && shortCopy==worn && !contains(shortCopy,extras[0].h));
            bp::leave();g_cc.open=false;
            if(!j)wd_close_player({{3,4},who});
            const auto exact=j?List{}:g_wd_exact.items;
            assert(exact.empty());
            g_subj.on=false;worn=exact.empty()?real:exact;
            step(9);
            assert(without(worn)==without(real));
            if(op<2)assert(worn==real && writes==before);
            else assert(inspect(worn).u==parts(op)[1] && writes==before+1);
            if(mode){
                // Recompose the current full pick using a source record that
                // omits the player's two live tattoos and accessory.
                auto& source=j?g_ol.items:g_src_items;
                const auto keep=source;
                source=start;clothes={start.back()};
                if(j){
                    g_ol_real_model=g_ol.model;
                    g_ol.played={real_player_ptr(),g_load_over_gen,source};
                }else assert(g_played_look.may_replace(real_player_ptr(),g_load_over_gen,0,worn,source,true));
                auto direct=[&]{return j?ol_want(worn):want_from(worn);};
                const List rebuilt=direct();
                if(op<2) {
                    for(auto i:extras)if(std::find(rebuilt.begin(),rebuilt.end(),i)==rebuilt.end())++dropped;
                    assert(!bp::active.id.body && !game_layers(who) && rebuilt==worn);
                    g_cfg.dress_gate=false;assert(direct()==start);g_cfg.dress_gate=true;
                    ++g_load_over_gen;assert(direct()==start);--g_load_over_gen;
                    ++g_full_edit;assert(direct()==start);--g_full_edit;
                    g_lc={true,g_full_model,who};assert(direct()==start);g_lc={};
                    auto duplicate=worn;duplicate.push_back(extras.front());
                    assert((j?ol_want(duplicate):want_from(duplicate))==start);
                } else {
                    ++protected_cases;
                    if(rebuilt!=worn)++missed;
                    // Never block a later deliberate wardrobe change.
                    ++g_wd_gen;
                    assert((j?ol_want(worn):want_from(worn))!=worn);
                }
                source=keep;
            }
            real=worn;
        }
        // A model can stream on the copy but refuse the real transfer.
        g_cc.open=g_subj.on=true; ++g_subj.since;
        bp::open();v={};bp::rows(v);apply(2);bp::leave();
        g_subj.on=g_cc.open=false;worn=real;reject=true;step(5);reject=false;
        assert(bp::saved.body==ids[3] && worn==real);
        // An accept followed by a shorter live read must recover the exact
        // previous adult body, tattoo variants and all other layers once.
        g_cc.open=g_subj.on=true;++g_subj.since;
        bp::open();v={};bp::rows(v);apply(2);bp::leave();
        g_cc.open=g_subj.on=false;worn=real;drop_once=true;step(14);
        assert(bp::saved.body==ids[3] && worn==real && bp::active.worn(who,worn));
        // Restore on a new copy with an existing custom body on the player.
        g_cc.open=g_subj.on=true;++g_subj.since;
        worn.resize(worn.size()-extras.size());
        bp::open();v={};bp::rows(v);apply(-1);bp::leave();
        assert(bp::closing(worn).empty());
        g_cc.open=g_subj.on=false;worn=real;step(8);
        assert(without(worn)==without(real) && inspect(worn).u.h==(j?0xb9bab173u:0x492eee75u));
        bp::forget();worn=start;
        g_cc.open=g_subj.on=true;
        bp::open();v={};bp::rows(v);bp::press(A_BP_PICK,2);step();
        file(2,parts(2),1.f);step(5);file(2,parts(2));
        assert(!bp::preview.body && worn==start);
        bp::press(A_BP_PICK,2);step();worn.back().v++;
        step(4);assert(!bp::preview.body && worn.back().v==start.back().v+1);
        worn=start;
        g_cc.open=g_subj.on=true;
        bp::open();v={};bp::rows(v);bp::press(A_BP_PICK,2);step();g_subj.real_who=j?PERSCHAR_LUCIA:PERSCHAR_JASON;
        step(4);assert(!bp::job.put.st && worn==start);
        ++routes;
    }
    saved_wardrobe();
    saved_sections();
    gtafits_tryon();
    tryon_then_body();
    printf("PASS %d delayed slot handoffs and %d missing or duplicate mesh refusals\n",routes,4*routes);
    printf("Whole-look control (game layers off, no preset) omitted %d unrelated entries across 8 compositions\n",dropped);
    printf("After body changes, %d/%d whole-look rebuilds differ from exact live items\n",missed,protected_cases);
    assert(!dropped && protected_cases==8 && !missed);
    printf("PASS %d shortened copy closes with exact unrelated layers including two tattoo variants\n",5*routes);
    printf("PASS %d shortened readbacks restored on copies and played actors\n",2*routes);
    printf("PASS %d routes, %d failed/late requests, %d simulated applications\n",routes,9*routes,writes);
}
"""
with tempfile.TemporaryDirectory() as d:
    path = Path(d)/'body.cpp'
    path.write_text(code)
    subprocess.run(['clang++', '-std=c++20', '-O0', '-I'+str(src), str(path), '-o', str(path.with_suffix(''))],check=True)
    subprocess.run([str(path.with_suffix(''))], cwd=d, check=True)
