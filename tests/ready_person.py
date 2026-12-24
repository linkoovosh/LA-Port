"""A ready person goes on whole, the marked one too, and what is picked after them outlives a new entry. Real code, MSVC."""
import subprocess, sys, tempfile
from pathlib import Path
src = Path(__file__).resolve().parent.parent / 'source/src'
def cut(name, *heads):
    text = (src / name).read_text(encoding='utf-8')
    return ''.join(text[(i := text.index(h)):text.index('\n}\n', i) + 3] for h in heads)
edit = cut('editapi.inc', 'bool op_keep(')
start = cut('editapi.inc', 'bool start_due(') if 'bool start_due(' in (src / 'editapi.inc').read_text(encoding='utf-8') else 'bool start_due(bool) { return false; }\n'
gate = cut('dressgate.inc', 'bool gt_steps_aside(', 'void gt_note_pick(', 'void gt_base_fill(', 'void gt_handed_over(')
again = cut('creator.inc', 'bool full_reselect(')
look = cut('lookapi.inc', 'WearSet pinned(', 'std::vector<Item> theirs_missing(')
host = r'''#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
struct Item { uint32_t h, v; };
using Items = std::vector<Item>;
struct WearSet {
    std::map<int, Items> kinds, was, base;
    bool has(int k) const { return kinds.count(k) != 0; }
    bool empty() const { return kinds.empty() && was.empty(); }
} g_wear;
constexpr int WD_N = 43, A_PERSON = 1;
constexpr uint32_t PERSCHAR_LUCIA = 1, PERSCHAR_JASON = 2;
uint32_t g_who_played = 1, g_cc_who = 1, g_load_over_gen = 1;
struct Game { Items pieces; };
std::map<uint32_t, Game> g_gt_game;
Items g_wd_seen;
struct { void commit(uint32_t, uintptr_t, uint32_t, bool = true) {} } g_game_layers;
struct Yield { uint32_t who = 0; } g_wd_yield;
uintptr_t real_player_ptr() { return 1; }
// piece 1002 is of kind 10; the thousands of 10000 say whose: 1 Cherise, 2 Andy, 0 the game's or the shop's
int wd_kind_of(uint32_t h) { return static_cast<int>(h % 10000 / 100); }
bool wd_in_kind(int k, uint32_t h) { return wd_kind_of(h) == k; }
bool wd_can_none(int k) { return k != 31; }
bool wd_stack(int) { return false; }
bool wd_item_in(const Items& v, uint32_t h) { return std::any_of(v.begin(), v.end(), [&](Item i) { return i.h == h; }); }
Items wd_worn_in(const Items& w, int k) { Items o; for (auto i : w) if (wd_in_kind(k, i.h)) o.push_back(i); return o; }
bool gt_in_related(int k, uint32_t h) { const int o = wd_kind_of(h); return o == k || (k == 0 && o == 1) || (k == 10 && o == 11); }
Items g_src_items;
bool gt_choice_piece(uint32_t, uint32_t h) { return !wd_item_in(g_src_items, h); }
Items wd_merge(const Items& cur, const WearSet& w) {
    Items o;
    for (auto i : cur) {
        const int k = wd_kind_of(i.h);
        if (!w.has(k) && !(k == 1 && w.has(0)) && !(k == 11 && w.has(10))) o.push_back(i);
    }
    for (const auto& [k, row] : w.kinds) o.insert(o.end(), row.begin(), row.end());
    return o;
}
namespace hairwear {
uint32_t choppy = 0;
bool available(uint32_t, const WearSet&) { return false; }
bool mixed_cut(uint32_t, const WearSet&, const Items&, const Item&) { return false; }
}
void cc_touch() {}
void logf(const char*, ...) {}
// the window's side
struct Json { std::string id; std::string str(const char*) const { return id; } };
struct Request { int32_t ticket = 0; Json json; };
struct Job { enum Kind { None, Look } kind = None; int person = -1; } g_job;
void job(Job::Kind k, int32_t) { g_job = Job{k}; }
struct Rules { bool own = false; bool page(const char*) const { return true; } };
struct Visit { Rules rules; bool fresh = false; int shown = 0; double dress = 0; } g_visit;
std::string fail(const char* e) { return e; }
std::string fine() { return "ok"; }
std::string op_keep_piece(const std::string&) { return ""; }
std::string op_keep_kind(const std::string&) { return ""; }
std::string op_keep_walk(const std::string&) { return ""; }
void su_prev_back(const char*) {}
void new_step() {}
bool ol_pick_blocked() { return false; }
struct CcRow { int kind, act, arg; std::string text; };
const std::vector<std::pair<std::string, std::string>> g_people{{"cherise", ""}, {"andy", ""}};
const Items THEIRS[] = {{{10001, 1}, {11001, 1}, {13101, 1}}, {{20101, 1}, {21101, 1}, {21501, 1}, {23101, 1}}};
int g_look = -1;
uint64_t g_full_model = 0;
Items worn;
int cc_look_now() { return g_look; }
uint64_t lc_model() { return static_cast<uint64_t>(g_look + 1); }
int person_of(const std::string& id) { for (int i = 0; i < 2; ++i) if (id == "m:" + g_people[i].first) return i; return -1; }
void cc_pick_person(int) {}
void cpy_everything(const CcRow& r) { g_look = r.arg, g_full_model = lc_model(), g_wear = {}, worn = g_src_items = THEIRS[r.arg]; }  // as lc_tick commits it
bool full_pending(uint32_t) { return true; }
const std::vector<uint64_t>& cc_people_hashes() { static const std::vector<uint64_t> h{1, 2}; return h; }
struct Prior { uint64_t full; int look; };
struct { Prior* prior; uint64_t target; } g_lc;
''' + again + gate + look + start + edit + r'''
bool same(Items a, Items b) {
    const auto less = [](Item x, Item y) { return x.h < y.h; };
    std::sort(a.begin(), a.end(), less), std::sort(b.begin(), b.end(), less);
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](Item x, Item y) { return x.h == y.h; });
}
void click(const char* who) { std::string out; Request q; q.json.id = who; op_keep(q, out); g_job = Job{}; }
int main() {
    // Left of an earlier character: Andy's head and body, the hair and the clothes of the game.
    const Items story{{1, 1}, {1001, 1}, {3105, 1}};
    g_look = 1, g_src_items = THEIRS[1], worn = story;
    assert(start_due(true) && !start_due(false));  // another sex was chosen: a person whole is put on
    click("m:andy");                               // and so does a click on the one marked already
    assert(same(worn, THEIRS[1]) && g_full_model == 2);
    assert(!start_due(true));
    click("m:cherise");
    assert(same(worn, THEIRS[0]));
    click("m:andy");
    assert(same(worn, THEIRS[1]) && g_wear.empty());
    // A top and trousers of the shop over hers, saved, and the game's own outfit on at the next entry.
    g_wear.kinds = {{0, {{7, 1}}}, {10, {{1007, 1}}}};
    g_wear.base = {{0, {}}, {10, {}}};
    worn = wd_merge(g_src_items, g_wear);
    const Items wanted{{7, 1}, {1007, 1}, {21501, 1}, {23101, 1}};
    assert(same(worn, wanted));
    const WearSet saved = pinned(g_wear, worn, g_src_items);
    g_wear = saved, g_gt_game[1].pieces = story;
    gt_handed_over(1);
    WearSet on = g_wear;
    for (const auto& [k, row] : saved.kinds) if (gt_steps_aside(1, k, story, g_wear)) on.kinds.erase(k);
    worn = wd_merge(g_src_items, on);
    assert(same(worn, wanted) && theirs_missing(g_src_items, worn, g_wear).empty());
    // A saved character opened to be changed is left as it is; a new one starts with a person, once for each sex.
    assert(!start_due(true));
    g_visit.fresh = true;
    assert(start_due(false));
    g_visit.shown = 2;
    assert(!start_due(true));
    // The clothes of the one whose body is on already are waited for, however that body came.
    Prior partly{0, 1}, whole{2, 1}, another{1, 0};
    g_lc = {&partly, 2};
    assert(full_reselect(1));
    g_lc.prior = &whole;
    assert(full_reselect(1));
    g_lc.prior = &another;
    assert(!full_reselect(1));
    puts("PASS a ready person whole, the marked one again, a piece after them, a new entry");
}
'''
vc = r'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
with tempfile.TemporaryDirectory() as tmp:
    (Path(tmp) / 'whole.cpp').write_text(host, encoding='utf-8')
    (Path(tmp) / 'whole.bat').write_text(f'@call "{vc}" >nul 2>nul\n@cl /nologo /std:c++20 /EHsc /utf-8 whole.cpp /Fe:whole.exe && .\\whole.exe\n')
    sys.exit(subprocess.run(['cmd', '/c', r'.\whole.bat'], cwd=tmp).returncode)
