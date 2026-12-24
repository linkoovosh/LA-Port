"""One bad step or file name must not end the mod. VISE stops calling a plugin whose tick throws: the look stays, but F5 is
dead until the game is started again.

The production wrapper around the tick runs with steps that throw, and the production outfit list reads a folder with
names from other alphabets, where path::string() behaves as on Windows (it throws for a name the PC's code page lacks)."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
from _steady_fixture import faults

root = Path(__file__).resolve().parents[1]
src = root / "source" / "src"
plugin = (src / "plugin.cpp").read_text()
start = plugin.index("void VISE_CALL on_tick(void*, double dt)")
guard = plugin.rfind("void tick_steps(double dt);", 0, start)
assert guard >= 0, "an error thrown by a step leaves the tick: VISE stops the mod for good"
wrapper = plugin[guard:plugin.index("void tick_steps(double dt)\n{", start)]
library = (src / "outfitlib.h").read_text()
listing = library.count("filename().string()")
library = library.replace("path.filename().string()", "windows_string(path.filename())")

tick = "#include <filesystem>\n#include <new>\n" + faults + r"""
#define VISE_CALL
double g_now=100;
struct {const char* last="";} g_tkp;
std::vector<std::string> lines;
void logf(const char* f,...){char b[600];va_list v;va_start(v,f);vsnprintf(b,sizeof b,f,v);va_end(v);lines.push_back(b);}
// what the wrapper needs for a memory fault (tests/steady_tick.py plays those)
uint64_t clock_ms=100000;uint64_t GetTickCount64(){return clock_ms;}
struct{bool fault_guard=true;}g_cfg;
#include "core/fault.hpp"
#include "core/steady.hpp"
std::atomic<uint64_t> g_tick_beat{0};
struct SteadyNote{char text[220]="";};
void steady_words(const fault::Report&,SteadyNote&){}
void steady_say(const steady::Part&,steady::Part::Next,const SteadyNote&){assert(!"no fault here");}
template<class F>bool steady_part(steady::Part&,F&& f){f();return true;}
bool gt_tick_enter(){return true;}void gt_tick_leave(){}
void hh_tick(){}void hh_clear_targets(){}
namespace rig{void stop(){}}
void cc_force_close(const char*){}
""" + wrapper + r"""
int mode=0,steps=0,locks=0;
void tick_steps(double dt){
    struct Lock{Lock(){++locks;}~Lock(){--locks;}}lock;
    g_now+=dt;g_tkp.last="face shape";
    if(mode==1)throw std::filesystem::filesystem_error("\xd0\x9d no conversion",std::make_error_code(std::errc::illegal_byte_sequence));
    if(mode==2)throw std::bad_alloc();
    if(mode==3)(void)std::vector<int>().at(3);
    ++steps;
}
int main(){
    on_tick(nullptr,.016);assert(steps==1 && lines.empty());
    for(mode=1;mode<4;++mode){on_tick(nullptr,.016);assert(!locks);}
    assert(steps==1 && lines.size()==3);
    assert(lines[0].find("face shape")!=std::string::npos);
    for(auto& l:lines)for(unsigned char c:l)assert(c>=32 && c<127);
    mode=0;on_tick(nullptr,.016);assert(steps==2);  // the next tick runs as usual
    mode=2;for(int i=0;i<60*120;++i)on_tick(nullptr,1/60.);  // two minutes of failing ticks
    assert(lines.size()<=9);
    mode=0;on_tick(nullptr,.016);assert(steps==3 && !locks);
    puts("PASS a step that throws costs that tick only");
}
"""
names = r"""
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>
static std::string windows_string(const std::filesystem::path& p){
    for(unsigned char c:p.native())if(c>126)throw std::system_error(std::make_error_code(std::errc::illegal_byte_sequence));
    return p.string();
}
#include "outfitlib_here.h"
int main(int,char** v){
    const std::filesystem::path dir=v[1];
    for(const char* n:{"\xd0\x9d\xd0\xb0\xd1\x80\xd1\x8f\xd0\xb4.txt","\xe6\x9c\x8d.mmchar","outfit_\xef\xbc\x94.txt","\xf0\x9f\x98\x80 outfit_5.txt","outfit_7.txt","outfit_0.txt","Outfit_12.TXT"})
        std::ofstream(dir/n)<<"x";
    olib::Store s;s.setDir(dir);
    std::vector<uint32_t> got;
    for(auto& e:s.scan())got.push_back(e.n);
    assert((got==std::vector<uint32_t>{7,12}));
    assert(olib::number(L"outfit_12.txt")==12 && !olib::number(L"outfit_\uff11.txt") && !olib::number(L"") && olib::number("outfit_3.txt")==3);
    puts("PASS the outfit list reads a folder with names in any alphabet");
}
"""
with TemporaryDirectory() as tmp:
    t = Path(tmp)
    (t / "outfitlib_here.h").write_text(library)
    (t / "saved").mkdir()
    for name, code, args in (("tick", tick, []), ("names", names, [str(t / "saved")])):
        (t / (name + ".cpp")).write_text(code)
        subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wno-format-security", "-I", str(t),
                        "-I", str(src), str(t / (name + ".cpp")), "-o", str(t / name)], check=True)
        subprocess.run([str(t / name), *args], check=True)
assert not listing, "path::string() on a listed file throws on Windows"
