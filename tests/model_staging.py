"""Simulate three real F5 loader names and mutable file metadata."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1]/'source/src'
add = (src/'characters/trial_add.inc').read_text()
editor = (src/'imported.inc').read_text()
cpp = r'''
#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <filesystem>
#include <cassert>
#include <cstdio>
#include <vector>
namespace imp{
struct Meta{unsigned raw,h64,h32,type,rsc,size;};
Meta files[3]={{0,100,77,4,1,456},{1,222,12,4,1,800},{2,132,89,4,1,777}};
bool seh_bind(uintptr_t owner,uintptr_t vt,const char* path,Meta* m){
    assert(!path&&owner==777&&vt==99&&m->raw<3);
    *m=files[m->raw];return true;
}
}
''' + add[add.index('struct RawBatch'):add.index('} stagedRaw;')]+r'''};
#include "characters/slot_kits.inc"
#include "core/model_list.hpp"
modmee::models::Slot library[8];
int bank=-1;
bool g_bs_sq=false,g_bs_sv=false,front=true,play=true,quiet=true;
namespace row{bool quiet_world(){return quiet;}}
bool allowed(){return play;}
bool gameFront(){return front;}
bool present(int i){return i>=4&&i<=6;}
using HMODULE=void*;
int refs=0,which=0;
unsigned magic=42;
std::vector<int> calls;
int GetCurrentProcessId(){return 123;}
bool GetModuleHandleExW(int,const wchar_t* leaf,HMODULE* h){
    for(int i=4;i<=6;i++){
        auto root=L"modmee_character_"+std::to_wstring(i);
        if(leaf==root+(i==5?L".asi":L".7.123.asi")){
            *h=&which;which=i;refs++;return true;
        }
    }
    return false;
}
int prepare(uint64_t k,uint32_t kit){
    assert(k==magic&&refs==1&&which!=bank&&kit32[which]==kit);
    calls.push_back(which);return 1;
}
auto GetProcAddress(HMODULE,const char* name){
    assert(std::string(name)=="modmee_character_prepare_v1");return prepare;
}
void FreeLibrary(HMODULE){refs--;}
void logf(const char*,...){}
''' + editor[editor.index('void stageLibrary()'):editor.index('bool playtick(double dt)')]+r'''
int main(int argc,char**argv){
    RawBatch b;b.manifest="original";b.owner=777;
    for(int i=0;i<3;i++){
        assert(!b.current(777,"original"));b.rows[std::to_string(i)]=imp::files[i];
    }
    assert(b.current(777,"original")&&!b.current(99,"original")&&!b.current(777,"changed"));
    for(int j=0;j<3;j++){
        auto& m=imp::files[j];imp::Meta value{};
        auto key=std::to_string(j);
        for(auto f:{&m.raw,&m.h64,&m.h32,&m.type,&m.size,&m.rsc}){
            ++*f;assert(!b.read(key,99,value));--*f;assert(b.read(key,99,value));
        }
    }
    assert(argc==2);std::string seq=argv[1];bank=seq[0]-'0';
    for(auto& slot:library)slot.ready=true;
    for(bool* flag:{&g_bs_sv,&g_bs_sq,&front,&play,&quiet}){
        *flag=!*flag;stageLibrary();*flag=!*flag;assert(calls.empty());
    }
    stageLibrary();assert(calls.size()==1);
    stageLibrary();assert(calls.size()==2&&calls[0]!=calls[1]);
    for(int i=0;i<1000;i++){bank=seq[i%3]-'0';stageLibrary();}
    assert(!refs&&calls.size()==2);
    printf("PASS %s two other modules staged once, save, foreground, quiet and 18 stale metadata checks\n",argv[1]);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'stage'
    subprocess.run(['clang++','-std=c++20','-I',src,'-O1','-x','c++','-','-o',exe,
                    '-fsanitize=address,undefined','-fno-sanitize-recover=all'],input=cpp.encode(),check=True)
    for order in ['456','465','546','564','645','654']:
        subprocess.run([exe,order],check=True)
