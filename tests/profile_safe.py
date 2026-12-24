"""Nobody loses the saved character.

* An unreadable profile (damaged, or held by another program when the character came up): 0.41.2 paused saving for that
  character for good, so every later edit was lost at the end of the game. The file is never written over; now it is read
  again while nothing was edited. At the first edit a damaged one is kept under a second name and saving goes on. One that
  was only held and is whole comes back, and what was changed meanwhile becomes a saved character (F5).
* Compare (the character without the edits) held while the other character comes up: 0.41.2 saved the plain values.
* A person of the world with only a new skin tone: saved, but dropped when the file was read at the next start.

The production save, load, retry and character change run here over small stand-ins."""
from pathlib import Path
from tempfile import TemporaryDirectory
import re
import subprocess

root = Path(__file__).resolve().parents[1]
src = root / "source" / "src"
plugin = (src / "plugin.cpp").read_text()
creator = (src / "creator.inc").read_text()


def cut(a, b, s=creator, optional=False):
    if optional and a not in s:
        return ""
    i = s.index(a)
    return s[i:s.index(b, i)]


old = "void cc_file_retry()" not in creator
loop = creator[creator.index('    tk_lap("body and fit");\n') + len('    tk_lap("body and fit");\n'):]
loop = loop[:loop.index("    static CcKey kup")]
kept = re.search(r"if \((!e\.ctl\.empty\(\) \|\| e\.size > 0 \|\| .*?)\) \{", creator).group(1)
clear = re.search(r"const bool clear = (.*?);", creator).group(1)
code = r"""
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include "core/document.hpp"
using DWORD=unsigned long;
constexpr DWORD ERROR_FILE_NOT_FOUND=2,ERROR_PATH_NOT_FOUND=3,ERROR_ACCESS_DENIED=5,ERROR_SHARING_VIOLATION=32,ERROR_LOCK_VIOLATION=33,
    ERROR_FILE_EXISTS=80,ERROR_ALREADY_EXISTS=183;
constexpr int MOVEFILE_WRITE_THROUGH=8,WD_N=39;
constexpr uint32_t PERSCHAR_LUCIA=0xd058819f,PERSCHAR_JASON=0x072b3ff4;
DWORD last=0;
double g_now=100,held=0;
DWORD GetLastError(){return last;}
void Sleep(int ms){held-=ms/1000.;}
FILE* _wfopen(const char* p,const wchar_t*){
    if(held>0){last=ERROR_SHARING_VIOLATION;return nullptr;}
    FILE* f=fopen(p,"rb");if(!f)last=ERROR_FILE_NOT_FOUND;return f;
}
bool MoveFileExW(const char* a,const char* b,int){
    if(held>0){last=ERROR_SHARING_VIOLATION;return false;}
    if(!std::filesystem::exists(a)){last=ERROR_FILE_NOT_FOUND;return false;}
    if(std::filesystem::exists(b)){last=ERROR_ALREADY_EXISTS;return false;}
    return !std::rename(a,b);
}
template<class... T> void logf(const char*,T...){}
std::filesystem::path g_dir;
uint32_t g_cc_who=PERSCHAR_LUCIA,g_who_played=PERSCHAR_LUCIA;
std::filesystem::path cc_char_file(){return g_dir/(g_cc_who==PERSCHAR_JASON?"jason.txt":"lucia.txt");}
std::map<std::filesystem::path,modmee::Document> cc_pending_files;
bool cc_file_blocked=false,g_cc_dirty=false,g_cc_retry_all=false,whole=false;
double cc_file_again=0,g_cc_save_at=0,g_shape_hold=0;
std::string g_cc_note;
uint32_t g_character_revision[2]{};
int g_cc_skin=0;                     // stands for everything that can be edited
struct{bool loaded=true,cmp=false;}g_cc;
struct{int steps=0;void clear(){steps=0;}}g_cc_undo,g_cc_redo;
double g_cc_slots_at=0;
std::vector<std::pair<uint32_t,float>> dofs;
const std::vector<std::pair<uint32_t,float>>* g_shape_base=&dofs;
uint32_t g_shape_starts=0;
bool lc_unconfirmed(){return whole;}
bool fc_pending(){return false;}
bool cc_ui3_on(){return true;}
std::filesystem::path cc_slot_file(int n){return g_dir/"modmee_saved"/((g_cc_who==PERSCHAR_JASON?"jason_":"lucia_")+std::to_string(n)+".txt");}
bool room=true;  // modmee_saved takes a new file
void lc_cancel(){} void fc_cancel(const char*){} void su_prev_back(const char*){} void cc_ctl_load(){} void wd_sex_sync(){}
struct CcSnap{int skin;};
CcSnap g_cc_cmp_keep;
CcSnap cc_snap_take(){return {g_cc_skin};}
CcSnap cc_snap_base(){return {0};}
void cc_snap_put(const CcSnap& s,bool){g_cc_skin=s.skin;}
const void* g_cc_saving=nullptr;  // save_worker=0 here: tests/save_beside.py runs the file lane
bool cc_save_beside(){return false;} void cc_save_take(){} void cc_save_settle(const std::filesystem::path* =nullptr){} void tk_lap(const char*){}
bool cc_save_to(const std::filesystem::path& file,bool slot,bool replace=true){
    if(slot ? !room || (!replace && std::filesystem::exists(file)) : held>0)return false;
    std::ofstream(file)<<modmee::Document::header<<"\nsize 1.0000\nskin "<<g_cc_skin<<"\n"<<modmee::Document::trailer<<"\n";
    return true;
}
void cc_apply_profile(const modmee::Document& d,std::string*){
    g_cc_skin=0;
    for(auto& l:d.lines)sscanf(l.c_str(),"skin %d",&g_cc_skin);
}
""" + cut("FILE* open_held(", "void load_cfg(bool force)", plugin, optional=True) + \
    cut("void cc_cmp(bool on)\n{", "uint32_t g_cc_rng") + \
    cut("void cc_file_aside()", "namespace saved_part", optional=True) + (cut("void cc_save()\n", "namespace saved_part") if old else "") + \
    cut("bool cc_load_from(", '#include "profile_mirror.inc"') + cut("void cc_who_sync()\n{", "// ----") + r"""
void second(){
    g_now+=1;held-=1;
""" + loop + r"""
}
void edit(int v){g_cc_skin=v;g_cc_dirty=true;g_cc_save_at=g_now+1;++g_cc_undo.steps;}
int slots(){int n=0;std::error_code ec;for(auto& e:std::filesystem::directory_iterator(g_dir/"modmee_saved",ec))(void)e,++n;return n;}
std::string text(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);std::stringstream s;s<<f.rdbuf();return s.str();}
std::string file(int skin){return std::string(modmee::Document::header)+"\nsize 1.0000\nskin "+std::to_string(skin)+"\n"+modmee::Document::trailer+"\n";}
void fresh(const std::string& lucia){
    for(auto& e:std::vector<std::filesystem::directory_entry>(std::filesystem::directory_iterator(g_dir),{}))std::filesystem::remove_all(e.path());
    std::ofstream(g_dir/"lucia.txt")<<lucia;std::ofstream(g_dir/"jason.txt")<<file(7);
    g_cc_who=g_who_played=PERSCHAR_LUCIA;g_cc_dirty=false;g_cc.cmp=false;held=0;g_cc_skin=0;g_now=100;room=true;g_cc_undo.steps=0;g_cc_note.clear();
}
struct Wear{bool on=false;bool empty()const{return !on;}};
struct NpcEdit{std::vector<int> ctl;float size=0;int skin=0;uint64_t look=0;Wear wear;};
int failed=0;
void check(bool ok,const char* what){printf("  %s: %s\n",ok?"ok":"FAILED",what);failed+=!ok;}
int main(int,char** v){
    g_dir=v[1];
    const std::string broken="# Modmee profile 2\nsize 1.0000\nskin 40\nface ja";
    fresh(file(40));cc_load();
    check(g_cc_skin==40 && !cc_file_blocked,"a good profile is read");
    edit(41);for(int i=0;i<3;++i)second();
    check(text(g_dir/"lucia.txt")==file(41),"and edits are saved");

    fresh(broken);cc_load();for(int i=0;i<30;++i)second();
    check(cc_file_blocked && text(g_dir/"lucia.txt")==broken,"a damaged profile, nothing edited: the file is not touched");
    std::ofstream(g_dir/"lucia.txt")<<file(40);for(int i=0;i<6;++i)second();
    check(g_cc_skin==40 && !cc_file_blocked,"put right by hand: it is read a few seconds later");

    fresh(broken);cc_load();second();edit(12);for(int i=0;i<8;++i)second();
    check(text(g_dir/"lucia.txt")==file(12) && !g_cc_dirty,"a damaged profile and an edit: the edit is saved");
    check(text(g_dir/"lucia.txt.unreadable-1")==broken,"and the damaged file is kept, byte for byte");
    std::ofstream(g_dir/"lucia.txt")<<broken;g_cc_dirty=false;cc_load();edit(13);for(int i=0;i<8;++i)second();
    check(text(g_dir/"lucia.txt")==file(13) && text(g_dir/"lucia.txt.unreadable-1")==broken && text(g_dir/"lucia.txt.unreadable-2")==broken,
          "a second time: the first copy is not written over");

    fresh(file(40));held=.1;cc_load();
    check(g_cc_skin==40 && !cc_file_blocked,"held for a moment by another program: read all the same");
    fresh(file(40));held=8.5;cc_load();check(cc_file_blocked,"held for longer: noticed");
    for(int i=0;i<20;++i)second();
    check(g_cc_skin==40 && !cc_file_blocked,"read as soon as it is free, nothing was lost");
    fresh(file(40));held=2.5;cc_load();for(int i=0;i<3;++i)second();
    check(g_cc_skin==40,"held for two seconds: read a second later, not five");

    // held at the load and edited before it could be read: 0.41.2 kept the file but lost the edit; never the file for the edit
    auto unread=[&]{return std::filesystem::exists(g_dir/"lucia.txt.unreadable-1");};
    fresh(file(40));held=.3;cc_load();check(cc_file_blocked && g_cc_skin==0,"held a little longer than the load waits");
    edit(15);second();second();
    check(text(g_dir/"lucia.txt")==file(40) && !unread(),"free again and an edit waits: the saved character stays in its file");
    check(g_cc_skin==40 && !cc_file_blocked && !g_cc_dirty && !g_cc_undo.steps,"and is on again");
    check(slots()==1 && text(cc_slot_file(1))==file(15) && g_cc_note.find("Look 1")!=std::string::npos,"the edit is a saved character, and F5 says which");
    edit(41);for(int i=0;i<3;++i)second();
    check(text(g_dir/"lucia.txt")==file(41) && slots()==1,"later edits go into the profile as usual");
    fresh(file(40));held=20;cc_load();second();edit(15);for(int i=0;i<40;++i)second();
    check(text(g_dir/"lucia.txt")==file(40) && g_cc_skin==40 && text(cc_slot_file(1))==file(15) && !unread(),"held for longer: the same");
    fresh(file(40));held=.3;cc_load();edit(15);g_now+=1;held=0;g_who_played=PERSCHAR_JASON;cc_who_sync();
    check(text(g_dir/"lucia.txt")==file(40) && text(g_dir/"modmee_saved"/"lucia_1.txt")==file(15) && g_cc_skin==7 && text(g_dir/"jason.txt")==file(7),
          "the other character comes up first: the same, and the other one has their own");
    g_who_played=PERSCHAR_LUCIA;cc_who_sync();check(g_cc_skin==40,"the first one comes back as saved");
    fresh(file(40));held=.3;cc_load();edit(15);room=false;for(int i=0;i<8;++i)second();
    check(text(g_dir/"lucia.txt")==file(15) && text(g_dir/"lucia.txt.unreadable-1")==file(40),"no place for a saved character: both files are kept all the same");
    fresh(file(40));held=.3;cc_load();edit(15);std::filesystem::remove(g_dir/"lucia.txt");for(int i=0;i<3;++i)second();
    check(text(g_dir/"lucia.txt")==file(15) && !unread() && !slots(),"the file taken away meanwhile: the edit is saved");

    fresh(file(40));cc_load();edit(41);cc_cmp(true);
    check(g_cc_skin==0,"Compare shows the character without the edits");
    g_who_played=PERSCHAR_JASON;cc_who_sync();
    check(text(g_dir/"lucia.txt")==file(41),"the other character comes up while Compare is held: the edits are saved, not the plain values");
    check(g_cc_skin==7 && text(g_dir/"jason.txt")==file(7) && !g_cc.cmp,"and the other one has their own");
    fresh(file(40));cc_load();edit(41);cc_cmp(true);cc_save();
    check(text(g_dir/"lucia.txt")==file(41) && g_cc_skin==41,"any other save while Compare is held: the same");

    for(int i=0;i<6;++i){
        NpcEdit e;
        if(i==1)e.ctl={1};if(i==2)e.size=1.1f;if(i==3)e.skin=-20;if(i==4)e.look=1;if(i==5)e.wear.on=true;
        const bool kept=""" + kept + r""",clear=""" + clear + r""";
        check(kept!=clear,i==3?"a person with only a new skin tone is still changed after a restart":"a person's saved change is read back");
    }
    printf("%d failed\n",failed);
    return failed!=0;
}
"""
with TemporaryDirectory() as tmp:
    t = Path(tmp)
    (t / "game").mkdir()
    code = code.replace('to += L".unreadable-" + std::to_wstring(n);', 'to += ".unreadable-" + std::to_string(n);')
    (t / "profile.cpp").write_text(code)
    subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wno-format-security", "-I", str(src),
                    str(t / "profile.cpp"), "-o", str(t / "profile")], check=True)
    subprocess.run([str(t / "profile"), str(t / "game")], check=True, timeout=30)
print("PASS the saved character survives a damaged or held file, Compare and a restart")
