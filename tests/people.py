"""Compile the shipping parser and picker with file I/O adapted for Linux."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "source/src"
plugin = (src / "plugin.cpp").read_text()
editor = (src / "creator.inc").read_text()
data = (root / "plugins/modmee_people.txt").read_text()
names = [line.split("=")[0].strip() for line in data.splitlines() if line and not line.startswith("#")]
assert len(names) == len(set(names)) and len(names) > 2000
blocked = set(re.findall(r'// (\w+)', (src / "people_adult.inc").read_text().split("uint64_t CHILD_MODELS")[1]))
assert not blocked.intersection(names)
for line in data.split("# Extended model list.")[1].splitlines()[1:]:
    assert re.fullmatch(r'[a-z0-9_]+ = .+', line)
    assert not re.search(r'kid|baby|child|boy|girl|teen|infant|toddler|junior|_jr|school|student|cousin|mannequin', line.split("=")[0])

# The copy inside the mod is the shipped list, line for line (tools/make_builtin.py writes it).
sys.path.insert(0, str(root / "tools"))
import make_builtin
assert (src / "builtin_lists.inc").read_text() == make_builtin.text(root / "plugins"), "run python3 tools/make_builtin.py"

def part(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]

code = r'''
#include <algorithm>
#include <chrono>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>
#include <functional>
#include <cerrno>
#include <filesystem>
#include <utility>
std::vector<std::pair<std::string,std::string>> g_people;
struct { unsigned f_who=0; int f_age=0,f_skin=0,f_sex=0; std::string search; } g_cc;
bool g_npc_browse=false;
constexpr unsigned PERSCHAR_LUCIA=1;
unsigned g_who_played=0x072B3FF4u;
namespace vise::game {
uint64_t model_hash64(const char* s){return std::hash<std::string>{}(s);}
}
uint64_t refused=0;
bool not_offered(uint64_t h){return h==refused;}
const char* people_file="modmee_people.txt";
#define _wfopen(path, mode) fopen(people_file,"rb")
#define MM_BASE
std::filesystem::path g_dir;
int said=0;
std::string told;
void logf(const char* f,const char* why,size_t n){char b[400];snprintf(b,400,f,why,n);told=b;++said;}
''' + part(plugin, "std::string trim(", "uint64_t parse_hex(") + "#ifndef MODMEE_CHARACTER\n" + part(
    plugin, '#include "builtin_lists.inc"', "void become_menu_shutdown();"
) + part(editor, "std::string cc_lower(", "std::string cc_upper(") + part(
    editor, '#include "people_tags.inc"', '// the person whose look is worn now:'
) + r'''
int main(){
    g_cc.search="M7 Mara";
    auto male=cc_face_people();
    assert(male.size()==4 && g_people.size()==EXPECTED);
    for (const char* n:{"g_m_m_m7mara_00","g_m_m_m7mara_01","g_m_m_m7mara_grd_00","g_m_m_m7mara_ldr_00"})
        assert(std::count_if(male.begin(),male.end(),[&](int k){return g_people[k].first==n;})==1);
    g_who_played=PERSCHAR_LUCIA;
    auto female=cc_face_people();
    assert(female.size()==1 && g_people[female[0]].first=="g_f_m_m7mara_00");
    g_cc.f_sex=0;
    assert(cc_face_people().size()==5);
    g_cc.search="M7MARA_GRD";
    assert(cc_face_people().size()==1);
    refused=vise::game::model_hash64("g_m_m_m7mara_grd_00");
    assert(cc_face_people().empty());
    g_cc.search.clear();
    assert(cc_face_people().size()==EXPECTED-1);
    assert(cc_sex("ie_gange_m_00",nullptr)==2 && cc_sex("s_f_x_aa_airlineattendant_00",nullptr)==1);
    printf("PASS %zu models loaded, four men, one woman, model search and refusal filtering\n",g_people.size());
    // #109: only the program files copied, a list that is empty, a list that cannot be read: everyone is still there
    const auto shipped=g_people;
    assert(!said);
    for (const char* f:{"no_such_file.txt",EMPTY,"."}) {
        people_file=f;
        g_people.clear();
        people_load(true);
        assert(g_people==shipped);
    }
    assert(said==1 && told.find("modmee_people.txt is not there beside modmee.asi")!=std::string::npos);
    people_file=OWN;  // a list of the player's own still comes first
    people_load(true);
    assert(g_people.size()==1 && g_people[0].first=="cs_abel" && g_people[0].second=="My Abel" && said==1);
    puts("PASS people list missing, empty or unreadable beside the mod: the same list from inside it; an own list wins");
}
'''
with tempfile.TemporaryDirectory() as td:
    path = Path(td) / "people.cpp"
    path.write_text(code)
    (Path(td) / "empty.txt").write_text("# nobody\n\n")
    (Path(td) / "own.txt").write_text("cs_abel = My Abel\n")
    exe = Path(td) / "people"
    subprocess.run(["clang++","-std=c++20","-O1","-fsanitize=address,undefined",
                    f"-DEXPECTED={len(names)}",f'-DEMPTY="{td}/empty.txt"',f'-DOWN="{td}/own.txt"',"-I",src,path,"-o",exe],check=True)
    subprocess.run([exe],cwd=root/"plugins",check=True)
