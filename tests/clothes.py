"""All the game's clothes: whose body an unnamed piece is cut for, what is offered, whose uniform it is. Real code, MSVC."""
import subprocess, sys, tempfile
from pathlib import Path
src = Path(__file__).resolve().parent.parent / 'source/src'
text = (src / 'editapi.inc').read_text(encoding='utf-8')
uniform = text[text.index('bool uniform_of(const std::string& model)\n{'):text.index("// `all`: everyone the engine can put on")]
keep = text[text.index('std::string op_keep_piece('):text.index('std::string op_keep_kind(')]
# what cannot go on is answered before anything is pressed: what is worn stays
press = keep.index('cc_press(')
assert keep.index('locked(r.arg)') < press and keep.index('in_memory(r.arg)') < press
assert 'locked(r.arg)' in text[text.index('std::string op_try('):text.index('bool in_memory(')]
code = r'''#undef NDEBUG
#include <cassert>
#include <cctype>
#include <cstring>
#include <string>
#include "core/make.hpp"
#include "core/editor_link.hpp"
using namespace modmee::make;
struct Part { int kind; const char *end, *id, *local; };
#include "piece_parts.inc"
''' + uniform + r'''
int main() {
    Index x;
    x.of[1] = {100, 0, 5}, x.of[2] = {100, 0, 5}, x.of[3] = {200, 0, 5}, x.of[4] = {0, 0, 5}, x.of[5] = {200, 0, 5};
    x.known(1, 1, 17);
    assert(sex_of(x.kin(2)) == 1 && x.kin(2).sexes == MEN && x.kin(2).named == 17);  // a colour of a man's shirt
    assert(!x.kin(3).sexes && !x.kin(4).sexes && !x.kin(9).sexes);
    x.known(5, 2, -1), x.known(5, 1, 3);
    assert(x.kin(3).sexes == (MEN | WOMEN) && sex_of(x.kin(3)) == 0 && x.kin(3).named == 3);
    x.known(4, 1, 1);
    assert(!x.kin(4).sexes);  // no mesh: nothing is said of the others without one
    assert(sits(true, true, true, 1, 1) == Sits::Through && sits(true, true, false, 0, 1) == Sits::Through);
    assert(sits(true, false, false, 0, 1) == Sits::Uneven && sits(true, true, true, 2, 2) == Sits::Uneven);
    assert(sits(true, true, true, 2, 1) == Sits::Well && sits(true, true, true, 0, 1) == Sits::Well && sits(false, true, false, 0, 1) == Sits::Well);
    for (const char* m : {"s_f_x_ab_policeboat_00", "ie_copsc_m_00", "s_m_x_aa_lightarmoredswat_00", "s_f_x_vd_firefighteruniform_00", "s_m_x_paramedic_00"}) assert(uniform_of(m));
    for (const char* m : {"a_m_y_beach_00", "a_f_items_00", "s_m_x_waiter_00", ""}) assert(!uniform_of(m));
    using modmee::link::Rules;
    assert(Rules::from(nullptr).service);
    const auto service = [](const std::string& s) { modmee::link::Json f; assert(modmee::link::Reader(s.data(), s.size()).read(f)); return Rules::from(f.get("rules")).service; };
    assert(!service(R"({"op":"open","rules":{"net":true}})") && service(R"({"op":"open","rules":{"net":true,"service":true}})"));
    int last = -1; bool closed = true;
    for (const Part& p : PARTS) {  // each kind ends with "everything else"
        if (p.kind != last) assert(closed), last = p.kind;
        closed = !*p.end;
    }
    assert(closed);
}
'''
vc = r'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
with tempfile.TemporaryDirectory() as tmp:
    (Path(tmp) / 'c.cpp').write_text(code, encoding='utf-8')
    (Path(tmp) / 'c.bat').write_text(f'@call "{vc}" >nul 2>nul\n@cl /nologo /std:c++20 /EHsc /utf-8 /I"{src}" c.cpp /Fe:c.exe && .\\c.exe && echo PASS clothes\n')
    sys.exit(subprocess.run(['cmd', '/c', r'.\c.bat'], cwd=tmp).returncode)
