"""A saved set with a piece no list names: the rest goes on, and whose it is, is found, held and kept. Real code, MSVC."""
import subprocess, sys, tempfile
from pathlib import Path
src = Path(__file__).resolve().parent.parent / 'source/src'
wear = (src / 'wear.inc').read_text(encoding='utf-8')
ui = (src / 'wear_ui.inc').read_text(encoding='utf-8')
ask = (src / 'wardrobe_backend_1021.inc').read_text(encoding='utf-8')
off = wear[wear.index('constexpr uint32_t WD_PLAIN'):wear.index('// A row of a wardrobe list names its piece')]
owner = wear[wear.index('struct WdOwner {'):wear.index('// LinkoArts (fork): the owner of a worn piece')]
find = ui[ui.index('bool wd_in_set(uint32_t h)\n{'):ui.index("// The owners of people's own pieces in a set: their models")]
hold = ui[ui.index('int wd_hold_set(const WearSet& w)\n{'):]
hold = hold[:hold.index('\n}\n') + 3]
assert 'if (wd_extra(h) || bad_h.size() * 4 <= want.size())' in ask
# a person's piece whose owner is away has its place from the table before it is sorted into a kind
build = ui[ui.index('void wd_extra_build('):]
assert build.index('g_wd_slot.emplace(p.h, place)') < build.index('dv2_kind(p.h) : wd_kind_of(p.h)')
keeper = ui[ui.index('auto cancel_close = [] {'):]
assert 'whose_seen != g_wd_whose_gen' in keeper and keeper.index('wd_whose_tick();') < keeper.index('wd_hold_set(g_wear) == 0')
code = r'''#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>
struct Item { uint32_t h, v; };
struct Face { uint64_t model = 0; bool on() const { return model != 0; } };
struct WearSet { std::map<int, std::vector<Item>> kinds, was; Face face; bool has(int k) const { return kinds.count(k) != 0; } } g_wear;
struct WdExtra { uint32_t h; uint64_t model; std::string label; };
std::map<uint32_t, WdExtra> rows;
const WdExtra* wd_extra(uint32_t h) { const auto i = rows.find(h); return i == rows.end() ? nullptr : &i->second; }
bool g_wd_extra_done = true, g_load_now = false, g_wd_refresh = false, g_wd_unavailable = false;
uint32_t g_wd_slot_at = 0;
double g_now = 1;
constexpr uint32_t WD_BASE = 7;
std::filesystem::path g_dir = L".";
struct { uint64_t src_model = 1; } g_cfg;
uint64_t g_full_model = 0;
namespace pp { constexpr uint64_t MODELS[] = {2, 3, 4, 9}; }
bool wd_find(uint32_t) { return false; }
uint32_t wd_slot(uint32_t) { return 0; }
bool wd_item_in(const std::vector<Item>& v, uint32_t h) { return std::any_of(v.begin(), v.end(), [&](const Item& x) { return x.h == h; }); }
bool model_adult(uint64_t m) { return m && m != 9; }
bool model_child(uint64_t m) { return m == 9; }
std::vector<std::pair<uint32_t, bool>> model_outfits(uint64_t) { return {{100, true}, {101, false}}; }
std::map<std::pair<uint64_t, uint32_t>, double> held;  // since when
int asked = 0;
bool hold_known(uint64_t m, uint32_t k) { return held.count({m, k}) != 0; }
void hold_drop(uint64_t m, uint32_t k) { held.erase({m, k}); }
int hold_outfit(uint64_t m, uint32_t k = 0) { assert(m != 9); if (!held.count({m, k})) held[{m, k}] = g_now, ++asked; return g_now - held[{m, k}] >= 0.3 ? 2 : 0; }
std::map<uint64_t, double> plain;
void request_model(uint64_t m) { if (!plain.count(m)) plain[m] = g_now; }
bool model_loaded(uint64_t m) { return plain.count(m) != 0; }
bool in(uint64_t m, uint32_t k) { const auto i = held.find({m, k}); return i != held.end() && g_now - i->second >= 0.3; }
bool taken(uint32_t h) { return h == 0xA ? true : h == 0xB ? in(5, 0) : h == 0xC ? in(3, 101) : h == 0xE ? plain.count(1) && g_now - plain[1] > 1 : false; }  // e: with the plain model of the first only; a: anybody's, b: 5's own, c: 3's second outfit, d: nobody's
uint32_t coll_new() { return 1; } bool coll_valid(uint32_t c) { return c != 0; } void coll_release(uint32_t) {}
bool coll_insert(uint32_t, uint32_t h, uint32_t) { return taken(h); }
void logf(const char*, ...) {}
''' + owner + off + find + hold + r'''
std::vector<uint32_t> put_on() {  // as the keeper asks: refused whole, then again without the refused
    for (int i = 0; i < 3; ++i) {
        std::vector<uint32_t> list, bad;
        for (const auto& [k, v] : g_wear.kinds) for (const auto& x : v) if (wd_extra_usable(x.h)) list.push_back(x.h);
        for (const uint32_t h : list) if (!taken(h)) bad.push_back(h);
        if (bad.empty()) return list;
        for (const uint32_t h : bad) wd_extra_refused(h);
    }
    return {};
}
void run(double s) { for (const double end = g_now + s; g_now < end; g_now += 0.05) wd_whose_tick(), wd_hold_set(g_wear); }
int main(int n, char** a) {
    using L = std::vector<uint32_t>;
    rows[0xB] = {0xB, 5, "b"};
    g_wear.kinds = {{1, {{0xA, 7}}}, {2, {{0xB, 7}}}, {3, {{0xC, 7}}}, {4, {{0xD, 7}}}};
    if (n > 1 && *a[1] == 'p') {  // whom looks are made from, asked for as a script asks: at once
        remove("modmee_piece_owners.txt");
        g_wear.kinds = {{1, {{0xA, 7}}}, {3, {{0xE, 7}}}};
        wd_hold_set(g_wear), put_on(), run(3);
        assert((put_on() == L{0xA, 0xE}) && g_wd_whose[0xE].kit == WD_PLAIN && held.empty());
        return 0;
    }
    if (n > 1) {  // the next day: the owner is known at once
        run(0.5);
        assert((put_on() == L{0xA, 0xB, 0xC}) && held.count({3, 101}));
        return puts("PASS a piece without an owner: the rest goes on, its owner is found and kept"), 0;
    }
    remove("modmee_piece_owners.txt");
    wd_hold_set(g_wear);
    g_now += 0.5;
    assert((put_on() == L{0xA, 0xB}));   // the two that nobody is known to have are left out alone
    const uint32_t gen = g_wd_whose_gen;
    run(30);
    assert(g_wd_whose_gen > gen && g_wd_whose.count(0xC) && g_wd_whose[0xC].model == 3 && g_wd_whose[0xC].kit == 101);
    assert((put_on() == L{0xA, 0xB, 0xC}) && held.count({3, 101}));
    assert(held.size() == 2 && g_wd_lost.empty());  // nobody else is kept in memory
    const int was = asked;
    g_now += 200, wd_hold_set(g_wear), g_now += 0.5, put_on(), run(5);
    assert(asked == was);                  // nobody's piece is not looked for twice
    wd_extra_refused(0xEE);
    assert(!g_wd_extra_off.count(0xEE));   // not of the set: the body's own, nothing is said of it
}
'''
vc = r'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
with tempfile.TemporaryDirectory() as tmp:
    (Path(tmp) / 'l.cpp').write_text(code, encoding='utf-8')
    (Path(tmp) / 'l.bat').write_text(f'@call "{vc}" >nul 2>nul\n@cl /nologo /std:c++20 /EHsc /utf-8 /D_CRT_SECURE_NO_WARNINGS l.cpp /Fe:l.exe && .\\l.exe && .\\l.exe plain && .\\l.exe && .\\l.exe again\n')
    sys.exit(subprocess.run(['cmd', '/c', r'.\l.bat'], cwd=tmp).returncode)
