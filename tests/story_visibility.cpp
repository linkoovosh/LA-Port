// Native-free replay of the production body checks and repair tick. Model the game as an
// equipped collection and a separate appearance read. This does not simulate disk serialization.
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "zrox_tables.hpp"
constexpr uint32_t PERSCHAR_LUCIA = 0xd058819f, PERSCHAR_JASON = 0x072b3ff4;
struct Item { uint32_t h = 0, v = 0; bool operator==(const Item&) const = default; };
using List = std::vector<Item>;
template<size_t N> bool in(const uint32_t (&a)[N], uint32_t h) { return std::binary_search(a, a+N, h); }
bool is_wearable(uint32_t h) { return in(zt::WARDROBE,h) || in(zt::CLOTHING,h); }
bool contains(const List& v, uint32_t h) { return std::any_of(v.begin(), v.end(), [=](Item i){return i.h == h;}); }
uint32_t wd_slot(uint32_t) { return 0; }
#include "story_body.inc"

namespace vise {
struct NativeHandle { unsigned lo = 0, hi = 0; bool valid() const { return lo; } };
struct NativeCall { void push_handle(NativeHandle) {} int return_i32(); };
}
using Ped = vise::NativeHandle;
Ped me{1, 2};
uint32_t g_who_played, g_cc_who, g_story_manual, g_wd_gen, g_load_over_gen, g_pending;
std::atomic<uint32_t> g_story_dresses{0};
constexpr uint64_t g_lucia_model=3, CC_DOLL_JASON=4;
uint64_t model;
double g_now;
enum class Stage { Ready };
Stage g_stage = Stage::Ready;
struct { bool enabled=false, body_meshes=true; uint64_t src_model=0, head_model=0; } g_cfg;
struct OlState { enum State { Off, Hold, Apply, On } st=Off; uint32_t who=0; List items; uint64_t model=0; } g_ol;
struct BodySwap { enum State { Off, On } st=Off; } g_bs;
struct { bool on=false; uint32_t real_who=0; } g_subj, g_pe;
struct { bool open=false; } g_cc;
struct WdExact {};
WdExact g_wd_exact;
bool g_story_editor_hide, g_own_back_real, g_was_enabled, g_ol_back_real, g_ol_backing_real, g_bs_on, g_gt_on=true;
int g_gt_pend=-1, g_bs_sv, g_bs_sq, writes, shows, alpha=255, visible=1, asks;
bool cut, refused, lost, waiting;
std::string g_cc_note;
std::set<uint32_t> g_old;
List worn, app, g_src_items, requested;
struct Entry { List pieces; uintptr_t stripped_on=0; unsigned gen=0; };
std::map<uint32_t,Entry> g_gt_game;
void gt_note_game(uint32_t who, List v, bool) {
    auto& e = g_gt_game[who];
    e.pieces=v; e.stripped_on=story_body::stripped(who,v) ? 123 : 0; ++e.gen;
}
std::atomic<int> g_bc_want{-1};
void ol_ask(int,uint64_t,const std::string&){g_ol.st=OlState::Off;}
bool ol_on() { return g_ol.st==OlState::On; }
bool ol_busy() { return false; }
bool hv_on() { return false; }
bool un_manual_on() { return false; }
bool ch_hold() { return false; }
bool who_fresh() { return true; }
bool orig_due_for(uint32_t) { return false; }
bool orig_slot(uint32_t w) { return w == PERSCHAR_LUCIA || w == PERSCHAR_JASON; }
const char* orig_name(uint32_t) { return "played"; }
List orig_sorted(List l) { std::sort(l.begin(),l.end(),[](Item x,Item y){return x.h<y.h;}); return l; }
void logf(const char*,...) {}
bool bs_same(Ped a, Ped b) { return a.lo==b.lo && a.hi==b.hi; }
bool bs_is_body(Ped) { return false; }
bool exists(Ped p) { return bs_same(p,me); }
Ped real_player_ped() { return me; }
uintptr_t real_player_ptr() { return 123; }
uint64_t sk_model_of(uintptr_t) { return model; }
const char* bs_unsafe(Ped, bool) { return cut ? "cut" : ""; }
int vise::NativeCall::return_i32() { return alpha; }
bool call(uint64_t,vise::NativeCall&) { return true; }
namespace bsn { constexpr int IS_ENTITY_DEAD = 1, IS_ENTITY_VISIBLE = 2; }
int bs_q(int n, Ped) { return n == bsn::IS_ENTITY_VISIBLE ? visible : 0; }
bool bs_ask(uint64_t id) { return id==0xB7CB1BED799F158EULL; }
void bs_vis(Ped p, bool) { assert(exists(p)); ++shows; alpha=255; visible=1; }
void cc_vis_untangle(const char*) {}
bool coll_valid(uint32_t c) { return c!=0; }
uint32_t coll_new() { return 1; }
void coll_release(uint32_t) {}
bool coll_capture_appearance(uint32_t,Ped) { return true; }
bool truncated=false;
List coll_items(uint32_t c,bool* complete=nullptr) { if(complete)*complete=!truncated; return c==1 ? app : requested; }
List capture(Ped p) { assert(exists(p)); return worn; }
uint32_t equipped_outfit(Ped) { return 1; }
int wd_kind_of(uint32_t) { return -1; }
bool wd_piece_of_item(uint32_t) { return false; }
bool is_known_identity(uint32_t h) { return in(zt::HEADS,h) || in(zt::APPEAR,h); }
int pg_cls(uint32_t){return 0;}
void su_prev_back(const char*) {}
void lc_cancel() {}
void cc_head_off() {}
int cc_look_now(){return (g_who_played==PERSCHAR_JASON ? ol_on() : g_cfg.enabled) ? 1 : -1;}
void cc_pick_person(int) { g_cfg.enabled=false; }
bool story_collection_ok(Ped, uint32_t);
struct WdPut {
    int st=0;
    uint32_t coll=2;
    void drop(){st=0;}
    bool ask(const List& l,std::string*){ ++asks; if (refused) return false; requested=l; st=1; return true; }
    int poll(Ped p) {
        if (waiting) return 0;
        const bool ok=story_collection_ok(p,coll);
        drop();
        if (!ok) return -1;
        assert(exists(p)); ++writes; ++g_story_dresses; if (!lost) worn=requested;
        return 1;
    }
} g_wd_keep;
struct { void request(uint32_t,uint32_t){} } g_orig_guard;
void gt_prime_body(uint32_t,const List&) {}
bool fs_head_visible(uintptr_t,uint32_t){return false;}
bool fc_story_ok(uint32_t,const std::vector<Item>&){return false;}  // Copy face (face_copy_ui.inc): no copied face here
#include "story_repair.inc"
void advance(int n=30) {
    while(n--){
        if(g_bc_want.exchange(-1)==-4) g_cfg.enabled=false;
        g_now+=0.25; story_repair_tick();
    }
}

int main(){
 using namespace story_body;
 int ok=0,n=0;
 for(auto w:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(int a:{0,255,-1})for(int v:{0,1,-1})for(int overlay:{0,1}){
    ++n; g_story_fix={};g_gt_game.clear();++g_load_over_gen;
    g_who_played=g_cc_who=w;model=w==PERSCHAR_LUCIA?g_lucia_model:CC_DOLL_JASON;
    auto clean=story_restore(w,{{0x18cd978d,base},{0xdc09f658,0x1e2f0834}},{});
    auto bad=clean;
    std::erase_if(bad,[](Item i){return essential(place(i.h));});
    assert(stripped(w,bad));
    // A stock body missing all three meshes must still be repaired,
    // even if the appearance record contains a complete body.
    g_cfg.enabled=false; g_ol={}; worn=bad; app=clean; alpha=255; visible=1;
    gt_note_game(w,bad,true); ++g_story_dresses;
    const int start=writes;
    advance(60);assert(writes==start+1 && own(w,inspect(worn)));
    g_cfg.enabled=w==PERSCHAR_LUCIA; g_src_items={{0xda41b1ae,base},{0x806b7d17,base},{0x2d338191,base}};
    g_ol.who=w;g_ol.st=w==PERSCHAR_JASON ? OlState::On : OlState::Off;g_ol.items=g_src_items;
    worn=g_src_items;app=overlay?clean:List{};
    assert(story_ok(w,worn));gt_note_game(w,bad,true);++g_story_dresses;
    alpha=a;visible=v;
    int prev=writes,old=shows;
    cut=true; advance();assert(writes==prev && shows==old && cc_look_now()!=-1);
    cut=false; advance(15);alpha=255;visible=1;advance();
    if(cc_look_now()!=-1 && worn==g_src_items && writes==prev) ++ok;
    else printf("lost selected look %08x alpha=%d visible=%d app=%d writes=%d\n",w,a,v,overlay,writes-prev);
 }
 printf("Retained %d/%d verified looks\n",ok,n);return ok!=n;
}
