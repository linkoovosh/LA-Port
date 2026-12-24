"""Timed regression for the Basketball Casual incident using two synthetic outfits.
Only elapsed event times come from the report. No user assets or profiles.
The guard, active look, collection delivery and profile writer come from production.
The game, actors and loader are doubles. Run with python3 -B tests/jason_timeline.py."""
from pathlib import Path
import subprocess, sys, tempfile
sys.path.insert(0, str(Path(__file__).resolve().parent))
from jason_retry import code,src
main = r'''
int main() {
    // Milliseconds relative to the first Basketball Casual request. The 28
    // stop times are passive observation points. Native resets are inputs
    // in one stress arm only. Never force the observed failures as outputs.
    const int probe[]={5765,12361,20057,23880,26637,29370,32465,37572,
        41022,43827,46296,48833,54326,59848,62659,65661,67492,69702,
        73008,76068,78335,84553,94654,378545,381353,384056,386385,389813};
    const int resets[]={23736,26082,28676,31392,39943,43099,46091,48315,
        53852,62040,64719,69578,71932,75081,78146,83572,94351,380748,383373,386298,388817};
    struct Request {int ms;bool first,blocked;};
    // Two synthetic adult outfits stand in for the real donors. The 67378
    // event comes from a Copy Everything action without a matching ask log.
    const Request picks[]={{0,true,false},{610,true,true},{4634,false,false},
        {4637,true,true},{10599,false,false},{19684,true,false},
        {36785,false,false},{58232,true,false},{67378,true,false},{373120,false,false}};
    for(int stress=0;stress<=1;++stress) for(int step:{10,16,33,50,100}) {
        init(); ol_ask(2,123,"previous");run();
        assert(ol_on() && wearing(B));
        auto previous=bytes(ol_file(J));
        const auto played=g_ol.played;
        editor_open();g_subj.on=true;
        const auto begin=g_now;
        int observed=0,blocked=0,accepted=0,restored=0,misses=0,wrong=0,busy=0;
        bool first=false;
        for(int t=0;t<=395000;++t) {
            if(t%step==0) {
                g_now=begin+t/1000.;
                ol_tick();orig_tick_one(orig_due_of(J));
            }
            if(t==3540) {
                assert(wearing(A) && ol_on());
                worn=A;worn[1]={0xb9bab173,base};worn[2]={0x25789079,base};
                worn.push_back(clothes[1]);
            }
            if(stress) for(auto at:resets) if(t==at) {native();++restored;}
            for(auto event:picks) if(t==event.ms) {
                g_now=begin+t/1000.;
                if(event.blocked) {
                    assert(ol_pick_blocked());++blocked;
                    if(t==610) waiting=false;
                    continue;
                }
                if(ol_pick_blocked()){++misses;continue;}
                first=event.first;
                record={123,1,1,first ? A : B,sliders,true};
                record.items.insert(record.items.end(),clothes.begin(),clothes.end());
                waiting=(t==0);
                ol_ask(2,123,first?"first":"second");
                ++accepted;
            }
            for(int at:probe) if(t==at) {
                ++observed;
                if(ol_busy()) ++busy;
                if(!wearing(first?A:B)) ++wrong;
                assert(bytes(ol_file(J))==previous);
                assert(g_ol.played.source==played.source && g_ol.played.actor==played.actor && g_ol.played.load==played.load);
            }
        }
        printf("step %d ms, injected redresses %d, accepted %d, busy guarded %d, unexpected blocks %d, probes %d, pending %d, body different %d, final match %d, available %d\n",
            step,restored,accepted,blocked,misses,observed,busy,wrong,int(wearing(B)),int(!ol_pick_blocked()));
        fflush(stdout);
        if (!stress) assert(!wrong);
        assert(accepted==8 && blocked==2 && !misses && observed==28);
        assert(ol_on() && wearing(B) && g_ol.items==B && !ol_pick_blocked());
        assert(bytes(ol_file(J))==previous);
        ol_ask(2,123,"retry");
        run(32);
        assert(wearing(B) && ol_on() && !ol_pick_blocked());
    }
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'timeline'
    subprocess.run(['clang++','-std=c++20','-O0','-fsanitize=address,undefined','-I',src,'-x','c++','-','-o',exe],
        cwd=tmp,input=code[:code.index('int main(){')]+main,text=True,check=True)
    subprocess.run([exe],cwd=tmp,check=True)
