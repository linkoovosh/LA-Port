"""Replay slot accounting and delayed stream submission with fake catalogue rows."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1] / "source/src/characters"
ownership = (root/"ownership.inc").read_text()
stream = (root/"single.inc").read_text()
code = r"""
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include "slot_kits.inc"
struct Profile {uint32_t kit;};
Profile profiles32[8];
constexpr unsigned parentKit=0x1278387fu;
struct Row {uint32_t kit,parent,pad[4],place;};
struct Cat {Row rows[8]; unsigned mask;};
struct {bool pending; unsigned kit,refs,siblings;}receipt;
uintptr_t cat_find(const Cat& c,unsigned kit,uint16_t* refs){
    for(int i=0;i<8;i++)if(kit==kit32[i]&&(c.mask&(1u<<i))){
        *refs=1; return uintptr_t(&c.rows[i]);
    }
    return 0;
}
bool rd(uintptr_t p,uint32_t& out){out=*reinterpret_cast<uint32_t*>(p);return true;}
""" + ownership[ownership.index("bool siblingMask"):ownership.index("// cat_find(0")] + r"""
int reads=0,fail=-1,stale=-1;
unsigned str[]={0,1,2},raw[]={40,41,42};
bool ask(unsigned i){assert(i==unsigned(reads++));return int(i)!=fail;}
bool identity(){return true;}bool saveClear(){return true;}bool in_load(){return false;}
void logf(const char*,...){}
int sample(bool){return 0;}
namespace ai {bool matches(int i,int r,int b){return i!=stale&&r==40+i&&b==1;}}
namespace imp {int seh_loaded(int){return 0;}}
bool submitted=false;
""" + stream[stream.index("bool submitOnce()"):stream.index("// Verify the named private texture")] + r"""
int main(){
    Cat c{};
    for(unsigned i=0;i<8;i++){
        profiles32[i].kit=kit32[i];c.rows[i]={kit32[i],parentKit,{},0x3f50f104u};
    }
    for(unsigned own=0;own<8;own++)for(unsigned old=0;old<256;old++){
        if(old&(1u<<own))continue;
        c.mask=old; receipt={true,kit32[own],5,0};
        assert(siblingMask(c,receipt.kit,receipt.siblings)&&receipt.siblings==old);
        for(unsigned now=0;now<256;now++){
            c.mask=now|(1u<<own);
            const unsigned added=now&~(old|(1u<<own));
            assert(expectedParent(c)==((old&now)==old?6+__builtin_popcount(added):0));
        }
    }
    c.rows[2].parent++;assert(!expectedParent(c));
    c.rows[2].parent--;c.rows[2].place++;assert(!expectedParent(c));
    for(int i=0;i<3;i++){
        stale=i;assert(!submitOnce()&&!submitted&&!reads);
    }
    stale=-1;
    for(fail=-1;fail<3;fail++){
        reads=0;submitted=false;
        assert(submitOnce()==(fail<0));
        assert(submitted&&!submitOnce()&&reads==(fail<0?3:fail+1));
    }
    puts("PASS 262144 sibling transitions, changed parent, changed place, stale batch, partial submissions and duplicate prevention");
}
"""
with tempfile.TemporaryDirectory() as folder:
    exe=Path(folder)/"registration"
    subprocess.run(["clang++","-std=c++20","-O1","-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all","-I",root,"-x","c++","-","-o",exe],
                   input=code.encode(),check=True)
    subprocess.run([exe],check=True)
