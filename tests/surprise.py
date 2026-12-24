"""Replay the header SURPRISE ME press on a wardrobe page with the real editor code, offline.

The chosen row stays chosen when SURPRISE ME is clicked. Whatever that row holds must not be tried on again over
the new character: not while the look is still on its way, and not once the clothes are written. Covers Jason and
Lucia, a running try-on, the worn row (which the Surprise may replace), the same look or a new one, a second press,
a click during the load, closing at once and at the release, and a person of the world (who is left alone).
A search typed on a wardrobe page is that page's: it neither narrows whose look the Surprise picks (the real
cc_face_people reads the search box) nor has its first piece tried on over the Surprise. A search on the People page
is a filter the user set and still narrows the pick. Also replay the same worn-row selection after Undo and Redo
while a wardrobe search is active.
"""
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
#include <atomic>
#include <cassert>
struct WearSet;
const WearSet* wd_confirmed_for_save(const WearSet* w){return w;}
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
struct Item;
bool cc_ui3_on();  // ui3 (12-19): the 0.40 layout and words (defined below)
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
enum { A_WD_PIECE=1, A_PERSON, A_NPC, A_PE_LOOK, A_PP_OUTFIT, A_WD_JUMP, A_WHO_CARD, A_SLOT, A_PE_SLOT,
       A_WD_NONE, A_WD_OWN, A_WD_DEFAULT };
constexpr uint32_t PERSCHAR_LUCIA=1, PERSCHAR_JASON=2;
struct CcRow { int act,arg; bool on=false; int kind=6; };
struct CcView { int sel=0; std::vector<CcRow> rows; };
struct { bool open=true,cmp=false; int page=P_WD-4,sel=0,top=0; std::string search; int f_sex=1,f_age=0,f_skin=0; uint32_t f_who=0; } g_cc;
struct { bool on=false,dirty=false; uint32_t who=3; WearSet wear; void changed(){dirty=true;} } g_pe;
struct { double used=0,kb=0; } g_cpad;
std::string g_cc_note;
double g_now=1;
bool g_wd_wear_any=true;
bool g_wear_cross=false, g_wd_changed_in_subj=false;
uint32_t g_cc_who=PERSCHAR_LUCIA, g_wd_gen=0;
int g_wd_sel[8]={};
std::unordered_set<uint32_t> g_wd_mask_ids;
WearSet g_wear;
std::vector<Item> g_wd_seen;
void wd_follow_wrist_removal(){} void wd_cancel_preview(){}
void wd_undo_picks(const std::map<int,std::vector<Item>>& before){assert(!before.count(23));}
bool wd_keep_wrist(int arg){assert(wd_arg_kind(arg)!=23);return false;}
void cc_touch(){}
void tb_stop(const char*){}
const WearSet* tb_file_set(){return nullptr;}
void logf(const char*,...){}
int wd_kind_of(uint32_t){return 19;}
bool wd_in_kind(int k,uint32_t h){return wd_kind_of(h)==k;}
std::vector<Item> wd_worn_in(const std::vector<Item>&,int){return {};}
extern bool g_su_reselect;  // (creator.inc: declared at the top)
bool contains(const std::vector<Item>& v,uint32_t h){return std::any_of(v.begin(),v.end(),[h](auto x){return x.h==h;});}
bool cc_other(){return g_cc_who && g_cc_who!=PERSCHAR_LUCIA;}
''' + part('wear_ui.inc', 'WearSet& wd_cur()', 'std::string wd_who()') + part(
    'wear_ui.inc', 'std::string wd_lower(', '// the body in the editor'
) + r'''
// Random previews have no explicit saved-outfit click.
struct OutfitPick { uint32_t revision=0; bool current(int) const { return false; } bool includes(int) const { return false; } } g_outfit_pick, g_style_pick;
bool pick_stays(const OutfitPick&){return false;}
''' + part('wear_ui.inc', 'void wd_changed(', '// Lucia and Jason: what they wore') + r'''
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
''' + part('wear_ui.inc', 'uint32_t wd_worn_choice(', '// Offer an explicit try-on.') + part(
    'creator.inc', 'bool g_su_preview = true;', '// The game can dress the player independently') + part('creator.inc','void su_wd_touched()', '// shop logic: a wardrobe page'
) + part('creator.inc', '// shop-ui: a reset waiting for its second press', '#include "finder.inc"') + r'''
// ---- the game around the Surprise: the look machines, the editor's copy, the view cover ----
namespace vise::game {
uint64_t model_hash64(const char* s){uint64_t h=1469598103934665603ull;while(*s)h=(h^uint8_t(*s++))*1099511628211ull;return h;}
}
std::vector<std::pair<std::string,std::string>> g_people={{"test_person_a","Person A"},{"test_person_b","Person B"},{"test_mascot_fan","Mascot Fan"}};
struct { struct { bool valid() const { return false; } } src; bool ours=false; uint64_t model=0; } g_ol;
struct { bool enabled=true; } g_cfg;
std::atomic<int> g_bc_want{-1};
enum class Stage { Idle, WaitModel, BuildSrc };
Stage g_stage=Stage::Idle;
uint32_t g_who_played=1;
int look_now=-1, look_pending=-1, pick=0;
double look_until=0, look_delay=1.0;
bool hv_on(){return false;}
bool ol_busy(){return cc_other() && look_pending>=0;}
bool ol_on(){return cc_other() && look_now>=0;}
int cc_look_now(){return look_now;}
void cc_pick_person(int k){  // as creator.inc: Jason through his look machine (ol_ask), Lucia through her body build
    look_pending=k, look_until=g_now+look_delay;
    if(cc_other()) g_ol.model=vise::game::model_hash64(g_people[k].first.c_str());
    else g_bc_want.store(k);
}
// the People list as creator.inc builds it (its filters and the search box), on three synthetic people
struct PTag { const char* name; uint8_t sex,age,skin; };
const PTag* cc_tag(const std::string&){return nullptr;}
int cc_sex(const std::string&,const PTag*){return 1;}  // (all on the list of the Show filter Lucia's set starts on)
std::string cc_person_tags(int){return "woman";}
std::string cc_lower(std::string s){for(auto& ch:s)ch=char(std::tolower((unsigned char)ch));return s;}
struct CcPerson { std::string words; const PTag* tag; int sex; };
CcPerson cc_person(int i){const PTag* t=cc_tag(g_people[i].first);return {cc_person_tags(i),t,cc_sex(g_people[i].first,t)};}
std::string cc_person_find(int i){return cc_lower(g_people[i].second+" "+cc_person_tags(i)+" "+g_people[i].first);}
void people_load(){}
bool not_offered(uint64_t){return false;}
bool g_npc_browse=false;
bool cc_ui3_on(){return false;}  // ui3 (12-19): the 0.40 layout and words
''' + part('creator.inc', 'const std::vector<uint64_t>& cc_people_hashes()', '// the person whose look is worn now') + r'''
int su_rand_i(size_t n){return pick%int(n);}
bool su_chance(float){return false;}
float cc_rand(float lo,float){return lo;}
constexpr float CC_MIN_SIZE=0.9f, CC_MAX_SIZE=1.25f;
float cc_size_base(){return 1.f;}
float g_cc_size=0;
int g_cc_warmth=0, g_cc_skin=0, g_cc_undo_key=0;
uint32_t g_full_model=0;
struct Step { bool look_ok=false; };
std::vector<Step> g_cc_undo;
bool cc_mark(int){g_cc_undo.push_back({});return true;}
void cc_random_face(){g_cc_undo.push_back({});}
void cc_random_body(){g_cc_undo.push_back({});}
void lc_cancel(){}
void cc_head_pick_end(){}
void wd_sex_sync(){}  // (both looks have the body of the character: the set stays in place)
int wd_body_sex(){return g_cc_who==PERSCHAR_JASON ? 2 : 1;}
#include "core/editor_options.hpp"
namespace saved_part=modmee::editor;
saved_part::Options& cc_options(){static saved_part::Options byCharacter[2];return byCharacter[g_cc_who==PERSCHAR_JASON];}
uint32_t surprise_mask=0;  // what this Surprise picks for the masks (0: none)
bool su_surprise_page(int page){
    if(page==4) wd_cur().kinds[19]=surprise_mask ? std::vector<Item>{{surprise_mask,WD_BASE}} : std::vector<Item>{};
    return true;
}
bool covered=false;
void vc_hold(const char*,double){covered=true;}
void vc_release(const char*){covered=false;}
void tw_tick(){}
void tw_hold(bool,const char*){}
// the copy: every change of the set is one request, on 0.4 s later
struct H { bool valid() const { return true; } };
struct CcDoll { enum St { Off, On } st=On; H h; uint32_t owner=1; bool veiled=false, want=true; int mir=0; } g_doll;
struct { bool on=true, cross=false; } g_subj;
uint32_t copy_gen=0; double copy_ready=0; int requests=0;
std::vector<Item> copy_items;
bool subj_body_ready(){return true;}
bool wd_copy_asking(){return g_now<copy_ready;}
bool in_owner_script(uint32_t){return true;}
bool exists(H){return true;}
std::vector<Item> capture(H){return copy_items;}
std::string wd_names(const std::vector<uint32_t>&){return "";}
''' + 'namespace body_preset {struct Choice{};void select(Choice){}}\n' + part('creator.inc', 'struct SuSurprise {', '// ---- Saved outfits') + r'''
std::vector<Item> flat(const WearSet& w){std::vector<Item> r;for(auto& [k,v]:w.kinds)r.insert(r.end(),v.begin(),v.end());return r;}
void world(){
    if(look_pending>=0 && g_now>=look_until){look_now=look_pending;look_pending=-1;g_bc_want.store(-1);}
    if(g_wd_gen!=copy_gen){copy_gen=g_wd_gen;copy_ready=g_now+0.4;++requests;}
    if(g_now>=copy_ready) copy_items=flat(wd_cur());
}
// the rows of the Masks kind: None, the character's own, Default, the old mask worn before, three masks
bool old_listed=true;
void cc_build(CcView& v){
    if(!cc_is_wd(g_cc.page)){v.rows.clear();v.sel=g_cc.sel;return;}  // (the People page: no pieces to try on)
    const WearSet& w=wd_cur();
    v.rows={{A_WD_NONE,19,w.has(19) && w.kinds.at(19).empty()},{A_WD_OWN,19,!w.has(19)},{A_WD_DEFAULT,19}};
    for(int a:{WD_XARG+3,WD_XARG,WD_XARG+1,WD_XARG+2}){
        const uint32_t h=wd_arg_item(a).h;
        if(a==WD_XARG+3 && !old_listed) continue;  // (a worn piece the list does not show: filtered out, or not offered)
        if(g_cc.search.empty() || wd_lower(wd_arg_label(a)).find(wd_lower(g_cc.search))!=std::string::npos)
            v.rows.push_back({A_WD_PIECE,a,w.has(19) && contains(w.kinds.at(19),h)});
    }
    v.sel=g_cc.sel;
}
enum Ev { NOTHING, SURPRISE, CHOOSE };
// one editor frame in cc_tick's order: the Surprise's tick, the presses, then cc_publish (worn row, try-on)
void frame(Ev e=NOTHING,int row=0,double dt=1.0/30){
    g_now+=dt;
    world();
    su_surprise_tick();
    if(e==SURPRISE && !g_cc.cmp && !g_pe.on) su_surprise_all();  // the header button (e.type 25): the chosen row stays
    if(e==SURPRISE && g_pe.on) su_surprise_all();                  // (a person: the press says what to use instead)
    if(e==CHOOSE) g_cc.sel=row;                                   // a click on a row (e.type 6)
    CcView v; cc_build(v);
    su_open_on_worn(v);
    su_prev_tick(v);
}
void run(double s){for(double t=0;t<s;t+=1.0/30)frame();}
uint32_t mask(const WearSet& w){
    if(!w.has(19)) return 1;  // (the character's own)
    return w.kinds.at(19).empty() ? 0 : w.kinds.at(19).front().h;
}
uint32_t copy_mask(){
    for(const Item& i:copy_items) if(g_wd_mask_ids.count(i.h)) return i.h;
    return 0;
}
int row_of(int arg){CcView v;cc_build(v);for(size_t i=0;i<v.rows.size();++i)if(v.rows[i].arg==arg && v.rows[i].act==A_WD_PIECE)return int(i);return -1;}
uint32_t saved(){
    FILE* f=tmpfile(); assert(f);
    wd_write(f,su_wear_for_file());
    rewind(f); WearSet read; char line[512];
    while(fgets(line,sizeof line,f)) assert(wd_read_line(line,read));
    fclose(f);
    return mask(read);
}
constexpr uint32_t OLD=0x1234;
uint32_t M60, M59, M58;
double t_case=0;
std::string search;
void fresh(uint32_t who,int start){
    t_case=g_now;
    g_su_surp=SuSurprise{}; g_sup=SuPrev{}; covered=false;
    g_cc.open=true; g_cc.search=search; g_pe.on=false; g_cc_who=who; g_wd_sel[cc_wd_index(g_cc.page)]=19;
    look_now=0; look_pending=-1; g_bc_want.store(-1); g_ol.model=0;
    g_wear={};
    g_wear.kinds[19]=start==1 ? std::vector<Item>{{M60,WD_BASE}} : start==2 ? std::vector<Item>{} : std::vector<Item>{{OLD,WD_BASE}};
    g_su_reselect=true;
    run(0.5);
    // start 0: Mascot 060 tried on over his/her old mask; 1: Mascot 060 worn, its row chosen; 2: no mask, None chosen
    if(start!=2) frame(CHOOSE,row_of(WD_XARG)), run(0.8);
    if(start==0) assert(g_sup.active() && g_cc.sel==row_of(WD_XARG));
    assert(mask(g_wear)==(start==2 ? 0 : M60) && g_sup.active()==(start==0));
    assert(copy_mask()==(start==2 ? 0 : M60));
    requests=0;
}
int main(){
    const uint32_t ids[4]={0xC69879C5u,0xF253EF95u,0x5A1C0E77u,OLD};
    for(uint32_t h:ids){
        auto it=std::find_if(std::begin(WD_LIBRARY),std::end(WD_LIBRARY),[&](auto e){return e.h==h;});
        const char* name=it!=std::end(WD_LIBRARY) ? it->name : h==OLD ? "Worn mask" : "Synthetic mask";
        g_wd_extra.push_back({h,WD_BASE,19,0,0,name});
        g_wd_mask_ids.insert(h);
    }
    M60=ids[0], M59=ids[1], M58=ids[2];
    for (uint32_t who:{PERSCHAR_JASON,PERSCHAR_LUCIA}) {
        fresh(who,1); surprise_mask=M59; pick=1;
        auto& opt=cc_options(); assert(!opt.locks);
        opt.toggle(6); opt.toggle(1);
        g_cc_size=1.125f; g_cc_skin=30; g_full_model=191;
        frame(SURPRISE); run(2);
        assert(look_now==0 && look_pending==-1 && mask(g_wear)==M60 && saved()==M60);
        assert(g_cc_size==1.125f && g_cc_skin==30 && g_full_model==191);
        opt.toggle(6);
        frame(SURPRISE); run(2);
        assert(look_now==0 && mask(g_wear)==M59 && saved()==M59);
        opt.locks=127;
        surprise_mask=M58; frame(SURPRISE);
        assert(!g_su_surp.on && mask(g_wear)==M59);
        opt.locks=0;
    }
    puts("PASS locked base, body and accessories, unlocked re-roll, all locked for both profiles");
    int stale=0, hidden=0, cases=0, control=0;
    for(uint32_t who:{PERSCHAR_JASON,PERSCHAR_LUCIA}) for(int start:{0,1,2}) for(bool newlook:{false,true}) for(uint32_t pickm:{0u,M59}){
        fresh(who,start);
        surprise_mask=pickm;
        pick=newlook ? 1 : 0;  // (look 0 is on: the same look composes at the press, look 1 comes after 1 s)
        frame(SURPRISE);
        assert(g_su_surp.on && covered);
        int tries=0;
        while(g_su_surp.on){frame(); if((g_su_surp.st==1 || g_su_surp.st==2) && g_sup.active()) ++tries; assert(g_now-t_case<60);}
        const uint32_t at_release=mask(g_wear);
        run(1.5);
        const bool bad=g_sup.active() || mask(g_wear)!=pickm || copy_mask()!=pickm || at_release!=pickm || saved()!=pickm;
        printf("%-6s %-9s %-9s surprise %-4s: %s (%d try-on frames before the write, set at release %s, %d copy requests)\n",
               who==PERSCHAR_JASON ? "Jason" : "Lucia", start==0 ? "try-on" : start==1 ? "worn row" : "None row",
               newlook ? "new look" : "same look", pickm ? "059" : "none", bad ? "STALE" : "ok", tries,
               at_release==pickm ? "ok" : "stale", requests);
        ++cases;
        if(bad) ++(start==2 ? control : stale);
        if(tries) ++hidden;
        // then: moving to the None row, closing - the set is the Surprise's either way
        frame(CHOOSE,0); run(0.4);
        assert(!g_sup.active() && mask(g_wear)==pickm);
        g_cc.open=false; frame(); assert(!g_sup.active() && mask(g_wear)==pickm && saved()==pickm);
    }
    printf("Stale pieces over a Surprise: %d/16 (control None row %d/8), try-ons under the cover %d/%d\n",stale,control,hidden,cases);
    // closing right away (the look not on yet) drops the Surprise and leaves what was worn, not the try-on
    int close_bad=0;
    for(uint32_t who:{PERSCHAR_JASON,PERSCHAR_LUCIA}){
        fresh(who,0); surprise_mask=M59; pick=1;
        frame(SURPRISE); g_cc.open=false; frame(); run(0.5);
        if(g_su_surp.on || g_sup.active() || mask(g_wear)!=OLD || saved()!=OLD || covered) ++close_bad;
        // and closing in the frame the cover lets go keeps the Surprise
        fresh(who,0); surprise_mask=M59; pick=1;
        frame(SURPRISE);
        while(g_su_surp.on){ if(g_su_surp.st==3 && g_now-g_su_surp.done_at>0.55) g_cc.open=false; frame(); assert(g_now-t_case<60); }
        frame(); run(0.3);
        if(g_sup.active() || mask(g_wear)!=M59 || saved()!=M59) ++close_bad;
    }
    printf("Closing at once or at the release: %d/4 wrong\n",close_bad);
    // the last of two presses wins, and a row clicked while the look comes is given back for the Surprise
    int latest_bad=0;
    for(uint32_t who:{PERSCHAR_JASON,PERSCHAR_LUCIA}){
        fresh(who,1); surprise_mask=M59; pick=1;
        frame(SURPRISE); run(0.3);
        surprise_mask=M58; pick=0;  // pressed again while look 1 comes: look 0 (the one on before) and Mascot 058
        frame(SURPRISE);
        while(g_su_surp.on){frame(); assert(g_now-t_case<60);}
        run(1.5);
        if(g_sup.active() || mask(g_wear)!=M58 || copy_mask()!=M58) ++latest_bad;
        fresh(who,2); surprise_mask=0; pick=1;
        frame(SURPRISE); run(0.2);
        frame(CHOOSE,row_of(WD_XARG+1)); run(0.4);  // Mascot 059 clicked under the cover: tried on meanwhile
        while(g_su_surp.on){frame(); assert(g_now-t_case<60);}
        run(1.5);
        if(g_sup.active() || mask(g_wear)!=0 || copy_mask()!=0) ++latest_bad;
    }
    printf("Second press / row clicked during the load: %d/4 wrong\n",latest_bad);
    // A missing worn row must not leave the previous try-on selected during the load.
    int unlisted_hidden=0, unlisted_bad=0;
    for(uint32_t who:{PERSCHAR_JASON,PERSCHAR_LUCIA}) for(bool newlook:{false,true}){
        old_listed=false;
        fresh(who,0); surprise_mask=M59; pick=newlook;
        frame(SURPRISE);
        int tries=0;
        while(g_su_surp.on){frame(); if((g_su_surp.st==1 || g_su_surp.st==2) && g_sup.active()) ++tries; assert(g_now-t_case<60);}
        run(1.5);
        unlisted_hidden+=tries>0;
        unlisted_bad+=g_sup.active() || mask(g_wear)!=M59 || copy_mask()!=M59 || saved()!=M59;
        old_listed=true;
    }
    printf("Worn piece without a row: try-on under the cover %d/4, stale after %d/4\n",unlisted_hidden,unlisted_bad);
    // Keep a search result, then restore both steps with the wardrobe part of Undo/Redo.
    // The old mask can be filtered out, visible below the first match, or absent (None).
    int undo_bad=0, redo_bad=0, jump_bad=0;
    for(uint32_t who:{PERSCHAR_JASON,PERSCHAR_LUCIA}) for(uint32_t prior:{OLD,M59,0u,M60}){
        fresh(who,2);
        if(prior) g_wear.kinds[19]={{prior,WD_BASE}};
        ++g_wd_gen;
        g_cc.search="Mascot";
        const int arg=prior==M60 ? WD_XARG+1 : WD_XARG;
        const uint32_t picked=wd_arg_item(arg).h;
        frame(CHOOSE,row_of(arg)); run(0.8);
        assert(g_sup.active() && mask(g_wear)==picked && saved()==prior);
        decltype(g_wear.kinds) before,after;
        uint32_t owner; bool cross;
        assert(su_undo_wd_take(before,owner,cross));
        CcView v; cc_build(v);
        assert(su_prev_press(v.rows.at(v.sel)));
        assert(su_undo_wd_take(after,owner,cross) && saved()==picked);
        su_undo_wd_put(before,owner,cross); run(1.0);
        undo_bad+=g_sup.active() || mask(g_wear)!=prior || copy_mask()!=prior || saved()!=prior ||
                  g_cc.search!="Mascot" || (prior==M59 && g_cc.sel!=row_of(WD_XARG+1));
        su_undo_wd_put(after,owner,cross); run(1.0);
        redo_bad+=g_sup.active() || mask(g_wear)!=picked || copy_mask()!=picked || saved()!=picked ||
                  g_cc.search!="Mascot" || g_cc.sel!=row_of(arg);
        // An ordinary category jump with the same query still goes to the first result.
        int& category=g_wd_sel[cc_wd_index(g_cc.page)];
        category=17; g_cc.sel=0; frame();
        category=19; g_cc.sel=0; frame(); run(0.8);
        jump_bad+=g_cc.sel!=row_of(WD_XARG) || mask(g_wear)!=M60 || saved()!=picked;
        g_cc.open=false; frame();
    }
    printf("Filtered wardrobe: wrong after Undo %d/8, Redo %d/8, ordinary search jump %d/8\n",undo_bad,redo_bad,jump_bad);
    // a search typed on the Masks page ("Mascot": two pieces and one person match it) is the page's, not whose look.
    // The Surprise picks from everyone the People page shows (person = pick), and the page ends on what it put on
    // (the None row, no try-on), with the search box empty as after another character is chosen.
    int search_bad=0, search_kept=0, people_bad=0;
    for(uint32_t who:{PERSCHAR_JASON,PERSCHAR_LUCIA}) for(bool newlook:{false,true}) for(int start:{0,1}){
        search="Mascot";
        fresh(who,start); surprise_mask=0; pick=newlook;
        frame(SURPRISE);
        const int want=g_su_surp.want;
        while(g_su_surp.on){frame(); assert(g_now-t_case<60);}
        run(1.5);
        const bool bad=g_sup.active() || mask(g_wear)!=0 || copy_mask()!=0 || g_cc.sel!=0;
        printf("%-6s %-9s %-9s search Mascot: %s, look of %s%s\n",who==PERSCHAR_JASON ? "Jason" : "Lucia",
               start==0 ? "try-on" : "worn row",newlook ? "new look" : "same look",bad ? "PIECE TRIED ON OVER IT" : "ok",
               want>=0 ? g_people[want].second.c_str() : "nobody",want!=int(newlook) ? " (NOT FROM EVERYONE)" : "");
        search_bad+=bad;
        search_kept+=!g_cc.search.empty();
        people_bad+=want!=int(newlook);
        g_cc.open=false; frame();
        assert(mask(g_wear)==0 && saved()==0);  // (closing gives a try-on back: the Surprise is what is kept)
        search.clear();
    }
    printf("Wardrobe search: piece tried on over the Surprise %d/8, search left in the box %d/8, look picked through the wardrobe search %d/8\n",
           search_bad,search_kept,people_bad);
    // a search on the People page is a filter the user set: it still narrows the pick, and it stays
    int filter_bad=0;
    for(uint32_t who:{PERSCHAR_JASON,PERSCHAR_LUCIA}) for(int k:{0,1}){
        fresh(who,2);
        g_cc.page=P_PEOPLE; g_cc.sel=0; g_cc.search=k ? "mascot" : "person b"; pick=0;
        frame(SURPRISE);
        const int want=g_su_surp.want;
        while(g_su_surp.on){frame(); assert(g_now-t_case<60);}
        run(1.0);
        filter_bad+=want!=(k ? 2 : 1) || g_cc.search!=(k ? "mascot" : "person b") || g_sup.active() || look_now!=want;
        g_cc.page=P_WD-4; g_cc.search.clear(); g_su_reselect=true;
        g_cc.open=false; frame();
    }
    printf("People page search kept as the filter: %d/4 wrong\n",filter_bad);
    // a person of the world: the press is refused and their try-on is left alone; the story set is untouched
    fresh(PERSCHAR_LUCIA,2);
    g_pe.on=true; g_pe.wear={}; g_pe.dirty=false; g_su_reselect=true;
    g_cc.search="Mascot";  // (their page's search stays too)
    run(0.3); frame(CHOOSE,row_of(WD_XARG+1)); run(0.4);
    assert(g_sup.active() && mask(g_pe.wear)==M59);
    frame(SURPRISE);
    assert(!g_su_surp.on && g_sup.active() && mask(g_pe.wear)==M59 && mask(g_wear)==0 && g_cc_note.find("each page")!=std::string::npos);
    run(0.5); assert(g_sup.active() && mask(g_pe.wear)==M59 && g_cc.search=="Mascot");
    puts("PASS person of the world: Surprise refused, their try-on and search kept, the story set untouched");
    fflush(stdout);
    assert(!undo_bad && !redo_bad && !jump_bad && !unlisted_hidden && !unlisted_bad);
    assert(!stale && !control && !hidden && !close_bad && !latest_bad && !search_bad && !search_kept && !people_bad && !filter_bad);
    puts("PASS Surprise me over a try-on or a chosen row on Jason and Lucia");
}
'''
with tempfile.TemporaryDirectory() as root:
    test = Path(root) / 'surprise.cpp'
    test.write_text(code)
    exe = Path(root) / 'surprise'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-fsanitize=address,undefined',
                    '-I', src, test, '-o', exe], check=True)
    subprocess.run([exe], cwd=root, check=True)
