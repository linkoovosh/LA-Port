"""Modmee's own settings asked for and set by the window: each one is told, moved and kept, and the look stays. Real code, MSVC."""
import subprocess, sys, tempfile
from pathlib import Path
src = Path(__file__).resolve().parent.parent / 'source/src'
text = (src / 'editapi.inc').read_text(encoding='utf-8')
code = text[text.index('constexpr const char* SETTINGS[]'):text.index("// The cards' pictures, taken while the window hides")]
names = text[text.index('bool names_ru()'):text.index('struct Named {')]
assert 'naked' not in code.lower()
plugin = (src / 'plugin.cpp').read_text(encoding='utf-8')
assert 'g_cfg.wear_any = authors ? any : g_cfg.any_cut;' in plugin and 'const bool authors = g_cfg.own_panel && !ours;' in plugin and 'k == "editor_any_cut"' in plugin and 'k == "editor_names"' in plugin
visit = text[text.index('void begin_visit('):text.index('void end_visit(')]
assert 'g_visit.has_person = false;' in visit
host = r'''#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include "core/editor_link.hpp"
using namespace modmee::link;
constexpr uint32_t PERSCHAR_LUCIA = 1, PERSCHAR_JASON = 2;
uint32_t g_cc_who = 1, g_lists = 0, g_tb_gen = 0;
double g_now = 0;
struct { bool custom_looks = true; int stock_cards = 2; std::string names; } g_cfg;
bool g_wd_wear_any = false, g_stack_clothes = false, disk = true, blocked = false;
std::map<std::string, std::string> ini;
void ini_set(const char* k, const std::string& v) { if (disk) ini[k] = v; }
void load_cfg(bool)
{
    if (ini.count("custom_looks")) g_cfg.custom_looks = ini["custom_looks"] == "1";
    if (ini.count("editor_any_cut")) g_wd_wear_any = ini["editor_any_cut"] == "1";
    if (ini.count("stock_cards")) g_cfg.stock_cards = std::stoi(ini["stock_cards"]);
    if (ini.count("editor_names")) g_cfg.names = ini["editor_names"];
}
void wd_layer_mode(int m) { if (disk) g_stack_clothes = m == 1; }
struct { int kind = 0; } g_clothcolour;
struct Pack { std::string code, name; };
struct {
    std::unordered_map<std::string, std::string> labels;
    std::vector<Pack> packs;
    std::string code;
    void scan() { packs = {{"", "English"}, {"ko-KR", "Korean"}}; }
    void load(const std::string& c) { code = c, labels.clear(); if (c == "ko-KR") labels["Shirt"] = "Syeocheu"; }
    bool known(const std::string& c) const { return std::any_of(packs.begin(), packs.end(), [&](const Pack& p) { return p.code == c; }); }
} g_ui_language;
void ui_lang_init() { g_ui_language.scan(); }
struct Words { std::string shirt = "Rubashka"; } g_words;
const std::string* word(const std::string& k) { return k == "Shirt" ? &g_words.shirt : nullptr; }
struct CcSnap { int person = -1, clothes = 0; };
int person = 7, clothes = 42;
CcSnap cc_snap_take() { return {person, clothes}; }
void full_snapshot(CcSnap&) {}
void cc_snap_put(const CcSnap& s, bool) { person = s.person, clothes = s.clothes; }
void cc_pick_person(int k) { person = k, clothes = 0; }
int cc_look_now() { return person; }
void su_prev_back(const char*) {}
void lc_cancel() {}
bool ol_pick_blocked() { return blocked; }
void logf(const char*, ...) {}
struct Job { enum Kind { None, Look, Restore } kind = None; size_t undo = 0; } g_job;
struct { struct { bool own = true; } rules; CcSnap person; bool has_person = false; double dress = 0; } g_visit;
std::vector<int> g_cc_undo;
void job(Job::Kind k, int32_t) { g_job = {k, g_cc_undo.size()}; }
void new_step() { g_cc_undo.push_back(1); }
void one_step(size_t before) { g_cc_undo.resize(std::min(g_cc_undo.size(), before + 1)); }
''' + names + code + r'''
bool later = false;
std::string set(const std::string& id, const std::string& value)
{
    Request q;
    const std::string s = "{\"op\":\"setting\",\"id\":\"" + id + "\",\"value\":\"" + value + "\"}";
    assert(Reader(s.data(), s.size()).read(q.json));
    std::string out;
    later = op_setting(q, out);
    return out;
}
bool ok(const std::string& s) { return s.rfind("{\"ok\":true", 0) == 0; }
bool err(const std::string& s, const char* c) { return s.find(std::string("\"err\":\"") + c + "\"") != std::string::npos; }
int main()
{
    const std::string all = op_settings();
    for (const char* id : SETTINGS) assert(all.find(std::string("\"id\":\"") + id + "\"") != std::string::npos);
    assert(all.find("Z-ROX") != std::string::npos);
    // every one moves both ways, and is told as moved; the look and its undo steps stay
    const std::vector<std::vector<std::string>> two{{"salon", "off", "on"}, {"cuts", "all", "fits"}, {"layers", "on", "off"}, {"pictures", "off", "on"}, {"language", "en", "ko-KR"}, {"language", "ru", "en"}};
    for (const auto& t : two)
        for (int i : {1, 2}) {
            const auto lists = g_lists;
            assert(ok(set(t[0], t[i])) && !later && setting_now(t[0]) == t[i] && g_lists > lists);
            assert(person == 7 && clothes == 42 && g_cc_undo.empty());
        }
    set("language", "ru");
    assert(*shown("Shirt") == "Rubashka");
    set("language", "ko-KR");
    assert(*shown("Shirt") == "Syeocheu" && !shown("Hat"));
    set("language", "en");
    assert(!shown("Shirt"));
    assert(ok(set("language_scan", "")));
    // a file that cannot be written is said, not hidden
    disk = false;
    assert(err(set("cuts", "all"), "file") && err(set("layers", "on"), "file"));
    assert(set("cuts", "all").find("\"value\":\"fits\"") != std::string::npos);  // and what stands is told
    disk = true;
    // what makes no sense changes nothing
    assert(err(set("cuts", "on"), "bad") && err(set("layers", "2"), "bad") && err(set("language", "xx"), "gone") && err(set("anatomy", "on"), "bad"));
    // the person off and on again: what was worn on them comes back, each is one step
    assert(set("person", "off").empty() && later && person == -1 && g_cc_undo.size() == 1);
    assert(set("person", "on").empty() && later && person == 7 && clothes == 42 && g_cc_undo.size() == 2);
    // on a server a character is always somebody's look
    g_visit.rules.own = false;
    assert(err(set("person", "off"), "denied") && person == 7 && !later);
    g_visit.rules.own = true, g_visit.has_person = false, person = -1;
    assert(err(set("person", "on"), "no_person"));
    puts("PASS the editor's further settings: told, moved, kept; the look stays");
}
'''
vc = r'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
with tempfile.TemporaryDirectory() as tmp:
    (Path(tmp) / 'more.cpp').write_text(host, encoding='utf-8')
    (Path(tmp) / 'more.bat').write_text(f'@call "{vc}" >nul 2>nul\n@cl /nologo /std:c++20 /EHsc /utf-8 /I"{src}" more.cpp /Fe:more.exe && .\\more.exe\n')
    sys.exit(subprocess.run(['cmd', '/c', r'.\more.bat'], cwd=tmp).returncode)
