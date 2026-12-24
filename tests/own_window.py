"""Modmee's own window: only in the owner's build, only while the server allows it, never beside ours, as its author set it. Real code, MSVC."""
import subprocess, sys, tempfile
from pathlib import Path
src = Path(__file__).resolve().parent.parent / 'source/src'
edit = (src / 'editapi.inc').read_text(encoding='utf-8')
plugin = (src / 'plugin.cpp').read_text(encoding='utf-8')
creator = (src / 'creator.inc').read_text(encoding='utf-8')
panel = plugin[plugin.index('namespace own_window {'):plugin.index('}  // namespace own_window')] + '}\n'
op = edit[edit.index('std::string op_own_window('):edit.index('#endif', edit.index('std::string op_own_window('))]
shut = edit[edit.index('bool own_open()'):edit.index('std::string mark_now();')]
# its key is asked only past this line, and never while ours is open
gate = creator.index('if (g_ed_on || !g_cfg.own_panel) {')
assert gate < creator.index('const bool f5 = cc_editor_key() || queued;')
assert 'if (own_open()) return out = fail("busy"), false;' in edit[edit.index('bool op_open('):]
# undressed for the work there: the server hears nothing of it (the state is busy, the text is not given)
if (src / 'naked.inc').exists():  # (the players' sources have no such state)
    assert '!un_manual_on()' in edit[edit.index('bool look_settled()'):][:120]
assert '!look_settled()' in edit[edit.index('std::string op_worn('):][:400] and '!look_settled()' in edit[edit.index('if (own) o.yes('):][:120]
assert '#else\n    static constexpr bool own_panel = false;' in plugin  # the players' build: nothing brings it back
at = edit.index('if (op == "own_window")')
assert edit[:at].rstrip().endswith('#ifdef LINKOARTS_OWN_WINDOW')  # the players' build does not know the command
code = r"""#undef NDEBUG
#include <cassert>
#include <string>
#include "core/editor_link.hpp"
using namespace modmee::link;
using Fields = Json;  // (as editapi.inc has it)
bool g_wd_wear_any = true, g_ed_on = false;
struct {
#ifdef LINKOARTS_OWN_WINDOW
    bool own_panel = true;
#else
    static constexpr bool own_panel = false;
#endif
    bool wear_any = true, any_cut = false; int copy_mode = 2;
} g_cfg;
struct { bool open = false; } g_cc;
struct { bool on = false; } g_visit;
int toggled = 0;
void cc_toggle() { g_cc.open = !g_cc.open, ++toggled; }
void logf(const char*, ...) {}
""" + panel + shut + '#ifdef LINKOARTS_OWN_WINDOW\n' + op + r"""
void ask(const std::string& s) { Fields f; assert(Reader(s.data(), s.size()).read(f)); op_own_window(f); }
#endif
int main() {
    own_window::read();
#ifndef LINKOARTS_OWN_WINDOW
    assert(!g_wd_wear_any && !g_cfg.copy_mode);
    return 0;
#else
    assert(!g_cfg.own_panel && !g_wd_wear_any && !g_cfg.copy_mode);  // whatever the file says
    ask(R"({"op":"own_window"})"), assert(!g_cfg.own_panel);
    ask(R"({"op":"own_window","allow":true})");
    assert(g_cfg.own_panel && g_wd_wear_any && g_cfg.copy_mode == 2 && !toggled);  // the author's settings
    own_window::opened(true), assert(!g_wd_wear_any && !g_cfg.copy_mode);          // ours has its own
    own_window::opened(false), assert(g_wd_wear_any && g_cfg.copy_mode == 2);
    g_cc.open = true, assert(own_open());
    g_visit.on = true, assert(!own_open());
    g_visit.on = false;
    g_cfg = {}, own_window::read(), assert(g_cfg.own_panel);                        // the file read again
    ask(R"({"op":"own_window","allow":false})");                                    // the role is gone: it closes
    assert(!g_cfg.own_panel && !g_cc.open && toggled == 1 && !g_wd_wear_any);
    ask(R"({"op":"own_window","allow":false})"), assert(toggled == 1);
#endif
}
"""
vc = r'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
with tempfile.TemporaryDirectory() as tmp:
    (Path(tmp) / 'o.cpp').write_text(code, encoding='utf-8')
    # (the players' build first, then the owner's)
    one = f'@cl /nologo /std:c++20 /EHsc /utf-8 /I"{src}" %1 o.cpp /Fe:o.exe && .\\o.exe || exit /b 1\n'
    (Path(tmp) / 'o.bat').write_text(f'@call "{vc}" >nul 2>nul\n' + one.replace('%1 ', '') + one.replace('%1', '/DLINKOARTS_OWN_WINDOW') + '@echo PASS own window\n')
    sys.exit(subprocess.run(['cmd', '/c', r'.\o.bat'], cwd=tmp).returncode)
