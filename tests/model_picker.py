"""Exercise F5 picker code against disposable slot catalogues."""
from pathlib import Path
import subprocess
import tempfile
src=Path(__file__).resolve().parents[1]/'source/src'
s=(src/'imported.inc').read_text()
picker=s[s.index('int choice=-1;'):s.index('    if(action!=981')]+'}\n'
picker='namespace row {'+s[s.index('bool lead()'):s.index('bool quiet_world()')]+'}\n'+picker
cpp=r'''
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <cassert>
#include "core/model_list.hpp"
#include "characters/slot_kits.inc"
namespace fs=std::filesystem;
fs::path g_dir=fs::current_path();
int PERSCHAR_LUCIA=1,PERSCHAR_JASON=2,g_cc_who=1,g_who_played=1,sex=1;
bool g_npc_browse=false;int wd_body_sex(){return sex;}
bool picker=false,blocked32[8]{};
modmee::models::Slot library[8];
std::string note,g_cc_note;
struct {bool cross=false;}g_subj;
struct {bool on=false;}g_pe;
struct {int get(){return 1;}}g_host;
namespace modmee::compat { bool models(int){return true;} }
struct {
    bool waiting=false;
    bool pending()const{return waiting;}
    bool busy()const{return waiting;}
    unsigned sequence()const{return 18;}
    void cancel(){waiting=false;}
}importSwitch;
void release(){}
namespace panel {void hide(){}}
void logf(const char*,...){}
uint64_t ms=10000;
uint64_t GetTickCount64(){return ms;}
struct Row{int act,arg;std::string text,value;int transaction=0,pic=-1;};
struct CcView{std::vector<Row> rows;};
void cc_row(CcView& v,int,const std::string& t,int act=0,int arg=0,const std::string& value={},bool=false){
    v.rows.push_back({act,arg,t,value});
}
''' + picker + r'''
int main(){
    auto has=[](int a,int i,const std::string& status=""){
        CcView v;rows(v);
        for(auto& r:v.rows)if(r.act==a && r.arg==i && (status.empty()||status==r.value))return true;
        return false;
    };
    assert(!has(985,0));
    for(int i:{0,2,5}){
        const auto root=folder()/std::to_string(i);
        fs::create_directories(root/"pack");
        for(auto file:{"modmee_people.txt","modmee.log","pack/verified.txt","custom.txt"})
            std::ofstream(root/file)<<"Local|model";
        if(i!=5)std::ofstream(g_dir/("modmee_character_"+std::to_string(i)+".asi"))<<"fixture";
    }
    std::ofstream(folder()/"selected.txt")<<"2 "<<kit32[2];
    ms+=501;assert(has(981,2,"Keep inventory"));
    press(985,0);assert(has(986,0,"Ready")&&has(986,2,"Selected")&&has(986,5,"Check files"));
    std::ofstream(folder()/"0/CREDIT.txt")<<"Synthetic credit";
    fs::rename(folder()/"0/modmee.log",folder()/"0/held.log");ms+=501;
    assert(has(986,0,"Restart needed")&&library[0].credit=="Synthetic credit");
    press(986,0);assert(note.find("Restart")!=std::string::npos&&choice==2);
    fs::rename(folder()/"0/held.log",folder()/"0/modmee.log");note.clear();
    auto link=folder()/"0/retry-for.txt";
    std::ofstream(link)<<"2 "<<kit32[2];ms+=501;
    assert(has(986,0,"Selected")&&!has(986,2)&&has(981,0));
    assert(!library[2].ready); // Never try to pre-stage the hidden original.
    library[0].meshes=0;library[2].meshes=3;ms+=501;
    assert(has(986,2,"Selected")&&!has(986,0)&&has(981,2));
    library[2].worked=true;library[0].meshes=3;ms+=501;
    assert(has(986,2,"Selected")&&!has(986,0)&&has(981,2));
    library[2].worked=false;library[0].meshes=library[2].meshes=-1;
    puts("PASS restart notice and previously played slot before unplayed 3 of 3 retry");
    int older[8]={4,6,0,1,-1,-1,-1,5};
    for(int mask=0;mask<256;mask++){
        modmee::models::Slot slots[8];
        for(int i=0;i<8;i++){
            slots[i].installed=true;slots[i].ready=(mask>>i)&1;
            slots[i].meshes=i==4?3:i==2?0:-1;
        }
        int pick=2;
        modmee::models::groupCopies(slots,older,pick);
        assert(pick==((mask&16)?4:(mask&1)?0:2));
        assert(slots[pick].installed);
    }
    puts("PASS verified resident model wins over empty replacement, 256 slot availability masks");
    for(int known=-1;known<=3;++known)for(int used=0;used<=3;++used)
    for(int n=0;n<=3;++n)for(int loaded=0;loaded<=3;++loaded)for(int ref=0;ref<=2;++ref){
        modmee::models::Slot item;
        item.retry=item.ready=true;item.meshes=known;item.reason="waiting";
        const bool pending=item.emptyRequest(n,loaded,used,ref);
        const bool complete=known==0 && n==3 && loaded==3 && ref==1;
        assert(pending==(complete && !used));
        if(pending)assert(item.status(false)=="0 / 3");
        if(complete && used==3)assert(item.meshes==3 && item.reason.empty());
    }
    puts("PASS 960 mesh rechecks including new loads, stale handles and late delivery");
    std::ofstream(link)<<"2 "<<kit32[3];ms+=501;
    assert(has(986,2)&&library[2].ready);
    fs::remove(link);ms+=501;assert(has(986,2));press(986,2);
    press(986,5);assert(choice==2 && !note.empty());
    press(986,0);ms+=501;assert(choice==0&&has(981,0)&&picker&&note.empty());
    importSwitch.waiting=true;
    press(986,2);assert(choice==0&&has(983,0)&&!has(985,0));
    importSwitch.waiting=false;
    blocked32[0]=true;library[0].reason="Previous model still in use";
    ms+=501;assert(!has(981,2)&&choice==0);assert(has(986,0,"Unavailable"));
    press(986,0);assert(choice==0 && note.find("Previous model")!=std::string::npos);
    blocked32[2]=true;ms+=501;assert(has(986,5,"Check files")&&choice==0);
    assert(!has(981,2));g_cc_who=2;assert(!has(985,0));g_who_played=2;assert(!has(985,0));
    sex=2;assert(has(985,0));g_npc_browse=true;assert(!has(985,0));
    g_npc_browse=false;g_pe.on=true;assert(!has(985,0));
    puts("PASS direct model picker, duplicate labels, session choice, missing module, pending, held, exhausted and lead switch");
}
'''
with tempfile.TemporaryDirectory() as d:
    out=Path(d)/'picker'
    subprocess.run(['clang++','-std=c++20','-I',src,'-fsanitize=address,undefined','-x','c++','-','-o',out],
                   input=cpp.encode(),cwd=d,check=True)
    subprocess.run([out],cwd=d,check=True)

# The picker as the core builds it (MODMEE_LOCAL_GARMENTS): Remove on the Character page list (models/slots.hpp).
# Synthetic slots in a temporary folder; loaded / in-use are fixture switches, never the game's.
remove_main=r'''
bool g_inuse[8]{},g_loaded[8]{};
int main(){
    namespace sl=mgs::models::slots;
    sl::loadedHook=[](int n){return n>=0&&n<8&&g_loaded[n];};
    sl::inUse=&slotInUse;  // as the core sets it (imported.inc slotHook)
    auto find=[](int a,int i){CcView v;rows(v);for(auto& r:v.rows)if(r.act==a&&r.arg==i)return r;return Row{-1,-1};};
    auto has=[&](int a,int i){return find(a,i).act==a;};
    auto backups=[](int n){
        int k=0;std::error_code ec;
        for(auto& e:fs::directory_iterator(folder()/"removed",ec))k+=sl::backupName(e.path().filename().string(),n);
        return k;
    };
    for(int i:{0,2,3,5}){
        const auto root=folder()/std::to_string(i);
        fs::create_directories(root/"pack");
        for(auto file:{"modmee_people.txt","modmee.log","pack/verified.txt"})std::ofstream(root/file)<<"x";
        std::ofstream(root/"custom.txt")<<(i==5?"Firefighter":i==3?"Miku":"Trevor");
        if(i!=5)std::ofstream(g_dir/("modmee_character_"+std::to_string(i)+".asi"))<<"fixture";
    }
    std::ofstream(folder()/"selected.txt")<<"2 "<<kit32[2];
    ms+=501;
    assert(has(981,2)&&find(988,2).text=="Remove Trevor  #2"&&find(988,2).value=="Moves it to a backup folder");
    // Twice within 4 s; a late second press only arms again.
    press(988,2);assert(find(988,2).text=="Press again to remove Trevor  #2"&&fs::is_directory(folder()/"2"));
    ms+=4001;assert(find(988,2).text=="Remove Trevor  #2");
    press(988,2);press(988,2);
    assert(!fs::exists(folder()/"2")&&!fs::exists(g_dir/"modmee_character_2.asi")&&backups(2)==1);
    assert(note=="Trevor removed. Slot 2 is free."&&g_cc_note==note);
    assert(!has(986,2)&&!has(981,2)&&!has(988,2)&&has(981,0)&&find(988,0).text=="Remove Trevor");  // listed again at once
    // A character that cannot load (no module) is removed through its list entry.
    press(985,0);press(986,5);assert(choice==0&&find(988,5).text=="Remove Firefighter");
    press(988,5);press(988,5);assert(!fs::exists(folder()/"5")&&backups(5)==1&&!has(986,5));
    // Loaded by the game: the module moves now, the folder at the next start; not listed while it waits.
    g_loaded[3]=true;press(986,3);assert(choice==3);
    ms+=2001;assert(find(988,3).value=="Frees at next game start");
    press(988,3);press(988,3);
    assert(fs::is_regular_file(folder()/"3"/"remove-pending.txt")&&!fs::exists(g_dir/"modmee_character_3.asi")&&backups(3)==1);
    assert(note=="Miku removed. Restart the game to free slot 3."&&!has(986,3)&&!has(981,3)&&!has(988,3)&&choice==0);
    // Never the character in use, never during a switch, never across leads or in the photo editor.
    g_inuse[0]=true;ms+=501;assert(has(981,0)&&!has(988,0));
    press(988,0);press(988,0);assert(fs::is_directory(folder()/"0"));
    sl::inUse=nullptr;press(988,0);press(988,0);assert(fs::is_directory(folder()/"0"));sl::inUse=&slotInUse;
    g_inuse[0]=false;importSwitch.waiting=true;assert(!has(988,0));press(988,0);press(988,0);
    assert(fs::is_directory(folder()/"0"));
    importSwitch.waiting=false;g_subj.cross=true;press(988,0);press(988,0);assert(fs::is_directory(folder()/"0"));
    g_subj.cross=false;
    // The converter's lock: refused with a reason, nothing moved.
    fs::create_directory(folder()/".install-0");press(988,0);press(988,0);
    assert(fs::is_directory(folder()/"0")&&note=="The converter is writing slot 0. Try again when it finishes.");
    fs::remove(folder()/".install-0");
    puts("PASS Character page Remove: twice within 4 s, unloadable entries, loaded slots wait for the next start, in-use, switch and lock refusals");
}
'''
head=cpp[:cpp.index('int main(){')]
with tempfile.TemporaryDirectory() as d:
    out=Path(d)/'remove'
    source='#include "models/slots.hpp"\nbool slotInUse(int);\n'+head+'bool slotInUse(int i){extern bool g_inuse[8];return i>=0&&i<8&&g_inuse[i];}\n'+remove_main
    subprocess.run(['clang++','-std=c++20','-pthread','-DMODMEE_LOCAL_GARMENTS','-I',src,'-fsanitize=address,undefined',
                    '-x','c++','-','-o',out],input=source.encode(),cwd=d,check=True)
    subprocess.run([out],cwd=d,check=True)
