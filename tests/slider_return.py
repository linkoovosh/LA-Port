"""Body sliders that come back (#29, #36, #55): do_shape with slider_return=1 against a made-up game.

The times are those of three players' logs, the controls and values are made up. Every check on "come back" fails with the
source of 0.41.2. The second half: two sides that take turns, in every rhythm, always end.
"""
from pathlib import Path
import subprocess
import tempfile

from slider_yield import world

code = world.replace("RETURNS", "true") + r'''
int failed=0,checks=0;
void check(bool ok,const char* what){++checks;if(!ok){++failed;printf("FAIL %s\n",what);}}
constexpr double tick=1/24.;
template<class F> void run(double seconds,F game,double dt=tick){
    for(double end=g_now+seconds;g_now<end;){g_now+=dt;game();do_shape(player_ptr());}
}
void quiet(double seconds){run(seconds,[]{});}
void set(uintptr_t ped,const std::vector<int>& ids,float v){for(int i:ids)body[ped][i]=v;}
int off(uintptr_t ped,const std::vector<int>& ids,float want){int n=0;for(int i:ids)n+=std::fabs(body[ped].at(i)-want)>1e-4f;return n;}
int total(){int n=0;for(auto [id,k]:writes)n+=k;return n;}
std::vector<int> range(int a,int b){std::vector<int> r;for(int i=a;i<=b;++i)r.push_back(i);return r;}
// Lucia wears a look: 1..20 are her sliders, 21..60 values the look changed, 61..70 her own body's.
const auto sliders=range(1,20),look=range(21,60),own=range(61,70);
void start(uintptr_t ped){
    static uint32_t load=100;
    g_load_over_gen=++load;g_now+=100;actor=ped;g_subj={};g_gt_pend=-1;g_who_played=g_cc_who=1;
    g_f5_models.clear();g_cc_over.clear();g_src_dofs.clear();g_lucia_dofs.clear();body.clear();writes.clear();
    for(int i:sliders)g_cc_over[i]=0.9f,body[ped][i]=0.2f;
    for(int i:look)g_src_dofs.emplace_back(i,0.7f),g_lucia_dofs.emplace_back(i,0.3f),body[ped][i]=0.3f;
    for(int i:own)g_src_dofs.emplace_back(i,0.5f),g_lucia_dofs.emplace_back(i,0.5f),body[ped][i]=0.5f;
    g_shape_base=&g_src_dofs;
}
void game_dress(uintptr_t ped,bool counted=true){  // the game's own values on the body
    if(counted)++g_story_dresses;
    set(ped,sliders,0.2f);set(ped,look,0.3f);
}
int main(){
    // #55, log 19:30:45: written once, not looked at for 1.4 s, the game's values again, then an outfit of the mod's.
    start(1000);do_shape(actor);
    check(!off(actor,sliders,0.9f)&&!off(actor,look,0.7f),"#55 the first write");
    g_now+=1.443;game_dress(actor,false);do_shape(actor);
    g_now+=0.03;g_gt_pend=2;game_dress(actor,false);do_shape(actor);
    g_now+=0.121;do_shape(actor);
    g_now+=0.108;g_gt_pend=-1;game_dress(actor);do_shape(actor);
    g_now+=tick;set(actor,sliders,0.2f);set(actor,look,0.3f);do_shape(actor);
    quiet(4);
    check(!off(actor,sliders,0.9f),"#55 the sliders come back after the load");
    check(!off(actor,look,0.7f),"#55 the look's body comes back after the load");
    printf("#55: %d of 20 sliders and %d of 40 look values off\n",off(actor,sliders,0.9f),off(actor,look,0.7f));

    // An older log (#102) 14:30:54: over the load the game writes three times within 50 ms, the outfit is on 1.3 s later.
    start(1001);g_gt_pend=1;do_shape(actor);
    for(int i=0;i<3;++i){g_now+=0.025;set(actor,range(1,10),0.2f);do_shape(actor);}
    quiet(1.3);g_gt_pend=-1;game_dress(actor);do_shape(actor);quiet(30);
    check(!off(actor,sliders,0.9f)&&!off(actor,look,0.7f),"#102 everything is back 30 s after the load");

    // #29 and #80, F5's copy: dressed again and again in its first seconds. Its dresses are not counted.
    start(1002);quiet(1);
    body[2000]=body[actor];g_subj.on=g_subj.look_in=true;g_subj.who=g_subj.real_who=1;g_subj.ptr=2000;g_subj.since=g_now;
    for(double wait:{0.0,0.05,0.04,0.9,0.05,0.3,0.05}){g_now+=wait;game_dress(2000,false);do_shape(2000);}
    check(!g_subj.shaped,"the copy is not taken for finished while the game has its sliders");
    quiet(5);
    check(!off(2000,sliders,0.9f)&&!off(2000,look,0.7f),"F5's copy gets the sliders and the look's body");
    check(g_subj.shaped&&g_subj.let.empty(),"and is then recorded with all of them");
    g_subj={};

    // F5's copy, and the game holds some of the look's values for good: still, moving, or set back after every write. The
    // copy is finished as soon as it was with 0.41.2 (1.1 s), and the later asks do not take that back.
    struct Hold{const char* name;int held;bool moves;double until;};
    for(const auto& h:{Hold{"one value held still",1,false,1e9},{"five values held still",5,false,1e9},{"one value moving",1,true,1e9},
                       {"one value held for 1.5 s",1,false,1.5},{"nothing held",0,false,0}}){
        static uintptr_t copy=2100;++copy;
        start(1006);quiet(1);
        body[copy]=body[actor];for(int i=1;i<=60;++i)body[copy][i]=0.2f;
        g_subj={};g_subj.on=g_subj.look_in=true;g_subj.who=g_subj.real_who=1;g_subj.ptr=copy;g_subj.since=g_now;
        const double came=g_now;double ready=-1;int lost=0,unlisted=0,asks=0;float t=0;
        const auto held=range(21,20+h.held);
        for(int i=0;i<60*12;++i){
            g_now+=1/60.;t+=0.01f;
            if(g_now-came<h.until)set(copy,held,h.moves?0.2f+0.1f*std::sin(t*20):0.2f);
            do_shape(copy);
            if(ready<0&&g_subj.shaped)ready=g_now-came;
            lost+=ready>=0&&!g_subj.shaped;
            // while the game still has a value it is on the list of what is not taken for the character's own, also in the
            // very pass that asks for it
            if(ready>=0&&g_now-came<h.until)for(int id:held){
                const bool listed=std::find(g_subj.let.begin(),g_subj.let.end(),id)!=g_subj.let.end();
                unlisted+=!listed;asks+=std::fabs(body[copy][id]-0.7f)<1e-4f;
            }
        }
        printf("F5's copy, %-26s ready after %.2f s, %d asks after that\n",h.name,ready,asks);
        check(ready>=1.0&&ready<=1.5,h.name);
        check(!lost,"ready stays ready");
        check(!unlisted,"what the game holds is listed as the game's");
        check(off(copy,sliders,0.9f)==0&&off(copy,range(21+h.held,60),0.7f)==0,"everything else is on the copy");
        if(h.until<10)check(!off(copy,held,0.7f)&&g_subj.let.empty(),"and the value comes back when the game lets it go");
        else check(asks<=2*h.held,"two more asks for each value at most");
        g_subj={};
    }
    // Set back a moment after it was won: still not finished before the next ask.
    start(1007);quiet(1);
    body[2200]=body[actor];for(int i=1;i<=60;++i)body[2200][i]=0.2f;
    g_subj.on=g_subj.look_in=true;g_subj.who=g_subj.real_who=1;g_subj.ptr=2200;g_subj.since=g_now;
    {
        const double came=g_now;int early=0;
        for(int i=0;i<60*6;++i){
            g_now+=1/60.;const double at=g_now-came;
            if(at<0.1||(at>0.9&&at<1.0))set(2200,sliders,0.2f);
            do_shape(2200);
            early+=g_subj.shaped&&off(2200,sliders,0.9f);
        }
        check(!early&&g_subj.shaped&&g_subj.let.empty(),"never finished while a slider is still to come back");
    }
    g_subj={};

    // Mission starts, one after the other: each time the values are back within two seconds.
    start(1003);quiet(1);
    int late=0;
    for(int mission=0;mission<30;++mission){
        for(double wait:{0.4,0.06,0.06,0.5}){run(wait,[]{});game_dress(actor,wait<0.1);do_shape(actor);}
        quiet(2);late+=off(actor,sliders,0.9f)+off(actor,look,0.7f);
        quiet(20);
    }
    check(!late,"30 mission starts lose nothing");

    // The character's own values that the game wants otherwise stay the game's, without a word (as before 0.42.0).
    start(1004);
    run(5,[]{set(actor,own,0.1f);});
    const int first=total();
    check(off(actor,own,0.1f)==0||off(actor,own,0.5f)==0,"one side has the own values");
    run(20,[]{set(actor,own,0.1f);});
    check(total()==first,"own values are not fought over");
    for(int again=0;again<5;++again){++g_shape_starts;run(5,[]{set(actor,own,0.1f);});}
    check(total()==first,"and not asked again when F5 opens");

    // Moved by hand in this session: never handed over, whatever else starts anew (as in 0.41.2).
    start(1005);quiet(1);
    g_cc_over[61]=0.8f;cc_retry_slider(61);run(1,[]{body[actor][61]=0.1f;});
    ++g_shape_starts;run(3,[]{});
    check(std::fabs(body[actor][61]-0.8f)<1e-4f,"a slider moved by hand stays");

    // Two sides that take turns. Every rhythm ends, and it stays ended.
    struct Rhythm{const char* name;double every;bool moves,dresses;};
    for(const auto& r:{Rhythm{"every tick",0,false,false},{"every tick, moving",0,true,false},{"every second tick",0.08,false,false},
                       {"8 times a second",0.125,false,false},{"3 times a second",0.3,false,false},{"every 0.7 s",0.7,false,false},
                       {"every 1.1 s",1.1,false,false},{"every 0.7 s, moving",0.7,true,false},
                       {"a dress 7 times a second, as in a log's bed",0.14,false,true}}){
        start(1010);quiet(5);
        const int before=total();
        double next=g_now;int turns=0;
        auto game=[&]{
            if(g_now<next)return;
            next=g_now+r.every;++turns;
            if(r.dresses)++g_story_dresses;
            set(actor,sliders,r.moves?0.2f+0.001f*(turns%50):0.2f);
        };
        run(120,game);
        const int fought=(total()-before)/20;
        const int then=total();
        if(!r.dresses){
            run(120,game);
            check(total()==then,r.name);
            printf("%-45s %4d turns of the game, %3d writes per slider, then none\n",r.name,turns,fought);
            check(fought<=90,"bounded");
        }else{
            next=1e18;quiet(3);  // the game stops: they are back
            check(!off(actor,sliders,0.9f),"back when the dresses stop");
            printf("%-45s %4d turns of the game, %3d writes per slider\n",r.name,turns,fought);
        }
        // F5 opens, or a load: it is asked once more, and is not lost for good.
        next=1e18;++g_shape_starts;quiet(3);
        check(!off(actor,sliders,0.9f),"a fresh start brings them back");
    }

    // An animation is held no longer than three reads for each start, and starts are at most one in two seconds.
    start(1011);quiet(5);
    int before=total();float t=0;
    run(60,[&]{t+=0.01f;set(actor,{1,2,3},0.2f+0.1f*std::sin(t*10));++g_shape_starts;});
    check((total()-before)/3<=31*3,"an animated control: three writes for each start at most");
    printf("animated, a start asked for on every tick for 60 s: %d writes per control\n",(total()-before)/3);
    before=total();
    run(60,[&]{t+=0.01f;set(actor,{1,2,3},0.2f+0.1f*std::sin(t*10));});
    check(total()-before<=3*3,"and without a start none");

    // Another character: their own body, their own values.
    start(1012);quiet(1);
    g_who_played=g_cc_who=JASON;actor=2;g_shape_base=&g_jason_dofs;
    g_jason_dofs={{1,0.4f},{2,0.4f}};g_cc_over={{2,0.6f}};body[2]={{1,0.4f},{2,0.4f}};
    for(int i=0;i<3;++i){g_now+=0.03;set(2,{1,2},0.1f);do_shape(2);}
    quiet(3);
    check(body[2][2]==0.6f&&body[2][1]==0.1f,"Jason's slider comes back, his own value stays the game's");

    printf("%s: %d checks, %d failed\n",failed?"FAIL":"PASS",checks,failed);
    return failed!=0;
}
'''
if "g_shape_starts" not in code.split("int main(){")[0]:
    code = code.replace("int failed=0", "uint32_t g_shape_starts=0;\nint failed=0", 1)  # 0.41.2
if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "return"
        subprocess.run(["c++", "-std=c++20", "-O1", "-x", "c++", "-", "-o", exe], input=code, text=True, check=True)
        subprocess.run([exe], check=True)
