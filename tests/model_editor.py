"""Replay the live model editor without a game window. Stub only platform IO."""
from pathlib import Path
import subprocess
import tempfile

src=Path(__file__).resolve().parents[1]/'source/src'
def part(file,start,end):
    s=(src/file).read_text()
    i=s.index(start)
    return s[i:s.index(end,i)]
code=r"""
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <atomic>
#include <mutex>
#include "core/model_body.hpp"
#include "core/regional.hpp"
#include "core/model_list.hpp"
#include "core/panel.hpp"
#include "core/view.hpp"
#include "appearance_session.hpp"
using HWND=int;
using DWORD=unsigned;
constexpr int WM_NULL=0,VK_ESCAPE=1,VK_UP=2,VK_DOWN=3,VK_LEFT=4,VK_RIGHT=5,VK_RETURN=6;
constexpr int GENERIC_WRITE=0,CREATE_NEW=0,FILE_ATTRIBUTE_NORMAL=0,MOVEFILE_REPLACE_EXISTING=1,MOVEFILE_WRITE_THROUGH=2;
constexpr FILE* INVALID_HANDLE_VALUE=nullptr;
FILE* CreateFileW(const wchar_t* name,int,int,void*,int,int,void*){return fopen(std::filesystem::path(name).c_str(),"wbx");}
bool WriteFile(FILE* f,const char* data,DWORD len,DWORD* written,void*){*written=fwrite(data,1,len,f);return *written==len;}
bool FlushFileBuffers(FILE*f){return !fflush(f);}
void CloseHandle(FILE*f){fclose(f);}
bool MoveFileExW(const wchar_t* tmp,const char* dest,int){return !rename(std::filesystem::path(tmp).c_str(),dest);}
void DeleteFileW(const wchar_t* name){std::filesystem::remove(name);}
void PostMessageW(int,int,int,int){}
struct CcKey{} g_story_key;
int key=0;
bool cc_key(int n,CcKey&,bool){if(n==key){key=0;return true;}return false;}
std::atomic<int> g_cc_wnd{0};
struct {std::mutex mx;std::vector<CcEv> ev;CcView view;} g_ccui;
struct {int editor_vk=7;}g_cfg;
constexpr int VK_PRIOR=9,VK_NEXT=10,VK_DELETE=11,A_NONE=0;
bool g_import_panel=false;
struct CcCam {int view=0;bool held=false;float dist=1.25f;}g_ccam;
uintptr_t real_player_ptr(){return 77;}
void cc_cam_view(int i){g_ccam.view=i;}
void cc_cam_close(){}void cc_cam_tick(uintptr_t i){assert(i==65||i==77);}
void cc_cam_turn(float,float){}void cc_cam_zoom(float){}
struct CcPadHit{bool a=false,b=false,lb=false,rb=false,up=false,dn=false,lf=false,rt=false,toggle=false;float turn=0,zoom=0;};
CcPadHit cc_pad_tick(bool,bool){return {};}
bool frame_set(uintptr_t m,float){assert(m==65||m==77);return true;}
namespace visual{
struct {uintptr_t model=65;int lead=1;bool hidden=true;}view;
int exits=0;bool ours(decltype(view)){return true;}bool original(decltype(view)){return true;}
bool live(){return view.model!=0;}
void leave(const char*){exits++;view.model=0;}
}
std::filesystem::path folder(){return std::filesystem::current_path();}
int bank=2,g_load_over_gen=7,PERSCHAR_LUCIA=1,PERSCHAR_JASON=2;
bool editAfterLoad=true,g_load_black=false,g_load_screen=false,g_bs_sq=false,g_bs_sv=false;
double g_now=0;
struct {double t;int gen,who,key;}g_story_open;
bool in_load(){return false;}bool gameFront(){return true;}
modmee::models::Slot library[8];
modmee::motion::Body leadBody{};
void reset_model_mesh(){}
struct {bool open=false;}g_cc;
int g_who_played=1;
uint64_t GetTickCount64(){return 2000;}
int GetAsyncKeyState(int){return 0;}
bool continuous=false;
bool observed(CcView& dst,CcView&& src){
 if(continuous)assert(dst.open&&src.open);
 return publish_panel(dst,std::move(src));
}
#define publish_panel observed
void logf(const char*,...){}
namespace model_mesh{
const char* failure="";
struct {unsigned mask=0;uint64_t hash=0;}regions;
void prepare(int){regions.mask=4094;}
bool accepted=true;
bool hasBody(const modmee::motion::Body& b){return b[1]||b[2]||b[0];}
bool preview(const modmee::motion::Body&,int){return accepted;}
}
""" +part('creator.inc','struct CcName {','bool g_cc_ctl_v2')+part('creator.inc','struct CcPair {','const CcPair* cc_pair_of(')+part('creator.inc','void cc_row_slider(','// the skin tone slider')+part('creator.inc','void cc_row(CcView& v, int kind,','// clothmesh.inc: no shape')+part('fit.inc','struct CfCtl {','constexpr int CF_AXIAL')+part('clothmesh.inc','enum { CM_ALL','constexpr float CM_LO')+part('sculpt.inc','enum { FS_SW','constexpr int FS_N')+r"""
#include "characters/import_panel.inc"
namespace outfits{
struct {std::string message;bool refit=false;int category=-1;}state;int rowArg=-1;
int framing(int){return 1;}void remember(int){}
bool busy(){return false;}
bool act(int action,int k,std::string&,int&){if(action!=2170)return false;rowArg=k;return true;}
void rows(CcView& v){cc_row(v,0,"Shirts",2170,7);}
}
#include "characters/model_editor.inc"
#undef publish_panel
void event(int type,int a=0,float f=0,uint64_t stale=0){
 CcEv e{type,a,f};assert(e.bind(g_ccui.view));
 if(stale)e.view_session=stale;
 g_ccui.ev.push_back(e);studio::update();
}
int main(){
 using namespace studio;
 auto path=folder()/"2/kits/additem-arm3-f/manifest.txt";
 std::filesystem::create_directories(path.parent_path());
 std::ofstream(path)<<"first";
 g_ccui.view.open=true;continuous=true;
 panel::begin(folder()/"custom.txt",appearance::next_sequence());
 panel::show("Loading");
 assert(g_import_panel&&g_ccui.view.busy&&g_ccui.view.import_id==panel::id);
 CcEv click{editor_input::Press,2,0};
 assert(click.bind(g_ccui.view)&&click.act==983);
 g_ccui.ev.push_back(click);
 assert(panel::cancelled());
 g_ccui.view.tabs={"Character","Face","Body","Style"};
 g_ccui.view.rows[2].act=981;
 g_ccam.view=1;g_ccam.dist=1.75f;
 panel::begin(folder()/"custom.txt",appearance::next_sequence(),true);
 g_ccam={};panel::track(true);
 panel::show("Loading again");
 assert(g_ccui.view.tabs.size()==4&&g_ccui.view.inline_load&&g_ccui.view.rows[2].act==983);
 assert(g_ccam.view==1&&g_ccam.dist==1.75f);
 g_ccui.ev.push_back(click);
 assert(!panel::cancelled());
 panel::handedOff();
 update();assert(session&&g_ccui.view.model_edit&&g_ccui.view.open&&g_import_panel);
 assert(g_ccam.view==1&&g_ccam.dist==1.75f&&!g_ccui.view.inline_load);
 assert(g_ccui.view.import_id==session&&session!=panel::id&&!g_ccui.view.busy);
 continuous=false;
 fit::available=1016;update();
 auto first=session;
 int seen[152]{};
 for(int pg=0;pg<PageCount;pg++){
    event(editor_input::Tab,pg);assert(page==pg&&!g_ccui.view.rows.empty());
    for(int i=0;i<int(g_ccui.view.rows.size());i++){
        auto r=g_ccui.view.rows[i];
        if(r.kind!=1||r.act==Regional)continue;
        assert(!r.rest&&r.arg>=0&&r.arg<152);seen[r.arg]++;
        int end=fit::top(r.arg)?fit::top(r.arg):fit::bottom(r.arg);event(editor_input::Slider,i,end>0?1:0);assert(shape[r.arg]==end);
        event(editor_input::Undo);assert(shape[r.arg]==0);
        event(editor_input::Redo);assert(shape[r.arg]==end);
        event(editor_input::Reset,i);assert(shape[r.arg]==0);
    }
 }
 for(int i=0;i<152;i++){if(!seen[i])fprintf(stderr,"missing %d\n",i);assert(seen[i]==1);}
 model_mesh::regions.mask=0;
 event(editor_input::Tab,ClothingPage);
 for(auto& r:g_ccui.view.rows)assert(r.kind!=1);
 event(editor_input::Press,0);assert(outfits::rowArg==7);
 event(editor_input::Tab,FacePage);
 int faces=0;for(auto& r:g_ccui.view.rows)if(r.kind==1)++faces;
 assert(faces==33);
 model_mesh::regions.mask=4094;
 event(editor_input::Tab,BodyPage);
 shape[10]=21;shape[11]=-4;update();
 assert(g_ccui.view.rows[5].value.find("mixed")!=std::string::npos);
 event(editor_input::Slider,5,1);assert(shape[10]==24&&shape[11]==16);
 event(editor_input::Undo);assert(shape[10]==21&&shape[11]==-4&&regions[0].amount==0);
 event(editor_input::Redo);shape[11]+=2;event(editor_input::Reset,5);
 assert(shape[10]==21&&shape[11]==-2);
 event(editor_input::Slider,6,1);assert(shape[20]!=shape[21]);
 event(editor_input::Reset,6);assert(!shape[20]&&!shape[21]);
 puts("PASS imported regional offsets, clamp, mixed, fine edits, zero, undo and redo");
 event(editor_input::Slider,3,1);
 event(editor_input::Save);assert(shape[1]==24&&read(shape));
 for(int k:fit::fatSlots)assert(shape[k]==24);
 event(editor_input::Tab,ClothingPage);
 auto layer=std::find_if(g_ccui.view.rows.begin(),g_ccui.view.rows.end(),[](const CcRow& row){
    return row.kind==1&&row.arg==fit::Layer+6;
 });
 assert(layer!=g_ccui.view.rows.end());
 event(editor_input::Slider,int(layer-g_ccui.view.rows.begin()),1);
 event(editor_input::Save);
 Shape reload{};assert(read(reload)&&reload[fit::Layer+6]==20&&!reload[fit::Layer]);
 model_mesh::regions.mask=0;assert(!read(reload));model_mesh::regions.mask=4094;
 event(editor_input::Tab,BodyPage);
 for(int i=0;i<300;i++){
    key=7;update();assert(!session&&visual::live()&&!g_ccui.view.open&&!g_import_panel);
    key=7;update();assert(session&&visual::live()&&g_ccui.view.model_edit);
 }
 event(editor_input::Reset,3,0,first);assert(shape[1]==24);
 event(editor_input::ResetAll);assert(shape[1]==0);event(editor_input::Undo);assert(shape[1]==24);
 model_mesh::accepted=false;event(editor_input::Slider,3,0);assert(shape[1]==24);
 model_mesh::accepted=true;g_load_black=true;update();assert(!session);g_load_black=false;
 end();visual::view.lead=2;editAfterLoad=true;update();assert(shape[1]==0);
 event(editor_input::Slider,4,1);event(editor_input::Save);assert(shape[2]==24&&read(shape));
 end();visual::view.lead=1;editAfterLoad=true;update();assert(shape[1]==24&&shape[2]==0);
 std::ofstream(path)<<"replacement";assert(!save());end();editAfterLoad=true;update();assert(shape[1]==0);
 g_bs_sq=true;event(editor_input::Character,1);assert(visual::live());g_bs_sq=false;
 event(editor_input::Character,1);assert(!visual::live()&&visual::exits==1&&!session&&!g_ccui.view.open&&g_story_open.who==1);
 visual::view.model=77;visual::view.lead=2;editAfterLoad=true;update();
 event(editor_input::Character,2);assert(g_story_open.who==2);
 puts("PASS continuous F5 handoff, cancel, stale click, normal events, 152 unique slider bindings, reset, Undo/Redo, 300 cycles, both lead profiles and returns");
}
"""
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/'studio'
    subprocess.run(['clang++','-std=c++20','-O1','-I',src,'-x','c++','-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all','-','-o',exe],input=code.encode(),check=True)
    subprocess.run([exe],check=True,cwd=d)
