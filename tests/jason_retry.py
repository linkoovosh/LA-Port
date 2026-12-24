"""Deterministic Jason replay, using the release's story_selection engine doubles.
Compile the complete look tick and menu dispatch, plus repair and layer composition.
Only scratch profiles are written. Run with python3 tests/jason_retry.py.
"""
from pathlib import Path
import subprocess
import tempfile
from story_selection import plugin, code, src, other, editor, function as fn, section as part

gate = (src/'dressgate.inc').read_text()
orig = (src/'orig.inc').read_text()
# Replace the smaller selection test's partial menu/request stubs with production functions.
code = code[:code.index('void select_look(')]
code = code.replace(part(code, 'void ol_ask(int kind,', 'bool bc_other() {'),
                    'void ol_ask(int,uint64_t,const std::string&);\n')
code = code.replace('struct SpawnTask {};','struct SpawnTask {unsigned prog,key;};')
code = code.replace('bool on=false; uint32_t real_who=0;', 'bool on=false,cross=false; uint32_t real_who=0,who=0; double since=0;')
code = code.replace('bool ol_hold_make(){return true;}','bool ol_hold_make();')
code = code.replace("Ped real_player_ped() { return me; }","Ped real_player_ped() { return g_subj.on ? Ped{2,3} : me; }")
code = code.replace('bool exists(Ped p) { return bs_same(p,me); }','bool exists(Ped p) { return bs_same(p,me) || p.lo==3; }')
code = code.replace('uint32_t coll_new() { return 2; }','uint32_t coll_new() {static unsigned id=10;return ++id;}')
code = code.replace('return worn; }','return p.lo==3 ? nearby : worn; }')
code = code.replace('List worn, app,','List nearby, worn, app,')
code = code.replace('uint64_t model_hash64(const char*){return 0;}','uint64_t model_hash64(const char*);')
code = code.replace('static std::vector<uint64_t> ids;return ids;', 'static std::vector<uint64_t> ids{123};return ids;')
code = code.replace('!g_cc.open);','(!g_cc.open || g_subj.on));')
code = code.replace('int* bad,std::string*,std::vector<uint32_t>*)','int* bad,std::string*,std::vector<uint32_t>* = nullptr)')
code = code.replace('bool internal_request(uint32_t){return true;}', 'bool decline; bool internal_request(uint32_t){return !decline;}')
# The identical test also runs on pristine 0.36.3, whose smaller fixture
# does not declare the close flags or have a garment snapshot method.
if 'bool g_ol_own_asked;' in code:
    code += 'bool g_ol_kick,g_ol_kick_real,g_ol_kick_force,g_ol_picked_in_subj;\n'
cache = 'void OlState::pin_clothes(' if 'void OlState::pin_clothes(' in other else 'bool ol_try_cached(uint64_t model)'
uncache = fn(other,'void ol_uncache()\n{') if 'void ol_uncache()\n{' in other else ''
code = code.replace('bool orig_due_for(uint32_t) { return false; }', 'bool orig_due_for(uint32_t);')
code += r"""
using namespace story_body;
bool mf_editor_open(){return g_cc.open;}
uint64_t vise::game::model_hash64(const char*){return 123;}
constexpr unsigned GT_MAX=255, MODEL_REQUEST_INDEX_MASK=65535;
double g_ol_put_at;
bool g_ol_bare;
bool g_game_cut, g_spawn_ok, g_wear_ok=true,g_wd_extra_done=true;
List g_ol_dress;
int g_ol_copies_made,g_cc_marks,g_prog_cur,g_prog_best,reads,scans;
std::vector<int> g_wd_kind_slots{1};
bool layers=true, everything=false, staging=false;
bool game_layers(uint32_t){return layers;}
bool keep_whole_layers(uint32_t,const List&,const List&){return false;}
bool full_pick(uint32_t w,uint64_t m){return everything && w==J && m==123;}
bool full_pending(uint32_t w){return staging && w==J;}
void full_target(uint32_t,uint64_t){}
bool wd_at_work(){return false;}
bool wd_main_set_piece(uint32_t,uint32_t){return false;}
bool wd_main_set_kind(uint32_t,uint32_t){return false;}
std::vector<uint32_t> wd_places(uint32_t h){return {h};}
bool wd_share_place(const std::vector<uint32_t>& a,const std::vector<uint32_t>& b){return a==b;}
int wd_main_sex(uint32_t){return 2;}
int wd_sex_of_model(uint64_t){return 2;}
void wd_sex_sync(){}
int skin_mark(uint32_t){return 1;}
void marks_note(const char*,const std::string&){}
List wd_on_main(List list,uint32_t){return list;}
List gt_game_cloth(uint32_t){return {};}
bool ol_clothing(uint32_t h){return h==clothes[0].h || h==clothes[1].h;}
bool ol_cross(){return false;}
List orig_appearance(uint32_t who){List ret;for(auto p:story_body::jason)ret.push_back({p.h,p.variant});return ret;}
void gt_whole_hair(uint32_t,const List&,List&){}  // No catalogue in this fixture. See barber_swaps.py.
List retain_layers(uint32_t,List,const List&,const List* = nullptr);
""" + part(gate,'struct ShowerOutfit {','ShowerOutfit g_shower;') + fn(gate,'bool gt_preview_piece(const Item& i)\n{') + \
part(gate,'std::vector<Item> companion_clothes(const std::vector<Item>& row) {','// Sample the played actor') + \
fn(gate,'bool ol_recovery_wait(bool mirror)') + fn(orig,'std::vector<Item> reset_outfit(') + fn(orig,'std::vector<Item> reset_body(') + r"""
WdPut g_wd_copy;
bool g_load_now;
float g_cc_size=1,g_other_size=1,CC_MIN_SIZE=1;
void frame_set(uintptr_t,float){}
uint32_t gt_who_of(uintptr_t){return g_who_played;}
bool shower_active(uint32_t){return false;}
struct Check {void begin(){}} state;
Check& original_check(uint32_t){return state;}
""" + part(orig,'struct OrigDue {','// the row\'s Undo:') + r"""
void orig_cancel(uint32_t who){auto& d=orig_due_of(who);d.put.drop();d={};}
""" + fn(orig,'void orig_ask(uint32_t who)') + fn(orig,'void orig_tick_one(OrigDue& d)\n{') + r"""
bool ol_copy_delete(const char*){return true;}
void hv_tick(){}
bool look_places_known(){return false;}
uintptr_t player_ptr(){return g_subj.on?456:real_player_ptr();}
void request_model(uint64_t){}
bool model_loaded(uint64_t){return true;}
bool model_outfit_loaded(uint32_t,IdOut){return true;}
uint32_t model_id_of(uint64_t){return 1;}
std::vector<std::pair<int,int>> model_outfits(uint64_t){return {{1,0}};}
bool model_outfit_id(unsigned,int,IdOut&){return true;}
unsigned request_model_wearing(unsigned,IdOut){return 1;}
bool coll_insert(uint32_t,uint32_t,uint32_t){return true;}
std::vector<std::pair<int,Ped>> peds_of_model(uint64_t,Ped){
    ++scans; if(nearby.empty())return {};return {{0,{3,1}}};
}
struct Point {float x,y,z;};
Point coords_of(Ped){return {1,2,3};}
bool prog_frequent(){return false;}
std::string spawn_ped(uint64_t,Point,float,SpawnTask&){assert(false);return "";}
int spawn_poll(SpawnTask&,Ped&,double){return 0;}
bool in_owner_script(uintptr_t){return false;}
void hide_ped(Ped){}
uintptr_t ped_ptr_of(Ped p,uint64_t){return p.lo;}
using Shape=std::vector<std::pair<uint32_t,float>>;
Shape read_body(uintptr_t){return {{1,.8f}};}
bool src_adult(const List& l,uintptr_t,uint64_t,std::string&){return l==nearby;}
float src_stature(uintptr_t){return 1;}
int frame_of(uintptr_t){return 1;}
struct PersonRead {uint64_t model;float height;int frame;List items;Shape dofs;bool sure;uint32_t kit;};
PersonRead record;
bool person_load(uint64_t, PersonRead& r){++reads;r=record;return r.sure;}
void person_save(const PersonRead& r){record=r;}
std::filesystem::path person_file(uint64_t){return "fixture";}
void not_offered_add(uint64_t){}
std::string dump(const List&){return {};}
int look_off(uint32_t,bool){return 0;}
""" + part(plugin,'bool is_body_mesh(uint32_t h) {','bool is_known_identity(') + fn(other,'std::vector<Item> ol_pieces(') + r"""
void finish_outfit(uint32_t){}
""" + fn(other,'bool ol_hold_make()\n{') + part(other,'void ol_prev_drop()', '// The pieces of a person') + \
part(other,cache, 'std::vector<Item> gt_game_cloth(uint32_t who);') + \
fn(other,'std::vector<Item> ol_want(') + fn(other,'bool ol_marks_again(') + \
uncache + fn(other,'void ol_tick()') + r"""
void clear_original(){
    const auto who=J;
    const int look=cc_look_now();
""" + part(editor, '    if (look != -1)\n        cc_pick_person(-1);', '    if (g_bs_on)') + r"""
    orig_ask(who);
}
void editor_open(){
    g_cc.open=true;
""" + part(editor, '        g_cc_note.clear();  // shop-ui: a note from the last visit', '        g_npc_browse = false;') + r"""
}
void editor_close(){
    bool relook=false,gone=false;
    struct {uintptr_t ptr=456;} d;
    const auto real=J;
""" + part(editor,'                if (!relook && !gone && d.ptr && g_subj.who == real && real == PERSCHAR_JASON', '                if (!relook && !gone && g_subj.who == real && g_cc_who == real && g_wd_changed_in_subj') + r"""
    g_ol_picked_in_subj=false;
    g_subj.on=g_cc.open=false;
}
""" + Path(__file__).with_suffix('.cpp').read_text()

if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp)/'retry'
        subprocess.run(['clang++','-std=c++20','-O0','-fsanitize=address,undefined','-I',src,
                        '-x','c++','-','-o',exe],cwd=tmp,input=code,text=True,check=True)
        subprocess.run([exe], cwd=tmp, check=True)
