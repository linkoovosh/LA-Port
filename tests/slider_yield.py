"""Exercise do_shape and ctl_put with synthetic stores, game resets and time.

This is slider_return=0, the rule up to 0.41.2. The rule since 0.42.0 is in tests/slider_return.py.
"""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / "source/src"
plugin = (src / "plugin.cpp").read_text()


def part(start, end):
    a = plugin.index(start)
    return plugin[a:plugin.index(end, a)]


shape_head = r'''
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
namespace vise { struct NativeHandle {}; }
''' + "".join(f'#include "{p}"\n' for p in src.glob("core/slider_return.hpp")) + part("struct Subj {", "vise::NativeHandle real_player_ped();") + part(
    "struct Dof {", "uintptr_t slot_of("
)
preset=(src/"body_presets.inc").read_text()
shape_fn=preset[preset.index("const Shape* shape("):preset.index("int skin_of(")]
shape_code = r'''
using Map=std::unordered_map<uint32_t,float>;
uint64_t g_src_active=0;
bool g_shape_ok=true,g_cc_busy=false,g_cc_retry_all=false;
Map g_cc_over, foreign_values;
std::unordered_set<uint32_t> g_cc_retry;
std::vector<std::pair<uint32_t,float>> g_src_dofs,shape_base,g_lucia_dofs,g_jason_dofs;
auto* g_shape_base=&shape_base;
namespace body_preset {
#ifdef SLIDER_YIELD_STANDALONE
using Shape=decltype(shape_base);
struct TestId { uint32_t body=0,who=0;bool operator==(const TestId&) const=default; };
struct { TestId id; Shape controls; } active;
TestId current(uint32_t body){return {body,g_who_played};}
#else
Choice current(uint64_t body){return {g_who_played,0,0,body};}
#endif
''' + shape_fn + r'''
}
const Map& lucia_over(){return foreign_values;}
uintptr_t store_of(uintptr_t ped){return ped;}
void logf(const char*,...){}
std::unordered_map<uintptr_t,Map> body;
std::unordered_map<uint32_t,int> writes;
std::vector<Dof> dofs_of(uintptr_t st){
    std::vector<Dof> out;
    for(auto [id,v]:body[st]) out.push_back({id,0,v,true});
    return out;
}
void set_param(uintptr_t st,uint32_t id,float v){body.at(st).at(id)=v;++writes[id];}
''' + part('struct CtlFight {', 'void restore_shape(')

code = shape_head + r'''
constexpr uint32_t PERSCHAR_LUCIA=1, JASON=2, PERSCHAR_JASON=2;
uint32_t g_who_played=1,g_cc_who=1,g_load_over_gen=0;
std::atomic<uint32_t> g_story_dresses{};
#define SLIDER_YIELD_STANDALONE
struct { bool f5_session_yield=true, f5_body_calm=true, body_meshes=true, slider_return=RETURNS; } g_cfg;
struct {bool on=false;} g_pe;
double g_now=1;
bool g_bs_on=false,pending=false;
int g_gt_pend=-1;
bool full_pending(uint32_t){return pending;}
uintptr_t actor=1;
uintptr_t player_ptr(){return g_subj.on?g_subj.ptr:actor;}
uintptr_t real_player_ptr(){return actor;}
uint64_t sk_model_of(uintptr_t ped){return ped==2?22:11;}
bool story_model(uint32_t who,uintptr_t ped){return sk_model_of(ped)==who*11;}
''' + shape_code
world, code = code, code.replace("RETURNS", "false") + r'''
void step(double dt=0.1){g_now+=dt;do_shape(player_ptr());}
void reset(int lo,int hi){for(int i=lo;i<=hi;++i) body[actor][i]=0.2f;}
int restored(){
    int n=0;
    for(auto [i,v]:g_cc_over) n+=body[actor].at(i)==v;
    return n;
}
int main(){
    {
        using namespace body_preset;
        Shape base{{1,0.5f},{2,0.3f}};
        active.id={7,1};active.controls={{2,0.8f}};
        assert(shape(&base,1)->at(1).second==0.8f && base.at(1).second==0.3f);
        assert(shape(&base,2)==&base);
        for(bool* blocked:{&g_pe.on,&g_subj.cross,&g_bs_on}){
            *blocked=true;assert(shape(&base,1)==&base);*blocked=false;
        }
        active={};assert(shape(&base,1)==&base);
        puts("PASS body preset shape overlay and actor guards");
    }
    // 33 edits, two animated defaults already yielded. Later 21 edited and
    // four unedited values reset in two batches. All ids and values synthetic.
    for(int i=1;i<=33;++i) g_cc_over[i]=body[1][i]=0.75f;
    for(int i=34;i<=39;++i) shape_base.emplace_back(i,0.6f),body[1][i]=0.6f;
    reset(34,35);step();reset(34,35);step();
    auto& lucia=g_f5_models.at(11);
    assert(lucia.left.size()==2);
    g_f5_models[22].left.insert(1);
    ++g_story_dresses;
    reset(1,21);step();
    ++g_story_dresses;
    reset(1,21);reset(36,39);step(0.38);
    ++g_story_dresses;
    reset(36,39);step(0.22);
    printf("wheel stream: %zu yielded, %d/33 edits held\n",lucia.left.size(),restored());
    int during=writes[1];
    for(int i=0;i<30;++i){
        if(i%8==0) ++g_story_dresses;
        reset(1,21);step(0.04);
    }
    assert(writes[1]==during);
    for(int i=0;i<700;++i) step();
    printf("settled: %zu yielded, %d/33 edits held, %d writes per reset slider\n",
           lucia.left.size(),restored(),writes[1]);
    g_cc_retry_all=true;step();
    printf("saved slot retry: %d/33 edits held\n",restored());
    fflush(stdout);
    assert(restored()==33 && writes[1]==during+1 && lucia.left.size()==6);
    for(int i=34;i<=39;++i) assert(writes[i]==1 && lucia.left.count(i));
    assert(g_f5_models.at(22).left.count(1));

    // A single outfit replacement, without a wheel flag or a second dress.
    ++g_story_dresses;reset(1,21);step();reset(1,21);step();
    for(int i=0;i<15;++i) step();
    assert(restored()==33 && lucia.left.size()==6);
    // At high frame rates, double calls in one tick must not consume retries.
    ++g_story_dresses;
    for(int i=0;i<3;++i){reset(1,1);step(0.02);do_shape(actor);}
    for(int i=0;i<15;++i) step();
    assert(restored()==33);
    puts("PASS repeated wheel, single trunk-style outfit reset and fast ticks");

    // A game-driven slider with changing values must stay yielded. Even
    // a constant, contested slider gets at most one post-stream probe.
    const int initial2=writes[2], initial3=writes[3];
    ++g_story_dresses;
    for(int i=0;i<60;++i){
        body[actor][2]=0.01f*i;
        reset(3,3);step();
    }
    assert(writes[2]==initial2+1 && writes[3]==initial3+2);
    const int animated=writes[2];
    assert(lucia.left.count(2) && lucia.left.count(3));
    for(int event=0;event<3;++event){
        if(event==0) g_cc_retry_all=true;
        if(event==1) ++g_load_over_gen;
        if(event==2) body[3]=body[1],actor=3;
        const int before=writes[3];
        if(!event) do_shape(4,true); // a copy can consume the old global flag first
        for(int i=0;i<15;++i) step();
        assert(body[actor][3]==0.75f && writes[3]==before+1 && writes[2]==animated);
        if(event<2){
            ++g_story_dresses;
            for(int i=0;i<20;++i){reset(3,3);step();}
        }
    }
    puts("PASS game ownership, bounded probe, slot retry, load and respawn");

    // Randomization never reclaims a yielded id. Direct manipulation does.
    cc_retry_slider(2,false);step();assert(writes[2]==animated);
    g_cc_over[2]=0.8f;cc_retry_slider(2);step();
    assert(body[actor][2]==0.8f && !lucia.left.count(2));
    g_cc_over.erase(2);cc_retry_slider(2);step();
    assert(!lucia.manual.count(2) && body[actor][2]==0);
    // Copies and pending full looks cannot take the active slider's retry.
    ++g_story_dresses;reset(4,4);step();reset(4,4);step();
    int before=writes[4];
    body[4]=body[actor];g_now+=1;do_shape(4,true);
    pending=true;step();pending=false;
    assert(writes[4]==before);
    step();step();assert(body[actor][4]==0.75f);
    assert(g_f5_models.at(22).left.count(1));
    // The world-copy path never unblocks a shared game conflict. NPC
    // edits have their own hold (default model 0), independent of either player.
    CtlHold world,npc;
    body[4][35]=0.2f;
    assert(ctl_put(world,4,35,0.6f,true,0.2f,false,40,30,"world",4,11)==-1);
    assert(ctl_put(npc,4,35,0.6f,true,0.2f,true,8,3,"npc",4)==1);
    assert(lucia.left.count(35));
    puts("PASS direct edit, reset, randomization, copy, pending look and NPC isolation");

    // Editing on a previously settled stand-in must wait for the delayed
    // probe, even when the old 0.2 second calm test would have passed.
    body[5]=body[actor];
    g_subj.on=g_subj.look_in=g_subj.settled_once=true;
    g_subj.who=g_subj.real_who=PERSCHAR_LUCIA;
    g_subj.ptr=5;
    body[5][5]=0.2f;step();
    body[5][5]=0.2f;step();
    for(int i=0;i<4;++i) step();
    assert(!g_subj.shaped);
    step(0.2);do_shape(5);
    assert(body[5][5]==0.75f && lucia.left.count(5)); // same-tick echo
    for(int i=0;i<5;++i) step();
    assert(g_subj.shaped && !lucia.left.count(5));
    g_subj={};

    // The same id on Jason has its own value and its own yield history.
    const auto lucia_body=body[actor];
    const auto lucia_overrides=g_cc_over;
    actor=2;g_who_played=g_cc_who=JASON;g_cc_retry_all=true;
    body[2]={{1,0.1f},{3,0.1f},{5,0.6f}};
    g_cc_over={{1,0.85f},{3,0.55f}};
    step();body[2][3]=0.1f;step();
    for(int i=0;i<12;++i) step();
    assert(body[2][1]==0.1f && body[2][3]==0.55f && body[2][5]==0.6f);
    assert(body[3]==lucia_body && lucia.left.size()==6);
    actor=3;g_who_played=g_cc_who=PERSCHAR_LUCIA;g_cc_retry_all=true;
    g_cc_over=lucia_overrides;step();
    assert(body[3]==lucia_body && g_f5_models.at(22).left.count(1));
    puts("PASS editor settle/readback and Jason/Lucia handoff");

    // A randomized edit cannot inherit a queued explicit-slider retry.
    ++g_story_dresses;reset(6,6);step();reset(6,6);step();
    g_cc_over[6]=0.9f;cc_retry_slider(6,false);
    for(int i=0;i<10;++i) step();
    assert(body[actor][6]==0.2f && lucia.left.count(6));
    // No dressing events: a late stable conflict follows the original yield.
    step(5);reset(7,7);step();reset(7,7);step();
    for(int i=0;i<20;++i) step();
    assert(body[actor][7]==0.2f && lucia.left.count(7));
    g_cc_retry_all=true;g_cc_over[7]=0.4f;
    for(int i=0;i<10;++i) step();
    assert(body[actor][7]==0.4f && !lucia.left.count(7));
    puts("PASS randomized edit during stream, ordinary yield and new slot value");

    // Motion starting after two identical reads still belongs to the game.
    ++g_story_dresses;reset(8,8);step();reset(8,8);step();
    const int before_motion=writes[8];
    body[actor][8]=0.25f;step();
    ++g_story_dresses;
    for(int i=0;i<20;++i)step();
    assert(writes[8]==before_motion && lucia.left.count(8));
    // Repeatedly crossing our target must not lift the yield each cycle.
    const int start=writes[9];
    ++g_story_dresses;
    for(int i=0;i<90;++i){
        body[actor][9]=i%3==2?g_cc_over.at(9):0.2f;
        step();
    }
    printf("oscillating control: writes in 90 frames = %d\n",writes[9]-start);
    fflush(stdout);
    assert(writes[9]==start+1 && lucia.left.count(9));
    // Motion between the first two reads counts even if the value then stops.
    const int before10=writes[10], before11=writes[11];
    ++g_story_dresses;reset(10,10);step();
    body[actor][10]=0.4f;step();
    for(int i=0;i<15;++i)step();
    assert(writes[10]==before10+1 && body[actor][10]==0.4f && lucia.left.count(10));
    puts("PASS changing game values before and during the quiet period");

    ++g_story_dresses;reset(11,11);step();reset(11,11);step();
    g_bs_on=true;step(1);g_bs_on=false;
    g_cc_who=JASON;step();g_cc_who=PERSCHAR_LUCIA;
    g_subj.on=g_subj.cross=true;g_subj.ptr=actor;g_subj.who=PERSCHAR_LUCIA;
    step();g_subj={};
    assert(writes[11]==before11+1 && body[actor][11]==0.2f);
    step();step();
    assert(writes[11]==before11+2 && body[actor][11]==0.75f && !lucia.left.count(11));
    puts("PASS swapped body, inactive list and cross-body preview leave the retry alone");
}
'''
if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "shape"
        subprocess.run(["c++", "-std=c++20", "-x", "c++", "-", "-o", exe],
                       input=code, text=True, check=True)
        subprocess.run([exe], check=True)
