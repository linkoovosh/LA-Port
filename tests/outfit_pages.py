"""Outfits page: More / Previous saved outfits page through the list that is shown, the saved outfits for the body
the character wears (wd_clothing_body), a copied body of the other sex included (Copy -> Body, copy_any_sex=1).
The shipped list, page and row code on synthetic outfit files. Native, temp folder only."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / 'source/src'
editor = (src / 'creator.inc').read_text()
wear = (src / 'wear_ui.inc').read_text()
outfits = (src / 'outfitlib.inc').read_text()


def part(text, start, stop):
    pos = text.index(start)
    return text[pos:text.index(stop, pos)]


def fn(text, start):
    return part(text, start, '\n}\n') + '\n}\n'


# The Outfits page lists the saved outfits for wd_clothing_body() in both layouts, and its page rows go to su_outfit_page.
page = part(editor, '} else if (g_cc.page == P_OUTFITS) {', 'su_pp_build();')
assert 'const int body = wd_clothing_body();' in page, 'the Outfits page lists the outfits for the worn body'
assert page.count('su_outfit_rows(v, body, who);') + page.count('su_outfit_rows(v,body,who);') == 2, 'both layouts list them'
assert 'case A_OUTFIT_PAGE: su_outfit_page(r.arg); return;' in editor, 'a page row goes to su_outfit_page'

prog = r'''
#include "core/view.hpp"
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>
#include "outfitlib.h"
constexpr uint32_t PERSCHAR_LUCIA = 0xD058819Fu, PERSCHAR_JASON = 0x072B3FF4u;
constexpr int A_NONE = 0, P_OUTFITS = 7;
enum { A_OUTFIT = 900, A_OUTFIT_NEW, A_UI3_OUTFIT };
std::filesystem::path g_dir;
double g_now = 100;
uint32_t g_cc_who = PERSCHAR_LUCIA;
struct { bool on = false; int sex = 0; } g_pe;
bool g_npc_browse = false;
struct { bool ui3 = false; } g_cfg;
struct PTag { int sex = 0; };
std::vector<std::pair<std::string, std::string>> g_people;
const PTag* cc_tag(const std::string&) { return nullptr; }
int cc_sex(const std::string&, const PTag*) { return 0; }
int cc_look_now() { return -1; }  // no person's look on: the character's own sex (wd_body_sex)
namespace body_preset {
int copied = 0;  // Copy -> Body of the other sex: that body's sex (1 a woman's, 2 a man's); 0 the character's own body
bool body_of(uint32_t, int& sex, uint64_t& model) { if (!copied) return false; sex = copied; model = 25; return true; }
}
struct Ui3Try { int n = 0, page = 0; } g_ui3_try;
bool su_ui3_try_live() { return false; }
int g_ui3_outfit_more = 0, g_ui3_arm_n = 0, g_ui3_arm_op = -1;
double g_ui3_arm_t = -1e9;
''' + part(editor, 'bool cc_other() {', '\n') + '\n' + part(editor, 'bool cc_ui3_on() {', '\n') + '\n' + \
    fn(editor, 'void cc_row(CcView& v, int kind, std::string text, int act = A_NONE') + \
    fn(wear, 'int wd_body_sex()') + fn(wear, 'int wd_clothing_body()') + \
    part(outfits, 'constexpr int A_OUTFIT_PAGE', 'olib::Store& su_outfit_store()') + fn(outfits, 'olib::Store& su_outfit_store()') + \
    fn(outfits, 'void su_outfits_scan(') + fn(outfits, 'uint32_t su_outfit_listed(int n)') + \
    fn(outfits, 'void su_outfit_rows(') + fn(outfits, 'void su_outfit_page(int page)') + r'''
static int fail = 0;
static void check(bool ok, const std::string& what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str()); fail += !ok; }
static void put(int n, int sex)
{
    std::ofstream(g_dir / "modmee_saved" / olib::fileName(uint32_t(n)), std::ios::binary)
        << "modmee outfit\nsex " << sex << "\nname Look " << n << "\nwear 0 " << std::hex << (0x1a2b00 + n) << ":00000000\n";
}
struct Shown { std::vector<int> outfits; int more = -1, previous = -1; };
static Shown shown(const std::string& who)
{
    CcView v;
    su_outfit_rows(v, wd_clothing_body(), who);  // as the Outfits page lists them
    Shown s;
    for (const auto& r : v.rows) {
        if (r.act == A_OUTFIT) s.outfits.push_back(r.arg);
        if (r.act == A_OUTFIT_PAGE && r.text == "More saved outfits") s.more = r.arg;
        if (r.act == A_OUTFIT_PAGE && r.text == "Previous saved outfits") s.previous = r.arg;
    }
    return s;
}
static void press(int act, int arg) { if (act == A_OUTFIT_PAGE) su_outfit_page(arg); }  // creator.inc cc_press
static std::vector<int> range(int a, int b, std::vector<int> also = {})
{
    std::vector<int> v;
    for (int i = a; i <= b; ++i) v.push_back(i);
    v.insert(v.end(), also.begin(), also.end());
    return v;
}
int main(int, char** argv)
{
    g_dir = argv[1];
    std::filesystem::create_directories(g_dir / "modmee_saved");
    for (int n = 1; n <= 50; ++n) put(n, 2);   // saved on a man's body
    for (int n = 51; n <= 95; ++n) put(n, 1);  // saved on a woman's body
    put(96, 0), put(97, 0);                    // any body
    su_outfits_scan(true);
    const std::vector<int> man = range(1, 50, {96, 97}), woman = range(51, 95, {96, 97});
    struct Case { const char* name; uint32_t who; int copied; const std::vector<int>& list; const std::vector<int>* own; };
    const Case cases[] = {
        {"Jason, his own body", PERSCHAR_JASON, 0, man, nullptr},
        {"Lucia, her own body", PERSCHAR_LUCIA, 0, woman, nullptr},
        {"Lucia with a copied man's body", PERSCHAR_LUCIA, 2, man, &woman},
        {"Jason with a copied woman's body", PERSCHAR_JASON, 1, woman, &man},
    };
    for (bool ui3 : {false, true})
        for (const auto& c : cases) {
            g_cfg.ui3 = ui3;
            g_cc_who = c.who;
            body_preset::copied = c.copied;
            for (int& p : g_su_outfit_page) p = 0;
            const std::string at = std::string(c.name) + (ui3 ? " (tiles)" : " (list)") + ": ";
            const std::vector<int> first(c.list.begin(), c.list.begin() + olib::kPage), rest(c.list.begin() + olib::kPage, c.list.end());
            const Shown one = shown(c.name);
            check(one.outfits == first && one.more == 1 && one.previous < 0, at + "the first 40 outfits for that body, More saved outfits offered");
            press(A_OUTFIT_PAGE, one.more);
            const Shown two = shown(c.name);
            check(two.outfits == rest && two.more < 0 && two.previous == 0, at + "More saved outfits shows the rest of that body's outfits");
            press(A_OUTFIT_PAGE, two.previous);
            check(shown(c.name).outfits == first, at + "Previous saved outfits goes back to the first page");
            if (c.own) {
                press(A_OUTFIT_PAGE, one.more);
                body_preset::copied = 0;  // the character's own body again
                const Shown own = shown(c.name);
                check(own.outfits == std::vector<int>(c.own->begin(), c.own->begin() + olib::kPage), at + "the own body's list keeps its own page");
            }
        }
    printf("%s Outfits page paging (%d failed)\n", fail ? "FAIL" : "PASS", fail);
    return fail ? 1 : 0;
}
'''

with tempfile.TemporaryDirectory() as tmp:
    t = Path(tmp)
    (t / 'main.cpp').write_text(prog)
    exe = t / 'pages'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-Wall', '-Werror', '-fsanitize=address,undefined', '-I', str(src), str(t / 'main.cpp'), '-o', str(exe)], check=True)
    data = t / 'game'
    data.mkdir()
    r = subprocess.run([str(exe), str(data)], capture_output=True, text=True)
    print(r.stdout, end='')
    if r.returncode:
        raise SystemExit(r.stderr or 'outfit pages failed')
