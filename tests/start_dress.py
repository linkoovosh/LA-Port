"""A game start dresses Jason in two steps (report #125), through the production callback.

A player's log of 0.41.2, both game starts in it: while the screen fades to black the game asks for Jason's outfit, 48
pieces. The mod's outfit, the same 48 in another order, is still loading: the game's is left as it is. 128 and 147 ms
later comes the game's second step, marked as forced, with the same collection. By then the mod's outfit is in, and up
to 0.42.0 it went into that call. The game never dressed Jason again. In four other starts of the same player both
steps were left to the game (gaps of 11 to 40 ms), and Jason could be dressed as usual.

The game's side here keeps the lists the game's code keeps: the first step lists the person as a user of its outfit, the
second one takes them off the list of the outfit it is given, puts that on and lists them there. Run python3
tests/start_dress.py.
"""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
salon = (root/'tests/salon_picks.py').read_text()
exec(salon[:salon.index('uint32_t who;\nbool lucia(){')] + '"""')
plugin = (src/'plugin.cpp').read_text()
rules = (src/'core/redress.hpp').read_text()


def swap(old, new, n=1):
    global code
    assert code.count(old) == n, (code.count(old), old)
    code = code.replace(old, new)


code = code.replace('struct GtRegs{uint64_t rcx=11,rdx=0;};', 'struct GtRegs{uint64_t r9=0,r8=1,rdx=0,rcx=11;};')
assert 'struct GtRegs{uint64_t r9=0,r8=1,rdx=0,rcx=11;};' in code
if 'start_dress=true' not in code:
    swap('bool dress_v2=false,', 'bool start_dress=true,dress_v2=false,')
if '#include "core/redress.hpp"' not in code:
    swap('#include <cstring>\n', '#include <cstring>\n#include <atomic>\n#include "core/redress.hpp"\n')
swap('bool ol_on(){return g_who_played==PERSCHAR_JASON;}', 'bool look_on=true;\nbool ol_on(){return look_on && g_who_played==PERSCHAR_JASON;}')
stand_in = 'alignas(16) uint8_t handed[16];\nvoid gt_hand(GtRegs* r,const uint8_t* look){memcpy(handed,look,12);r->rdx=reinterpret_cast<uint64_t>(handed);}\n'
swap(stand_in, 'uint32_t g_gt_slot=0;\nalignas(16) uint8_t g_gt_slots[8][16];\nredress::Echo g_gt_echo;\nstd::atomic<uint32_t> g_gt_echoes{0};\n' +
     section('dressgate.inc', 'void gt_hand(GtRegs* r, const uint8_t* look12)', '// Keep the verified activity outfit'))
if 'g_gt_steps' in gate and 'redress::Steps g_gt_steps;' not in code:
    swap('int touched=0;\n', 'redress::Steps g_gt_steps;\nuint32_t g_gt_steps_left=0;\nint touched=0;\n')
swap('int gt_body_hold(uint32_t,int,uint64_t){return -1;}', 'int held=-1;\nint gt_body_hold(uint32_t,int,uint64_t){return held;}')
code += r"""
#define __try try
#define __except(x) catch (...)
#define EXCEPTION_EXECUTE_HANDLER 1
using DWORD=unsigned long;
DWORD GetCurrentThreadId(){return 2;}
bool tick_runs=false;  // the mod's tick holds the gate's lock on another thread
bool TryAcquireSRWLockExclusive(SRWLOCK*){return !tick_runs;}
bool gt_lock_wait(){return false;}
""" + section('plugin.cpp', 'std::atomic<int> g_gt_own{0};', 'void tw_before_apply(') + r"""
uintptr_t gt_own_actor_of(vise::NativeHandle){return 0;}
bool safe_read(uintptr_t p,void* out,size_t n){memcpy(out,reinterpret_cast<void*>(p),n);return true;}
template<class T> bool rd(uintptr_t,T& x){x=T{};return true;}
bool pg_listed(uintptr_t){return false;}
struct Dresses{uint64_t n=0;uint64_t note(uintptr_t){return ++n;}} g_other_dresses,g_person_dresses;
SRWLOCK g_gt_mx;
std::atomic<DWORD> g_gt_mx_owner{0},g_gt_inside_tid{0};
std::atomic<uint32_t> g_gt_busy{0},g_gt_own_seen{0},g_gt_faults{0},g_gt_calls{0},g_gt_other_amid{0},g_gt_tick_no{0},g_gt_me_missed{0};
std::atomic<uint32_t> g_gt_tops{0},g_gt_other_tops{0};
std::atomic<bool> g_gt_own_far{false};
std::atomic<uintptr_t> g_gt_copy_missed{0},g_pg_missed{0};
uint32_t g_gt_waited=0;
struct PersonRow{uintptr_t ptr=0;int cur=-1;};
std::vector<PersonRow> g_gt_people;
void gt_miss_note(uintptr_t,const uint8_t*,uint32_t){}
void companion_answer(GtRegs*,uintptr_t,uint64_t){}
void gt_body_safe(GtRegs* r,const uint8_t* look,uintptr_t caller,uint64_t token){gt_body(r,look,caller,token);}
void gt_copy_body_safe(GtRegs* r,const uint8_t* look,uintptr_t caller,uint64_t token,uintptr_t ped){gt_copy_body(r,look,caller,token,ped);}
void gt_person_body_safe(GtRegs*,const uint8_t*,uintptr_t,uint64_t,uintptr_t,uint64_t){}
""" + section('dressgate.inc', 'void gt_cb(GtRegs* r)\n{', "// on_tick (plugin.cpp): the tick holds the gate's lock") + r"""
// ---- the game's side of a dress ----
int done=0;
void expect(const char* name,bool ok){if(!ok)printf("FAIL %s: %s\n",stage.c_str(),name);fails+=!ok;++done;}
std::map<uint64_t,int> users;                    // how often the played one is on a collection's list
uint64_t on=0,caught=0;                          // the collection on the body; the one the first step was given
uint64_t call(uint64_t id,bool forced){
    alignas(16) uint8_t mem[16]{};
    memcpy(mem,&id,8);
    GtRegs r;r.rcx=player;r.rdx=reinterpret_cast<uint64_t>(mem);r.r9=forced;
    gt_cb(&r);
    return number(reinterpret_cast<const uint8_t*>(r.rdx));
}
void puts_on(uint64_t id){on=id;on_body=collections.at(id);}
uint64_t first_step(const Row& items){
    const uint64_t id=next_look++;collections[id]=items;
    caught=call(id,false);
    ++users[caught];
    return id;
}
void second_step(){
    const uint64_t given=call(caught,true);
    if(users[given]>0)--users[given];
    ++users[given];
    puts_on(given);
}
int listed(){int n=0;for(const auto& [id,k]:users)n+=k;return n;}
bool who_fresh(){return true;}
int put_ons=0;
bool apply_request(Ped,std::pair<uint64_t,uint64_t> id){  // the mod's own put-on: both steps are the mod's own outfit
    ++put_ons;
    users.clear();
    alignas(16) uint8_t mem[16]{};memcpy(mem,&id.first,8);
    ++g_story_dresses;
    g_gt_echo.put(player,mem,g_now);
    caught=id.first;++users[caught];g_now+=.02;second_step();
    return true;
}
void wheel_applied(const Row&){}
namespace wheel{Row select(const Row&,bool){return {};}}  // no wheel in this test
struct{Row worn;} g_wheel;
void tick(){
""" + section('dressgate.inc', '    // A missed callback advances the serial now, but its note is read next', '    // copies of the played character: gone ones forgotten') + r"""
}
Row plus(Row a,const Row& b){a.insert(a.end(),b.begin(),b.end());return a;}
bool same(Row a,Row b){
    auto less=[](Item x,Item y){return x.h==y.h?x.v<y.v:x.h<y.h;};
    std::sort(a.begin(),a.end(),less);std::sort(b.begin(),b.end(),less);return a==b;
}
bool holds(const Row& row,const Row& all){for(const auto& i:all)if(std::count(row.begin(),row.end(),i)!=1)return false;return true;}
Row look,own,clothes,home;
void begin(uint32_t person,bool with_look){
    const bool lucia=person==PERSCHAR_LUCIA;
    sex=lucia?1:2;look_on=with_look;
    g_wear={};g_salon={};
    g_who_played=g_cc_who=person;g_cfg.enabled=lucia && with_look;g_cfg.dress_v2=false;g_dv2_admit=nullptr;
    g_cfg.src_model=g_ol.model=g_full_model=lucia?0x63073D1EE4A0783Aull:0x7BECE0542858499Bull;
    if(!with_look)g_full_model=0;
    g_ol.who=PERSCHAR_JASON;g_ol.items.clear();g_src_items.clear();
    g_game_cut=g_load_now=g_load_screen=g_load_had_screen=saving=loading=activity=g_cc.open=g_subj.on=g_pe.on=tick_runs=false;
    g_cfg.start_dress=true;held=-1;
    refused.clear();loading_files.clear();collections.clear();g_gt_outs.clear();g_gt_copies.clear();
    g_gt_cur=g_gt_pend=-1;g_gt_game.clear();++g_load_over_gen;g_now+=1000;++g_wd_gen;
    g_gt_echo.clear(player);users.clear();put_ons=0;
    slots.clear();look.clear();own.clear();
    const uint32_t places[]={0x378ad10c,0x3817131d,0x44925bfd,0xea24b45e,0x864b03ae,0x83bc550a};
    for(int i=0;i<6;++i){const uint32_t h=0xee000000u|(lucia?0u:0x10u)|unsigned(i);look.push_back({h,WD_BASE});slots[h]=places[i];}
    if(with_look)(lucia?g_src_items:g_ol.items)=look;
    for(const auto& p:story_body::lucia)if(lucia)own.push_back({p.h,p.variant});
    for(const auto& p:story_body::jason)if(!lucia)own.push_back({p.h,p.variant});
    clothes=lucia?Row{{0x18cd978d,WD_BASE},{0x29f12aa7,WD_BASE}}:Row{{0x250779e3,WD_BASE},{0x29f12aa7,WD_BASE}};
    home={clothes[0]};home=plus(home,own);home.push_back(clothes[1]);  // the clothes stand between the body's pieces
}
// The start: the screen fades to black, then the two steps. in: the mod's outfit is in by the second one.
uint64_t start(double gap,bool in,bool over_between=false){
    g_load_now=g_game_cut=true;g_now+=1.08;
    loading_all=true;
    const uint64_t asked=first_step(home);
    expect("the first step is the game's while ours loads",caught==asked);
    g_now+=gap;loading_all=!in;
    if(over_between){g_load_now=g_game_cut=false;++g_load_over_gen;}
    second_step();
    loading_all=false;
    return asked;
}
void over(){g_now+=1.6;if(g_load_now){g_load_now=g_game_cut=false;++g_load_over_gen;}tick();g_now+=.05;tick();}
int main(int argc,char**){
    talk=argc>1;g_wd_kind_slots.resize(WD_N);
    for(double gap:{.128,.147,.011,.031}){
        begin(PERSCHAR_JASON,false);
        stage="Jason as he is, "+std::to_string(int(gap*1000))+" ms";
        const auto asked=start(gap,true);
        expect("the second step puts on what the first one was asked for",on==asked);
        expect("the game lists him once, for the outfit on him",listed()==1 && users[on]==1);
        over();
        expect("after the fade nothing of the mod's follows",on==asked && !put_ons && g_gt_pend<0);
        // playing on: a change of clothes is answered as before
        g_now+=30;
        const Row more=plus(home,{{0x0b33daf3,WD_BASE}});
        const auto later=first_step(more);
        g_now+=.02;second_step();
        expect("a later dress goes on",same(on_body,more) && (on==later || gt_out_of_look(reinterpret_cast<const uint8_t*>(&on))>=0));
    }
    {
        begin(PERSCHAR_JASON,false);stage="ours late in both steps";
        const auto asked=start(.031,false);
        expect("left to the game, as before",on==asked && listed()==1);
        over();expect("and stays",on==asked && !put_ons);
    }
    {
        begin(PERSCHAR_JASON,false);stage="the load ends between the steps";
        const auto asked=start(.128,true,true);
        expect("the second step still belongs to it",on==asked && listed()==1 && users[on]==1);
    }
    for(uint32_t person:{PERSCHAR_JASON,PERSCHAR_LUCIA}){
        begin(person,true);
        stage=person==PERSCHAR_JASON?"Jason in a look":"Lucia in a look";
        const auto asked=start(.128,true);
        expect("the second step puts on what the first one was asked for",on==asked);
        expect("the game lists them once, for the outfit on them",listed()==1 && users[on]==1);
        over();
        expect("the look follows right after the fade",put_ons==1 && holds(on_body,look) && holds(on_body,clothes) && g_gt_pend<0);
        expect("listed once again",listed()==1 && users[on]==1);
    }
    {   // the first step comes in while the mod's tick runs: nobody answers it, the second one alone tells
        begin(PERSCHAR_JASON,false);stage="the first step unseen";
        g_load_now=g_game_cut=true;tick_runs=true;
        const auto asked=first_step(home);
        tick_runs=false;g_now+=.128;second_step();
        expect("the second step keeps the outfit",on==asked && listed()==1 && users[on]==1);
    }
    {   // ours was in at the first step already: both steps have it, as before
        begin(PERSCHAR_JASON,true);stage="ours in at once";
        g_load_now=g_game_cut=true;
        const auto asked=first_step(home);
        expect("the first step gets the look",caught!=asked);
        g_now+=.03;second_step();
        expect("the second step has the same one",on==caught && holds(on_body,look) && listed()==1);
    }
    {   // an outfit without a body is repaired at once, as before
        begin(PERSCHAR_JASON,false);stage="an outfit without a body";
        g_load_now=g_game_cut=true;
        restored=home;g_gt_game[PERSCHAR_JASON].stripped_on=player;
        const Row bare=plus(clothes,{{0x9bb292b4,WD_BASE},{0xbf43d9dd,WD_BASE},{0x8595c4c1,WD_BASE},{0xdc09f658,WD_BASE},{0x0b33daf3,WD_BASE},{0x7c0f552b,WD_BASE}});
        expect("(the outfit has no head and no body)",story_body::stripped(PERSCHAR_JASON,bare));
        loading_all=true;first_step(bare);
        g_now+=.128;loading_all=false;second_step();
        expect("his body is there in the second step",story_body::own(PERSCHAR_JASON,story_body::inspect(on_body)));
        restored.clear();
    }
    {   // free play: as before, the look goes on in the second step
        begin(PERSCHAR_JASON,true);stage="playing";
        loading_all=true;const auto asked=first_step(home);
        g_now+=.03;loading_all=false;second_step();
        expect("ours goes on in the second step, as in 0.42.0",caught==asked && on!=asked && holds(on_body,look));
    }
    {   // the switch: 0.42.0's behaviour
        begin(PERSCHAR_JASON,false);stage="start_dress=0";
        g_cfg.start_dress=false;
        const auto asked=start(.128,true);
        expect("the second step gets the mod's, as in 0.42.0",on!=asked && same(on_body,home) && listed()==2);
    }
""" + (r"""
    {   // the rule itself
        stage="the rule";
        redress::Steps s;
        const uint8_t a[12]={1},b[12]={2};
        expect("a first step is never held",!s.in_load(5,a,false,true,10));
        expect("its second step is",s.in_load(5,a,true,false,10.15) && s.in_load(5,a,true,true,10.15));
        expect("not for another person, another outfit or much later",!s.in_load(6,a,true,false,10.15) && !s.in_load(5,b,true,false,10.15) && !s.in_load(5,a,true,false,11));
        expect("nor when the first step was made while playing",!s.in_load(5,b,false,false,20) && !s.in_load(5,b,true,false,20.02));
        expect("a second step on its own counts when the game loads now",s.in_load(7,a,true,true,30) && !s.in_load(7,a,true,false,30));
    }
""" if 'class Steps' in rules else '') + r"""
    printf("%s start dress: %d checks, %d failed\n",fails?"FAIL":"PASS",done,fails);
    return fails!=0;
}
"""
swap('std::set<uint32_t> refused,loading_files;', 'bool loading_all=false;  // no outfit of ours is in yet\nstd::set<uint32_t> refused,loading_files;')
swap('    for(const auto& i:it->second)if(loading_files.count(i.h))return -1;\n', '    if(loading_all)return -1;\n    for(const auto& i:it->second)if(loading_files.count(i.h))return -1;\n')
swap('Row story_restore(uint32_t,Row,Row){return {};}', 'Row restored;\nRow story_restore(uint32_t,Row,Row){return restored;}')
code = code.replace('#include <cstring>\n', '#include <cstring>\n#include <cstdarg>\n' + ('#define SALON 1\n' if rule.exists() else ''), 1)
with TemporaryDirectory() as folder:
    exe = Path(folder)/'start_dress'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', '-I', src,
                    '-x', 'c++', '-', '-o', exe], input=code, text=True, check=True)
    sys.exit(subprocess.run([exe, *sys.argv[1:]]).returncode)
