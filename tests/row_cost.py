"""What one build of the longest list costs: everyone of "Someone's look", the page the first F5 of a game start opens on.

The shipped code makes the rows (the loop of cc_build, cc_face_people, the texts of the Copy choice, cc_row) from the
shipped list of people and their shipped tags. Counted: how often a person's tag and sex are looked up, how many
entries of the list are walked to find a person who is already known by their number, and how often memory is asked for.
The rows themselves must stay what they were.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "source/src"
creator = (src / "creator.inc").read_text()
copy = (src / "copy_modes.inc").read_text()
wear = (src / "wear_ui.inc").read_text()


def part(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


def counted(text, head, count):
    """The function `head` with a counter as its first statement."""
    i = text.index("{", text.index(head)) + 1
    return text[:i] + " " + count + ";" + text[i:]


people = part(creator, '#include "people_tags.inc"', "// the person whose look is worn now:")
people = counted(people, "const PTag* cc_tag(", "++tags")
people = counted(people, "int cc_sex(", "++sexes")
people = part(people, "#include", "const std::vector<uint64_t>& cc_people_hashes()") + r'''
const std::vector<Hash>& cc_people_hashes()
{
    static std::vector<Hash> h;
    if (h.size() != g_people.size()) {
        h.clear();
        for (const auto& p : g_people)
            h.push_back({std::hash<std::string>{}(p.first)});
    }
    return h;
}
''' + people[people.index("// The people the list shows (indexes into g_people)"):]
loop = part(creator, "        const auto& hashes = cc_people_hashes();\n        int budget = 12;", "        if (g_people.empty())\n            cc_row(v, 4, \"People list missing")
lower = part(creator, "std::string cc_lower(", "std::string cc_upper(")

code = r'''
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <new>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "core/view.hpp"
size_t asked = 0;  // how often memory was asked for
void* operator new(size_t n) { ++asked; if (void* p = std::malloc(n)) return p; throw std::bad_alloc(); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { std::free(p); }
size_t tags = 0, sexes = 0, walked = 0;
struct Hash {  // a model's hash; comparing it is counted
    uint64_t v = 0;
    operator uint64_t() const { return v; }
    bool operator==(uint64_t o) const { ++walked; return v == o; }
};
std::vector<std::pair<std::string, std::string>> g_people;
void people_load() {}
constexpr uint32_t PERSCHAR_LUCIA = 1, PERSCHAR_JASON = 2;
uint32_t g_who_played = PERSCHAR_LUCIA, g_cc_who = PERSCHAR_LUCIA;
struct { uint32_t f_who = 0; int f_age = 0, f_skin = 0, f_sex = 0; std::string search; } g_cc;
struct { bool copy_any_sex = false; } g_cfg;
bool g_npc_browse = false;
bool not_offered(uint64_t) { return false; }
enum { A_NONE = 0, A_PERSON = 77 };
constexpr int WD_N = 40;
enum { CPY_ALL, CPY_CLOTHES, CPY_BODY, CPY_HEAD, CPY_HAIR, CPY_MAKEUP, CPY_WALK, CPY_N };
struct CpyNow { uint64_t head = 0, body = 0, clothes = 0, hair = 0, makeup = 0; };
int wd_body_sex() { return g_cc_who == PERSCHAR_JASON ? 2 : 1; }
std::string walk_take_text(uint64_t) { return "their walk"; }
struct CpyTake { bool ok = true; int clothes = 0, acc = 0, tattoos = 0; bool kinds[WD_N] = {}; };
const CpyTake* cpy_take_of(uint64_t, int&) { static CpyTake t; t.clothes = 3; return &t; }
''' + lower + people + part(wear, "int wd_sex_of_model(uint64_t m)", "// The body main character") + \
    part(copy, "std::string cpy_row_on(uint64_t m, const CpyNow& n)", "// ---- what the mode takes from a person") + \
    part(copy, "std::string cpy_take_text(int mode, int i, int& budget)", "// ---- Hair, Makeup & tattoos: the person's") + \
    part(creator, "void cc_row(CcView& v, int kind", "// clothmesh.inc: no shape") + r'''
size_t room = 0;
void page(CcView& v, int mode, bool cm_here, int look, const CpyNow& now)
{
    v.rows.clear();
    if (LEAVES_ROOM)
        v.rows.reserve(room);  // (cc_build: as many as the page had the last time)
    const auto ppl = cc_face_people();
''' + loop + r'''
    room = v.rows.size();
}
// What the rows must say, made the plain way.
std::string words(const std::string& model)
{
    const PTag* t = nullptr;
    for (const PTag& x : PEOPLE_TAGS)
        if (model == x.name) t = &x;
    if (t) return std::string(t->sex == 1 ? "woman" : "man") + ", " + CC_AGE[t->age] + ", " + CC_SKIN[t->skin];
    const int s = cc_sex(model, nullptr);
    return s ? s == 1 ? "woman" : "man" : "";
}
int sex(const std::string& model)
{
    for (const PTag& x : PEOPLE_TAGS)
        if (model == x.name) return x.sex;
    return cc_sex(model, nullptr);
}
void same(const CcView& v, int mode, int body)
{
    size_t at = 0;
    for (size_t i = 0; i < g_people.size(); ++i) {
        const int s = sex(g_people[i].first);
        if (g_cc.f_sex && s != g_cc.f_sex)
            continue;
        assert(at < v.rows.size());
        const CcRow& r = v.rows[at++];
        const std::string w = words(g_people[i].first), tail = w.empty() ? "" : " - " + w;
        const bool other = s && s != body;
        const std::string say = mode == CPY_ALL ? "head, body, hair + their clothes" + tail
            : mode == CPY_BODY ? other ? std::string(s == 2 ? "a man's" : "a woman's") + " body - other sex: not offered" : "body and body skin" + tail
            : mode == CPY_HEAD ? !s || other ? std::string(s == 2 ? "a man's" : "a woman's") + " head - other sex: not offered" : "head and face" + tail
            : mode == CPY_WALK ? "their walk" + tail : "3 clothes";
        assert(r.kind == 6 && r.act == A_PERSON && r.arg == static_cast<int>(i) && !r.on);
        if (r.text != g_people[i].second || r.value != say)
            printf("row %zu mode %d: '%s' / '%s', meant '%s' / '%s'\n", at - 1, mode, r.text.c_str(), r.value.c_str(), g_people[i].second.c_str(), say.c_str());
        assert(r.text == g_people[i].second && r.value == say);
    }
    assert(at == v.rows.size());
}
int main(int, char** arg)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    std::ifstream f(arg[1]);
    for (std::string l; std::getline(f, l);) {
        const size_t eq = l.find('=');
        if (l.empty() || l[0] == '#') continue;
        std::string a = l.substr(0, eq), b = eq == std::string::npos ? l : l.substr(eq + 1);
        while (!a.empty() && a.back() == ' ') a.pop_back();
        while (!b.empty() && b.front() == ' ') b.erase(0, 1);
        g_people.emplace_back(a, b);
    }
    assert(g_people.size() > 2000);
    CpyNow now;
    int bad = 0;
    CcView v;
    for (int all = 0; all < 2; ++all) {
        g_cc.f_who = g_who_played, g_cc.f_sex = all ? 0 : 1;
        page(v, CPY_ALL, true, -1, now);  // (the first build may look everyone up)
        same(v, CPY_ALL, 1);
        asked = tags = sexes = walked = 0;
        page(v, CPY_ALL, true, -1, now);
        const size_t a = asked, t = tags, s = sexes, w = walked;
        using clock = std::chrono::steady_clock;
        double best = 1e9;
        for (int r = 0; r < 60; ++r) {
            const auto t0 = clock::now();
            page(v, CPY_ALL, true, -1, now);
            best = std::min(best, std::chrono::duration<double, std::milli>(clock::now() - t0).count());
        }
        printf("%zu rows (%s): %.2f ms a build here; %zu tags and %zu sexes looked up, %zu entries walked, memory asked for %zu times\n",
               v.rows.size(), all ? "everyone" : "women", best, t, s, w, a);
        if (t || s) printf("  FAIL people who did not change are looked up again\n"), ++bad;
        if (w) printf("  FAIL the list is walked to find a person whose number is known\n"), ++bad;
        if (a > v.rows.size() * 3) printf("  FAIL memory is asked for more than three times a row\n"), ++bad;
    }
    // every choice of the Copy row, on both of them
    for (uint32_t who : {PERSCHAR_LUCIA, PERSCHAR_JASON})
        for (int mode : {CPY_ALL, CPY_CLOTHES, CPY_BODY, CPY_HEAD, CPY_WALK}) {
            g_cc_who = who;
            page(v, mode, true, -1, now);
            same(v, mode, wd_body_sex());
        }
    g_cc_who = PERSCHAR_LUCIA;
    // the mark of the person worn now, and a page without the Copy row
    now.head = now.body = now.hair = now.makeup = now.clothes = std::hash<std::string>{}(g_people[7].first);
    page(v, CPY_ALL, true, 7, now);
    assert(v.rows[7].on && v.rows[7].value == "everything on now" && !v.rows[8].on);
    page(v, CPY_ALL, false, 7, now);
    assert(v.rows[7].on && v.rows[7].value == "on now" && v.rows[8].value == words(g_people[8].first));
    now = {};
    // the list is read again with other people in it, as many as before: nobody gets another person's words
    std::reverse(g_people.begin(), g_people.end());
    page(v, CPY_ALL, true, -1, now);
    same(v, CPY_ALL, 1);
    std::swap(g_people[3], g_people[900]);
    g_people[5].first = "g_m_m_somebody_new_00";
    page(v, CPY_ALL, true, -1, now);
    same(v, CPY_ALL, 1);
    g_people.resize(40);
    page(v, CPY_ALL, true, -1, now);
    same(v, CPY_ALL, 1);
    // the search box still looks in the name, the words and the model
    g_cc.search = "SOMEBODY_new";
    assert(cc_face_people() == std::vector<int>{5});
    g_people[5].second = "Rosalind";
    g_cc.search = "rosal";
    assert(cc_face_people() == std::vector<int>{5});
    if (bad) { printf("%d failed\n", bad); return 1; }
    puts("PASS the list of people: the same rows, nobody looked up twice");
}
'''
# (the counted number stands for a plain 64-bit one: "? hs[i] : 0" would make an int of it)
code = code.replace("? hs[i] : 0", "? hs[i].v : 0").replace("? hashes[i] : 0", "? hashes[i].v : 0")
code = code.replace("LEAVES_ROOM", "true" if "v.rows.reserve(" in part(creator, "void cc_build(CcView& v)\n", "const auto pages = cc_pages();") else "false")
with tempfile.TemporaryDirectory() as td:
    path = Path(td) / "row_cost.cpp"
    path.write_text(code)
    exe = Path(td) / "row_cost"
    subprocess.run(["clang++", "-std=c++20", "-O2", "-I", src, path, "-o", exe], check=True)
    subprocess.run([exe, root / "plugins/modmee_people.txt"], check=True)
