"""Replay real editor hover, save and keep logic for unlisted masks, offline."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / "source/src"


def part(file, start, end):
    text = (src / file).read_text()
    a = text.index(start)
    return text[a:text.index(end, a)]


code = r'''
#include <algorithm>
#include <cassert>
struct WearSet;
const WearSet* wd_confirmed_for_save(const WearSet* w){return w;}
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
struct Item;
bool su_uncover_dyed(int,const std::vector<Item>&){return false;}
void gt_note_pick(WearSet&,int,uint32_t){assert(false && "mask has no covering layer");}
''' + part('plugin.cpp', 'struct Item {', 'bool g_pool_ok') + part(
    'wear.inc', '#include "wardrobe.inc"', 'struct WdKit {'
) + part('wear.inc', 'struct WdExtra {', '// The game takes a put-on') + part(
    'wear.inc', 'constexpr int WD_XARG', '// fits the body:'
) + '#include "face_copy.inc"\n' + part('wear.inc', 'struct WearSet {', '// What a body wears with the set') + part(
    'wear.inc', 'void wd_write(FILE*', 'WearSet g_wear;'
) + part('wear.inc', 'struct WdPage {', 'static_assert(std::size(WD_SHORT)') + part(
    'wardrobe_more.inc', 'struct WdLibraryEntry {', 'int wd_library_group('
) + part('creator.inc', 'enum CcPage {', 'constexpr int A_WHO_CARD') + part(
    'creator.inc', 'bool cc_is_wd(int pg)', 'enum CcAct {'
) + r'''
enum { A_WD_PIECE=1, A_PERSON, A_NPC, A_PE_LOOK, A_PP_OUTFIT, A_WD_JUMP, A_WHO_CARD, A_SLOT, A_PE_SLOT, A_BP_PICK };
struct CcRow { int act,arg; bool on=false; int kind=0; };
struct CcView { int sel; std::vector<CcRow> rows; };
struct { bool open=true,cmp=false; int page=P_WD-4,sel=0,top=0; std::string search; } g_cc;
struct { bool on=false,dirty=false; uint32_t who=3; WearSet wear; void changed(){dirty=true;} } g_pe;
struct { double used=0,kb=0; } g_cpad;
std::string g_cc_note;
double g_now=1;
bool g_wd_wear_any=true;
bool g_wear_cross=false, g_wd_changed_in_subj=false, g_su_reselect=false;
uint32_t g_cc_who=1, g_wd_gen=0;
std::unordered_set<uint32_t> g_wd_mask_ids;
WearSet g_wear;
std::vector<Item> g_wd_seen;
uint32_t cancelled=0;
void wd_follow_wrist_removal(){} void wd_cancel_preview(){cancelled=g_wd_gen;}
void wd_undo_picks(const std::map<int,std::vector<Item>>& before){assert(!before.count(23));}
bool wd_keep_wrist(int arg){assert(wd_arg_kind(arg)!=23);return false;}
void cc_touch(){}
bool g_ui3_test=false;
bool cc_ui3_on(){return g_ui3_test;}  // ui3 (page 5): the slot model's words on a try-on and its keep
void tb_stop(const char*){}
const WearSet* tb_file_set(){return nullptr;}
void logf(const char*,...){}
int wd_kind_of(uint32_t){return 19;}
bool wd_in_kind(int k,uint32_t h){return wd_kind_of(h)==k;}
std::vector<Item> wd_worn_in(const std::vector<Item>&,int){return {};}
''' + part('wear_ui.inc','WearSet& wd_cur()', 'std::string wd_who()') + part(
    'wear_ui.inc','std::string wd_lower(', '// the body in the editor'
) + r'''
// The mask-only fixture does not own a saved shirt.
struct OutfitPick { uint32_t revision=0; bool current(int) const { return false; } bool includes(int) const { return false; } } g_outfit_pick, g_style_pick;
bool pick_stays(const OutfitPick&){return false;}
''' + part('wear_ui.inc','void wd_changed(', '// Lucia and Jason: what they wore') + r'''
int wd_main_sex(uint32_t){assert(false);return 0;}
int wd_clothing_body(){return wd_main_sex(0);}
uint32_t wd_slot(uint32_t){assert(false);return 0;}
bool wd_extra_usable(uint32_t){assert(false);return false;}
''' + part('wear.inc','inline bool wd_fits_sex(', '// is a worn piece') + part('wear_ui.inc','bool wd_stock_ready(', 'void wd_note_wrist_removal(') + r'''
void wd_press(int act,int arg,int chip){
    assert(act==A_WD_PIECE && chip==-1 && wd_arg_ok(arg) && wd_arg_extra(arg));
    assert(wd_arg_kind(arg)==19 && g_wd_mask_ids.count(wd_arg_item(arg).h));
    wd_cur().kinds[19]={wd_arg_item(arg)};
    wd_changed(wd_arg_label(arg));
}
''' + part('wear_ui.inc','uint32_t wd_worn_choice(', '// Offer an explicit try-on.') + part(
    'creator.inc', 'bool g_su_preview = true;', '// The game can dress the player independently') + part('creator.inc','void su_wd_touched()', '// shop logic: a wardrobe page') + part(
    'creator.inc', 'bool cc_has_search(', '// shop-ui: the person\'s Save row') + r'''
// Keep the search box and the first two masks. The first result can change
// without changing row number, category, or the character being edited.
void cc_build(CcView& view){
    view.rows={{0,0,false,3}};
    for(int arg:{WD_XARG, WD_XARG+1})
        if(wd_lower(wd_arg_label(arg)).find(wd_lower(g_cc.search))!=std::string::npos)
            view.rows.push_back({A_WD_PIECE,arg});
}
void type_key(CcView& now,int key){
    struct {int a;} e{key};
    auto row_ok = [&](int i){return i>=0 && i<int(now.rows.size());};
''' + part('creator.inc','            if (cc_has_search(now)) {','        } else if (e.type == 23)') + r'''
    cc_build(now);
    now.sel=g_cc.sel;
    su_prev_tick(now);
}
uint32_t mask(const WearSet& w) {
    if(!w.has(19)) return 0;
    assert(w.kinds.at(19).size()==1);
    return w.kinds.at(19).front().h;
}
uint32_t saved(bool preview){
    FILE* f=tmpfile(); assert(f);
    const auto draft = g_wear.kinds;
    const auto& view = su_wear_for_file();
    assert((&view!=&g_wear)==preview);
    assert(&view==&su_wear_for_file() && g_wear.kinds==draft);
    wd_write(f,view);
    assert(g_wear.kinds==draft);
    rewind(f);
    WearSet read; char line[512];
    while(fgets(line,sizeof line,f)) assert(wd_read_line(line,read));
    fclose(f);
    return mask(read);
}
int main(){
    constexpr uint32_t m60=0xC69879C5u,m59=0xF253EF95u,old=0x1234,other=0x5678;
    for(uint32_t h:{m60,m59}){
        auto it=std::find_if(std::begin(WD_LIBRARY),std::end(WD_LIBRARY),[&](auto e){return e.h==h;});
        assert(it!=std::end(WD_LIBRARY) && it->slot==WD_MASK);
        g_wd_extra.push_back({h,WD_BASE,19,0,0,it->name});
        g_wd_mask_ids.insert(h);
    }
    g_wd_extra.push_back({0x777,WD_BASE,19,0,111,"NPC owned"});
    CcView v{0,{{A_WD_PIECE,WD_XARG},{A_WD_PIECE,WD_XARG+1},{0,0},
                {A_WD_PIECE,WD_XARG+2},{A_WD_PIECE,WD_XARG+3},{A_WD_PIECE,-1}}};
    auto tick=[&](int sel,double dt=0.0){v.sel=sel;g_now+=dt;su_prev_tick(v);};
    auto hover=[&](int sel){tick(sel);tick(sel,.31);};
    g_wear.kinds[19]={{old,WD_BASE}};
    tick(0);tick(0,.29);assert(!g_sup.active() && mask(g_wear)==old);
    tick(0,.02);assert(g_sup.active() && mask(g_wear)==m60 && g_cc_note.starts_with("Trying on Mascot 060"));
    assert(saved(true)==old && mask(g_wear)==m60);
    hover(1);assert(g_sup.active() && mask(g_wear)==m59 && g_cc_note.starts_with("Trying on Mascot 059"));
    assert(saved(true)==old && mask(g_wear)==m59);
    tick(2);assert(!g_sup.active() && !g_wd_changed_in_subj && mask(g_wear)==old);
    assert(cancelled==g_wd_gen && cancelled!=0);
    for(int sel:{3,4,5,-1,60}) { hover(sel);assert(!g_sup.active() && mask(g_wear)==old); }
    hover(0);assert(su_prev_press(v.rows[0]) && !g_sup.active() && saved(false)==m60);
    assert(g_cc_note.starts_with("Mascot 060 - Chase Fox: kept"));
    hover(1);assert(mask(g_wear)==m59 && saved(true)==m60);
    g_cc.open=false;tick(1);assert(!g_sup.active() && mask(g_wear)==m60);
    g_cc.open=true;hover(1);assert(g_sup.active());
    g_cc_who=2;g_wear.kinds[19]={{other,WD_BASE}};tick(1,.5);
    assert(!g_sup.active() && saved(false)==other && mask(g_wear)==other);
    hover(1);assert(mask(g_wear)==m59);
    g_cc_who=1;g_wear.kinds[19]={{m60,WD_BASE}};
    assert(!su_prev_press(v.rows[1]) && !g_sup.active() && mask(g_wear)==m60);
    g_pe.on=true;hover(1);
    assert(g_sup.active() && g_pe.dirty && mask(g_pe.wear)==m59 && saved(false)==m60);
    su_prev_back("discard NPC preview");
    assert(!g_pe.dirty && mask(g_pe.wear)==0 && mask(g_wear)==m60);
    // Leaving after only 290 ms must not donate the dwell period to another owner.
    g_pe.on=false;
    tick(1);tick(1,.29);assert(!g_sup.active());
    g_cc_who=2;g_wear.kinds[19]={{other,WD_BASE}};
    tick(1,.02);assert(!g_sup.active() && mask(g_wear)==other);
    tick(1,.31);assert(g_sup.active() && mask(g_wear)==m59 && saved(true)==other);
    tick(2);assert(!g_sup.active() && mask(g_wear)==other);
    puts("PASS Mascot 060/059 preview, leaving, keeping, autosave isolation, stale owner, NPC draft and invalid extra rows");
    int stale=0;
    for(bool npc:{false,true}) for(bool backspace:{false,true}){
        g_pe.on=npc;
        g_pe.dirty=false;
        g_wd_changed_in_subj=false;
        wd_cur().kinds[19]={{old,WD_BASE}};
        g_cc.search=backspace ? "Mascot 05" : "Mascot 0";
        cc_build(v);
        hover(1);
        assert(g_sup.active() && mask(wd_cur())==(backspace ? m59 : m60));
        type_key(v,backspace ? 8 : '5');
        const auto next=backspace ? m60 : m59;
        assert(v.sel==1 && wd_arg_item(v.rows[1].arg).h==next);
        tick(1,.29);
        if(g_sup.active() || mask(wd_cur())!=old || g_pe.dirty || g_wd_changed_in_subj) ++stale;
        assert(saved(!npc && g_sup.active())==old);
        tick(1,.02);
        assert(g_sup.active() && mask(wd_cur())==next && saved(!npc)==old);
        // Narrowing to the same piece keeps it. No results or Esc return it.
        const auto gen=g_wd_gen;
        type_key(v,backspace ? '6' : '9');
        assert(g_sup.active() && mask(wd_cur())==next && g_wd_gen==gen);
        type_key(v,backspace ? 'x' : 27);
        assert(!g_sup.active() && mask(wd_cur())==old && !g_pe.dirty && !g_wd_changed_in_subj);
        if(!npc) assert(cancelled==g_wd_gen);
    }
    printf("Stale mask previews during a changed search: %d/4\n",stale);
    fflush(stdout);
    assert(!stale);
    // ui3 (page 5, 12-19): a wardrobe try-on speaks as a saved character or outfit tried on does
    g_pe.on=false;g_cc.search.clear();g_ui3_test=true;
    CcView u{0,{{A_WD_PIECE,WD_XARG},{A_WD_PIECE,WD_XARG+1}}};
    u.sel=0;su_prev_tick(u);g_now+=.31;su_prev_tick(u);
    assert(g_sup.active() && mask(g_wear)==m60);
    assert(g_cc_note=="Trying on Mascot 060 - Chase Fox. KEEP (or Enter / A) keeps it, Esc / B goes back.");
    assert(su_prev_press(u.rows[0]) && !g_sup.active() && mask(g_wear)==m60);
    assert(g_cc_note=="Kept: Mascot 060 - Chase Fox.");
    // Esc / B (cc_tick's chain): given back, its card stays chosen and resting on it does not try it on again
    u.sel=1;su_prev_tick(u);g_now+=.31;su_prev_tick(u);
    assert(g_sup.active() && mask(g_wear)==m59);
    const int piece=g_sup.piece;
    su_prev_back("Esc / B");g_sup.tookOff(su_owner(),g_cc.page,piece);
    assert(!g_sup.active() && mask(g_wear)==m60);
    g_now+=1.0;su_prev_tick(u);g_now+=1.0;su_prev_tick(u);
    assert(!g_sup.active() && mask(g_wear)==m60);
    u.sel=0;su_prev_tick(u);g_now+=.31;su_prev_tick(u);u.sel=1;su_prev_tick(u);g_now+=.31;su_prev_tick(u);
    assert(g_sup.active() && mask(g_wear)==m59);  // a genuine move away and back tries it on again
    su_prev_back("done");
    puts("PASS ui3 try-on words, keep words, Esc / B gives back without trying it on again");
    // #136: a starred row put back from an earlier session is asked of the game by a click or Enter only. Resting on it
    // with the keys, the pad or as the first search result does nothing to the body and says nothing.
    constexpr uint32_t kept=0x85cf0f27u;
    WdExtra waits{kept,WD_BASE,19,0,0,"Hairstyle 85CF0F27"};
    waits.back=true;
    g_wd_extra.push_back(waits);
    CcView k{0,{{A_WD_PIECE,WD_XARG},{A_WD_PIECE,WD_XARG+int(g_wd_extra.size())-1}}};
    int asked=0;
    for(bool ui3:{false,true})for(bool npc:{false,true}){
        g_ui3_test=ui3;g_pe.on=npc;g_pe.dirty=false;g_wd_changed_in_subj=false;
        g_wd_extra.back().back=true;
        wd_cur().kinds[19]={{old,WD_BASE}};
        g_wd_mask_ids.insert(kept);  // only so that the stand-in above takes it, if it is asked after all
        k.sel=0;su_prev_tick(k);g_cc_note="as before";
        k.sel=1;su_prev_tick(k);g_now+=.31;su_prev_tick(k);g_now+=1;su_prev_tick(k);
        asked+=g_sup.active() || mask(wd_cur())!=old || g_cc_note!="as before" || g_pe.dirty || g_wd_changed_in_subj;
        su_prev_back("next");
        assert(!su_prev_press(k.rows[1]));  // Enter or a click goes on to the press itself
        g_wd_extra.back().back=false;       // it was asked for: from now on a row like any other
        k.sel=0;su_prev_tick(k);
        k.sel=1;su_prev_tick(k);g_now+=.31;su_prev_tick(k);
        assert(g_sup.active() && mask(wd_cur())==kept);
        su_prev_back("done");
    }
    printf("Rows of an earlier session asked for without a click: %d/4\n",asked);
    fflush(stdout);
    assert(!asked);
    puts("PASS a starred row of an earlier session waits for a click");
}
'''
with tempfile.TemporaryDirectory() as root:
    test = Path(root) / 'tryon.cpp'
    test.write_text(code)
    exe = Path(root) / 'tryon'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-fsanitize=address,undefined',
                    '-I', src, test, '-o', exe], check=True)
    subprocess.run([exe], cwd=root, check=True)
