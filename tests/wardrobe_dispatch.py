"""Exercise the actual F5 switch with and without the optional import rows."""
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import sys

root = Path(__file__).resolve().parents[1]
file = 'source/src/creator.inc'
src = (subprocess.check_output(['git', 'show', sys.argv[1]+':'+file], cwd=root, text=True)
       if len(sys.argv)>1 else (root/file).read_text())
body = src.split('void cc_press_do(const CcRow& r, int chip)\n{',1)[1]
start = body.index('    case A_WD_FAVORITES:')
start = body.index('\n    }\n',start)+7
end = body.index('    case A_PE_SAVE:',start)
assert 'case A_AI_MINE:' in body[start:end] and 'case A_WD_PIECE:' in body[start:end]
code = r"""
#include <string>
#include <cstdio>
enum { P_WD=-7, A_WD_KIND=1,A_WD_PIECE,A_WD_NONE,A_WD_OWN,A_WD_DEFAULT,
       A_WD_RESET,A_WD_ALL,A_WD_HAIR_FIT,A_WD_JUMP,A_AI_MINE=930 };
struct {bool on=false;} g_pe;
struct {int page; std::string search;} g_cc;
struct {bool dirty=false;} g_hc_keys;
struct HcCol {bool on=false;};
struct {HcCol t[1];} g_cc_hair;
struct CcRow {int act,arg;};
void cc_touch(){}
bool wd_arg_ok(int i){return i>=0;}
int wd_arg_kind(int i){return i==32?32:0;}
int stock=0, jump=0;
void wd_press(int a,int b,int c){if(a==A_WD_JUMP && b==300 && !c)++jump;}
void su_wardrobe_press(int a,int b,int c,int d){if(c==8 && d==7)stock=a;}
void dispatch(CcRow r,int chip=8){
    const int original=7;
    switch(r.act){
""" + body[start:end] + r"""
    }
}
int main(){
    int done=0;
    for(int page=0;page<5;++page)for(bool npc:{false,true})
    for(int act=A_WD_KIND;act<=A_WD_JUMP;++act)
    for(int arg:{0,19,32,300,399,2024}){
        g_pe.on=npc;g_cc={P_WD-page,""};stock=jump=0;
        dispatch({act,arg});
        if(stock!=act || jump || !g_cc.search.empty()){
            printf("FAIL page=%d npc=%d action=%d argument=%d normal=%d import=%d\n",page,npc,act,arg,stock,jump);
            return 1;
        }
        ++done;
    }
#ifdef MODMEE_LOCAL_GARMENTS
    g_pe.on=false;g_cc={P_WD-3,""};stock=jump=0;
    dispatch({A_AI_MINE,300});
    if(stock || jump!=1 || g_cc.search!="(import)")return 2;
#endif
    printf("PASS %d wardrobe dispatch cases\n",done);
}
"""
with TemporaryDirectory() as tmp:
    out = Path(tmp)/'dispatch'
    for flags in (['-DMODMEE_LOCAL_GARMENTS'],[]):
        subprocess.run(['c++','-std=c++20','-x','c++',*flags,'-o',out,'-'],input=code,text=True,check=True)
        subprocess.run([out],check=True)
