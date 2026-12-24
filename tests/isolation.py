"""Exercise NPC confirmation, world skin targeting and Windows I/O failures offline."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / 'source/src'
creator = (src / 'creator.inc').read_text()


def extract(first, end, source=creator):
    start = source.index(first)
    return source[start:source.index(end, start)]


plugin = (src / 'plugin.cpp').read_text()
skin = (src / 'skin.inc').read_text()
wear = (src / 'wear.inc').read_text()
wardrobe = (src / 'wear_ui.inc').read_text()
rows_rest = (src / 'rows_rest.inc').read_text()
skin_code = ''.join(extract(start, end, skin) for start, end in [
    ('int sk_pair(', 'constexpr size_t SK_BLOCK_BYTES'),
    ('struct SkWant {', 'uint64_t sk_model_of('),
    ('bool sk_story_model(', 'void sk_chars_tick()'),
    ('void sk_wants(', '// the wanted tones'),
    ('enum SkRes {', '\n'),
])


code = r'''
#include <algorithm>
#include <atomic>
#include <cassert>
namespace sharing {bool closing(){return true;} bool guard(){return true;} bool worldBackup(){return true;}} // storage exercised by character_sharing.py
namespace clothing_rgb {void processLive(bool){}}
namespace iris_live::surface { int closed=0; void close_copy(){ ++closed; } }
void wd_finish_fitting(){}
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
uint32_t g_shape_starts=0;  // plugin.cpp: fresh starts of the body sliders
struct Item;
bool su_uncover_dyed(int,const std::vector<Item>&){return false;}
''' + extract('struct Item {', 'bool g_pool_ok', plugin) + r'''
#include "face_copy.inc"  // WearSet::face (Copy face); none here
void fc_cancel(const char*,bool=false){}
''' + extract('struct WearSet {', 'int wd_hold_set(', wear) + extract('void wd_write(FILE*', '// one line of a file:', wear) + r'''
''' + extract('struct CtlFight {','extern uint64_t g_src_active', plugin) + r'''
struct IdOut {};
#include "core/stream.hpp"
using PendingOutfit=modmee::OutfitChange<std::vector<Item>>;
''' + extract('struct PeSession {', 'extern bool g_npc_browse') + extract('struct CcNpc {', '// The pieces that make the body') + extract('struct NpcEdit {', 'bool g_npc_loaded') + r'''
struct NpcRestore {
    uint64_t model, only;
    uint32_t kit;
    double until;
    std::vector<Item> own, old;
};
std::vector<NpcRestore> g_npc_restore;
int drops=0;
void npc_restore_drop(uint64_t){ ++drops; }
bool contains(const std::vector<Item>& v, uint32_t h){
    return std::any_of(v.begin(),v.end(),[&](Item i){return i.h==h;});
}
bool wd_item_in(const std::vector<Item>& v, uint32_t h){ return contains(v,h); }
// Synthetic outfits have just one occupied slot.
uint8_t pg_cls(uint32_t){assert(false); return 0;}
std::vector<Item> wd_merge(const std::vector<Item>& game,const WearSet& w,bool,bool stock){
    assert(!stock);
    return w.has(17) ? w.kinds.at(17) : game;
}
''' + extract('std::vector<Item> pg_want(', '// The people of the world with a change') + r'''
void npc_look_split(NpcEdit&){}
bool npc_worn_foreign(){return false;}
bool model_child(uint64_t){return false;}
''' + extract('struct CcCtl {','bool g_cc_dirty') + extract('std::string cc_lower(', '// the measured names') + extract('bool pe_offered(', 'void pe_begin()') + r'''
struct {bool open=true,cmp=false,loaded=true; std::string search; int page,sel,top,f_sex; uint32_t ver; std::string last_sig;} g_cc;
struct {bool on=false; uint32_t real_who,who;} g_subj;
double g_now=11;
constexpr float CC_MIN_SIZE=.5f, CC_MAX_SIZE=2.f;
std::string g_cc_note,g_cc_later_note;
std::atomic<uint64_t> g_panel_asked{0};uint64_t GetTickCount64(){return 1;}
void logf(const char*,...){}
constexpr int MOVEFILE_REPLACE_EXISTING=1, MOVEFILE_WRITE_THROUGH=8, ERROR_FILE_NOT_FOUND=2;
enum Fault { OK, OPEN, WRITE, CLOSE, REPLACE, REMOVE } fault=OK;
std::filesystem::path npc_file(uint64_t){return "npc.txt";}
FILE* _wfopen(const char* p,const wchar_t* mode){
    if(*mode==L'r') return fopen(p,"rb");
    return fault==OPEN ? nullptr : fopen(p,"wb");
}
int checked_close(FILE* f){return fclose(f) || fault==CLOSE;}
bool MoveFileExW(const char* a,const char* b,int flags){
    assert(flags==(MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH));
    return fault!=REPLACE && rename(a,b)==0;
}
int last_error;
bool DeleteFileW(const char* file) {
    if(fault==REMOVE) {last_error=5;return false;}
    if(remove(file)==0) return true;
    last_error=errno==ENOENT ? ERROR_FILE_NOT_FOUND : 1;
    return false;
}
int GetLastError(){return last_error;}
#include "core/document.hpp"
constexpr int WD_N=43;
#define ferror(f) (fault==WRITE || std::ferror(f))
#define fclose(f) checked_close(f)
bool g_npc_loaded=true, g_su_reselect=false, g_npc_browse=false;
struct { bool ui3=false, rows_once=true, panel_dirty=true; } g_cfg;  // ui3 (12-19): cc_ui3_on reads the switch; 0.40 layout here
void npc_load_all(){assert(false);}
std::vector<std::pair<std::string,std::string>> g_people;
std::vector<uint64_t> cc_people_hashes(){return {};}
int cc_tag(std::string){return 0;}
int cc_sex(std::string,int){return 0;}
''' + extract('void pe_begin()', 'void pe_reset()') + r'''
// Model discovery and the game camera are simulated. Use the editor's actual
// selection, close, copy departure and queued Save handlers.
''' + extract('enum CcPage {','constexpr int A_WHO_CARD') + r'''
constexpr int PERSCHAR_LUCIA=1, PERSCHAR_JASON=2;
uint32_t g_who_played=PERSCHAR_LUCIA;
struct CcDoll {
    enum {Off, On} st=On;
    uint32_t who=31, want_who=31;
    uint64_t model=31;
    uintptr_t ptr=10;
    int up=0;
    bool want=true,veiled=false;
} g_doll;
bool npc_pick_index(int i){
    if(i<0 || i>1) return false;
    g_npc=CcNpc{};
    g_npc.model=g_npc.who=31+i;
    return true;
}
bool npc_pick(){npc_pick_index(0); g_npc.ptr=20; return true;}
bool ol_busy(){return false;}
void ol_stop_replay(){}
bool cc_who_go(uint32_t,std::string&){assert(false); return false;}
struct {uint32_t home,want; int state; double until;} g_ccwho;
struct {bool held;} g_ccam;
int g_ccam_show=0, g_ccam_doll_up=0;
bool g_ccam_doll_auto=true;
void su_prev_back(const char*);
namespace editor_pose {void stop(){}}
namespace motion_preview {void stop(){}}
void hl_drop(uintptr_t){}
void hold_adopt(uint64_t,uint16_t,uint32_t,IdOut){}
bool coll_valid(uint32_t){return false;}
void coll_release(uint32_t){}
''' + extract('constexpr bool CC_WHO_ON', '// Instead:') + extract('void cc_who_ask(', 'void cc_who_tick(') + r'''
void depart(){
    auto& d=g_doll;
    bool gone=false, relook=false;
''' + extract('        if (!d.want || !g_cc.open || gone', '            if (g_subj.on) {') + r'''
    }
}
struct {bool pending;} g_cc_release;
bool bs_editor_wait(){return false;}
void cc_unfreeze_mark_open(){} void cc_cmp(bool){} void ch_begin(){}
void cc_cam_close(){g_doll.want=false;}
int g_game_open_who,g_cc_who,g_game_open_clothes,g_game_open_fit,g_game_open_full,g_full_model,g_game_open_edit,g_full_edit;
WearSet g_wear;
decltype(WearSet::face) g_game_open_face;
uint32_t g_wd_gen=0;
// NPC previews never own the story player's saved clothing selection.
struct OutfitPick { uint32_t revision=0; bool current(int) const { return false; } bool includes(int) const { return false; } } g_outfit_pick, g_style_pick;
bool pick_stays(const OutfitPick&){return false;}
bool g_wear_cross=false, g_wd_changed_in_subj=false;
void tb_stop(const char*){} void wd_follow_wrist_removal(){} void wd_cancel_preview(){} void cc_touch(){}
bool wd_keep_wrist(int arg){assert(!g_pe.on);return false;}
''' + extract('WearSet& wd_cur()', 'std::string wd_who()', wardrobe) + extract('void wd_changed(', '// Lucia and Jason: what they wore', wardrobe) + extract('#include "wardrobe_preview.hpp"', '// Both the wardrobe') + extract('void su_wd_touched()', '// A click before the preview delay') + extract('void su_prev_back(const char* why)\n{', '// Undo and the wardrobe:') + r'''
decltype(g_wear.kinds) g_game_open_set; struct {void begin(){}} g_cc_opening_outfit;
int wardrobe_clothes(){return 0;}
bool wd_hair_fitted(){return false;}
void cc_menu_controls(){} void cc_ui_start(){}
std::filesystem::path lists[3];
std::filesystem::path cc_ctl_file(){return lists[g_cc_who];}
#include "builtin_lists.inc"
''' + extract('std::string trim(', 'uint64_t parse_hex(', plugin) + extract('// the measured names','// ---- the panel:') + extract(
    'bool cg_has(', 'float cg_val(') + extract('struct CcPair {','// the "whole body" sliders:') + extract(
    'std::vector<const CcCtl*> cc_page_ctls()', '// ---- undo, redo') + r'''
constexpr float CC_MIN_CTL=-.5f, CC_MAX_CTL=1.5f;
double g_cc_slots_at;
void cc_guard(bool){} void cc_pad_toggle(){} void cc_publish(){} void cpy_log(const char*){}
void cc_slot_new(){assert(false);}
#include "import_switch.hpp"
appearance::ImportSwitch importSwitch;
void live_cancel() {} // no in-flight story pick in this NPC world fixture
namespace gtaward { bool armed=false; void cancel(){armed=false;} }
namespace gf { bool browsing=false; void close(){browsing=false;} }
struct { int st=0; } g_ccm;
void cc_meas_end(const char*) { assert(false); } // NPC editing cannot run a lead slider scan.
namespace finder_ui {struct Dialog{} box;int quietRow=-1;}
''' + extract('void cc_toggle()', 'void cc_reset_all()') + r'''
void save(int session){
    struct {int type,a;} e{28,session};
''' + extract('if (e.type == 28) {', '} else if (e.type == 25)') + r'''
    }
}
// The copy (10) and a bystander (20) share a model. Record the tone each
// would receive, including a previously confirmed world edit if present.
constexpr uint64_t CC_DOLL_MODEL=1,CC_DOLL_JASON=2,g_lucia_model=3;
uintptr_t cc_doll_ptr(){return g_doll.ptr;}
template<class F> void sk_each_ped(F f){f(10,g_doll.model); f(20,31); f(30,32);}
std::map<uintptr_t,int> tones;
struct {unsigned load(){return 0;}} g_sk_crowd;
''' + skin_code + r'''
int sk_apply(uintptr_t p,uint64_t,int tone,int=0,int=0){tones[p]=tone;return SK_OK;}
''' + extract('struct SkTally {', '// ---- script thread', skin) + r'''
int bystander(uintptr_t p=20){
    tones.clear();
    sk_wants(g_sk_wants);
    sk_pass();
    return tones[p];
}
std::string contents() {
    std::ifstream file("npc.txt");
    return {std::istreambuf_iterator<char>(file),{}};
}
void switches(){
    int leaks=0, retained=0, fresh=0, replayed=0;
    // Lucia, Jason, nearest (same model), list (same/different), close/reopen.
    for(int choice : {1,2,4,100,101,0}) for(int prior : {0,4}){
        g_cc.open=true;
        g_doll=CcDoll{};
        g_npc_edits.clear();
        std::ofstream("npc.txt")<<"original";
        npc_pick_index(0);
        pe_begin();
        g_pe.base_ok=true;
        const int old=g_pe.session;
        if(prior){
            g_pe.skin=prior; g_pe.changed();
            save(old); save(old);
        }
        const auto before=contents();
        const auto gen=g_npc_gen;
        g_pe.skin=18; g_pe.changed();
        save(old);
        assert(g_pe.apply_until>g_now && bystander()==prior && tones.at(10)==18);
        cc_who_ask(102);  // refused selection leaves this preview usable
        assert(g_pe.session==old && g_pe.apply_until>g_now);
        if(choice) cc_who_ask(choice);
        else {
            const auto released=iris_live::surface::closed;
            gtaward::armed=true;
            gf::browsing=true;
            cc_toggle();
            assert(!gtaward::armed);
            assert(!gf::browsing);
            assert(iris_live::surface::closed == released+1);
            save(old);
            assert(!g_cc.open && bystander()==prior && contents()==before);
            cc_toggle();  // stress a reopen before the copy tick
            assert(iris_live::surface::closed == released+1);
        }
        // A second click in the same input batch precedes the next copy tick.
        save(old);
        const bool leak=bystander()!=prior || tones.count(30) || contents()!=before || g_npc_gen!=gen;
        if(leak) ++leaks;
        // Rebuilt rows can also carry the departing session's current value.
        const int row=g_pe.session;
        const bool replay=pe_apply_all(row) || pe_apply_all(row);
        if(replay) ++replayed;
        depart();
        if(g_pe.on) ++retained;
        if(!leak && !replay) assert(g_npc_gen==gen && contents()==before && bystander()==prior);
        printf("choice %d prior %d stale %d retained %d\n",choice,prior,leak,g_pe.on);
        npc_pick_index(choice==101 ? 1 : 0);
        g_doll.model=g_npc.model;
        g_doll.who=g_doll.want_who=g_npc.who;
        g_doll.want=true;
        pe_begin();
        if(!leak && !replay) assert(g_pe.skin==(choice==101 ? 0 : prior));
        g_pe.base_ok=true;
        g_pe.skin=22; g_pe.changed();
        const int current=g_pe.session;
        assert(current!=old);
        save(old);
        assert(g_pe.apply_until<g_now);
        save(current);
        save(old);
        assert(g_pe.dirty && g_pe.apply_until>g_now);
        save(current);
        if(!g_pe.dirty && bystander(choice==101 ? 30 : 20)==22 && contents().find("skin 22\n")!=std::string::npos) ++fresh;
        g_pe.skin=45; g_pe.changed();
        save(current);
        cc_toggle();
        depart();
        cc_toggle();
        save(current);
        assert(!g_pe.on && bystander(choice==101 ? 30 : 20)==22);
    }
    printf("stale world writes %d/12, retained sessions %d/12, row replays %d/12, fresh confirmations %d/12\n",leaks,retained,replayed,fresh);
    fflush(stdout);
    assert(!leaks && !retained && !replayed && fresh==12);
}
#include "core/view.hpp"
''' + extract('enum CcAct {','struct CcState {') + r'''
using ULONGLONG=uint64_t;
struct Grab {uint32_t ver=0;};
struct {std::mutex mx; std::vector<CcEv> ev; CcView view; Grab grab;} g_ccui;
struct {Grab p; bool dirty;} g_cgw;
''' + extract('struct CcWin {', 'std::vector<std::string> cc_chips(') + r'''
bool cc_face_wait(){return false;}
namespace shape_library {bool regular(){return !g_pe.on;}}
bool g_load_now=false,g_load_screen=false;
namespace regional_ui {constexpr int adjust=1850;void set(const CcRow&,bool,float,int,bool){assert(false);}}
namespace material_rgb {
    constexpr int slider=956;
    void channel(int,bool,float,int,bool){assert(false && "NPC input reached GLB colours");}
}
''' + extract('void pe_set_row(', '// "Their look"') + extract(
    'void cc_set_row(', '    cc_mark(r.act') + r'''
    assert(false);
}
bool wd_arg_ok(int){return true;}
std::string wd_arg_label(int){return "hat";}
bool cc_ui3_on();  // ui3 (12-19): creator.inc's, further down its slice
''' + extract('bool su_prev_press(', 'void su_prev_tick(') + r'''
// This fixture exercises NPC saving and navigation. Clothing click
// transitions run against the real rack in garment.py.
bool su_preview_click(const CcView&,int){return false;}
void cc_press(const CcRow& r,int){
    if(su_prev_press(r)) return;
    switch(r.act){
''' + extract('    case A_PE_SAVE:', '    case A_PE_SLOT:') + r'''
    default: assert(false);
    }
}
constexpr int P_HATS=-11, WD_NPAGES=5, FS_N=0;
''' + extract('constexpr int P_SETTINGS =', 'bool cc_fs_scale(') + extract('struct SuNames {', '// shop-ui: this page') + r'''
// The engine reports a confirmed story handoff while the NPC copy stays up.
// Stub the story settings and rig, but reload the shipped lists through cc_who_sync.
bool g_cc_dirty=false,g_cc_retry_all=false;
int g_shape_hold=0;
const std::vector<std::pair<uint32_t,float>>* g_shape_base;
std::vector<int> g_cc_undo,g_cc_redo;
void lc_cancel(){}
void cc_load(){} void cc_save(){assert(false);}
std::filesystem::path cc_char_file(){return {};}
''' + extract('void cc_who_sync()\n{', '// The profile could not be read') + extract(
    'void cc_row_slider(', '// clothmesh.inc: no shape') + extract('std::string su_pe_save_text()', '// shop-ui: the names') + r'''
void cc_defaults_row(CcView& v){cc_row(v,0,"Defaults",A_DEFAULTS);}
int hat=93;
void cc_build(CcView& v){
    v.rows.clear();
    v.tab=cc_tab_of(g_cc.page);
    char b[96];
''' + extract('    v.npc_session =', '    v.can_save =') + r'''
    if(g_cc.page==P_HATS){
        // First rows of wd_build for hats, then a synthetic catalog.
        cc_row(v,2,"Hats");
        cc_defaults_row(v);
        cc_row(v,4,"Rest on a piece");
        bool g_wd_all=false;
''' + extract('        cc_row(v, 7, "Show pieces', '\n', wardrobe) + r'''
        cc_row(v,6,"Hat",A_WD_PIECE,hat);
''' + extract('    } else if (g_cc.page == P_BODY && g_pe.on)', '    } else if (g_cc.page == P_BODY)') + extract(
    '    } else if (g_pe.on) {  // a person of the world, part by part', '    } else {\n        if (!cc_page_ctls().empty())') + r'''
    }
}
struct {uint32_t builds=0;} g_rows;  // rows_once (tests/rows_once.py): the rows are built again after every event that can change them
uint64_t cc_rows_sign(){return 0;}
''' + extract('bool cc_rows_camera(', '\n', rows_rest) + r'''
void dispatch(){
    std::vector<CcEv> evs;
    evs.swap(g_ccui.ev);
    CcView now;
    cc_build(now);
    uint64_t now_sign=0;(void)now_sign;
    auto row_ok=[&](int i){return i>=0 && i<int(now.rows.size());};
''' + extract('    for (const CcEv& e : evs) {','        if (e.type == 5)') + extract(
    '        if (e.type == 1) {\n            g_cc.page = cc_page_of', '        } else if (e.type == 13)'
) + '        }\n' + extract('        else if (e.type == 4) {\n            g_cc.sel', '    bool up = cc_key(') + r'''
}
// Fake Win32 capture and hit testing. Exercise the panel's slider branches
// on the NPC Body page with a 100-pixel track and a chosen slider row.
enum {WM_LBUTTONDOWN, WM_MOUSEMOVE, WM_LBUTTONUP, WM_CAPTURECHANGED};
constexpr int wnd=1, skin_row=6;
int capture=0;
int GetCapture(){return capture;}
void SetCapture(int h){assert(!capture);capture=h;}
void ReleaseCapture();
int mouse(int m,int x=0,int row=skin_row){
    auto& w=g_ccw;
    const int h=wnd,x0=0,x1=100,ry=0,y=40;
    if(m==WM_CAPTURECHANGED){
''' + extract('        w.drag = -1;\n        w.sdrag', '    case WM_RBUTTONDOWN:') + '    }\n' + extract(
    '        const float frac = std::clamp(static_cast<float>(x - x0)', '        if (w.sdrag >= 0)'
) + extract('        if (m == WM_LBUTTONUP) {\n            if (w.drag', '        int idx = -1;') + extract(
    '        if (m != WM_LBUTTONDOWN)', '        logf("panel: click') + r'''
    const CcRow& r=w.v.rows.at(row);
    assert(r.kind==1 && (r.act==A_PE_SKIN || r.act==A_PE_CTL));
''' + extract('                cc_ev(6, row);\n                if (y >= ry', '\n            }\n        }\n        return 0;') + r'''
    return 0;
}
void ReleaseCapture(){
    assert(capture==wnd);
    capture=0;
    mouse(WM_CAPTURECHANGED);
}
void publish(){
    CcView v;
    cc_build(v);
    v.open=true;
    std::lock_guard<std::mutex> lk(g_ccui.mx);
    publish_panel(g_ccui.view,std::move(v));
}
struct {int drag=0;bool mine=false;} g_suwh;
void refresh(){
    // The panel drains input first, then copies the newest published view.
''' + extract('            DispatchMessageW(&m);\n        }\n', '        if (!v.open && !shown').split('}\n',1)[1] + r'''
}
void held_sliders(){
    int queued=0,stale=0,draft=0,sel=0,world=0,disk=0,held=0,fresh=0;
    for(int index:{0,1}) for(int prior:{0,4}) for(bool pending:{false,true}){
        g_npc_edits.clear();
        std::ofstream("npc.txt")<<"original";
        if(prior){
            npc_pick_index(index); pe_begin(); g_pe.base_ok=true;
            g_pe.skin=prior; g_pe.changed();
            save(g_pe.session); save(g_pe.session);
        }
        const auto before=contents();
        const auto gen=g_npc_gen;
        const int other=index ? 30 : 20;
        g_doll=CcDoll{};
        npc_pick_index(0); pe_begin(); g_pe.base_ok=true;
        g_cc.page=P_BODY;
        publish(); refresh();
        const int old=g_pe.session;
        mouse(WM_LBUTTONDOWN,55);
        dispatch();
        assert(g_pe.skin==10 && capture==wnd);
        publish(); refresh();
        mouse(WM_MOUSEMOVE,60); mouse(WM_MOUSEMOVE,65);
        assert(g_ccui.ev.size()==1 && g_ccui.ev.front().npc_session==old);
        dispatch();
        assert(g_pe.skin==30 && g_pe.dirty);
        // With both confirmations pending even the visible row values match.
        if(pending) save(old);
        publish(); refresh();
        cc_who_ask(100+index);
        depart();
        assert(!g_pe.on);
        g_doll.who=g_doll.want_who=g_npc.who;
        pe_begin(); g_pe.base_ok=true;
        assert(g_pe.skin==prior && g_pe.session!=old && !g_pe.dirty);
        if(pending){
            g_pe.skin=30; g_pe.changed();
            save(g_pe.session);
            assert(g_pe.apply_until>g_now);
        }
        const int tone=g_pe.skin;
        const double until=g_pe.apply_until;
        g_cc.sel=0;
        publish();
        mouse(WM_MOUSEMOVE,70);  // drained before refresh, still tagged with old session
        assert(g_ccui.ev.size()==1 && g_ccui.ev.front().npc_session==old);
        refresh();
        assert(g_ccw.v.npc_session==g_pe.session && g_ccw.v.rows.at(skin_row).act==A_PE_SKIN);
        if(capture || g_ccw.drag>=0) ++held;
        mouse(WM_MOUSEMOVE,75); mouse(WM_MOUSEMOVE,80); mouse(WM_LBUTTONUP);
        if(g_ccui.ev.size()!=1 || g_ccui.ev.front().npc_session!=old || g_ccui.ev.front().f!=.7f) ++queued;
        dispatch();
        if(bystander(other)!=prior || g_npc_gen!=gen) ++world;
        if(contents()!=before) ++disk;
        if(tones.at(10)!=tone) ++stale;
        if(g_pe.dirty!=pending || g_pe.apply_until!=until) ++draft;
        if(g_cc.sel!=0) ++sel;
        assert(!capture && g_ccw.drag<0);
        mouse(WM_LBUTTONDOWN,35); mouse(WM_MOUSEMOVE,30); mouse(WM_LBUTTONUP);
        mouse(WM_MOUSEMOVE,90);
        dispatch();
        assert(bystander(other)==prior && g_npc_gen==gen && contents()==before);
        if(!capture && g_ccw.drag<0 && tones.at(10)==-40 && g_pe.dirty && g_pe.apply_until<g_now) ++fresh;
    }
    printf("held sliders: captured %d/8, stale queued %d/8, copy changes %d/8, draft changes %d/8, "
           "selection changes %d/8, world changes %d/8, file changes %d/8, fresh drags %d/8\n",
           held,queued,stale,draft,sel,world,disk,fresh);
    fflush(stdout);
    assert(!held && !queued && !stale && !draft && !sel && !world && !disk && fresh==8);
}
// Compare the copy's set with the outfit requested for a same-model bystander.
uint32_t world_hat(){
    for(const auto& e:g_npc_edits)
        if(e.model==g_pe.model) return pg_want(e,{{0}},nullptr).at(0).h;
    return 0;
}
void try_hat(int piece){
    assert(!g_sup.active());
    g_cc.page=P_HATS;
    g_cc.sel=4;
    g_sup.saved=wd_cur(); g_sup.pe_dirty=g_pe.dirty;
    g_sup.phase=SuPrev::Phase::Preview; g_sup.pe=true; g_sup.owner=g_pe.who; g_sup.page=P_HATS;
    g_sup.piece=hat=piece;
    wd_cur().kinds[17]={{uint32_t(piece)}}; wd_changed("Trying on hat");
}
void queued_rows(){
    int armed=0,writes=0,kept=0,fresh=0,selected=0;
    for(int model:{31,32}) for(int clicks:{1,2}){
        g_npc_edits.clear();
        npc_pick_index(model-31);
        pe_begin();
        g_pe.base_ok=true;
        g_pe.wear.kinds[17]={{71}};
        g_pe.changed();
        save(g_pe.session); save(g_pe.session);
        assert(world_hat()==71 && contents().find("wear 17 00000047:")!=std::string::npos);
        const auto before=contents();
        const auto gen=g_npc_gen;
        // Stress a delayed panel across a switch to the same or a different model.
        npc_pick_index(0);
        pe_begin();
        g_doll=CcDoll{};
        try_hat(93);
        cc_build(g_ccw.v);
        cc_who_ask(100+model-31);
        depart();
        assert(!g_pe.on && !g_sup.active());
        g_doll.model=model;
        g_doll.who=g_doll.want_who=g_npc.who;
        pe_begin();
        g_now+=1;
        g_pe.base_ok=true;
        assert(wd_cur().kinds.at(17).front().h==71);
        // Same index and piece on the new copy, then a different piece after
        // filtering in the same session. A stale WEAR must not keep either.
        for(int piece:{93,94}){
            try_hat(piece);
            cc_build(g_ccui.view);
            cc_ev(4,4,-1.f);
            dispatch();
            su_prev_back("cancel");
            if(wd_cur().kinds.at(17).front().h!=71) ++kept;
            assert(g_npc_gen==gen && world_hat()==71 && contents()==before);
            g_ccw.v=g_ccui.view;
        }
        wd_cur().kinds[17]={{82}}; wd_changed("draft");
        try_hat(93);
        // The panel drains messages before copying the latest published view.
        // A tab click rebuilds the game rows before the next queued option click.
        cc_build(g_ccw.v);
        assert(g_ccw.v.rows.at(3).act==A_WD_ALL);
        cc_ev(1,3);
        for(int i=0;i<clicks;i++){cc_ev(6,3);cc_ev(4,3,1.f);}
        dispatch();
        if(g_cc.sel==3) ++selected;
        if(g_pe.apply_until>=g_now) ++armed;
        if(g_npc_gen!=gen || world_hat()!=71 || contents()!=before) ++writes;
        printf("model %d clicks %d copy %u bystander %u file changed %d\n",model,clicks,
               wd_cur().kinds.at(17).front().h,world_hat(),contents()!=before);
        su_prev_back("left wardrobe");
        assert(wd_cur().kinds.at(17).front().h==82);
        // A fresh pair of intentional presses still updates the matching model.
        wd_cur().kinds[17]={{99}}; wd_changed("keep");
        const auto pending=contents();
        const auto previous=world_hat();
        cc_build(g_ccw.v);
        assert(g_ccw.v.rows.at(3).act==A_PE_SAVE);
        cc_ev(4,3,-1.f); dispatch();
        assert(g_pe.apply_until>=g_now && g_pe.dirty && contents()==pending && world_hat()==previous);
        cc_build(g_ccw.v);
        cc_ev(4,3,-1.f); dispatch();
        if(!g_pe.dirty && world_hat()==99 && contents().find("wear 17 00000063:")!=std::string::npos) ++fresh;
    }
    printf("stale selections %d/4, arms %d/2, writes %d/2, try-ons kept %d/8, fresh pairs %d/4\n",selected,armed,writes,kept,fresh);
    fflush(stdout);
    assert(!selected && !armed && !writes && !kept && fresh==4);
}
// Replay the copy writes from pe_tick and the bystander's saved controls.
using Body=std::map<uint32_t,float>;
Body copy;
void set_param(uintptr_t st,uint32_t id,float v){assert(st==10);copy.at(id)=v;}
void update_copy(){
    auto& s=g_pe;
    const auto st=g_doll.ptr;
    const auto cur=copy;
''' + extract('    auto now_of = [&](uint32_t id, float& out)', '    float pm[16];') + r'''
}
Body world_body(){
    Body body;
    for(const auto& e:g_npc_edits) if(e.model==31){
        auto put=[&](uint32_t id,float v,bool){body[id]=v;};
''' + extract('            for (const auto& [id, v] : e.ctl)\n                put(', '            if (e.size > 0 && sn.own') + r'''
    }
    return body;
}
void rebuilt_sliders(){
    int held=0,queued=0,wrong=0,draft=0,world=0,disk=0,fresh=0;
    enum Case { ToBiceps, NewIndex, ToTriceps, Missing };
    for(auto mode:{ToBiceps,NewIndex,ToTriceps,Missing}) for(bool prior:{false,true}){
        const bool fromJason=mode==ToTriceps || mode==Missing;
        // A body with both arm controls. Only Jason's list includes Biceps.
        constexpr uint32_t biceps=0xc0fd5915u,triceps=0xa981e727u;
        g_npc_edits.clear();
        std::ofstream("npc.txt")<<"original";
        g_doll=CcDoll{};
        npc_pick_index(0); pe_begin();
        const int session=g_pe.session;
        g_who_played=PERSCHAR_JASON; cc_who_sync();
        copy.clear();
        for(const auto& c:g_cc_ctls) copy[c.id]=0;
        assert(copy.size()>=20 && copy.count(biceps) && copy.count(triceps));
        g_pe.base.assign(copy.begin(),copy.end());
        g_pe.base_of.insert(copy.begin(),copy.end());
        g_pe.base_ok=true; g_pe.own=1;
        if(prior){
            g_pe.over[triceps]=.25f; g_pe.changed();
            save(session); save(session);
            assert(world_body().at(triceps)==.25f);
        }
        const auto before=contents();
        assert(!prior || before.find("ctl a981e727 0.250000")!=std::string::npos);
        const auto approved=world_body();
        const auto gen=g_npc_gen;
        g_who_played=fromJason ? PERSCHAR_JASON : PERSCHAR_LUCIA;
        cc_who_sync();
        // The Neck rows look identical across the handoff but index different lists.
        const char* group=mode==NewIndex ? "Neck and head" : "Arms and shoulders";
        const auto page=std::find(g_cc_groups.begin(),g_cc_groups.end(),group);
        assert(page!=g_cc_groups.end());
        g_cc.page=int(page-g_cc_groups.begin());
        publish(); refresh();
        const auto& v=g_ccw.v;
        const int tab=v.tab;
        const int row=mode==NewIndex ? 2 : mode==Missing ? int(v.rows.size())-1 : 6;
        const auto old=v.rows.at(row);
        assert(old.act==A_PE_CTL);
        const auto id=g_cc_ctls.at(old.arg).id;
        mouse(WM_LBUTTONDOWN,50,row); dispatch(); update_copy();
        assert(g_pe.over.count(id) && copy.at(id)==.5f);
        publish(); refresh();
        mouse(WM_MOUSEMOVE,55); mouse(WM_MOUSEMOVE,60); dispatch(); update_copy();
        assert(capture==wnd && g_pe.over.at(id)==.7f && copy.at(id)==.7f);
        if(prior){save(session); assert(g_pe.apply_until>g_now);}
        const auto over=g_pe.over;
        const auto preview=copy;
        const auto until=g_pe.apply_until;
        publish(); refresh();
        mouse(WM_MOUSEMOVE,70); // old move still queued as the control list reloads
        assert(g_ccui.ev.size()==1 && g_ccui.ev.front().arg==old.arg);
        g_who_played=fromJason ? PERSCHAR_LUCIA : PERSCHAR_JASON;
        cc_who_sync();
        dispatch(); update_copy();
        assert(g_pe.over==over && copy==preview && g_pe.apply_until==until);
        publish(); refresh();
        assert(v.tab==tab && v.npc_session==session);
        const bool gone=row>=int(v.rows.size());
        const int next=gone ? row-1 : row;
        const auto& r=v.rows.at(next);
        const auto target=g_cc_ctls.at(r.arg).id;
        assert(gone==(mode==Missing) && r.act==A_PE_CTL && (gone || r.arg!=old.arg));
        if(mode==ToBiceps) assert(id==triceps && target==biceps);
        if(mode==ToTriceps) assert(id==biceps && target==triceps);
        if(mode==NewIndex) assert(id==target && old.text==r.text);
        printf("part row %d: %s (%d) -> %s (%d)\n",row,old.text.c_str(),old.arg,gone?"gone":r.text.c_str(),gone?-1:r.arg);
        if(capture || g_ccw.drag>=0) ++held;
        mouse(WM_MOUSEMOVE,75); mouse(WM_MOUSEMOVE,80); mouse(WM_LBUTTONUP);
        if(!g_ccui.ev.empty()) ++queued;
        dispatch(); update_copy();
        if(copy!=preview) ++wrong;
        if(g_pe.over!=over || !g_pe.dirty || g_pe.apply_until!=until) ++draft;
        mouse(WM_LBUTTONDOWN,35,next); mouse(WM_MOUSEMOVE,30); mouse(WM_LBUTTONUP);
        dispatch(); update_copy();
        if(!capture && g_ccw.drag<0 && copy.at(target)==.1f && g_pe.over.at(target)==.1f && g_pe.apply_until<g_now) ++fresh;
        if(world_body()!=approved || g_npc_gen!=gen) ++world;
        if(contents()!=before) ++disk;
    }
    printf("rebuilt sliders: captured %d/8, stale queued %d/8, copy changes %d/8, draft changes %d/8, "
           "world changes %d/8, file changes %d/8, fresh drags %d/8\n",held,queued,wrong,draft,world,disk,fresh);
    fflush(stdout);
    assert(!held && !queued && !wrong && !draft && !world && !disk && fresh==8);
}

int main(int argc,char** argv){
    assert(argc==3);
    lists[PERSCHAR_LUCIA]=argv[1];
    lists[PERSCHAR_JASON]=argv[2];
    std::ofstream("npc.txt")<<"original";
    NpcEdit prior;
    prior.model=31; prior.skin=4; prior.look=91; prior.look_items={{1}};
    g_npc_edits.push_back(prior);
    g_npc.model=g_pe.model=31;
    g_npc.fresh={{2},{3},{4}};
    g_pe.session=8;
    g_pe.on=g_pe.base_ok=g_pe.saved=true;
    g_pe.skin=17;
    g_pe.changed();
    assert(!pe_apply_all(8));
    g_pe.skin=18;
    g_pe.changed();
    for(Fault f : {OPEN,WRITE,CLOSE,REPLACE,REMOVE}){
        fault=f;
        if(f==REMOVE){g_pe.skin=0;g_pe.changed();}
        assert(!pe_apply_all(8));
        assert(g_pe.apply_until>g_now);
        assert(!pe_apply_all(8));
        assert(g_pe.apply_until<g_now && g_pe.dirty && g_pe.saved);
        assert(g_npc_gen==0 && g_npc_edits.size()==1 && g_npc_edits[0].skin==4);
        assert(drops==0 && g_npc_restore.empty());
        assert(contents()=="original" && !std::filesystem::exists("npc.txt.tmp"));
    }
    fault=OK;
    g_pe.skin=18;
    g_pe.changed();
    assert(!pe_apply_all(8) && pe_apply_all(8));
    assert(contents().find("skin 18\n")!=std::string::npos);
    assert(!g_pe.dirty && g_pe.saved && g_npc_edits.size()==1 && g_npc_edits[0].skin==18);
    assert(drops==1 && g_npc_restore.size()==1 && g_npc_gen==1);
    g_pe.skin=0;
    g_pe.changed();
    assert(!pe_apply_all(8) && pe_apply_all(8));
    assert(!g_pe.saved && !g_pe.dirty && g_npc_edits.empty() && !std::filesystem::exists("npc.txt"));
    g_pe.changed();
    assert(!pe_apply_all(8) && pe_apply_all(8));
    puts("PASS changed preview requires fresh confirmation, five file failures preserve world and disk, update and reset succeed");
    switches();
    queued_rows();
    held_sliders();
    rebuilt_sliders();
}
'''

with tempfile.TemporaryDirectory() as tmp:
    test = Path(tmp) / 'npc.cpp'
    test.write_text(code)
    exe = Path(tmp) / 'npc'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-fsanitize=address,undefined', '-I', src,
                    test, '-o', exe], check=True)
    plugins = src.parents[1] / 'plugins'
    subprocess.run([exe, plugins / 'modmee_controls_default.txt', plugins / 'modmee_controls_default_072b3ff4.txt'],
                   check=True, cwd=tmp)
