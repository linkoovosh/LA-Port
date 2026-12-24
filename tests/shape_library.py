"""Replay schema 1 input to the native parser without a running editor."""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root/'source/src'
header = (src/'core/shape_library.hpp').read_text()
installer = (root/'installer/Shapes.cs').read_text()
def names(field):
    return re.search(r'const string '+field+r'="([^"]+)"',installer)[1].split()

channels = re.findall(r'\{"(gc\w+)",(0x\w+u),(0x\w+u|0),(true|false)\}',header)
assert len(channels)==35 and [x[0] for x in channels]==names("Names")
assert {k for k,_,_,m in channels if m=="false"}==set(names("FemaleOnly"))
source = (src/'creator.inc').read_text()
for name,more,less,male in channels:
    for control in (more,less):
        if control!='0':
            assert re.search(r'\{'+control+r',.*?// '+name+r'\b',source),name
    if less!='0':
        assert re.search(more+r',\s*'+less,source),name

code = r'''
#include "core/shape_library.hpp"
#include <cassert>
#include <cstdio>
using namespace modmee::shapes;
int main(){
    Shape s;
    std::string prefix="Modmee shape 1 female\nRunner\n";
    std::string input=prefix+"gcweightback -0.5\ngcmuscleback 0.65\nend\n";
    assert(s.read(input,false) && s.name=="Runner" && s.values.size()==2);
    assert(s.values.front().channel->less && s.values.front().value==-.5f);
    assert(!s.read(input,true));
    for (size_t i=0;i<input.size();++i) assert(!s.read(input.substr(0,i),false));
    for(auto bad:{"","gcweightback 0.1\ngcweightback 0.2\n","unknown 1\n","gcbutt 1.6\n",
        "gcbutt nan\n","gcbutt -inf\n","gcbutt 1tail\n","gcbutt 1,0\n","gcbutt 1e1000\n"})
        assert(!s.read(prefix+bad+"end\n",false));
    assert(!s.read(input+"x",false) && !s.read(input+std::string(8200,'a'),false));
    assert(s.name=="Runner" && s.values.size()==2);
    for(auto ch:channels){
        std::string suffix=std::string(ch.name)+" -0.2\nend\n";
        assert(s.read(prefix+suffix,false));
        assert(s.read("Modmee shape 1 male\nTest\n"+suffix,true)==ch.male);
    }
    for(int step=1;step<=4;++step){
        float x=blend(-.5f,.5f,step,-1,1);
        assert(x==-.5f+step*.25f);
        assert(blend(0.f,1.5f,step,-1,.5f)==.5f*step*.25f);
        assert(blend(0.f,-.5f,step,0,1)==0);
    }
    namespace f=modmee::finish;
    f::Settings cfg;
    assert(s.read(prefix+"@1 134\n@2 134\n@10 7\n@13 56\nend\n",false));
    auto x=s.mix(cfg,2);
    assert(x.v[f::HipL]==117 && x.v[f::HipR]==117 && x.v[f::Tier]==7 && x.v[f::Tan]==28);
    assert(s.read("Modmee shape 1 male\nRunner\n@10 7\nend\n",true) && s.mix(cfg,4).v[f::Tier]==f::Abs);
    assert(!s.read("Modmee shape 1 male\nRunner\n@7 120\nend\n",true));
    for(auto bad:{"@2 74\n","@10 -1\n","@10 8\n","@11 101\n","@0 120\n@0 130\n","@-1 10\n","@7 1e5\n"})
        assert(!s.read(prefix+bad+"end\n",false));
    assert(!cfg.parse("100 99 101",false));
    cfg.v[f::Tier]=f::Auto;
    assert(cfg.resolved(true,1.5f,0)==f::Abs && cfg.resolved(false,1.5f,0)==f::Builder);
    assert(cfg.resolved(false,.4f,.9f)==f::Heavy && cfg.resolved(false,.4f,0)==f::Athletic);
    assert(f::selectTag(f::Builder,88,[](auto tag){return tag==f::tags[f::Abs];})==f::tags[f::Abs]);
    assert(f::selectTag(f::Builder,88,[](auto){return false;})==88);
    struct C{int r,g,b;};
    assert(f::match(C{80,80,80},C{150,150,150},50)==6);
    assert(f::match(C{80,80,80},C{60,100,140},100)==0);
    puts("PASS body definition, tier fallback, partial and malformed imports, blend and seam limits");
    puts("PASS 35 shared channels, paired directions, reader bounds, malformed data, actor selection and four blend levels");
}
'''
with tempfile.TemporaryDirectory() as folder:
    exe=Path(folder)/'read_shapes'
    subprocess.run(['clang++','-std=c++20','-fsanitize=address,undefined','-I',str(src),'-x','c++','-','-o',str(exe)],
                   text=True,input=code,check=True)
    subprocess.run([exe],check=True)
