"""modmee.ini keeps every setting when another program holds it for a moment (virus scanner, backup, text editor).

0.41.2 took a file it could not read for an empty one: the next change on F5 wrote a modmee.ini with that single line, so
the chosen look, the key and every other setting were gone. At the start of the game an unreadable file meant default
settings until it changed. The production reader and writer run here over a small Windows with held files."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

root = Path(__file__).resolve().parents[1]
plugin = (root / "source" / "src" / "plugin.cpp").read_text()


def cut(a, b, start=0):
    i = plugin.index(a, start)
    return plugin[i:plugin.index(b, i)]


old = "bool ini_write()" not in plugin
head = cut("void load_cfg(bool force)", "    Config c;\n") if old else cut("FILE* open_held(", "    Config c;\n")
writer = cut("void ini_set(const char* key, const std::string& value)\n{", "void lk_write(") if old else \
    cut("std::map<std::string, std::string> g_ini_wait;", "void lk_write(")
tick = cut("    if (g_now - g_cfg_check >= 1.0) {", "    // A layout mismatch cannot be fixed")
code = r"""
#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#define MM_BASE "modmee"
#define MM_NAME "modmee"
#define L_(x) x
using DWORD=unsigned long;
constexpr DWORD ERROR_FILE_NOT_FOUND=2,ERROR_PATH_NOT_FOUND=3,ERROR_ACCESS_DENIED=5,ERROR_SHARING_VIOLATION=32,ERROR_LOCK_VIOLATION=33;
constexpr int GetFileExInfoStandard=0,MOVEFILE_REPLACE_EXISTING=1;
struct WIN32_FILE_ATTRIBUTE_DATA{long ftLastWriteTime=0;};
std::filesystem::path g_dir;
double g_now=100,g_cfg_check=-10;
long g_cfg_time=0,written=1;
DWORD last=0;
double held=0,unlisted=0;  // seconds another program still keeps the file open / its attributes cannot be read
bool full=false;           // the disk takes no new file
bool sealed=false;         // the file is read-only
int tmps=0;                // how often a new file was written
int slept=0,refuse=0;       // refuse: this many reads fail, the program lets go right after
DWORD GetLastError(){return last;}
void Sleep(int ms){slept+=ms;held-=ms/1000.;}
bool exists(const std::filesystem::path& p){return std::filesystem::exists(p);}
int GetFileAttributesExW(const char* p,int,WIN32_FILE_ATTRIBUTE_DATA* d){
    if(unlisted>0){last=ERROR_ACCESS_DENIED;return 0;}
    if(!exists(p)){last=ERROR_FILE_NOT_FOUND;return 0;}
    d->ftLastWriteTime=written;return 1;
}
int CompareFileTime(const long* a,const long* b){return *a<*b?-1:*a>*b;}
FILE* _wfopen(const char* p,const wchar_t* m){
    const bool ini=std::filesystem::path(p).extension()==".ini";
    if((held>0 || (refuse>0 && refuse--)) && ini){last=ERROR_SHARING_VIOLATION;return nullptr;}
    if(*m!='r' && full){last=112;return nullptr;}
    tmps+=*m!='r' && !ini;
    FILE* f=fopen(p,*m=='r'?"rb":"wb");
    if(!f)last=ERROR_FILE_NOT_FOUND;else if(ini && *m=='w')++written;
    return f;
}
bool MoveFileExW(const char* a,const char* b,int){
    if(held>0 || sealed){last=sealed?ERROR_ACCESS_DENIED:ERROR_SHARING_VIOLATION;return false;}
    ++written;return !std::rename(a,b);
}
void logf(const char*,...){}
const char* DEFAULT_INI="enabled=0\n";
struct{bool ini_once=false;}g_cfg;  // every setting written at once: tests/settings_beside.py runs the other way
void ini_beside(){}
bool ini_waits(size_t,char*,size_t);
""" + cut("std::string trim(std::string s)", "// editor_key=") + r"""
std::string text;  // what the mod read last
int reads=0;
""" + head + r"""
    ++reads;text.clear();
    char line[8192];while(fgets(line,sizeof line,f))text+=line;
    fclose(f);
}
""" + writer + r"""
void second(){
    g_now+=1;held-=1;unlisted-=1;
""" + tick + r"""
}
std::string disk(){std::ifstream f(g_dir/"modmee.ini",std::ios::binary);std::stringstream s;s<<f.rdbuf();return s.str();}
const std::string mine="# my notes\r\nenabled=1\r\nsource_model=95460bfdb3907738\r\neditor_key=F7\r\nui3=0";
void fresh(){
    std::ofstream(g_dir/"modmee.ini",std::ios::binary)<<mine;
    ++written;held=unlisted=0;refuse=0;full=false;g_cfg_time=0;reads=slept=0;text.clear();
}
int failed=0;
void check(bool ok,const char* what){printf("  %s: %s\n",ok?"ok":"FAILED",what);failed+=!ok;}
int main(int,char** v){
    g_dir=v[1];
    fresh();load_cfg(true);
    check(text==mine,"the settings are read");
    ini_set("enabled","0");
    check(disk()=="# my notes\r\nenabled=0\r\nsource_model=95460bfdb3907738\r\neditor_key=F7\r\nui3=0","one setting changes, the others stay");
    ini_set("glasses","1");
    check(disk().ends_with("ui3=0\nglasses=1\n"),"a new setting goes to the end");

    fresh();load_cfg(true);held=2.5;
    ini_set("enabled","0");ini_set("f5_reveal","0");
    held=-1;check(disk()==mine,"held by another program: the file stays as it is, no setting is lost");
    held=1.5;second();check(text==mine || text.empty(),"still held: nothing is written, nothing is reset");
    second();second();
    check(disk()=="# my notes\r\nenabled=0\r\nsource_model=95460bfdb3907738\r\neditor_key=F7\r\nui3=0\nf5_reveal=0\n","free again: both changes are in, once");
    check(text==disk(),"and the mod reads them");
    const auto after=disk();second();second();check(disk()==after,"nothing is written again");

    fresh();load_cfg(true);refuse=1;
    ini_set("enabled","0");
    check(disk().find("editor_key=F7")!=std::string::npos,"held only while it was read: every other setting is still there");
    second();
    check(disk()=="# my notes\r\nenabled=0\r\nsource_model=95460bfdb3907738\r\neditor_key=F7\r\nui3=0","and the change is in a second later");

    fresh();held=.1;load_cfg(true);
    check(text==mine && slept<=200,"held for a moment at the start: the settings are read all the same");
    fresh();held=3;load_cfg(true);
    check(text.empty() && slept<=200,"held for longer: the start does not wait for it");
    for(int i=0;i<4;++i)second();
    check(text==mine,"and the settings are read as soon as the file is free");
    check(reads==1,"once");

    fresh();unlisted=1.5;load_cfg(true);unlisted=-1;
    check(disk()==mine,"attributes not readable: the defaults are not written over the file");

    fresh();load_cfg(true);full=true;ini_set("enabled","0");
    check(disk()==mine,"no room on the disk: the file stays as it is");
    full=false;second();second();
    check(disk().find("enabled=0")!=std::string::npos,"and the change follows");

    // a read-only modmee.ini: every try writes modmee.ini.tmp and cannot put it in place
    fresh();load_cfg(true);sealed=true;ini_set("enabled","0");tmps=0;
    for(int i=0;i<600;++i)second();
    printf("  read-only for ten minutes: %d tries\n",tmps);
    check(tmps<=25 && disk()==mine,"a file that cannot be replaced is not written over and over");
    std::ofstream(g_dir/"modmee.ini",std::ios::binary)<<mine<<"\nlook_clothes=1\n";++written;second();second();
    check(text.ends_with("look_clothes=1\n"),"edited by hand meanwhile: read as ever");
    sealed=false;for(int i=0;i<31;++i)second();
    check(disk().find("enabled=0")!=std::string::npos && text==disk(),"writable again: the change is in within half a minute");
    sealed=true;ini_set("enabled","1");sealed=false;second();second();
    check(disk().find("enabled=1")!=std::string::npos,"a new change is tried soon again");

    std::filesystem::remove(g_dir/"modmee.ini");g_cfg_time=0;load_cfg(true);
    check(disk()==DEFAULT_INI,"no file yet: the defaults are written");
    printf("%d failed\n",failed);
    return failed!=0;
}
"""
for name in ("ini", "ini.tmp"):
    code = code.replace('MM_BASE L".' + name + '"', 'MM_BASE ".' + name + '"')
with TemporaryDirectory() as tmp:
    t = Path(tmp)
    (t / "game").mkdir()
    (t / "settings.cpp").write_text(code)
    subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wno-format-security",
                    str(t / "settings.cpp"), "-o", str(t / "settings")], check=True)
    subprocess.run([str(t / "settings"), str(t / "game")], check=True, timeout=20)
print("PASS the settings file survives other programs that hold it")
