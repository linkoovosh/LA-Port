"""People of the world with a change (F5, Any person, Apply to all), in a scene, over many of them, and their face (#118).

From 0.39.0-rc.3 to 0.41.2 the dress gate and the world tick both stopped while a cutscene ran: at its start the game's
own dress put their own head, hair and clothes back, and a change that was a wardrobe set or a look not split yet was
put back at most six times in the person's whole life. What the game refuses in a scene must not use up the tries of the
time after it. The production gate function, the outfit they get, what of it goes
on in a scene and the decision of the tick run here against a stand-in game.

"If you change the facial hair on male npcs the face often goes invisible entirely with only the eyes and hair showing":
with a wardrobe set alone the list put on them was what they wore at that moment plus the set. Read without a head, that
was the list from then on, and nothing looked at the head again. The list of the tick, the decision and what is kept in
memory for them run here too.
"""
from pathlib import Path
import subprocess,sys,tempfile
here=Path(__file__).resolve().parent
root=Path(sys.argv[1]).resolve() if len(sys.argv)>1 else here.parent
src=root/'source/src'
f=root/'tests/garment.py'
ns={'__file__':str(f)}
exec(f.read_text().split('\ncode+=r"""')[0],ns)
section=ns['section']
gate,creator=((src/n).read_text() for n in ('dressgate.inc','creator.inc'))
fails=[]
def check(name,ok):
    if not ok: fails.append(name)
check('the tick asks pg_off','const bool off = pg_off(e, sn, worn);' in creator)
check('the tick runs in a scene, with the part that belongs to the body',
      'if ((scene && !g_cfg.npc_scenes) || g_load_now || g_load_screen || story_saving()) return;' in creator and
      'const NpcEdit& e = scene ? part : saved;' in creator)
check('a scene counts its own tries, before the tick can leave',creator.count('    pg_scene_turn(scene);\n    if ((scene && !g_cfg.npc_scenes)')==1)
check('nobody gets their own outfit back over a costume','if (!g_npc_restore.empty() && !scene)' in creator)
check('an outfit still loading may go on in a scene',
      'if ((g_game_cut && !g_cfg.npc_scenes) || g_load_now || g_bs_on || story_saving() || *gt_person_why_not() ||' in gate)
check('the tick puts the completed list on','const auto want = pg_list(e, sn, worn);' in creator)
check('the tick keeps their own outfit in memory','pg_hold_own(e, sn, own_held);' in creator)
check('their own face is read before anything of ours is on','sn.face = pg_face(worn), sn.kit = equipped_outfit(h);' in creator)
if 'pg_scene_part' not in creator or 'bool pg_off(' not in creator:
    print('FAIL: a scene leaves changed people as the game has them, and their tries never start anew (0.41.2)')
    sys.exit(1)
if 'void pg_scene_turn(' not in creator:
    print('FAIL: a beard the game refuses in a scene does not come back after it: its tries are used up')
    sys.exit(1)
code=ns['code'].split('int wardrobe_test()')[0]
code=code.replace('namespace zt { constexpr uint32_t CHILD_ITEMS[]={0xffffffffu}; }','#include "zrox_tables.hpp"')
code=code.replace('std::vector<Item> wd_head_guard(const std::vector<Item>& c){return c;}','')
code+=r'''
#include <atomic>
#include <unordered_set>
#include <set>
using Row=std::vector<Item>;
constexpr uint32_t PERSCHAR_LUCIA=0xd058819f, PERSCHAR_JASON=0x072b3ff4;
template<size_t N>bool in(const uint32_t (&a)[N],uint32_t h){return std::binary_search(a,a+N,h);}
bool is_wearable(uint32_t h){return in(zt::WARDROBE,h)||in(zt::CLOTHING,h);}
std::map<uint32_t,uint32_t> slots;
uint32_t wd_slot(uint32_t h){auto it=slots.find(h);return it==slots.end()?0:it->second;}
#include "story_body.inc"
int cc_look_now(){return -1;}
int cc_head_now(){return -1;}
struct {bool enabled=false,npc_scenes=true,npc_own_face=true,look_head=true;}g_cfg;
uint32_t g_cc_who=0;  // whose set it is
std::vector<std::pair<uint64_t,uint32_t>> kept;
std::set<std::pair<uint64_t,uint32_t>> g_holds;  // what is kept in memory, for 30 s after the last use
bool hold_known(uint64_t m,uint32_t kit){return g_holds.count({m,kit})!=0;}
int hold_outfit(uint64_t m,uint32_t kit=0){kept.push_back({m,kit});g_holds.insert({m,kit});return 2;}
struct OlState{enum {Off,On} st=Off;Row items;}g_ol;
Row g_src_items;
struct NpcEdit{std::string variant;Row variant_outfit;uint64_t model=0,look=0;uint32_t gen=0;Row look_items,look_id;WearSet wear;};
std::map<uint32_t,uint8_t> classes;            // 1 clothes, 2 the body's own
uint8_t pg_cls(uint32_t h){auto it=classes.find(h);return it==classes.end()?0:it->second;}
std::unordered_set<uint32_t> g_stuck;
namespace variants{struct Look{static bool same_items(const Row& a,const Row& b){return wd_same(a,b);}};}
bool converged(const Row& now,const Row& want){return wd_same(now,want);}
struct PendingOutfit{};struct CtlHold{};
'''+section('wear_ui.inc','template<size_t N> void wd_add_story_head','// a piece in the places of the face worn now')+section(
    'creator.inc','std::vector<Item> pg_want(','// The people of the world with a change')+section(
    'creator.inc','struct PgSeen {','// The models with a look or a wardrobe set')+section(
    'creator.inc','std::vector<Item> pg_face(',"// A person saved in somebody's look")+r'''
// ---- what the gate's function asks of the rest of the mod ----
namespace vise{struct NativeHandle{uint64_t lo=0,hi=0;bool valid()const{return lo!=0;}};}
struct GtRegs{uint64_t r9=0,r8=0,rdx=0,rcx=0;};
constexpr uint32_t GT_MAX=96;
bool g_game_cut=false,g_load_now=false,g_bs_on=false;
bool story_saving(){return false;}
const char* gt_person_why_not(){return "";}
bool gt_ped_live(uintptr_t){return true;}
bool gt_copy_skip(uintptr_t){return false;}
uintptr_t real_player_ptr(){return 1;}
bool model_child(uint64_t){return false;}
constexpr uint64_t MODEL=0x9000;
template<class T>bool rd(uintptr_t a,T& out){out=T(a==0x5020?0x20000:a==0x20060?MODEL:0);return true;}
vise::NativeHandle entity_guid(uintptr_t p){return {p,7};}
struct Events{uint64_t n=0;uint64_t last(uintptr_t)const{return n;}}g_person_dresses;
std::vector<NpcEdit> g_npc_edits;
Row callback;
bool gt_read_raw(const uint8_t*,Item* to,uint32_t* n){*n=uint32_t(callback.size());std::copy(callback.begin(),callback.end(),to);return true;}
int g_gt_done=0,g_gt_left=0,g_gt_failed=0;
uint32_t g_load_over_gen=1;
void gt_say(const char*,...){}
std::string gt_diff(const Row&,const Row&){return {};}
std::string gt_hex(const uint8_t*,int){return {};}
struct GtOut{uint8_t look[16]={};Row want;double used=0;};
std::vector<GtOut> g_gt_outs;
int gt_out_find(const Row& w){for(size_t i=0;i<g_gt_outs.size();++i)if(g_gt_outs[i].want==w)return int(i);return -1;}
int gt_out_make(const Row& w,std::string*){GtOut o;o.want=w;o.look[0]=uint8_t(100+g_gt_outs.size());g_gt_outs.push_back(o);return int(g_gt_outs.size())-1;}
int fit=1;
int gt_fits_raw(const uint8_t*,uint64_t,uint64_t*){return fit;}
void gt_hand(GtRegs* r,uint8_t* l){r->rdx=reinterpret_cast<uint64_t>(l);}
'''+section('dressgate.inc','struct GtRepeat {','std::vector<Item> g_gt_test_last;')+section(
    'dressgate.inc','struct GtPerson {','OtherDresses g_person_dresses;')+r'''
GtPerson* gt_person_of(uintptr_t ped,uint64_t lo,uint64_t,bool){
    for(auto& x:g_gt_people)if(x.ptr==ped)return &x;
    g_gt_people.push_back({});g_gt_people.back().ptr=ped;g_gt_people.back().lo=lo;return &g_gt_people.back();
}
'''+section('dressgate.inc','void gt_person_body(GtRegs* r','void gt_person_body_safe(')+r'''
// ---- the test ----
int failures=0,done=0;
void check(const char* what,bool ok){++done;if(!ok){++failures;printf("FAIL %s\n",what);}}
Item piece(int kind,int sex,int nth=0){
    for(const auto& q:wd::PIECES)if(q.cat==kind && wd_fits(q,sex) && !in(zt::CHILD_ITEMS,q.h) && nth--==0)return wd_arg_item(int(&q-wd::PIECES));
    assert(false);return {};
}
Row worn;                 // what the person shows
constexpr uintptr_t PED=0x5000;
// The game dresses the person in an outfit of its own.
void game_dresses(const Row& own){
    uint8_t look[16]={1,2,3};GtRegs r;r.rcx=PED;r.rdx=reinterpret_cast<uint64_t>(look);
    callback=own;++g_person_dresses.n;
    gt_person_body(&r,look,0,0,PED,g_person_dresses.n);
    worn=own;
    for(const auto& o:g_gt_outs)if(reinterpret_cast<uint64_t>(o.look)==r.rdx)worn=o.want;
}
bool same(const Row& a,const Row& b){return wd_same(a,b);}
int main(){
    // A person as the game has them: head, hair, body (2) and clothes (1); the chosen person's look the same way.
    const Item head{0x51000001,WD_BASE},face{0x51000002,WD_BASE},upper{0x51000003,WD_BASE},lower{0x51000004,WD_BASE},hair{0x51000005,WD_BASE};
    const Item h2{0x52000001,WD_BASE},f2{0x52000002,WD_BASE},u2{0x52000003,WD_BASE},l2{0x52000004,WD_BASE},hair2{0x52000005,WD_BASE},dress2{0x52000006,WD_BASE};
    const Item shirt{0x53000001,WD_BASE},trousers{0x53000002,WD_BASE},uniform{0x54000001,WD_BASE},boots{0x54000002,WD_BASE};
    using namespace story_body;
    for(Item i:{head,h2})slots[i.h]=story_body::head;
    for(Item i:{face,f2})slots[i.h]=story_body::face;
    for(Item i:{upper,u2})slots[i.h]=story_body::upper;
    for(Item i:{lower,l2})slots[i.h]=story_body::lower;
    for(Item i:{hair,hair2})slots[i.h]=0x777;
    for(Item i:{head,face,upper,lower,hair,h2,f2,u2,l2,hair2})classes[i.h]=2;
    for(Item i:{shirt,trousers,uniform,boots,dress2})classes[i.h]=1;
    const Row street{head,face,upper,lower,hair,shirt,trousers},costume{head,face,upper,lower,hair,uniform,boots};
    const Row look{h2,f2,u2,l2,hair2,dress2},look_id{h2,f2,u2,l2,hair2};
    const Item beard=piece(33,2),jacket=piece(0,2);
    auto begin=[&](NpcEdit e){
        e.model=MODEL;e.gen=1;g_npc_edits={e};g_gt_people.clear();g_gt_outs.clear();g_gt_outs.reserve(64);g_gt_rep.clear();
        g_pg_seen.clear();auto& s=g_pg_seen[PED];s.lo=PED;s.hi=7;s.ok=1;s.look=e.look;s.gen=1;
        g_game_cut=false;g_cfg.npc_scenes=true;fit=1;g_now+=100;
    };
    auto plus=[](Row a,std::initializer_list<Item> b){a.insert(a.end(),b);return a;};
    NpcEdit chosen;chosen.look=5;chosen.look_items=look;chosen.look_id=look_id;

    begin(chosen);game_dresses(street);
    check("in the open: the chosen person in the game's clothes",same(worn,plus(look_id,{shirt,trousers})));
    g_game_cut=true;g_now+=20;game_dresses(costume);
    check("a scene: the chosen person in the scene's costume",same(worn,plus(look_id,{uniform,boots})));
    g_game_cut=false;g_now+=20;game_dresses(street);
    check("after the scene: the chosen person in the game's clothes",same(worn,plus(look_id,{shirt,trousers})));
    g_cfg.npc_scenes=false;g_game_cut=true;g_now+=20;game_dresses(costume);
    check("npc_scenes=0: themselves in a scene, as 0.41.2",same(worn,costume));

    begin(chosen);game_dresses(street);g_game_cut=true;fit=-1;g_now+=20;
    {   // the new outfit is not in memory yet: ours on them now stays (gt_fits_raw is asked per outfit)
        const int before=g_gt_people.at(0).cur;assert(before>=0);
        game_dresses(costume);
        check("a scene whose files are still loading: ours waits for them",g_gt_people.at(0).pend>=0 && g_gt_outs.at(size_t(g_gt_people.at(0).pend)).want==plus(look_id,{uniform,boots}));
    }

    NpcEdit set;set.wear.kinds[33]={beard};set.wear.kinds[0]={jacket};
    const Row both=wd_merge(street,set.wear,false,false);
    assert(contains(both,beard.h)&&contains(both,jacket.h));
    begin(set);game_dresses(street);
    check("in the open: every pick of theirs",same(worn,both));
    g_game_cut=true;g_now+=20;game_dresses(costume);
    check("a scene: the beard stays, the picked jacket does not cover the costume",
          contains(worn,beard.h) && !contains(worn,jacket.h) && contains(worn,uniform.h) && contains(worn,boots.h) && contains(worn,head.h));
    {   NpcEdit clothes;clothes.wear.kinds[0]={jacket};
        begin(clothes);g_game_cut=true;game_dresses(costume);
        check("a scene: picks of clothes alone leave the costume as it is",same(worn,costume));}
    {   NpcEdit whole=chosen;whole.look_id.clear();   // not told apart from its clothes yet
        begin(whole);g_game_cut=true;game_dresses(costume);
        check("a scene: a look not split yet never replaces the costume",same(worn,costume));}
    {   NpcEdit v=chosen;v.variant="x";v.variant_outfit=look;
        const NpcEdit p=pg_scene_part(v);
        check("a scene: a captured outfit gives its body only",p.variant.empty() && p.look_id==look_id && v.variant=="x");}
    {   begin(chosen);g_pg_seen[PED].ok=-1;g_game_cut=true;game_dresses(costume);
        check("refused by the adults-only check: never dressed, in a scene too",same(worn,costume));
        begin(chosen);g_pg_seen[PED].ok=0;g_pg_missed=0;g_game_cut=true;game_dresses(costume);
        check("not checked yet: left to the tick, in a scene too",same(worn,costume) && g_pg_missed.load()==PED);}

    // The tick: put on again after each of 40 scenes that dress them anew. Until 0.41.2 it stopped after six.
    for(int which:{0,1}){
        NpcEdit e=which?chosen:set;if(which)e.look_id.clear();
        PgSeen sn;int put=0;
        for(int scene=0;scene<40;++scene){
            Row now=street;
            for(int t=0;t<5;++t)if(pg_off(e,sn,now)){++sn.tries;++put;now=pg_want(e,now,nullptr);}
        }
        check(which?"40 scenes: a whole look comes back after each":"40 scenes: a wardrobe set comes back after each",put==40);
        printf("%s: %d of 40\n",which?"whole look":"wardrobe set",put);
        PgSeen bad;int tries=0;   // a change the game never lets show is not asked for for ever
        for(int t=0;t<500;++t)if(pg_off(e,bad,street)){++bad.tries;++tries;}
        check("a change that never shows: six tries",tries==6);
    }
    {   // The game refuses the beard under a scene's mask. After the scene it goes on again, at once.
        begin(set);PgSeen& sn=g_pg_seen[PED];const Row masked=costume;
        auto tick=[&](const NpcEdit& e,const Row& now){  // the tick's own counting (npc_world_tick)
            if(g_now<sn.quiet_until || !pg_off(e,sn,now))return false;
            if(sn.redo.size()>=4){sn.quiet_until=g_now+60;sn.redo.clear();return false;}
            ++sn.tries;sn.redo.push_back(g_now);return true;
        };
        for(int visit=0;visit<3;++visit){
            pg_scene_turn(true);const NpcEdit part=pg_scene_part(set);int tries=0;
            for(int t=0;t<200;++t,g_now+=1)tries+=tick(part,masked);
            check("a beard refused in a scene: six tries there",tries==6);
            pg_scene_turn(false);
            check("after the scene the whole change goes on at once",tick(set,street) && sn.tries==1);
            check("and is on",!tick(set,both) && sn.tries==0);
        }
        // what the open world has used up stays used up: a scene is no reason to ask for ever
        for(int t=0;t<300;++t,g_now+=1)tick(set,street);
        const int used=sn.tries;check("a set that never shows in the open: six tries",used==6);
        pg_scene_turn(true);check("the scene starts its own count",sn.tries==0);
        PgSeen& extra=g_pg_seen[PED+1];extra.tries=3;extra.quiet_until=g_now+50;   // somebody the scene brought in
        pg_scene_turn(false);check("and gives the open one back",sn.tries==used && !tick(set,street));
        check("somebody new in the scene starts anew after it",g_pg_seen[PED+1].tries==0 && g_pg_seen[PED+1].quiet_until==0);
        g_now+=1000;
    }
    {   Item listed{0,WD_BASE};   // the game hides one listed mesh of the look
        for(uint32_t h:zt::HEADS)if(!in(zt::CHILD_ITEMS,h) && h!=0x144e6ee3 && h!=0x1ffa54dc){listed.h=h;break;}
        classes[listed.h]=2;slots[listed.h]=story_body::head;
        NpcEdit e=chosen;e.look_id={listed,f2,u2,l2,hair2};e.look_items=plus(e.look_id,{dress2});
        PgSeen sn;int tries=0;const Row headless{f2,u2,l2,hair2,shirt,trousers};
        for(int t=0;t<500;++t)if(pg_off(e,sn,headless)){++sn.tries;++tries;}
        check("a look with a mesh the game leaves out: three tries, not for ever",tries==3);
        check("the look on them: nothing to do and the count starts anew",!pg_off(e,sn,plus(e.look_id,{shirt,trousers})) && sn.tries==0);
        check("the game put their own head and body back: at once",pg_off(e,sn,street));}
    // ---- their own face (#118) ----
    {   NpcEdit just;just.wear.kinds[33]={beard};
        const Row headless{face,upper,lower,hair,shirt,trousers};
        auto has=[](const Row& r,Item i){return contains(r,i.h);};
        // The gate knows the game's own list for them. Then a read without the head: the list that goes on has it.
        begin(just);game_dresses(street);
        PgSeen& sn=g_pg_seen[PED];
        check("the game's own head and eyes are remembered",sn.face==Row({head,face}));
        const Row list=pg_list(g_npc_edits[0],sn,headless);
        check("a read without the head: the list put on has it, and the beard",has(list,head) && has(list,beard) && has(list,face) && has(list,shirt));
        check("a whole read: the list is what it was before",same(pg_list(g_npc_edits[0],sn,street),pg_want(g_npc_edits[0],street,nullptr)));
        Row blind=street;std::erase_if(blind,[&](Item i){return i.h==face.h;});
        check("a read without the eyes: the list put on has them",has(pg_list(g_npc_edits[0],sn,blind),face));
        // Headless with the beard on (what 0.41.2 left there for good): put back.
        auto tick=[&](PgSeen& s,Row& now,bool shows){   // one look of the tick at them: is it worth a try, and what goes on
            if(!pg_off(g_npc_edits[0],s,now))return 0;
            ++s.tries;s.face_tries+=!pg_face_lost(g_npc_edits[0],s,now).empty();
            if(shows)now=pg_list(g_npc_edits[0],s,now);
            return 1;
        };
        const Row gone=[&]{Row r=headless;r.push_back(beard);return r;}();
        Row now=gone;int put=0;
        for(int t=0;t<50;++t)put+=tick(sn,now,true);
        check("a face that went is put back, once",put==1 && has(now,head) && has(now,beard) && sn.tries==0 && sn.face_tries==0);
        // A head the game never shows (a helmet over it): two tries, not for ever, and none of those the beard has.
        put=0;now=gone;for(int t=0;t<500;++t)put+=tick(sn,now,false);
        check("a head the game never shows: two tries",put==2 && sn.tries==0);
        now=headless;put=0;for(int t=0;t<500;++t)put+=tick(sn,now,false);
        check("... and the beard still has its own six",put==6);
        PgSeen after;after.face=sn.face;put=0;   // the head stays hidden from the first moment on, the beard is put back each time
        for(int scene=0;scene<40;++scene){now=headless;for(int t=0;t<5;++t){put+=tick(after,now,true);std::erase_if(now,[&](Item i){return i.h==head.h;});}}
        check("... and comes back after every one of 40 scenes",has(now,beard) && put>=40 && put<=42);
        // The game changes them into an outfit with another head (street models have several): that one from now on.
        Row other=street;other[0]=h2;g_now+=20;game_dresses(other);
        const Row second=pg_list(g_npc_edits[0],sn,headless);
        check("another head from the game: that one is completed, never the old one beside it",has(second,h2) && !has(second,head));
        check("another head in the read: stays alone",!has(pg_list(g_npc_edits[0],sn,other),head));
        // An outfit of the game's without a head (all of the face under a mask): nothing is added.
        g_now+=20;game_dresses(headless);
        check("an outfit the game makes without a head: none is added",sn.face==Row({face}) && !has(pg_list(g_npc_edits[0],sn,headless),head) && !pg_off(g_npc_edits[0],sn,gone));
        // Somebody's whole look brings its own head.
        begin(chosen);game_dresses(street);
        check("a look: its own rule as before",pg_face_lost(g_npc_edits[0],g_pg_seen[PED],headless).empty());
        // The switch.
        begin(just);game_dresses(street);g_cfg.npc_own_face=false;
        PgSeen& off=g_pg_seen[PED];
        check("npc_own_face=0: as 0.41.2",same(pg_list(g_npc_edits[0],off,headless),pg_want(g_npc_edits[0],headless,nullptr)) && !pg_off(g_npc_edits[0],off,gone));
        // What is kept in memory for them.
        std::vector<std::pair<uint64_t,uint32_t>> held;
        off.kit=11;kept.clear();pg_hold_own(g_npc_edits[0],off,held);
        check("npc_own_face=0: nothing is kept",kept.empty());
        g_cfg.npc_own_face=true;
        for(int people=0;people<40;++people){PgSeen one=off;one.kit=uint32_t(100+people%12);pg_hold_own(g_npc_edits[0],one,held);}
        check("their own outfits are kept in memory, each asked for once, eight at most",kept.size()==8 && held.size()==8 && kept[0]==std::pair<uint64_t,uint32_t>{MODEL,100});
        g_holds.clear();kept.clear();
        for(int second=0;second<30;++second){  // a drive through a crowd: other people, in other outfits, every second
            held.clear();
            for(int people=0;people<8;++people){PgSeen one=off;one.kit=uint32_t(1000+second*8+people);pg_hold_own(g_npc_edits[0],one,held);}
        }
        check("where many come and go, sixteen at most",g_holds.size()==16);
        held.clear();kept.clear();
        {PgSeen one=off;one.kit=1003;pg_hold_own(g_npc_edits[0],one,held);}
        check("... and those stay kept while they are used",kept.size()==1 && g_holds.size()==16);
        kept.clear();held.clear();g_holds.clear();
        PgSeen none=off;none.kit=0;pg_hold_own(g_npc_edits[0],none,held);
        PgSeen child=off;child.ok=-1;pg_hold_own(g_npc_edits[0],child,held);
        NpcEdit l=chosen;l.model=MODEL;pg_hold_own(l,off,held);
        NpcEdit empty;empty.model=MODEL;pg_hold_own(empty,off,held);
        check("not known, refused, a look or no set: nothing is kept",kept.empty() && held.empty());
    }
    printf("%d checks, %d failed\n",done,failures);
    return failures!=0;
}
'''
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/'test'
    subprocess.run(['clang++','-std=c++20','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all','-Wno-unused-value',
                    '-I',src,'-x','c++','-','-o',exe],input=code,text=True,cwd=src,check=True)
    rc=subprocess.run([exe],cwd=d).returncode
for n in fails: print('FAIL',n)
sys.exit(bool(rc or fails))
