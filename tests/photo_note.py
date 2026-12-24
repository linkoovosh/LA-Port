"""Report #126 (0.41.2): with another person's look on, photo mode opens but calls itself unavailable. The cause is not proven:
the game does the same without any mod for some outfits, so the pieces of the look may be it. photonote.inc writes two lines
after a pause: what photo mode found, and which of the game's own outfit rules are met by which pieces. This runs the
production file over a small game: the lines come after a pause and only then, they name the look, the rules and the pieces,
a log cannot fill up with them, and nothing in the game is changed or asked while the game simply runs.
Run python3 tests/photo_note.py.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import re
import struct
import subprocess

root = Path(__file__).resolve().parents[1]
src = root / "source" / "src"
note = (src / "photonote.inc").read_text()
plugin = (src / "plugin.cpp").read_text()

# The address of the game's mark comes out of the very bytes the file checks before it reads it:
# mov eax,[rip+a]; mov [rip+b],eax; ret
site = re.search(r"S_PHOTO_ON\{(0x[0-9A-Fa-f]+), \{([^}]*)\}\}", note)
at, code_bytes = int(site[1], 16), bytes(int(b, 16) for b in site[2].split(","))
assert len(code_bytes) == 13 and code_bytes[:2] == b"\x8b\x05" and code_bytes[6:8] == b"\x89\x05" and code_bytes[12] == 0xC3
picture = at + 6 + struct.unpack_from("<i", code_bytes, 2)[0]
mark = at + 12 + struct.unpack_from("<i", code_bytes, 8)[0]
assert picture == 0x0ABBEF40 and mark == 0x0692CF48, (hex(picture), hex(mark))
assert mark == int(re.search(r"RVA_PHOTO_LAST = (0x[0-9A-Fa-f]+)", note)[1], 16)
# So does the address of the outfit rules: movzx r9d,word [rip+a]; test r9,r9; je; mov r8,[rip+b]
site = re.search(r"S_OUTFIT_RULES\{(0x[0-9A-Fa-f]+), \{([^}]*)\}\}", note)
at, code_bytes = int(site[1], 16), bytes(int(b, 16) for b in site[2].split(","))
assert len(code_bytes) == 24 and code_bytes[:4] == b"\x44\x0f\xb7\x0d" and code_bytes[17:20] == b"\x4c\x8b\x05"
rows = at + 24 + struct.unpack_from("<i", code_bytes, 20)[0]
assert at + 8 + struct.unpack_from("<i", code_bytes, 4)[0] == rows + 8 == 0x0AB569E8
assert rows == int(re.search(r"RVA_OUTFIT_RULES = (0x[0-9A-Fa-f]+)", note)[1], 16)

# Called once per tick, before anything else of the mod has its turn, and it writes nothing into the game.
steps = plugin[plugin.index("void tick_steps(double dt)\n{"):]
steps = steps[:steps.index("\n}\n")]
assert steps.count("pn_tick();") == 1 == plugin.count("pn_tick();") and plugin.count('#include "photonote.inc"') == 1
assert steps.index("g_now += dt;") < steps.index("pn_tick();") < steps.index('tk_lap("tick setup");')
body = "\n".join(line.split("//")[0] for line in note.splitlines())
for word in ("wr(", "safe_write", "WriteProcessMemory", "put_on", "dress(", "apply(", "memcpy", "SetOutfit", "g_ol.st = ", "g_pending = "):
    assert word not in body, word
assert re.findall(r"\bcall\((\w+)", body) == ["PN_MEETS_RULE"] and body.count("NativeCall") == 1, "the one native it calls itself only answers a question"

code = r"""
#define MODMEE_LOCAL_GARMENTS
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
struct Site{uint32_t rva;std::vector<uint8_t> bytes;};
struct Item{uint32_t h=0;};
namespace vise{
struct NativeHandle{uint64_t v=0;bool valid()const{return v!=0;}};
struct NativeCall{uint64_t ped=0;uint32_t number=0;bool answer=false;void push_handle(NativeHandle h){ped=h.v;}void push_u32(uint32_t v){number=v;}bool return_bool()const{return answer;}};
}
enum class Stage{Init,Ready};enum class OlState{Idle,Apply};
constexpr uint32_t PERSCHAR_LUCIA=0xd058819f,PERSCHAR_JASON=0x072b3ff4;
Stage g_stage=Stage::Ready;
uintptr_t g_base=0x140000000;
uint32_t g_who_played=PERSCHAR_JASON;
uint64_t g_src_active=0;
struct{uint64_t model=0;OlState st=OlState::Idle;}g_ol;
struct{std::atomic<long> outfit{0},dress{0};}g_wc;
struct{bool open=false;}g_cc;
uint32_t g_pending=0;
bool g_bs_on=false;
namespace bsn{constexpr uint64_t IS_CUTSCENE_PLAYING=0x5729033625EDA6F2ULL;}
// the game
uint64_t now_ms=1000;
uint32_t photo_mark=0xffffffffu;
int asked=0,mark_reads=0,site_checks=0,rule_checks=0,rules_asked=0;
bool same_code=true,loading=false,scene=false,ready=true,readable=true;
std::vector<Item> look_jason,look_lucia,body;
bool has_jason=false,has_lucia=false,own_model=true;
std::vector<std::string> log_lines,rule_lines;
// its pieces and outfit rules, laid out in memory as the game has them
struct Tags{uint32_t kind,a,b,n;const uint32_t* at;};
struct Entry{uint32_t h,parent;uint8_t gap[0x28];const Tags* tags;uint16_t n;uint8_t rest[0x1e];};
struct Points{uint32_t tag;int8_t worth;uint8_t gap[3];};
struct Rule{uint32_t number;uint8_t gap[12];const Points* at;uint16_t n;uint8_t gap2[12];uint8_t takes,rest[9];};
static_assert(sizeof(Tags)==0x18 && sizeof(Entry)==0x58 && offsetof(Entry,tags)==0x30 && offsetof(Entry,n)==0x38);
static_assert(sizeof(Rule)==0x30 && offsetof(Rule,at)==0x10 && offsetof(Rule,n)==0x18 && offsetof(Rule,takes)==0x26 && sizeof(Points)==8);
std::vector<Entry> pieces;
std::vector<Rule> rules;
uint16_t rules_n=0;
bool list_ready=true;
namespace ai{
struct Cat{int entries=0;};
bool cat_read(Cat& c){c.entries=int(pieces.size());return list_ready;}
uintptr_t cat_find(const Cat&,uint32_t h){for(Entry& e:pieces)if(e.h==h)return reinterpret_cast<uintptr_t>(&e);return 0;}
}
uint64_t GetTickCount64(){return now_ms;}
bool site_ok(const Site& s){
    if(s.rva==0x00FA2838){++rule_checks;return same_code && s.bytes.size()==24;}
    ++site_checks;return same_code && s.rva==0x028C0430 && s.bytes.size()==13;
}
template<class T> bool rd(uintptr_t p,T& x){
    if(p==g_base+0x0692CF48){++mark_reads;if(!readable)return false;x=static_cast<T>(photo_mark);return true;}
    if(p==g_base+0x0AB569E0){x=static_cast<T>(reinterpret_cast<uintptr_t>(rules.data()));return true;}
    if(p==g_base+0x0AB569E8){x=static_cast<T>(rules_n);return true;}
    if(p<0x10000 || (p>=g_base && p<g_base+0x10000000))return false;
    memcpy(&x,reinterpret_cast<const void*>(p),sizeof x);return true;
}
// the game's own sum: for each rule tag, once for each worn piece that has it (0x27A3BC0)
bool call(uint64_t hash,vise::NativeCall& nc){
    ++rules_asked;
    if(hash!=0x96E960A6566F49B5ULL || nc.ped!=7)return false;
    for(const Rule& r:rules)if(r.number==nc.number){
        int sum=0;
        for(const Item& w:body)for(int k=0;k<r.n;++k){
            bool has=false;
            for(uint32_t h=w.h;h;){
                const uintptr_t at=ai::cat_find({},h);
                if(!at)break;
                const Entry& e=*reinterpret_cast<const Entry*>(at);
                for(int i=0;i<e.n;++i)if(e.tags[i].kind==0x2F77D9)for(uint32_t t=0;t<e.tags[i].n;++t)has|=e.tags[i].at[t]==r.at[k].tag;
                h=e.parent;
            }
            if(has)sum+=r.at[k].worth;
        }
        nc.answer=sum>=r.takes;return true;
    }
    return false;
}
bool in_load(){return loading;}
uintptr_t real_player_ptr(){return 0x1000;}
vise::NativeHandle real_player_ped(){return {7};}
bool exists(vise::NativeHandle){++asked;return true;}
const std::vector<Item>* story_look(uint32_t who){return who==PERSCHAR_JASON?(has_jason?&look_jason:nullptr):has_lucia?&look_lucia:nullptr;}
std::vector<Item> capture(vise::NativeHandle){++asked;return body;}
bool contains(const std::vector<Item>& v,uint32_t h){for(const Item& i:v)if(i.h==h)return true;return false;}
uint64_t sk_model_of(uintptr_t){return own_model?0xAAAAULL:0xBBBBULL;}
bool story_model(uint32_t,uintptr_t){return own_model;}
int bs_q(uint64_t h,vise::NativeHandle){++asked;return h==0x273014C35F437051ULL?ready:-1;}
int bs_ask(uint64_t h){++asked;return h==bsn::IS_CUTSCENE_PLAYING?scene:h==0xB7CB1BED799F158EULL?1:-1;}
bool bs_native_switching(){return false;}
bool coll_valid(uint32_t c){return c!=0;}
size_t longest=0;
void logf(const char* f,...){
    static char b[40000];va_list a;va_start(a,f);const int n=vsnprintf(b,sizeof b,f,a);va_end(a);
    longest=std::max(longest,size_t(n));
    (strstr(b,"outfit rules")?rule_lines:log_lines).push_back(b);
}
""" + note + r"""
int fails=0,done=0;
void expect(const char* what,bool ok){++done;if(!ok){++fails;printf("FAIL %s\n",what);for(auto& l:log_lines)printf("   %s\n",l.c_str());}}
bool says(const char* t){return !log_lines.empty() && log_lines.back().find(t)!=std::string::npos;}
bool rules_say(const std::string& t){  // the second line belongs to the first, and ends with this
    if(rule_lines.empty() || rule_lines.size()!=log_lines.size())return false;
    const std::string& l=rule_lines.back();
    const bool ok=l.size()>t.size() && l.compare(l.size()-t.size(),t.size(),t)==0;
    if(!ok)printf("   %s\n",l.c_str());
    return ok;
}
void run(int n){for(int i=0;i<n;++i){now_ms+=16;pn_tick();}}
void pause(uint64_t ms,bool photo){static uint32_t pic=5000;if(photo)photo_mark=pic+=300;now_ms+=ms;pn_tick();}
void fresh(){g_pn=PhotoNote{};log_lines.clear();rule_lines.clear();asked=0;mark_reads=0;}
int main(int argc,char** argv){
    const std::string part=argc>1?argv[1]:"";
    if(part=="other code"){  // another version of the game: said once, the mark is never read
        same_code=false;
        run(200);
        expect("it says once that it cannot read the mark",log_lines.size()==1 && says("not where this version expects it"));
        pause(9000,true);
        expect("a pause is still written, without a claim about photo mode",log_lines.size()==2 && says("photo mode not readable"));
        expect("the mark is not read there and the bytes are compared once",mark_reads==0 && site_checks==1);
        expect("the outfit rules are not read there either",rule_lines.size()==1 && rule_lines[0].ends_with(": not readable") && rules_asked==0);
        pause(9000,true);
        expect("... and their bytes are compared once",rule_checks==1 && site_checks==1);
        return fails?1:(printf("%d checks\n",done),0);
    }
    if(part=="no game"){  // before the mod knows the game
        g_stage=Stage::Init;
        run(50);pause(9000,true);
        g_stage=Stage::Ready;g_base=0;
        run(50);pause(9000,true);
        expect("nothing happens before the mod is ready",log_lines.empty() && rule_lines.empty() && !asked && !mark_reads && !site_checks && !rule_checks);
        return fails?1:(printf("%d checks\n",done),0);
    }
    run(2000);
    expect("the running game: no line, nothing asked",log_lines.empty() && asked==0 && rules_asked==0 && rule_checks==0);
    pause(600,false);
    expect("a stutter is no pause",log_lines.empty() && asked==0);
    pause(4200,false);
    expect("a pause without photo mode",log_lines.size()==1 && says("stood still for 4.2 s, photo mode was not on; Jason played"));
    expect("... with no look on",says("(their own body), no look of another person;"));
    run(500);
    expect("one line for one pause",log_lines.size()==1);

    has_jason=true;g_ol.model=0xf00dULL;look_jason={{1},{2},{3}};body={{1},{3},{9}};scene=true;ready=false;
    pause(31000,true);
    expect("photo mode, Jason wears a look",log_lines.size()==2 && says("stood still for 31.0 s, photo mode was ON; Jason played"));
    expect("... it names the look and what of it is on",says("the look of 000000000000f00d, 2 of its 3 pieces on;"));
    expect("... and what the game answers",says("every piece loaded 0, cut scene 1, game camera 1,"));
    run(500);
    expect("one line for one photo mode",log_lines.size()==2);

    g_who_played=PERSCHAR_LUCIA;has_lucia=true;look_lucia={{4}};body={{4}};g_src_active=0xbeefULL;own_model=false;g_ol.st=OlState::Apply;g_cc.open=true;g_wc.outfit=3;g_wc.dress=1;
    pause(8000,true);
    expect("Lucia's look is hers",log_lines.size()==3 && says("Lucia played, model 000000000000bbbb (another body), the look of 000000000000beef, 1 of its 1 pieces on;"));
    expect("... the mod's own part in it",says("still on its way 1; put on by the mod this minute: 3 outfits, 1 looks; F5 open"));
    g_ol.st=OlState::Idle;g_cc.open=false;own_model=true;

    // A runner whose ticks go on while photo mode is open: the mark moves with every picture.
    run(500);
    size_t had=log_lines.size();
    for(int i=0;i<3000;++i){++photo_mark;now_ms+=16;pn_tick();}
    expect("ticks that go on in photo mode: one line",log_lines.size()==had+1 && says("stood still for 0.0 s, photo mode was ON"));
    run(500);
    expect("... and none after it",log_lines.size()==had+1);

    loading=true;had=log_lines.size();
    pause(20000,false);
    loading=false;
    expect("no line for a loading screen",log_lines.size()==had);
    readable=false;pause(5000,true);readable=true;
    expect("a mark that cannot be read is no photo mode",says("photo mode not readable"));
    run(10);
    had=log_lines.size();
    run(100);
    expect("the first reading after it is no photo mode either",log_lines.size()==had);

    // The game's outfit rules: which are met, what each takes, and which of the worn pieces bring the points.
    static const uint32_t bare[]={0xAA,0x11},cloth[]={0xCC},shoe[]={0xBB};
    static const Tags bare_tags[]={{0x1234,0,0,1,cloth},{0x2F77D9,0,0,2,bare}},cloth_tags[]={{0x2F77D9,0,0,1,cloth}},shoe_tags[]={{0x2F77D9,0,0,1,shoe}};
    static const Points undressed[]={{0xAA,2,{}},{0xBB,1,{}},{0xCC,-5,{}}},dressed[]={{0xCC,1,{}}};
    pieces={{0x10,0,{},bare_tags,2,{}},{0x20,0,{},cloth_tags,1,{}},{0x30,0x31,{},nullptr,0,{}},{0x31,0,{},shoe_tags,1,{}},{0x40,0,{},nullptr,0,{}}};
    rules={{0x1a2b3c4d,{},undressed,3,{},3,{}},{0x5e6f7a8b,{},dressed,1,{},1,{}}};rules_n=2;
    body={{0x10},{0x30},{0x40}};
    pause(5000,true);
    expect("the rule that is met, with its pieces (one has its tag from the piece it is made from)",rules_say(": 1 of 2: 1a2b3c4d (3: 00000010 +2, 00000030 +1)"));
    body={{0x10},{0x30},{0x20}};
    pause(5000,true);
    expect("with clothes on another rule is met",rules_say(": 1 of 2: 5e6f7a8b (1: 00000020 +1)"));
    body={{0x40}};
    pause(5000,true);
    expect("no rule met",rules_say("bring them): 0 of 2"));
    list_ready=false;body={{0x20}};rules[1].takes=0;
    pause(5000,true);
    expect("a rule is still named when the pieces cannot be read",rules_say(": 1 of 2: 5e6f7a8b (0: no piece)"));
    list_ready=true;
    rules_asked=0;
    for(uint16_t odd:{uint16_t(0),uint16_t(60000)}){
        rules_n=odd;
        pause(5000,true);
        expect("a table that cannot be right is not used",rules_say(": not readable") && rules_asked==0);
    }
    {   // the most a log line can meet: it stays below the 4 KB of logf and says that it is not complete
        const std::vector<Rule> had_rules=rules;const std::vector<Entry> had_pieces=pieces;
        rules.assign(400,{0,{},dressed,1,{},1,{}});body.clear();pieces.clear();
        for(uint32_t i=0;i<400;++i)rules[i].number=0x10000000+i;
        for(uint32_t i=1;i<=60;++i){pieces.push_back({0x20000000+i,0,{},cloth_tags,1,{}});body.push_back({0x20000000+i});}
        rules_n=400;longest=0;
        pause(5000,true);
        expect("a long line fits and counts what it leaves out",longest>2000 && longest<3600 && rule_lines.back().find(": 400 of 400: 10000000 (1: 20000001 +1, ")!=std::string::npos &&
               rule_lines.back().find(" 20000008 +1, ...), 10000001 (1:")!=std::string::npos && rule_lines.back().ends_with(" more"));
        rules=had_rules;pieces=had_pieces;rules_n=2;body={{4}};
    }
    fresh();run(5);
    for(int i=0;i<200;++i){pause(3000,false);run(3);}
    expect("pauses: 15 lines per start at most",log_lines.size()==15);
    for(int i=0;i<200;++i){pause(3000,true);run(3);}
    expect("photo mode: 40 more at most",log_lines.size()==55 && rule_lines.size()==55);
    asked=rules_asked=0;
    pause(3000,true);
    expect("... and nothing is asked for a line that is not written",asked==0 && rules_asked==0);

    fresh();photo_mark=0xffffffffu;run(5);
    photo_mark=1234;now_ms+=2500;pn_tick();
    expect("the first photo mode of a start",says("photo mode was ON"));
    photo_mark=0xffffffffu;now_ms+=2500;pn_tick();
    expect("the start value is none",says("photo mode was not on"));
    return fails?1:(printf("%d checks\n",done),0);
}
"""
with TemporaryDirectory() as d:
    cpp, exe = Path(d) / "t.cpp", Path(d) / "t"
    cpp.write_text(code)
    subprocess.run(["clang++", "-std=c++20", "-O1", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-unused-variable", str(cpp), "-o", str(exe)], check=True)
    for part in ("", "other code", "no game"):
        r = subprocess.run([str(exe), part], capture_output=True, text=True)
        print(part or "the game", "|", r.stdout.strip())
        assert r.returncode == 0, part or "the game"
print("PASS")
