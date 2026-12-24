"""Whose tick it is (plugin.cpp in_owner_script): by the script's thread, on the real code. MSVC."""
import subprocess, sys, tempfile
from pathlib import Path
text = (Path(__file__).resolve().parent.parent / 'source/src/plugin.cpp').read_text(encoding='utf-8')
def cut(a, b):
    i = text.index(a)
    return text[i:text.index(b, i)]
owner = cut('bool in_owner_script(uintptr_t owner)\n', '\n}\n') + '\n}\n'
if 'struct ThreadProg {' in text:
    owner = cut('struct ThreadProg {', 'bool in_owner_script') + owner
note = cut('struct ProgStat {', 'std::string prog_text()')
host = r'''#undef NDEBUG
#define NOMINMAX
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <algorithm>
uintptr_t prog=0;uint32_t thr=0;double g_now=0;bool g_load_now=false,g_load_screen=false;
constexpr uint64_t PED_TASK_TYPE_HASH=1;
uintptr_t current_program(int& slot){slot=22;return prog;}
uint32_t program_token(uintptr_t,uint64_t){return 1;}
uint32_t cur_script_key(uintptr_t* out);
''' + owner + 'uint32_t cur_script_key(uintptr_t* out=nullptr){if(out)*out=0;return thr;}\n' + note + r'''
void tick(uint32_t t,uintptr_t p){thr=t;prog=p;g_now+=.045;prog_note();}
int main(){
    constexpr uintptr_t MINE=0x1802800000,OTHER=0x182A000000,THIRD=0x183A000000;
    tick(7,MINE);assert(in_owner_script(MINE)&&!in_owner_script(OTHER)&&!in_owner_script(0));
    for(int i=0;i<400;++i){tick(7,OTHER);assert(in_owner_script(MINE));}   // the same thread, 18 s in another program
    tick(5,OTHER);assert(!in_owner_script(MINE));                          // another thread that never ran it
    tick(5,THIRD);assert(!in_owner_script(MINE));
    tick(0,OTHER);assert(!in_owner_script(MINE));                          // outside any thread
    tick(7,0);assert(!in_owner_script(MINE));                              // outside any script
    g_load_now=true;tick(7,OTHER);assert(!in_owner_script(MINE));g_load_now=false; // a load: the numbers are given anew
    tick(7,OTHER);assert(!in_owner_script(MINE));
    tick(7,MINE);tick(7,OTHER);assert(in_owner_script(MINE));
    for(uint32_t i=0;i<2000;++i)tick(100+i,OTHER+i*64);
    assert(g_thread_progs.size()<=256);
    puts("PASS the ped's own thread in another program, other threads, a load");
}
'''
if 'struct ThreadProg {' not in text:
    host = host.replace('assert(g_thread_progs.size()<=256);', '')
vc = r'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
with tempfile.TemporaryDirectory() as tmp:
    (Path(tmp) / 'owner.cpp').write_text(host, encoding='utf-8')
    (Path(tmp) / 'owner.bat').write_text(f'@call "{vc}" >nul\n@cl /nologo /std:c++20 /EHsc /utf-8 owner.cpp /Fe:owner.exe && .\\owner.exe\n')
    sys.exit(subprocess.run(['cmd', '/c', r'.\owner.bat'], cwd=tmp).returncode)
