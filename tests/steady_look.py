"""0.42.3 (#137, stable 7): a woman's look on Jason. In 0.42.2 it came off again or never went on, and with body_swap=1 he
could not be hurt any more. The piece lists are the ones of the player's log (0.42.0, Valentina on Jason).

steady_look_head   the clean-up behind Copy face (wd_head_guard) took Jason's list for Lucia's, because the look's teeth are in
                   her list too, and put Lucia's head and eyes in: a body the checks refuse. look_head=1
steady_look_load   a save made in the look comes back with 20 pieces and no body; the look was refused over it, given up after
                   some tries, or put on only after his own body had come first. look_after_load=1
steady_look_hurt   F5 opens on the body the swap gives back; for a picture or two it still reads "cannot be hurt". hurt_back=1

Every scenario "old" is 0.42.2 again: its switch at 0."""
from _steady_fixture import cut, root, run, src

look = (src / "other_look.inc").read_text()
creator = (src / "creator.inc").read_text()
swap = (src / "bodyswap.inc").read_text()

# What the log says, all in the piece's plain state unless given
LISTS = """
constexpr uint32_t PLAIN=0x44e21c90;
// Valentina's look on Jason as he wore it (18:47:27, the played one), without the clothes that are his
const uint32_t LOOK[]={0x09b38f1f,0x1283a1ae,0x1a3985c4,0x25931df4,0x2d338191,0x32e6191c,0x367a7205,0x3abddada,0x444fd895,0x4f04ec27,
    0x53f9a174,0x58be41ae,0x639e7460,0x69967828,0x72c83830,0x806b7d17,0x8989f992,0x8ee41e40,0x917f47d3,0x999e33c4,0x9a20772d,
    0xadb206b7,0xc2e4d73b,0xcc0ba891,0xd86bd72a,0xe2cf81e3,0xe619434a,0xf4501057};
// what a load brings back of it: 20 pieces, no head, eyes, torso or legs ("Restoring own body (20 -> 39 pieces)")
const uint32_t HOLLOW[]={0xadb206b7,0x9a20772d,0x917f47d3,0x53f9a174,0x1283a1ae,0xe619434a,0xe2cf81e3,0x25931df4,0x32e6191c,
    0x367a7205,0x3abddada,0x444fd895,0x4f04ec27,0x639e7460,0x69967828,0x72c83830,0x8989f992,0x8ee41e40,0xc2e4d73b,0xd86bd72a};
// the places the game gives for the look's own pieces, which stand in no list of Modmee's
uint32_t look_place(uint32_t h){return h==0xcc0ba891?0x378ad10c:h==0x58be41ae?0xea24b45e:0;}
"""

# ---------------------------------------------------------------- (A) the head clean-up, with the real wardrobe set
f = root / "tests/garment.py"
ns = {"__file__": str(f)}
exec(f.read_text().split('\ncode+=r"""')[0], ns)
section = ns["section"]
head = ns["code"].split("int wardrobe_test()")[0]
head = head.replace("namespace zt { constexpr uint32_t CHILD_ITEMS[]={0xffffffffu}; }", '#include "zrox_tables.hpp"')
head = head.replace("std::vector<Item> wd_head_guard(const std::vector<Item>& c){return c;}", "")
head += r"""
using Row=std::vector<Item>;
constexpr uint32_t PERSCHAR_LUCIA=0xd058819f, PERSCHAR_JASON=0x072b3ff4;
template<size_t N>bool in(const uint32_t (&a)[N],uint32_t h){return std::binary_search(a,a+N,h);}
bool is_wearable(uint32_t h){return in(zt::WARDROBE,h)||in(zt::CLOTHING,h);}
uint32_t g_cc_who=0;
std::map<uint32_t,uint32_t> slots;
uint32_t look_place(uint32_t);
uint32_t wd_slot(uint32_t h){auto it=slots.find(h);return it==slots.end()?look_place(h):it->second;}
#include "story_body.inc"
int choice=-1;
int cc_look_now(){return choice;}
int cc_head_now(){return -1;}
struct {bool enabled=false,look_head=true;}g_cfg;
struct OlState{enum {Off,Find,Hold,Apply,On} st=Off;Row items;}g_ol;
Row g_src_items;
""" + section("wear_ui.inc", "template<size_t N> void wd_add_story_head", "// a piece in the places of the face worn now") + LISTS + r"""
using namespace story_body;
Row row(const uint32_t* a,size_t n){Row r;for(size_t i=0;i<n;++i)r.push_back({a[i],PLAIN});return r;}
Row jasons_own(){Row r;for(auto x:jason)r.push_back({x.h,x.variant});return r;}
Row lucias_own(){Row r;for(auto x:lucia)r.push_back({x.h,x.variant});return r;}
Row without_head(Row r){std::erase_if(r,[](Item x){return place(x.h)==story_body::head||place(x.h)==face;});return r;}
constexpr uint32_t LUCIA_HEAD=0x144e6ee3,LUCIA_EYES=0x9b098d4e,JASON_HEAD=0x1ffa54dc,JASON_EYES=0x90355d25;
WearSet jacket(uint32_t h){WearSet s;s.kinds[0]={{h,PLAIN}};return s;}
// the list the set makes for `who` over what he wears, as wd_on_main and the F5 copy ask for it
Row over(uint32_t who,const Row& worn,const WearSet& set){g_cc_who=who;return wd_merge(worn,set,false);}
int look(){
    // the look is being put on: the list is asked for before the look is on (choice -1), for him and for the F5 copy,
    // who wear different clothes
    const auto items=row(LOOK,std::size(LOOK));
    auto played=items,copy=items;
    played.push_back({0xabcd1234,PLAIN});copy.push_back({0xabcd5678,PLAIN});
    slots[0xabcd1234]=slots[0xabcd5678]=0x11110001;
    g_ol.items=items;g_ol.st=OlState::Hold;choice=-1;
    int wrong=0;
    for(const auto* worn:{&played,&copy}){
        for(const auto& set:{WearSet{},jacket(0xabcd9999)}){
            const auto want=over(PERSCHAR_JASON,*worn,set);
            const auto got=inspect(want);
            const bool ok=selected(got,want,items,true,PERSCHAR_JASON);  // what story_collection_ok asks before it goes on
            if(contains(want,LUCIA_HEAD)||contains(want,LUCIA_EYES))++wrong;
            else if(got.h.h!=0xcc0ba891||got.f.h!=0x58be41ae||!ok)return printf("the look's own head is gone\n"),1;
            else if(!set.empty()&&!contains(want,0xabcd9999))return printf("the chosen jacket is missing\n"),1;
        }
    }
    if(wrong)return printf("Jason in Valentina's look: in %d of 4 lists he gets Lucia's head and eyes, which the body checks refuse\n",wrong),1;
    return 0;
}
int settled(){
    // the look is worn, nothing is chosen in the wardrobe: nothing is to be done, so nobody asks for a new list
    const auto worn=row(LOOK,std::size(LOOK));
    g_ol.items=worn;g_cc_who=PERSCHAR_JASON;
    for(auto st:{OlState::Off,OlState::Hold}){
        g_ol.st=st;
        if(!wd_satisfied(worn,{},false))return printf("a look that is on counts as not finished: its head is to be Lucia's\n"),1;
    }
    return 0;
}
int man_on_lucia(){
    // the same the other way round: Billy's teeth are Jason's
    const uint32_t billy[]={0xe8f3995d,0xf8185625,0x6219b6a2,0xd2d31d4a,0x9bb292b4};
    const auto items=row(billy,5);
    g_src_items=items;g_cfg.enabled=false;choice=-1;
    const auto want=over(PERSCHAR_LUCIA,items,jacket(0xabcd9999));
    if(contains(want,JASON_HEAD)||contains(want,JASON_EYES))return printf("Lucia in Billy's look gets Jason's head and eyes\n"),1;
    return selected(inspect(want),want,items,true,PERSCHAR_LUCIA)?0:(printf("Billy's look is not whole\n"),1);
}
int leftover(){
    // what the clean-up is for: a copied face taken off left its head behind on a body of the lead's own
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        auto worn=without_head(who==PERSCHAR_LUCIA?lucias_own():jasons_own());
        for(bool other:{false,true}){
            auto in=worn;
            if(other)in.push_back({0xda41b1ae,PLAIN});  // Mandy's head
            g_cc_who=who;
            if(wd_satisfied(in,{},false))return printf("a %s stays\n",other?"left-over head":"missing head"),1;
            if(!own(who,inspect(over(who,in,jacket(0xabcd9999)))))return printf("the lead's own head does not come back\n"),1;
        }
        g_cc_who=who;
        if(!wd_satisfied(who==PERSCHAR_LUCIA?lucias_own():jasons_own(),{},false))return printf("an own body is not left alone\n"),1;
    }
    return 0;
}
int before(){
    g_cfg.look_head=false;
    const auto items=row(LOOK,std::size(LOOK));
    g_ol.items=items;g_ol.st=OlState::Hold;
    const auto want=over(PERSCHAR_JASON,items,jacket(0xabcd9999));
    return contains(want,LUCIA_HEAD)&&contains(want,LUCIA_EYES)&&!contains(want,0xcc0ba891)?0:(printf("the switch does not bring 0.42.2 back\n"),1);
}
int main(int argc,char** argv){
    const std::string s=argc>1?argv[1]:"";
    return s=="look"?look():s=="settled"?settled():s=="man_on_lucia"?man_on_lucia():s=="leftover"?leftover():s=="old"?before():2;
}
"""

# ---------------------------------------------------------------- (B) the look over what a load brought back
f = root / "tests/jason_wardrobe.py"
body = f.read_text()
ns = {"__file__": str(f), "__name__": "part"}
exec(body[:body.index("with tempfile.TemporaryDirectory()")], ns)
load = ns["code"].split("using namespace story_body;\nconst List donor")[0]
hold = cut(look, "    case OlState::Hold: {", "    case OlState::Apply:")
load = load.replace("custom_looks=true", "custom_looks=true, look_after_load=true", 1)
load = load.replace("uint32_t wd_slot(uint32_t) { return 0; }", "uint32_t look_place(uint32_t);\nuint32_t wd_slot(uint32_t h) { return look_place(h); }", 1)
assert "return look_place(h)" in load
load += LISTS + r"""
using namespace story_body;
std::string failed;
int failures,inserted;
void ol_fail(const std::string& why){failed=why;++failures;g_ol.st=OlState::Off;}
bool request_loaded(std::pair<uint64_t,uint64_t>){return true;}
void wd_extra_refused(uint32_t){}
void ol_drop(uint32_t& c){c=0;}
int insert_items(uint32_t,const List& want,int* bad,std::string*,std::vector<uint32_t>*){*bad=0;++inserted;requested=want;return 0;}
bool internal_request(uint32_t){return true;}
std::pair<uint64_t,uint64_t> coll_request_id(uint32_t){return {7,7};}
List g_ol_base_own;
uintptr_t player_ptr(){return 123;}
void hold(){
    const auto owner=[]{return OlState::Owner{player_ptr(),g_load_over_gen,g_ol.who,g_wd_gen,g_subj.on,0.0};};
    auto& o=g_ol;const double keep=o.at;(void)keep;
    switch(o.st){
""" + hold + r"""
    default:assert(false);
    }
}
List row(const uint32_t* a,size_t n){List r;for(size_t i=0;i<n;++i)r.push_back({a[i],PLAIN});return r;}
List his_own(){List r;for(auto p:jason)r.push_back({p.h,p.variant});return r;}
List hers(){List r;for(auto p:lucia)r.push_back({p.h,p.variant});return r;}
List without_body(List r){std::erase_if(r,[](Item i){return essential(place(i.h));});return r;}
void start(const List& on){
    g_who_played=g_cc_who=PERSCHAR_JASON;model=CC_DOLL_JASON;g_now+=100;++g_load_over_gen;
    g_ol={};g_ol.who=PERSCHAR_JASON;g_ol.items=row(LOOK,std::size(LOOK));g_ol.model=0x93c2cf3838498dd7ull;
    g_ol.own=g_ol_base_own=his_own();g_ol.was_on=true;g_ol.cached=true;g_ol.hold=3;g_ol.st=OlState::Hold;
    // the look was put on before the load: that proof belongs to the time before it
    g_ol.played={real_player_ptr(),g_load_over_gen-1,g_ol.items};
    g_subj.on=false;worn=on;failed.clear();failures=inserted=0;requested.clear();
}
bool goes_on(){
    if(g_ol.st!=OlState::Apply||failures)return false;
    // the list asked for is the whole look, and the last check before it goes on takes it
    const auto got=inspect(requested);
    return got.h.h==0xcc0ba891&&got.f.h==0x58be41ae&&got.u.h==0x806b7d17&&got.l.h==0x2d338191&&story_collection_ok(me,2);
}
int hollow(){
    for(bool put_on_before:{true,false}){  // put on again by itself, or chosen anew in F5 after it was given up
        start(row(HOLLOW,std::size(HOLLOW)));
        {const auto on=inspect(worn);assert(worn.size()==20&&!on.h.h&&!on.f.h&&!on.u.h&&!on.l.h&&on.mixed(PERSCHAR_JASON));}
        g_ol.was_on=put_on_before;if(!put_on_before)g_ol.own.clear();
        hold();
        if(!goes_on())return printf("after a load Jason has no head, torso or legs, and the look is refused over it: %s\n",failed.c_str()),1;
        if(!own(PERSCHAR_JASON,inspect(g_ol.own)))return printf("his own body is not kept for the way back\n"),1;
    }
    return 0;
}
int with_own_body(){  // Modmee gave him his own body meanwhile, the look's teeth are still on him: the look goes on too
    auto on=his_own();
    for(uint32_t h:{0xadb206b7u,0x9a20772du})on.push_back({h,PLAIN});
    start(on);hold();
    return goes_on()?0:(printf("his own body with the look's teeth: refused: %s\n",failed.c_str()),1);
}
int half_lucia(){
    // the game is changing the character: what is read is Lucia, whole or without her body. Never dressed over, never learned
    for(const auto& on:{hers(),without_body(hers())}){
        start(on);hold();
        if(g_ol.st!=OlState::Off||inserted||failed.find("doesn't match the active character")==std::string::npos)
            return printf("a look goes on over Lucia\n"),1;
    }
    // ... and with the look's head on, one piece of Lucia's that the look does not have
    auto on=row(LOOK,std::size(LOOK));on.push_back({0x343c3d48,PLAIN});
    start(on);hold();
    if(g_ol.st!=OlState::Off||inserted)return printf("a stranger's piece of Lucia's is taken for the look's\n"),1;
    // ... and the look's teeth under a third person's head (Billy's): a body in the middle of a change, too
    on=row(HOLLOW,std::size(HOLLOW));on.push_back({zt::HEADS[7],PLAIN});
    assert(inspect(on).h.h==zt::HEADS[7]&&inspect(on).mixed(PERSCHAR_JASON));
    start(on);hold();
    return g_ol.st==OlState::Off&&!inserted?0:(printf("a third person's head is taken for the look's\n"),1);
}
int before(){
    g_cfg.look_after_load=false;
    start(row(HOLLOW,std::size(HOLLOW)));hold();
    return g_ol.st==OlState::Off&&failures==1&&!inserted?0:(printf("the switch does not bring 0.42.2 back\n"),1);
}
int main(int argc,char** argv){
    const std::string s=argc>1?argv[1]:"";
    return s=="hollow"?hollow():s=="with_own_body"?with_own_body():s=="half_lucia"?half_lucia():s=="old"?before():2;
}
"""

# ---------------------------------------------------------------- (C) can be hurt again after a swap that ended for F5
guard = cut(creator, "constexpr uint64_t CCG_SET_EVERYONE_IGNORE_PLAYER", '// #15 (issue "Disable controller input')
hurt = r"""
#include <algorithm>
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
namespace vise{struct NativeHandle{unsigned long long lo=0,hi=0;bool valid()const{return lo;}};struct Vec3{float x=0,y=0,z=0;};}
using H=vise::NativeHandle;
struct SpawnTask{};
double g_now=100;
bool g_bs_on=false;
struct{bool hurt_back=true;}g_cfg;
std::string said;
void logf(const char* f,...){char b[400];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);said+=b;said+='\n';}
// The game: whether a body can be hurt is a value of its own that a script sets; while the game itself still holds the body
// (it was not the played one until now) the answer is 0, whatever was set.
struct Body{H h;int can=1;double held=-1;bool frozen=false,solid=true;}jason{{11,1}},lucia{{12,1}};
Body& body(H h){return h.lo==jason.h.lo?jason:lucia;}
H me=jason.h;
H real_player_ped(){return me;}
bool exists(H h){return h.valid();}
bool bs_same(H a,H b){return a.valid()&&b.valid()&&a.lo==b.lo&&a.hi==b.hi;}
namespace nat{constexpr uint64_t SET_ENTITY_INVINCIBLE=1,FREEZE_ENTITY_POSITION=2;}
namespace bsn{constexpr uint64_t GET_ENTITY_CAN_BE_DAMAGED=3,SET_ENTITY_CAN_BE_DAMAGED=4;}
int bs_q(uint64_t,H h){const Body& b=body(h);return g_now<b.held?0:b.can;}
void ent_call(uint64_t n,H h,int v){
    Body& b=body(h);
    if(n==nat::SET_ENTITY_INVINCIBLE&&v)b.can=0;
    if(n==bsn::SET_ENTITY_CAN_BE_DAMAGED)b.can=v,b.held=-1;
    if(n==nat::FREEZE_ENTITY_POSITION)b.frozen=v;
}
constexpr uint8_t BS_LIST_COLLISION=1u<<2;
void bs_col(H h,bool on){body(h).solid=on;}
void bs_vis(H,bool){}
int bs_untake(H,uint32_t,uint8_t){return 0;}
uint32_t cur_script_key(){return 7;}
const char* bs_name(uint32_t){return "Jason";}
int bs_hurt_get(H h);
void bs_hurt_put(H h,int could);
""" + guard + cut(swap, "struct BodySwap {", "\n} g_bs;") + "\n} g_bs;\n" + cut(swap, "int bs_hurt_get(vise::NativeHandle h) {", "// While the story body is not played") \
    + cut(swap, "void bs_story_normal(const char* why", "// Our body: deleted in its own script") + r"""
// the swap holds his body (hurt=0), plays another one, and gives his back; the game's own hold on it ends two pictures later
void swapped(double back_at){
    g_bs=BodySwap{};g_bs.story=jason.h;g_bs.who=1;g_bs.could_hurt=bs_hurt_get(jason.h);g_bs.touched=g_bs.hidden=true;g_bs.hide_key=7;
    ent_call(nat::SET_ENTITY_INVINCIBLE,jason.h,1);
    g_now=back_at;
    bs_story_normal("the editor");
    jason.held=g_now+0.034;
}
int editor(){
    swapped(150);g_now+=0.016;  // the editor was asked for: it opens in the next picture
    cc_guard(true);
    if(bs_hurt_get(jason.h))return printf("he can be hurt while F5 is open\n"),1;
    g_now+=7;cc_guard(false);
    if(!bs_hurt_get(jason.h))return printf("body swap, F5 opened and closed: Jason cannot be hurt any more, until the game is started again\n"),1;
    // and once more, as in the log: the next swap reads what he had
    swapped(170);g_now+=0.016;cc_guard(true);g_now+=3;cc_guard(false);
    return bs_hurt_get(jason.h)?0:(printf("the second time it stays at 0\n"),1);
}
int unhurtable(){
    // he could not be hurt before the swap (a mission, another mod): that is his, and stays
    jason.can=0;swapped(150);g_now+=0.016;cc_guard(true);g_now+=5;cc_guard(false);
    if(bs_hurt_get(jason.h))return printf("he can be hurt although he could not before\n"),1;
    // F5 long after a swap: somebody else has made him unhurtable since
    jason.can=1;swapped(200);g_now+=20;jason.held=-1;jason.can=0;cc_guard(true);g_now+=5;cc_guard(false);
    if(bs_hurt_get(jason.h))return printf("an old swap decides over what holds now\n"),1;
    // another body than the one given back
    jason.can=1;swapped(300);g_now+=0.016;me=lucia.h;lucia.can=0;cc_guard(true);g_now+=5;cc_guard(false);
    return bs_hurt_get(lucia.h)?(printf("the swap of one body decides over the other\n"),1):0;
}
int plain(){  // no swap at all
    cc_guard(true);if(bs_hurt_get(jason.h))return 1;
    cc_guard(false);if(!bs_hurt_get(jason.h))return printf("F5 without a swap: he stays unhurtable\n"),1;
    return said.find("body swap that ended")==std::string::npos?0:1;
}
int before(){
    g_cfg.hurt_back=false;
    swapped(150);g_now+=0.016;cc_guard(true);g_now+=7;cc_guard(false);
    return bs_hurt_get(jason.h)?(printf("the switch does not bring 0.42.2 back\n"),1):0;
}
int main(int argc,char** argv){
    const std::string s=argc>1?argv[1]:"";
    return s=="editor"?editor():s=="unhurtable"?unhurtable():s=="plain"?plain():s=="old"?before():2;
}
"""

raise SystemExit(run({
    "steady_look_head": (head, [("look",), ("settled",), ("man_on_lucia",), ("leftover",), ("old",)]),
    "steady_look_load": (load, [("hollow",), ("with_own_body",), ("half_lucia",), ("old",)]),
    "steady_look_hurt": (hurt, [("editor",), ("unhurtable",), ("plain",), ("old",)]),
}, ("-fms-extensions",)))
