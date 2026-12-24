"""Guard against live slot changes with the same bone count."""
from pathlib import Path
import tempfile,subprocess
src=Path(__file__).resolve().parents[1]/'source/src'
s=(src/'sculpt.inc').read_text()
code=r'''
#include <cassert>
#include <cstdio>
#include <cstdint>
struct FsEnt {int slot=-1,bone=-1;};
''' + s[s.index('constexpr int FS_MAX_ENT'):s.index('bool fs_current(')] + r'''
int main(){
    FsSet set; set.n=2; set.slots=3; set.count=5;
    set.e[0]={0,3}; set.e[1]={1,4};
    int16_t slots[]{2,-1,-1,0,1};
    assert(fs_mapping(set,3,5,slots));
    assert(!fs_mapping(set,2,5,slots) && !fs_mapping(set,3,6,slots));
    slots[3]=1; slots[4]=0;
    assert(!fs_mapping(set,3,5,slots));
    set.e[0].slot=1; set.e[1].slot=0;
    assert(fs_mapping(set,3,5,slots));
    set.e[1].bone=5;
    assert(!fs_mapping(set,3,5,slots));
    puts("PASS remapped and missing eye slots refused, rebound mapping accepted");
}
'''
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/'face_slots'
    subprocess.run(['clang++','-std=c++20','-x','c++','-','-o',str(exe)],input=code.encode(),check=True)
    subprocess.run([str(exe)],check=True)
