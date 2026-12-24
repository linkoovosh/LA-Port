"""Replay a missing private hairstyle through the production wardrobe transaction."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

root=Path(__file__).resolve().parents[1]
fixture=(root/'tests/garment.py').read_text()
exec(fixture[:fixture.index('with TemporaryDirectory() as d:')])
code=code[:code.index('int main(')]
code=code.replace('int wd_kind_of(uint32_t h){','int wd_kind_of(uint32_t h){ if(h==0x1111abcd)return 31;')
code+=r"""
int main(){
    constexpr Item hair{0x1111abcd,WD_BASE},shop{0x1db87671,WD_BASE},uniform{0x22333444,9};
    WdExtra x{}; x.h=hair.h; x.model=71; x.sex=2; x.kind=31;
    g_wd_extra_of[x.h]=static_cast<uint32_t>(g_wd_extra.size());g_wd_extra.push_back(x);
    const Outfit scene={{11,4},{55,5},uniform};
    auto tick=[](double dt){g_now+=dt;garment::tick(true);};
    for(int mode=0;mode<10;++mode){
        garment::tick(false);
        g_wear={}; ++g_wd_gen;
        g_wear.kinds[31]={hair};g_wd_owner[71].in=false;
        g_gt_game.clear(); g_game_cut=false; actor=123; worn=scene;
        const unsigned before=applies;
        tick(10);
        assert(!garment::pending() && applies==before && worn==scene);
        g_wd_owner[71].in=true;
        tick(3);
        assert(garment::pending() && queue.back()==hair && contains(queue,uniform.h));
        switch(mode){
            case 0: break;
            case 1: ++g_load_over_gen;break;
            case 2: ++actor;break;
            case 3: ++g_story_dresses;break;
            case 4: ++g_outfit_epoch;break;
            case 5: ++g_wd_gen;break;
            case 6: g_game_cut=true;break;
            case 7: worn.push_back(shop);break;
            case 8: ++worn.back().v;break;
            case 9: queue.pop_back();break;
        }
        const auto prior=worn;
        tick(.2);
        assert(!garment::pending());
        if(mode)assert(applies==before && worn==prior);
        else {
            assert(applies==before+1 && worn.back()==hair);
            auto expected=scene; expected.push_back(hair);
            for(int j=0;j<500;++j)tick(.1);
            assert(applies==before+1 && worn==expected && !garment::pending());
            // Recovery follows readiness transitions, not repeated outfit requests.
            g_wd_owner[71].in=false;worn=scene;tick(3);
            g_wd_owner[71].in=true;tick(3);tick(.2);
            assert(applies==before+2 && worn==expected);
        }
    }
    puts("PASS streamed style recovery with mission clothing, 500 idle ticks, owner reload and nine interruptions");
}
"""
with TemporaryDirectory() as d:
    exe=Path(d)/'persistence'
    subprocess.run(['clang++','-std=c++20','-O0','-I',str(src),'-x','c++','-','-o',str(exe)],input=code.encode(),check=True)
    subprocess.run([str(exe)],cwd=d,check=True)
