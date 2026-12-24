"""The game's second call for what it was just given (reports #107, #99, #103), through the production callback.

Three players' logs, 39 presses on the item wheel: a hat, glasses or a mask whose files are not in yet leaves the worn
outfit on for a moment. 10 to 35 ms later the game dresses the character once more with the collection it was given.
Up to 0.41.2 that call dropped the outfit on its way: all 15 presses with it were lost, the 24 without it went on.
This test plays the game's side of it: the wheel's request, the second call, the files coming in (0.09 to 0.21 s in the
logs). The gate's callback, its hand-over, the start of its work on the played character, the wheel's answer and the
tick that puts a waiting outfit on are the ones of the source. Run python3 tests/dress_echo.py.
"""
import wheel

gate, section = wheel.gate, wheel.section
plugin = (wheel.src/"plugin.cpp").read_text()
rules = (wheel.src/"core/redress.hpp").read_text()

code = wheel.code[:wheel.code.index("int main(){")]
stand_in = "void gt_hand(GtRegs* r,const uint8_t* look){r->given=look[0];}\n"
assert code.count(stand_in) == 1
code = code.replace("#include <cstring>\n", "#include <cstring>\n#include <array>\n#include \"core/redress.hpp\"\n", 1)
code = code.replace(stand_in, r"""
uint32_t g_gt_slot=0;
alignas(16) uint8_t g_gt_slots[8][16];
""" + ("redress::Echo g_gt_echo;\nstd::atomic<uint32_t> g_gt_echoes{0};\n" if "g_gt_echo" in gate else "") +
    section(gate, "void gt_hand(GtRegs* r, const uint8_t* look12)", "// Keep the verified activity outfit"))
who_of = "uint32_t gt_who_of(uintptr_t){return g_who_played;}"
assert code.count(who_of) == 1
code = code.replace(who_of, "uint32_t gt_who_of(uintptr_t p){return p==77?0:g_who_played;}")  # 77: someone of the world
code = code.replace("struct GtRegs{uintptr_t rcx=11;", "struct GtRegs{uint64_t r9=0;uintptr_t rcx=11;", 1)  # no load here: a second step is as before
code = code.replace("bool enabled=true,body_meshes=true,", "bool start_dress=true,enabled=true,body_meshes=true,", 1)
code += r"""
#define __try try
#define __except(x) catch (...)
#define EXCEPTION_EXECUTE_HANDLER 1
using DWORD=unsigned long;
struct SRWLOCK{bool held=false;};
bool TryAcquireSRWLockExclusive(SRWLOCK* l){if(l->held)return false;l->held=true;return true;}
void ReleaseSRWLockExclusive(SRWLOCK* l){l->held=false;}
DWORD g_thread=2;  // the game's thread; the mod's tick is thread 1
DWORD GetCurrentThreadId(){return g_thread;}
""" + section(plugin, "std::atomic<int> g_gt_own{0};", "void tw_before_apply(") + r"""
uintptr_t gt_own_actor_of(vise::NativeHandle){return 0;}
bool safe_read(uintptr_t p,void* out,size_t n){memcpy(out,reinterpret_cast<void*>(p),n);return true;}
template<class T> bool rd(uintptr_t,T& x){x=T{};return true;}
bool g_listed=false;
bool pg_listed(uintptr_t p){return g_listed && p==77;}  // a changed person of the world
struct Dresses{std::vector<uintptr_t> seen;uint64_t note(uintptr_t p){seen.push_back(p);return seen.size();}};
Dresses g_other_dresses,g_person_dresses;
SRWLOCK g_gt_mx;
uintptr_t g_base=1;
std::atomic<DWORD> g_gt_mx_owner{0},g_gt_inside_tid{0};
std::atomic<uint32_t> g_gt_busy{0},g_gt_own_seen{0},g_gt_faults{0},g_gt_calls{0},g_gt_other_amid{0};
double g_gt_own_at=-100;
std::atomic<bool> g_gt_own_far{false};
uint32_t g_gt_waited=0,g_gt_failed=0;
""" + ("std::atomic<uint32_t> g_gt_tops{0},g_gt_other_tops{0};\nredress::Steps g_gt_steps;\n" if "g_gt_steps" in gate else "") + r"""
std::atomic<uintptr_t> g_gt_copy_missed{0},g_pg_missed{0};
struct GtCopy{int cur=-1;};
GtCopy* gt_copy_of(uintptr_t,bool){return nullptr;}
struct GtPerson{uintptr_t ptr=0;int cur=-1;};
std::vector<GtPerson> g_gt_people;
bool gt_lock_wait(){return false;}
void companion_answer(GtRegs*,uintptr_t,uint64_t){}
""" + section(gate, "int gt_out_of_look(const uint8_t* look12)", "void gt_out_drop(") + section(
    gate, "void gt_body(GtRegs* r, const uint8_t* look, uintptr_t caller, uint64_t token)",
    "    if (story_body::inspect(game).mixed(who)) {\n        // #22.") + r"""
    pass_through=game;  // from here on the gate treats it as a new outfit of the game's
    g_gt_pend=-1;
}
void gt_body_safe(GtRegs* r,const uint8_t* look,uintptr_t caller,uint64_t token){gt_body(r,look,caller,token);}
void gt_copy_body_safe(GtRegs*,const uint8_t*,uintptr_t,uint64_t,uintptr_t){}
int person_calls=0;
void gt_person_body_safe(GtRegs* r,const uint8_t*,uintptr_t,uint64_t,uintptr_t,uint64_t){
    ++person_calls;gt_hand(r,g_gt_outs.at(0).look);
}
""" + section(gate, "void gt_cb(GtRegs* r)\n{", "// on_tick (plugin.cpp): the tick holds the gate's lock") + r"""
// ---- the game's side ----
int fails=0,done=0;
void check(const char* name,bool ok){if(!ok)printf("FAIL %s\n",name);fails+=!ok;++done;}
using Look=std::array<uint8_t,12>;
Look now_on{};      // the collection the body was dressed with last
List now_items;
uint8_t next_id=200;
Look game_look(){Look l{};l[0]=next_id++;l[1]=0xee;l[8]=0x20;return l;}  // a collection of the game's own
// One call of the game's dress routine. True: it was given one of the gate's outfits instead of its own.
bool dress(const Look& look,const List& items,uintptr_t ped=11){
    alignas(16) uint8_t mem[16]{};
    memcpy(mem,look.data(),12);
    callback=items;
    GtRegs r;r.rcx=ped;r.rdx=reinterpret_cast<uint64_t>(mem);
    gt_cb(&r);
    memcpy(now_on.data(),reinterpret_cast<void*>(r.rdx),12);
    const int ours=gt_out_of_look(now_on.data());
    now_items=ours>=0?g_gt_outs[size_t(ours)].want:items;
    return r.rdx!=reinterpret_cast<uint64_t>(mem);
}
void second_call(){dress(now_on,now_items);}  // the game's second call: what is on, once more
void own_put_on(int i){  // the mod's tick puts one of its outfits on
    const Look l=[&]{Look x{};memcpy(x.data(),g_gt_outs.at(size_t(i)).look,12);return x;}();
    g_thread=1;g_gt_mx.held=true;g_gt_mx_owner=1;
    {GtOwn own(uintptr_t(11));dress(l,g_gt_outs[size_t(i)].want);}
    g_gt_mx.held=false;g_gt_mx_owner=0;g_thread=2;
}
void start(uint32_t who,const List& active){
    g_wheel={who,8,9,10,11,active};
    g_gt_outs={outfit(active)};g_gt_cur=0;g_gt_pend=-1;
    g_wheel_picked=false;g_wheel_picks.clear();pass_through.clear();
    g_gt_me_missed=0;fit=-1;attempts=0;expected_id=1;g_now+=100;
}
int main(){
    using namespace story_body;
    slots();
    const Item shirt{0x250779e3,base},pants{0x29f12aa7,base},chain{0x49d8ccb5,base};
    const List donor{{0x9ab7ebb0,base},{0x6675a3a8,base},{0x06bed6f8,base}};
    const uint32_t gear[]={0x0b33daf3,0x7c0f552b,0xc69879c5,0x14cfc80d,0x2b6ba4b2};  // hat, glasses, mask, helmet, headphones
    int lost=0,presses=0,quick_lost=0,quick=0,busy_lost=0,busy=0;
    for(auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA}){
        g_who_played=g_cc_who=who;
        g_ol.items=g_src_items=donor;
        List active=donor;
        active.insert(active.end(),{shirt,pants,chain});
        List raw{pants,chain,shirt};
        for(const auto& p:jason) if(who==PERSCHAR_JASON)raw.push_back({p.h,p.variant});
        for(const auto& p:lucia) if(who==PERSCHAR_LUCIA)raw.push_back({p.h,p.variant});
        for(auto h:gear) for(int delay:{0,10,16,23,35}) for(int load:{90,130,210}){
            // The press: the pick's files are still loading. delay 0: no second call.
            start(who,active);
            auto request=raw,expected=active;
            request.push_back({h,base});expected.push_back({h,base});
            const uint32_t serial=g_story_dresses.load();
            check("the worn outfit stays on while the pick loads",dress(game_look(),request) && now_items==active && g_gt_pend==1);
            check("the press is counted once",g_story_dresses.load()==serial+1);
            if(delay){g_now+=delay/1000.0;second_call();}
            g_now+=load/1000.0;fit=1;
            tick();
            const bool on=attempts==1 && g_gt_cur==1 && g_gt_pend==-1 && g_gt_outs.at(1).want==expected &&
                          g_wheel_picks==wheel::select(expected,true);
            if(delay){++presses;lost+=!on;}else check("without a second call it goes on (as before)",on);
        }
        // The pick's files are in at once: the second call must not be read as a new pick either.
        for(auto h:gear){
            start(who,active);fit=1;
            auto request=raw,expected=active;
            request.push_back({h,base});expected.push_back({h,base});
            check("a loaded pick is handed over at once",dress(game_look(),request) && now_items==expected && g_gt_cur==1);
            const uint32_t serial=g_story_dresses.load();
            g_now+=.02;second_call();
            ++quick;quick_lost+=!(g_gt_cur==1 && g_gt_pend==-1 && now_items==expected && g_wheel_picks==wheel::select(expected,true) &&
                                  g_story_dresses.load()==serial);
        }
        // The second call while the mod's tick holds the gate's lock.
        for(auto h:gear){
            start(who,active);
            auto request=raw,expected=active;
            request.push_back({h,base});expected.push_back({h,base});
            dress(game_look(),request);
            g_gt_mx.held=true;g_gt_mx_owner=1;
            g_now+=.02;second_call();
            g_gt_mx.held=false;g_gt_mx_owner=0;
            g_now+=.1;fit=1;tick();
            ++busy;busy_lost+=!(attempts==1 && g_gt_cur==1 && !g_gt_me_missed.load() && g_gt_outs.at(1).want==expected);
        }
        const Item hat{gear[0],base},glasses{gear[1],base};
        auto with=[](List l,std::initializer_list<Item> add){l.insert(l.end(),add);return l;};
        {   // a second real press while the first one loads: both go on
            start(who,active);expected_id=2;
            dress(game_look(),with(raw,{hat}));g_now+=.02;second_call();
            g_now+=.06;dress(game_look(),with(raw,{hat,glasses}));g_now+=.02;second_call();
            g_now+=.1;fit=1;tick();
            check("two presses in a row, both with a second call",attempts==1 && g_gt_cur==2 && g_gt_outs.at(2).want==with(active,{hat,glasses}));
        }
        {   // off again before the files are in: back to what was worn, nothing follows
            start(who,active);
            dress(game_look(),with(raw,{hat}));g_now+=.02;second_call();
            g_now+=.2;dress(game_look(),raw);
            g_now+=.02;second_call();
            fit=1;tick();
            check("a real undo while the pick loads",!attempts && g_gt_cur==0 && g_gt_pend==-1 && now_items==active);
        }
        {   // the mod's own put-on of a gate outfit: its second call is not a new dress either
            start(who,active);fit=1;
            const uint32_t serial=g_story_dresses.load();
            own_put_on(0);
            check("the mod's own put-on is counted, as before",g_story_dresses.load()==serial+1 && g_gt_cur==0);
            g_now+=.03;second_call();
            check("the second call after the mod's own put-on is not counted",g_story_dresses.load()==serial+1 && g_gt_cur==0 && pass_through.empty());
        }
        {   // the waiting outfit goes on, then the second call for the outfit from before comes in late
            start(who,active);
            dress(game_look(),with(raw,{hat}));
            const Look kept=now_on;const List kept_items=now_items;
            g_now+=.02;fit=1;tick();own_put_on(1);
            g_now+=.01;dress(kept,kept_items);
            check("a late second call is not read as an undo",g_wheel_picks==List{hat} && g_gt_pend==-1 && pass_through.empty());
        }
        {   // the same collection after the moment is over is a dress like any other
            start(who,active);
            dress(game_look(),with(raw,{hat}));
            uint32_t serial=g_story_dresses.load();
            g_now+=.6;second_call();
            check("0.6 s later the same collection is counted",g_story_dresses.load()==serial+1);
        }
        {   // another outfit of the game's in between (a costume): from then on nothing is a second call
            start(who,active);
            dress(game_look(),with(raw,{hat}));
            const Look kept=now_on;const List kept_items=now_items;
            uint32_t serial=g_story_dresses.load();
            g_now+=.05;dress(game_look(),with(raw,{{0x7998a2d4,base}}));
            check("a costume passes through and is counted",g_story_dresses.load()==serial+1 && !pass_through.empty());
            pass_through.clear();
            g_now+=.05;dress(kept,kept_items);
            check("after a costume the old collection is counted",g_story_dresses.load()==serial+2);
        }
        {   // one piece on top (a bag): not a dress, and what follows is counted
            start(who,active);
            dress(game_look(),with(raw,{hat}));
            const Look kept=now_on;const List kept_items=now_items;
            uint32_t serial=g_story_dresses.load();
            auto single=game_look();single[8]=0x21;
            g_now+=.01;dress(single,{{0x916416e4,base}});
            check("one piece on top is not counted",g_story_dresses.load()==serial);
            g_now+=.01;dress(kept,kept_items);
            check("a dress after one piece on top is counted",g_story_dresses.load()==serial+1);
        }
    }
    printf("%d/%d presses with a second call lost, %d/%d loaded picks disturbed, %d/%d lost while the tick ran\n",lost,presses,quick_lost,quick,busy_lost,busy);
    check("every press goes on",!lost && presses==120 && !quick_lost && !busy_lost);
    {   // a changed person of the world: the second call does not cancel their outfit on its way
        g_listed=true;g_gt_outs={outfit({{1,1}})};person_calls=0;g_person_dresses.seen.clear();g_now+=100;
        dress(game_look(),{{2,2}},77);
        const Look given=now_on;
        g_now+=.02;dress(given,{{1,1}},77);
        check("a changed person's second call is left alone",person_calls==1 && g_person_dresses.seen.size()==1);
        g_now+=.02;dress(game_look(),{{3,3}},77);
        check("a changed person's next outfit is answered",person_calls==2 && g_person_dresses.seen.size()==2);
    }
""" + (r"""
    {   // the rows themselves
        redress::Echo e;
        const uint8_t a[12]={1},b[12]={2};
        e.put(5,a,10);
        check("the same person, the same outfit, in time",e.is(5,a,10) && e.is(5,a,10.49) && e.is(5,a,9.99));
        check("another person, another outfit, too late",!e.is(6,a,10) && !e.is(5,b,10) && !e.is(5,a,10.5) && !e.is(0,a,10));
        e.put(5,b,10.1);
        check("two outfits in a row are both known",e.is(5,a,10.2) && e.is(5,b,10.2));
        for(uintptr_t p=100;p<100+redress::Echo::N-1;++p)e.put(p,a,10.2);
        check("a full table loses the oldest row only",!e.is(5,a,10.3) && e.is(5,b,10.3) && e.is(100,a,10.3));
        e.put(5,b,10.55);
        check("put on again: the time starts anew",e.is(5,b,11));
        e.clear(5);
        check("forgotten for that person only",!e.is(5,b,10.6) && e.is(101,a,10.6));
        e.put(0,a,11);
        check("no person, no row",!e.is(0,a,11));
    }
""" if "class Echo" in rules else "") + r"""
    printf("%s dress echo: %d checks, %d failed\n",fails?"FAIL":"PASS",done,fails);
    return fails!=0;
}
"""
if __name__ == "__main__":
    wheel.run(code, "dress_echo")
