"""Reports #42, #128 and a comment of #28: a watch Jason has put on cannot be seen. The cause is not proven, no log so far shows
whether the watch is taken off again, is on without a model, or is on with its model and hidden. watchnote.inc writes lines into
modmee.log that tell these three apart. This runs the production file over a small game laid out in memory as the game has it:
each of the three cases gets its own words, a log cannot fill up with them, a list that cannot be read is no news, the editor's
copy is only looked at in memory, and nothing in the game is changed.
Run python3 tests/watch_note.py.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import re
import subprocess

root = Path(__file__).resolve().parents[1]
src = root / "source" / "src"
note = (src / "watchnote.inc").read_text()
plugin = (src / "plugin.cpp").read_text()

# Once per tick, after the clock has gone on, and nothing in it writes into the game or calls it by itself.
steps = plugin[plugin.index("void tick_steps(double dt)\n{"):]
steps = steps[:steps.index("\n}\n")]
assert steps.count("wn_tick();") == 1 == plugin.count("wn_tick();") and plugin.count('#include "watchnote.inc"') == 1
assert steps.index("g_now += dt;") < steps.index("wn_tick();") < steps.index('tk_lap("tick setup");')
body = "\n".join(line.split("//")[0] for line in note.splitlines())
for word in ("wr(", "safe_write", "WriteProcessMemory", "put_on", "dress(", "apply(", "memcpy", "NativeCall", "g_pending = ", "g_gt_pend = "):
    assert word not in body, word
assert not re.findall(r"\bcall\(", body)
# The same places and the same layout as the files that read it already.
garment = (src / "garment_picture.inc").read_text()
assert "size_t(0x110) * i + 0x10" in garment and "models + size_t(80) * i + 24 * lod" in garment
assert "rd(rec + 0x1c, g.place)" in (src / "garment_rgb.inc").read_text()
def joaat(text):
    h = 0
    for c in text.encode():
        h = (h + c) * 1025 & 0xFFFFFFFF
        h ^= h >> 6
    h = h * 9 & 0xFFFFFFFF
    h ^= h >> 11
    return h * 32769 & 0xFFFFFFFF
assert re.search(r"WATCHES = (0x\w+), LEFT_BRACELET = (0x\w+);", note).groups() == tuple("0x%08X" % joaat(n) for n in ("watches", "braceletleft"))

code = r"""
#include <algorithm>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
namespace vise{struct NativeHandle{uint64_t v=0;bool valid()const{return v!=0;}};}
struct Item{uint32_t h=0,v=0;};
struct ApplyNote{vise::NativeHandle h{};double at=-1e9;};
ApplyNote g_apply_notes[16];
enum class Stage{Init,Ready};
constexpr uint32_t PERSCHAR_LUCIA=0xd058819f,PERSCHAR_JASON=0x072b3ff4;
Stage g_stage=Stage::Ready;
uintptr_t g_base=0x140000000;
uint32_t g_who_played=PERSCHAR_JASON,g_pending=0;
int g_gt_pend=-1;
double g_now=100;
struct{bool open=false;}g_cc;
// the game: a body, its handler, its look, the rows of its pieces and of their models
uint64_t now_ms=5000;
int asked=0,reads=0;
bool loading=false;
struct Row{uint8_t a[0x10];uint32_t piece;uint8_t b[8];uint32_t place;uint8_t c[4];uint8_t marks[3];uint8_t d[0x110-0x27];};
struct Models{uint64_t level[10];};
struct Look{uint8_t a[0x1c];uint32_t n;uint64_t rows;uint32_t with,gap;uint64_t models;};
static_assert(sizeof(Row)==0x110 && offsetof(Row,place)==0x1c && offsetof(Row,marks)==0x24 && sizeof(Models)==80);
static_assert(offsetof(Look,n)==0x1c && offsetof(Look,rows)==0x20 && offsetof(Look,with)==0x28 && offsetof(Look,models)==0x30);
struct Body{
    alignas(8) uint64_t ped[8]{},handler[0x40]{};
    Look look{};
    std::vector<Row> rows;std::vector<Models> models;std::vector<Item> items;
    uintptr_t at(){return reinterpret_cast<uintptr_t>(ped);}
    void put(uint32_t piece,uint32_t place,int levels,uint32_t variant=0x44e21c90){
        Row r{};r.piece=piece,r.place=place,r.marks[2]=1;Models m{};
        for(int i=0;i<levels;++i)m.level[3*i]=0x20000+8*i;
        rows.push_back(r),models.push_back(m),items.push_back({piece,variant});lay();
    }
    void off(uint32_t piece){for(size_t i=0;i<rows.size();++i)if(rows[i].piece==piece){rows.erase(rows.begin()+i);models.erase(models.begin()+i);items.erase(items.begin()+i);break;}lay();}
    void model(uint32_t piece,int levels){for(size_t i=0;i<rows.size();++i)if(rows[i].piece==piece){models[i]=Models{};for(int k=0;k<levels;++k)models[i].level[3*k]=0x20000+8*k;}}
    void lay(){
        ped[5]=reinterpret_cast<uintptr_t>(handler),handler[0x2a]=reinterpret_cast<uintptr_t>(&look);
        look.n=look.with=uint32_t(rows.size()),look.rows=reinterpret_cast<uintptr_t>(rows.data()),look.models=reinterpret_cast<uintptr_t>(models.data());
    }
};
constexpr uint32_t WATCH=0x7fe84e9e,LEFT=0x192e2c0b,SHIRT=0xd7c6badd,ORCA=0x4fe62ba4,DIGITAL=0x8459f6c8,BAND=0x0aad7ffb;
Body jason,jason2,copy;
Body* played=&jason;
bool copy_there=false;
uint64_t GetTickCount64(){return now_ms;}
template<class T> bool rd(uintptr_t p,T& x){++reads;if(p<0x100000)return false;memcpy(&x,reinterpret_cast<const void*>(p),sizeof x);return true;}
bool in_load(){return loading;}
uintptr_t real_player_ptr(){return played?played->at():0;}
vise::NativeHandle real_player_ped(){++asked;return {7};}
bool exists(vise::NativeHandle h){++asked;return h.v==7;}
bool same_h(vise::NativeHandle a,vise::NativeHandle b){return a.v==b.v;}
bool coll_valid(uint32_t c){return c!=0;}
std::vector<Item> capture(vise::NativeHandle h){++asked;return h.v==7 && played?played->items:std::vector<Item>{};}
uintptr_t cc_doll_ptr(){return copy_there?copy.at():0;}
std::string wd_names(const std::vector<uint32_t>& v){return v.size()==1 && v[0]==ORCA?"Crowex Octane 'Orca' - Steel & Black":"another watch";}
std::vector<std::string> lines;
void logf(const char* f,...){static char b[4096];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);lines.push_back(b);}
""" + note + r"""
int fails=0,done=0;
void expect(const char* what,bool ok){++done;if(!ok){++fails;printf("FAIL %s\n",what);for(auto& l:lines)printf("   %s\n",l.c_str());}}
bool says(const char* t){return !lines.empty() && lines.back().find(t)!=std::string::npos;}
void run(double s){for(int i=0,n=int(s*50+.5);i<n;++i){now_ms+=20;g_now+=.02;wn_tick();}}
int main(){
    jason.put(0x11111111,SHIRT,3);copy.put(0x11111111,SHIRT,3);jason2.put(0x11111111,SHIRT,3);
    g_stage=Stage::Init;run(2);g_stage=Stage::Ready;g_base=0;run(2);
    expect("nothing is read before the mod knows the game",!reads && !asked);
    g_base=0x140000000;
    run(10);
    expect("no watch on: no line, and the game is asked nothing",lines.empty() && !asked);
    reads=0;run(10);
    expect("it looks at most four times a second",reads>0 && reads<=41*8);

    // the usual case: on, and its model comes in with it
    jason.put(ORCA,WATCH,3);run(5);
    expect("a watch that is on with its model: one line",lines.size()==1 && says("watch note (#128): Jason's watch 4fe62ba4 (Crowex Octane 'Orca' - Steel & Black) is on and the game has its model, 0.0 s after it came on (3 of 3 detail levels)"));
    expect("... with the marks, F5 and everything that is worn",says("marks 000001, F5 closed; all that is worn: 11111111:44e21c90 4fe62ba4:44e21c90"));
    run(600);
    expect("... and no second line while nothing changes",lines.size()==1);
    asked=0;jason2.put(ORCA,WATCH,2);played=&jason2;run(20);played=&jason;run(20);
    expect("a new body with the same watch (a respawn, a character change) is no news",lines.size()==1 && !asked);
    played=nullptr;run(5);played=&jason;run(5);
    expect("no body for a while is no news either",lines.size()==1);
    jason2.off(ORCA);played=&jason2;run(5);played=&jason;run(5);
    expect("another body without the watch took none off",lines.size()==1);
    jason.look.with=1;jason.model(ORCA,0);run(5);jason.model(ORCA,3);jason.lay();run(1);
    expect("a list of models shorter than the list of pieces: nothing is concluded",lines.size()==1);
    const uint64_t h=jason.handler[0x2a];jason.handler[0x2a]=0;run(5);jason.handler[0x2a]=h;run(5);
    expect("a list that cannot be read: nothing is concluded",lines.size()==1);
    loading=true;jason.off(ORCA);run(5);jason.put(ORCA,WATCH,3);loading=false;run(5);
    expect("nor from what happens while the game loads",lines.size()==1);

    // case 1: it is taken off again
    g_apply_notes[3]={{9},g_now-1};
    jason.off(ORCA);run(1);
    expect("taken off: it says so, and that no outfit of the mod went onto this body",lines.size()==2 && says("Jason's watch 4fe62ba4") && says("is off again after") && says("the last outfit the mod put on this body: none so far; one still on its way: 0"));
    expect("... without the list of what is worn",!says("all that is worn"));
    jason.put(DIGITAL,WATCH,3);run(.6);g_apply_notes[4]={{7},g_now};g_apply_notes[5]={{7},g_now-20};g_gt_pend=2;run(.2);jason.off(DIGITAL);run(.5);
    expect("gone within a second, just after an outfit of ours",lines.size()==4 && says("8459f6c8 (another watch) is off again after 0.") && says("one still on its way: 1"));
    {double ago=-1;sscanf(strstr(lines.back().c_str(),"this body: "),"this body: %lf s ago",&ago);expect("... how long ago that was, of all that went onto this body the last",ago>=.1 && ago<=.6);}
    g_gt_pend=-1;g_pending=5;jason.put(DIGITAL,WATCH,0);run(.6);jason.off(DIGITAL);run(.5);g_pending=0;
    expect("taken off before its model was there: said as well",lines.size()==5 && says("is off again after 0.") && says("one still on its way: 1"));

    // case 2: it is on, but the game has no model for it
    jason.put(ORCA,WATCH,0);run(2.5);
    expect("no model yet: it is given three seconds",lines.size()==5);
    run(1);
    expect("... then it says that nothing is drawn",lines.size()==6 && says("is on, but the game has NO model for it, 3.") && says("nothing is drawn") && says("all that is worn: 11111111"));
    run(60);
    expect("... once",lines.size()==6);
    jason.model(ORCA,1);run(1);
    expect("the model comes later: said, with the time it took",lines.size()==7 && says("the game has its model now, 6") && says("(1 of 3 detail levels)"));
    jason.model(ORCA,0);run(1);jason.model(ORCA,2);run(10);
    expect("a model that is away for a second is no news",lines.size()==7);
    jason.model(ORCA,0);run(5);
    expect("a model that goes and stays away is",lines.size()==8 && says("NO model"));
    jason.off(ORCA);run(1);

    // the editor's copy, and Lucia
    lines.clear();copy.put(ORCA,WATCH,0);copy_there=true;run(10);
    expect("the copy is not looked at while F5 is closed",lines.empty());
    asked=0;g_cc.open=true;run(5);
    expect("F5's copy: the same words, only from its memory",lines.size()==1 && says("the watch of F5's copy 4fe62ba4") && says("NO model") && says("F5 open") && !says("all that is worn") && !asked);
    copy_there=false;run(5);g_cc.open=false;run(5);
    expect("a copy that goes away took no watch off",lines.size()==1);
    g_who_played=PERSCHAR_LUCIA;jason.put(BAND,LEFT,3);run(1);
    expect("the second place of F5's page Watches, and Lucia by name",lines.size()==2 && says("Lucia's watch 0aad7ffb"));
    jason.put(DIGITAL,WATCH,3);run(1);
    expect("two at once",lines.size()==3 && says("Lucia's watch 8459f6c8"));
    g_who_played=1;jason.off(BAND);run(1);
    expect("... and only the one that goes is off",lines.size()==4 && says("the watch of the played one 0aad7ffb") && says("is off again"));
    g_now=0;jason.off(DIGITAL);run(1);
    expect("a clock that starts again does not stop it",lines.size()==5);

    for(int i=0;i<200;++i){jason.put(ORCA,WATCH,3);run(.5);jason.off(ORCA);run(.5);}
    size_t closing=0;for(auto& l:lines)closing+=l.find("no more of these lines")!=std::string::npos;
    expect("a log cannot fill up: 60 lines a start, and one that says so",closing==1 && lines.back().find("no more of these lines until the game is started again")!=std::string::npos && lines.size()<=60);
    asked=0;const size_t n=lines.size();run(1);jason.put(ORCA,WATCH,3);run(1);
    expect("... after that nothing is written",lines.size()==n);
    if(!fails)printf("%d checks\n",done);
    return fails!=0;
}
"""
with TemporaryDirectory() as d:
    cpp, exe = Path(d) / "t.cpp", Path(d) / "t"
    cpp.write_text(code)
    subprocess.run(["clang++", "-std=c++20", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(exe)], check=True)
    r = subprocess.run([str(exe)], capture_output=True, text=True)
    print(r.stdout.strip(), r.stderr.strip()[:2000])
    assert r.returncode == 0
print("PASS")
