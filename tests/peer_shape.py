"""Other players' bodies (edshape.inc, fit.inc): each its own shape, by the body, on the real writer and binder. MSVC."""
import subprocess, sys, tempfile
from pathlib import Path
here = Path(__file__).resolve().parent
src = here.parent / 'source/src'
text = (here / 'companion_fit.py').read_text(encoding='utf-8')
space = {'__file__': str(here / 'companion_fit.py')}
argv, sys.argv = sys.argv, sys.argv[:1]
exec(text[:text.index('with tempfile.TemporaryDirectory()')], space)
host = space['host']
host = host[:host.index('int check(int i){')]
host = host.replace('void st_qrot(const float*, const float*,float*){abort();}', r'''void st_qrot(const float* q,const float* v,float* o){
    const float t[3]={2*(q[1]*v[2]-q[2]*v[1]),2*(q[2]*v[0]-q[0]*v[2]),2*(q[0]*v[1]-q[1]*v[0])};
    o[0]=v[0]+q[3]*t[0]+q[1]*t[2]-q[2]*t[1];o[1]=v[1]+q[3]*t[1]+q[2]*t[0]-q[0]*t[2];o[2]=v[2]+q[3]*t[2]+q[0]*t[1]-q[1]*t[0];
}''')
host += r'''
int main(){
    static float fits[2][CF_N]={};
    finish::Settings shape[2];
    assert(shape[0].parse("121 128 82 114 91 88 117 105 99 0 0 0 0 0 0",false));
    fits[0][1]=2;fits[1][1]=-3;fits[1][6]=4;   // the waist of the clothes, the shoulders' width
    auto sync=[&](float r0,float r1){
        g_now+=1;
        ed_shape_sync(g_ed_shapes[0],key(0),shape[0],fits[0],r0);
        ed_shape_sync(g_ed_shapes[1],key(1),shape[1],fits[1],r1);
    };
    auto at=[&](int i,const char* name)->float*{return buf[i].local[st_bone_id(name)];};
    for(int i=0;i<3;++i){fresh(i);for(auto& w:buf[i].world)w[3]=1,w[8]=w[9]=w[10]=1;}
    g_cf_v[1]=9;                                // the played one's own: never on another
    sync(10,-20);
    for(int n=0;n<50;++n){if(n%7==0)fresh(n%2);for(int i=0;i<3;++i)for(auto& w:buf[i].world)w[3]=1,w[8]=w[9]=w[10]=1;for(int i=0;i<3;++i)pose(i);}
    assert(near(at(0,"bm_stomach")[9],1.21f)&&near(at(1,"bm_stomach")[9],1));
    assert(near(at(0,"gm_u01_c_spine0_l")[5],.18f)&&near(at(1,"gm_u01_c_spine0_l")[5],.13f));
    assert(near(at(0,"skel_l_upperarm")[4],.12f)&&near(at(1,"skel_l_upperarm")[4],.12f*(1+.04f/.2f)));
    for(const char* b:{"bm_l_butt","bm_r_butt"})assert(near(at(0,b)[6],.01f)&&near(at(1,b)[6],-.02f));
    assert(near(at(2,"bm_stomach")[9],1)&&near(at(2,"gm_u01_c_spine0_l")[5],.16f)); // nobody's
    assert(near(at(0,"bm_l_butt")[9],1.28f)&&near(at(0,"bm_r_butt")[9],.82f));       // scale and height on one bone
    // said to be as the game's again: the held pose gives its values back
    shape[0]={};memset(fits[0],0,sizeof fits[0]);sync(0,-20);pose(0);
    assert(near(at(0,"bm_stomach")[9],1)&&near(at(0,"gm_u01_c_spine0_l")[5],.16f));
    fresh(0);for(auto& w:buf[0].world)w[3]=1,w[8]=w[9]=w[10]=1;pose(0);assert(near(at(0,"bm_l_butt")[6],0));
    // another body at the same place: nothing of the one before is written to it
    ++epoch[1];fresh(1);pose(1);assert(near(at(1,"gm_u01_c_spine0_l")[5],.16f)&&near(at(1,"bm_l_butt")[6],0));
    sync(0,0);for(auto& w:buf[1].world)w[3]=1,w[8]=w[9]=w[10]=1;pose(1);
    assert(near(at(1,"gm_u01_c_spine0_l")[5],.13f)&&near(at(1,"bm_l_butt")[6],0));
    ed_shape_fault();fresh(1);pose(1);assert(near(at(1,"gm_u01_c_spine0_l")[5],.16f));
    puts("PASS two bodies, each its own shape; held poses, given back, another body, off");
}
'''
vc = r'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
with tempfile.TemporaryDirectory() as tmp:
    (Path(tmp) / 'peer.cpp').write_text('#undef NDEBUG\n#define NOMINMAX\n#include <cmath>\n#include <algorithm>\n' + host, encoding='utf-8')
    (Path(tmp) / 'peer.bat').write_text(f'@call "{vc}" >nul\n@cl /nologo /std:c++20 /EHa /utf-8 /DNEW /I"{src}" /I"{here}" peer.cpp /Fe:peer.exe && .\\peer.exe\n')
    sys.exit(subprocess.run(['cmd', '/c', r'.\peer.bat'], cwd=tmp).returncode)
