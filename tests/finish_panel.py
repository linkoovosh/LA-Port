"""Exercise the real F5 rows, guards, slider math and mixed shape action for both leads."""
from pathlib import Path
import subprocess,tempfile
src=Path(__file__).resolve().parents[1]/'source/src'
editor=(src/'creator.inc').read_text()
def part(start,stop):
    a=editor.index(start)
    return editor[a:editor.index(stop,a)]
code=r'''
#include <cassert>
#include <filesystem>
#include <fstream>
#include "core/view.hpp"
#include "core/shape_library.hpp"
namespace finish=modmee::finish;
finish::Settings g_finish;
constexpr unsigned PERSCHAR_LUCIA=1,PERSCHAR_JASON=2;
unsigned g_cc_who=1;
enum {A_NONE,A_FINISH,A_FINISH_OPEN,A_SHAPES_APPLY,A_SHAPES_REFRESH,A_SHAPES_HIDE,A_SHAPES_BLEND,P_BODY};
struct {int page=P_BODY;bool cmp=false;} g_cc;
struct {bool on=false;} g_pe,g_su_surp;
struct {bool on=true,cross=false;unsigned who=1;} g_subj;
struct CcDoll{enum {On}st=On;bool model=false,veiled=false,want=false;unsigned want_who=0;} g_doll;
bool g_cf_dirty=false,g_load_now=false,g_load_screen=false,g_wear_cross=false,g_bs_on=false;
bool su_look_busy(bool){return false;} bool lc_unconfirmed(){return false;}bool fc_pending(){return false;}
bool cc_face_wait(){return g_doll.want;}
std::filesystem::path g_dir;
std::string g_cc_note;
struct Snap {finish::Settings before;std::string what;};
std::vector<Snap> g_cc_undo;
int g_cc_undo_key=0;
void cc_mark(int k){if(g_cc_undo_key!=k)g_cc_undo.push_back({g_finish,{}});g_cc_undo_key=k;}
void cc_touch(){}
std::string cc_flags(int,int){return {};}
bool cg_has(unsigned){return true;}
float value=0;
float cg_pair(unsigned,unsigned){return value;}
void cg_pair_range(unsigned,unsigned,float& lo,float& hi){lo=0;hi=1;}
void cg_pair_add(unsigned,unsigned,float d,bool){value+=d;}
''' + part('void cc_row_slider(', '// the skin tone slider') + part('void cc_row(CcView& v, int kind','// clothmesh.inc: no shape') + r'''
#include "shape_library.inc"
std::string finish_status(){return {};}
namespace surface {int automatic(){return finish::Athletic;}}
''' + part('bool g_finish_open=false;', 'void cc_build(CcView& v)') + part('void cc_set_row(', '    if (r.act == A_FS') + part('    cc_mark(r.act * 4096', '    case A_FS: {') + part('    case A_FINISH: {', '    case A_CF: {') + r'''
    }
}
int main(){
    for(bool male:{false,true}){
        g_cc_who=g_subj.who=male?2:1;g_finish={};
        g_finish_open=true;
        CcView view;
        finish_rows(view);
        int count=0;
        for(auto& row:view.rows) if(row.act==A_FINISH){
            int i=row.arg;
            assert(row.kind==1 && row.transaction==g_cc_who && !row.changed);
            cc_set_row(row,true,1,0,false);
            assert(g_finish.v[i]==finish::high(i,male));
            cc_set_row(row,true,0,0,false);
            assert(g_finish.v[i]==finish::low(i));
            cc_set_row(row,false,0,0,true);
            assert(g_finish==finish::Settings{});
            g_subj.who=3;
            cc_set_row(row,true,.1f,0,false);
            assert(g_finish==finish::Settings{});
            g_subj.who=g_cc_who;
            ++count;
        }
        assert(count==(male?13:15));
        g_cc_undo.clear();
        auto& lib=shape_library::active();
        lib.shown=true;lib.strength=1;
        modmee::shapes::Shape shape;
        std::string prefix=male?"Modmee shape 1 male":"Modmee shape 1 female";
        assert(shape.read(prefix+"\nTest\ngcmuscleback 0.8\n@3 120\n@10 6\n@13 60\nend\n",male));
        lib.entries.push_back(shape);
        view.rows.clear();shape_library::rows(view);
        value=0;
        shape_library::press(view.rows.back(),-1);
        assert(g_cc_undo.size()==1 && g_cc_undo.back().before==finish::Settings{} && value==.4f);
        assert(g_finish.v[finish::Tier]==(male?finish::Abs:finish::Ripped));
        assert(g_finish.v[finish::ThighL]==110 && g_finish.v[finish::Tan]==30);
        ++lib.revision;
        shape_library::press(view.rows.back(),-1);
        assert(g_cc_undo.size()==1);
    }
    puts("PASS 28 F5 sliders, two leads, reset, wrong character, grouped half blend and stale row");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'panel'
    subprocess.run(['clang++','-std=c++20','-fsanitize=address,undefined','-I',str(src),'-x','c++','-','-o',exe],input=code,text=True,check=True)
    subprocess.run([exe],check=True)
