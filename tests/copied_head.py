"""A copied head stays after a load and after a switch of character (#80) - no game needed.

A player's log: Lucia wears a copied head. After a load with Jason played, and again after the switch to her, she had
her own head on the copied body until the saved character was put on again by hand (76 s and 43 s later). The game
dresses her before the owner of the head is in memory, and nothing looked again afterwards.

This builds the real code (the face overlay, the test whether a head is in memory, the story checks, the gate's queue and
copied_head.inc) with stand-ins for the game and replays that moment, a load, a bed, dresses in between, a game that
never takes the head, a refused piece and every state in which nothing may be put on. On 0.41.2 the head stays lost."""
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "source/src"
read = lambda n: (SRC / n).read_text(encoding="utf-8", errors="replace") if (SRC / n).exists() else ""
gate, repair, wear_ui, face_ui = read("dressgate.inc"), read("story_repair.inc"), read("wear_ui.inc"), read("face_copy_ui.inc")


def section(text, first, after):
    start = text.index(first)
    return text[start:text.index(after, start)]


fix = read("copied_head.inc")
tick = section(gate, "void gt_tick()\n{", "\n}\n")
hooked = "copied_head::tick();" in tick and tick.index("wd_hold_set(g_wear)") < tick.index("copied_head::tick();")
if fix and not hooked:
    print("FAIL copied_head.inc is there, but the gate's tick does not call it after the head's owner is asked for")

head = (Path(__file__).parent / "story_visibility.cpp").read_text().split("namespace vise")[0]
code = head + r"""
#include <cmath>
#include <cstdarg>
#include <cstring>
#include <functional>
#include "core/equipment.hpp"
#include "face_copy.inc"
bool model_child(uint64_t m){return m==666;}
#include "face_pick.inc"
int fails=0,lines=0;
void check(const char* name,bool ok){ if(!ok)++fails; printf("%s %s\n",ok?"PASS":"FAIL",name); }
bool loud=false;
void logf(const char* f,...){ ++lines; if(!loud)return; va_list a; va_start(a,f); vprintf(f,a); va_end(a); puts(""); }
#define gt_say logf
struct Handle { uint32_t lo=0,hi=0; bool valid() const { return lo; } };
constexpr size_t GT_MAX=128;
enum class Stage { Off, Ready } g_stage=Stage::Ready;
struct { bool enabled=false,body_meshes=true,dress_gate=true,copied_head=true,fc_on_looks=false,fc_drop_part=true; uint64_t src_model=0,head_model=0; } g_cfg;
struct OlState { enum State { Off, Hold, Apply, On } st=Off; uint32_t who=0; List items; uint64_t model=0; bool kill=false; } g_ol;
struct BodySwap { enum State { Off, On } st=Off; } g_bs;
struct { bool on=false,open=false; uint32_t real_who=0,who=0; } g_subj,g_pe,g_cc;
struct WdExact {} g_wd_exact;
bool g_bs_on,g_game_cut,g_load_now,g_load_screen,g_gt_test,g_own_back_real,g_ol_back_real,g_ol_backing_real,
     g_story_editor_hide,g_was_enabled,g_bs_sv,g_bs_sq,g_load_had_screen,g_gt_on=true;
uint32_t g_who_played=PERSCHAR_LUCIA,g_cc_who=PERSCHAR_LUCIA,g_load_over_gen=1,g_wd_gen=1,g_pending=0xFFFFFFFF,g_story_manual=0;
bool coll_valid(uint32_t c){return c!=0xFFFFFFFF;}
struct { int st=0; } g_wd_keep;
double g_now=100;
std::atomic<uint32_t> g_story_dresses{0};
List g_src_items;
uintptr_t actor=11;
uintptr_t real_player_ptr(){return actor;}
uintptr_t player_ptr(){return actor;}
Handle real_player_ped(){return {uint32_t(actor),1};}
bool exists(Handle){return true;}
bool bs_is_body(Handle){return false;}
constexpr uint64_t g_lucia_model=101,CC_DOLL_JASON=102;
uint64_t sk_model_of(uintptr_t){return g_who_played==PERSCHAR_JASON?CC_DOLL_JASON:g_lucia_model;}
uint32_t gt_who_of(uintptr_t){return g_who_played;}
bool fresh=true,resting=false,layers=true,style=false,saving=false;
bool who_fresh(){return fresh;}
bool shower_active(uint32_t){return resting;}
bool game_layers(uint32_t){return layers;}
bool game_style_due(uint32_t){return style;}
struct { bool holds(uintptr_t,uint32_t,uint32_t) const {return false;} } g_wd_yield;

bool ol_busy(){return false;}
bool ol_on(){return g_ol.st==OlState::On;}
bool orig_due_for(uint32_t){return false;}
bool full_pending(uint32_t){return false;}
int look_now=-1;
int cc_look_now(){return look_now;}
bool gt_same_clothes(const List& a,const List& b){return a==b;}
struct WearSet { facecopy::Face face; } g_wear;
struct WdOwner { double since=-100,last=-100; bool in=false; };
std::map<uint64_t,WdOwner> g_wd_owner;
bool adult=true;
bool fc_checked(const facecopy::Face& f,std::string* =nullptr){return f.on()&&adult;}
bool wd_face_drop_part(){return g_cfg.fc_drop_part;}
""" + section(wear_ui, "bool fc_on_looks()\n", "// 12-15 (live test23)") + r"""
#define save_in_progress saving
struct { bool a; } nothing;
bool fc_story_ok(uint32_t who,const std::vector<Item>& items);
""" + section(repair, "bool story_ok_plain(", "std::vector<Item> story_restore(").replace("bool fc_story_ok(uint32_t who, const std::vector<Item>& items);", "") + section(
    face_ui, "bool fc_story_ok(uint32_t who", "\n}\n") + "\n}\n" + r"""
bool story_saving(){return saving;}
""" + section(gate, "const char* gt_why_not(uint32_t who, bool activity", "bool ol_recovery_wait(") + r"""
struct GtOut { uint8_t look[24]{}; void* state=nullptr; List want; double used=0; uint32_t who=0; };
std::vector<GtOut> g_gt_outs;
int g_gt_cur=-1,g_gt_pend=-1;
double g_gt_pend_at=0;
uint32_t g_gt_pend_gen=0;
""" + section(gate, "struct StoryPending {", "uint32_t g_gt_pend_gen") + section(gate, "bool wheel_allowed(uint32_t who)", "// Until the next equipped read") + r"""
struct { bool matches(uint32_t,uintptr_t,uint32_t,uint32_t,uint32_t) const {return false;} List worn; } g_wheel;
bool g_wheel_picked=false;
namespace wheel { int select(const List&,bool){return 0;} }
void wheel_applied(const List&){}
// ---- the game: what the body wears, what it takes, when an outfit's files are in
List body;
int captures=0,put_ons=0,made=0;
bool takes_head=true,refuses=false,unread=false;
double file_wait=0.2;
std::vector<double> asked;
List capture(Handle,bool* complete=nullptr){ ++captures; if(complete)*complete=!unread; return unread?List{}:body; }
int gt_out_find(const List& w){ for(size_t i=0;i<g_gt_outs.size();++i) if(g_gt_outs[i].want==w) return int(i); return -1; }
int gt_out_make(const List& w,std::string* why){
    ++made;
    if(refuses){ if(why)*why="a piece the game refuses now"; return -1; }
    GtOut o; o.want=w; o.look[0]=uint8_t(g_gt_outs.size()); g_gt_outs.push_back(o); asked.resize(g_gt_outs.size(),g_now); asked.back()=g_now;
    return int(g_gt_outs.size())-1;
}
int gt_fits_raw(const uint8_t* look,uint64_t,uint64_t*){ return g_now-asked[look[0]]>=file_wait?1:-1; }
struct GameRow { List pieces; bool from_game=true; };
std::map<uint32_t,GameRow> g_gt_game;
List gt_want(uint32_t,const List&){return {};}
bool apply_request(Handle,std::pair<uint64_t,uint64_t> id){
    ++put_ons;
    List w=g_gt_outs[size_t(id.first&0xff)].want;
    if(!takes_head){  // the game keeps the character's own head whatever it is given
        List own; for(auto i:w) if(story_body::place(i.h)!=story_body::head) own.push_back(i);
        for(auto i:body) if(story_body::place(i.h)==story_body::head) own.push_back(i);
        w=own;
    }
    body=w; return true;
}
""" + (fix if fix else "namespace copied_head { void tick(){} }") + r"""
void gate_queue(){
    const auto discard_pending=[&]{ g_gt_pend=-1; };
""" + section(gate, "    // An outfit requested during a cinematic fade", "    // copies of the played character: gone") + r"""
}
// ---- the replay
double comes_in=1.6;     // the owner's model is in memory this long after it is asked for
double asked_owner=-1;
void hold(){             // wd_hold_set, called by the gate's tick for the set of the played one
    if(!g_wear.face.on()) return;
    auto& o=g_wd_owner[g_wear.face.model];
    if(g_now-o.last>30) o.since=g_now,o.in=false;
    o.last=g_now;
    o.in=g_now-o.since>=comes_in;
}
void run(double seconds,const std::function<void()>& each={}){
    for(const double end=g_now+seconds;g_now<end;){
        g_now+=0.033;
        if(each) each();
        gate_queue();
        hold();
        copied_head::tick();
    }
}
Item garment1{0x01010101,1},garment2{0x01010102,2},hair{0x01010103,3};
List lucia_row(){ List v; for(const auto& p:story_body::lucia) v.push_back({p.h,p.variant}); v.push_back(garment1); v.push_back(garment2); v.push_back(hair); return v; }
List jason_row(){ List v; for(const auto& p:story_body::jason) v.push_back({p.h,p.variant}); v.push_back(garment1); v.push_back(hair); return v; }
uint32_t head_of(const List& v){ uint32_t h=0; for(auto i:v) if(story_body::place(i.h)==story_body::head) h=i.h; return h; }
Item copied{};
facecopy::Face face_of(uint64_t model){ facecopy::Face f; f.model=model; f.pieces={copied}; f.places={facecopy::P_HEAD}; f.name="Test"; return f; }
void fresh_world(uint32_t who){
    g_now+=1000; g_who_played=g_cc_who=who; g_wear.face=face_of(9000+(++g_wd_gen)); ++g_load_over_gen; actor+=8;
    g_gt_outs.clear(); asked.clear(); g_gt_pend=g_gt_cur=-1; g_wd_owner.clear();
    body=who==PERSCHAR_LUCIA?lucia_row():jason_row(); ++g_story_dresses;
    captures=put_ons=made=lines=0; takes_head=true; refuses=unread=false; resting=g_game_cut=saving=style=false; layers=fresh=adult=true;
    look_now=-1; g_cfg.copied_head=true; comes_in=1.6; g_wd_keep.st=0; g_cc.open=g_subj.on=false; file_wait=0.2;
}
bool head_on(){ return head_of(body)==copied.h && copied.h; }
bool rest_kept(const List& before){  // everything but head and face is as it was, in the same order
    auto strip=[](List v){ std::erase_if(v,[](Item i){auto p=story_body::place(i.h); return p==story_body::head||p==story_body::face;}); return v; };
    return strip(before)==strip(body);
}
int main(int argc,char**){
    loud=argc>1;
    for(auto h:zt::HEADS) if(story_body::place(h)==story_body::head && h!=0x144e6ee3u && h!=0x1ffa54dcu){ copied={h,7}; break; }
    if(!copied.h) for(auto h:zt::HEADS) if(h!=0x144e6ee3u && h!=0x1ffa54dcu){ copied={h,7}; break; }
    check("the test has a head that is nobody's of the story, in the head place",copied.h && story_body::place(copied.h)==story_body::head);
    // the log's switch: dressed at once, the head's owner in memory 1.6 s later
    fresh_world(PERSCHAR_LUCIA);
    auto before=body; run(1.0);
    check("the moment of the switch: her own head, the copied one is not in memory yet, nothing asked for",!head_on() && !put_ons && !captures);
    run(3.0);
    check("#80: the copied head is on her within 4 s of the switch",head_on());
    check("everything else she wears is as it was",rest_kept(before));
    check("one put-on is enough",put_ons==1);
    const int reads=captures; run(300);
    check("then nothing more is read or put on for five minutes",put_ons==1 && captures-reads<=1);
    // a load of a save
    ++g_load_over_gen; g_wd_owner.clear(); body=lucia_row(); ++g_story_dresses; put_ons=0; run(4);
    check("after loading a save the head comes back too",head_on() && put_ons==1);
    fresh_world(PERSCHAR_JASON); before=body; run(4);
    check("Jason's copied head comes back the same way",head_on() && rest_kept(before) && put_ons==1);
    // bed or shower: the game dresses them, the owner's hold ran out, nothing is touched until it is over
    fresh_world(PERSCHAR_LUCIA); resting=true; run(40);
    check("nothing is put on in bed or in the shower",!put_ons && !head_on());
    resting=false; run(3);
    check("the head is back within 3 s after it",head_on() && put_ons==1);
    // the game dresses her while our outfit is on its way: its clothes win, the head goes over them
    fresh_world(PERSCHAR_LUCIA); file_wait=1.0; run(2.4);
    check("(an outfit of ours is on its way)",g_gt_pend>=0 && !put_ons);
    List mission=lucia_row(); mission.push_back({0x01010109,9}); body=mission; ++g_story_dresses; run(0.2);
    check("a dress of the game drops it",g_gt_pend<0 && !put_ons && body==mission);
    run(4);
    check("the head goes on over the game's new clothes, which stay",head_on() && rest_kept(mission) && put_ons==1);
    // never an endless fight
    fresh_world(PERSCHAR_LUCIA); takes_head=false; run(1200);
    printf("a game that never takes the head: %d put-ons, %d reads in 20 minutes\n",put_ons,captures);
    check("a game that never takes the head: three put-ons, then none",put_ons==3 && captures<=8);
    fresh_world(PERSCHAR_LUCIA);
    { double next=g_now; run(600,[&]{ if(g_now>=next){ next=g_now+2.5; body=lucia_row(); ++g_story_dresses; } }); }
    printf("a game that puts her own head back every 2.5 s: %d put-ons in 10 minutes\n",put_ons);
    check("a game that puts her own head back every 2.5 s: three put-ons, then none",put_ons<=3);
    fresh_world(PERSCHAR_LUCIA);
    { double next=g_now; run(1800,[&]{ if(g_now>=next){ next=g_now+45; body=lucia_row(); ++g_story_dresses; } }); }
    check("a head lost now and then (every 45 s) comes back each time",put_ons>=38 && put_ons<=41);
    fresh_world(PERSCHAR_LUCIA); refuses=true; run(1200);
    check("a refused head: three requests at most, nothing put on",made<=3 && !put_ons && !head_on());
    fresh_world(PERSCHAR_LUCIA); unread=true; run(600);
    check("a body that cannot be read: at most six looks",captures<=6 && !put_ons);
    // every state in which nothing may be put on
    struct Case { const char* name; std::function<void()> set; };
    const std::vector<Case> cases={
        {"in a cutscene",[]{g_game_cut=true;}},{"with F5 open",[]{g_cc.open=true;}},{"with F5's copy up",[]{g_subj.on=true;}},
        {"while the game saves",[]{saving=true;}},{"while the played one is not known for sure",[]{fresh=false;}},
        {"while the wardrobe keeper has a request out",[]{g_wd_keep.st=1;}},{"while the keeper's own turn is due",[]{style=true;}},
        {"when the clothes are not the game's (the keeper's job)",[]{layers=false;}},{"with a whole look on (the face rests)",[]{look_now=3;}},
        {"when the face did not pass the adults-only check",[]{adult=false;}},{"when the set has no copied face",[]{g_wear.face={};}},
        {"when the head never comes into memory",[]{comes_in=1e9;}},{"with copied_head=0",[]{g_cfg.copied_head=false;}},
    };
    for(const auto& c:cases){
        fresh_world(PERSCHAR_LUCIA); c.set(); run(60);
        check((std::string("nothing is put on ")+c.name).c_str(),!put_ons && !made && !head_on());
    }
    fresh_world(PERSCHAR_LUCIA); g_game_cut=true; run(20); g_game_cut=false; run(3);
    check("the head goes on once the cutscene is over",head_on() && put_ons==1);
    // a body the story checks do not take is the body repair's; looked at again after it
    fresh_world(PERSCHAR_LUCIA); { List hollow; for(auto i:body) if(!story_body::place(i.h)) hollow.push_back(i); body=hollow; } run(3.2);
    check("a hollow body gets no head alone",!put_ons);
    body=lucia_row(); run(4);
    check("once the body is there, the head goes on",head_on());
    printf("%d failed\n",fails);
    return fails?1:0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    (tmp / "copied_head.cpp").write_text(code)
    subprocess.run(["clang++", "-std=c++20", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wno-everything",
                    "-I", str(SRC), str(tmp / "copied_head.cpp"), "-o", str(tmp / "copied_head")], check=True)
    r = subprocess.run([str(tmp / "copied_head")], text=True, capture_output=True, timeout=300)
    print(r.stdout[-9000:], r.stderr[-2000:], sep="")
    if r.returncode or (fix and not hooked):
        raise SystemExit("copied head: FAILED")
print("PASS: a copied head stays after a load and a switch of character")
