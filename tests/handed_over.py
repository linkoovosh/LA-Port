"""A look handed over by another mod keeps its clothes whatever the game dressed the character in, on the real code. MSVC."""
import subprocess, sys, tempfile
from pathlib import Path
gate = (Path(__file__).resolve().parent.parent / 'source/src/dressgate.inc').read_text(encoding='utf-8')
def cut(head):
    i = gate.index(head)
    return gate[i:gate.index('\n}\n', i) + 3]
real = cut('bool gt_steps_aside(') + cut('void gt_note_pick(') + cut('void gt_base_fill(')
real += cut('void gt_handed_over(') if 'void gt_handed_over(' in gate else 'void gt_handed_over(uint32_t) {}\n'
host = r'''#undef NDEBUG
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <map>
#include <vector>
struct Item { uint32_t h, v; };
struct WearSet {
    std::map<int, std::vector<Item>> kinds, was, base;
    bool has(int k) const { return kinds.count(k) != 0; }
    bool empty() const { return kinds.empty() && was.empty(); }
} g_wear;
constexpr int WD_N = 43;
constexpr uint32_t PERSCHAR_LUCIA = 1;
uint32_t g_who_played = 1, g_cc_who = 1, g_load_over_gen = 1;
struct Game { std::vector<Item> pieces; };
std::map<uint32_t, Game> g_gt_game;
std::vector<Item> g_wd_seen;
struct Layers { bool edited = false; void commit(uint32_t, uintptr_t, uint32_t, bool c = true) { edited = c; } } g_game_layers;
struct Yield { uint32_t who = 1; } g_wd_yield;
uintptr_t real_player_ptr() { return 1; }
bool wd_item_in(const std::vector<Item>& v, uint32_t h) { for (auto i : v) if (i.h == h) return true; return false; }
bool wd_stack(int) { return false; }
bool gt_in_related(int k, uint32_t h) {  // piece 1002 is of kind 10; three real ones by their places
    return h == 0x18cd978d ? k == 0 : h == 0xdaf6ac13 ? k == 10 : h == 0xdc09f658 ? k == 15 : static_cast<int>(h / 100) == k;
}
bool gt_choice_piece(uint32_t, uint32_t) { return true; }
namespace hairwear {
uint32_t choppy = 0;
bool available(uint32_t, const WearSet&) { return false; }
bool mixed_cut(uint32_t, const WearSet&, const std::vector<Item>&, const Item&) { return false; }
}
void cc_touch() {}
void logf(const char*, ...) {}
''' + real + r'''
int main() {
    const std::vector<Item> entry{{7, 1}, {1007, 1}, {1507, 1}}, shop{{8, 1}, {1007, 1}, {1507, 1}};
    const auto aside = [](int k, const std::vector<Item>& game) { return gt_steps_aside(1, k, game, g_wear); };
    const auto saved = [] {  // a top, trousers and shoes, picked over nothing and over other shoes, on another day
        g_wear = {};
        g_wear.kinds = {{0, {{1, 1}}}, {10, {{1001, 1}}}, {15, {{1501, 1}}}};
        g_wear.base = {{0, {}}, {10, {}}, {15, {{1502, 1}}}};
    };
    saved(), g_gt_game[1].pieces = entry;  // the game dressed the character at the entry, then the look came
    gt_handed_over(1);
    for (int k : {0, 10, 15}) assert(!aside(k, entry));
    assert(aside(0, shop) && !aside(10, shop));  // bought afterwards: that one wins, as before
    assert(g_game_layers.edited);
    saved(), g_gt_game.clear();  // the look came first
    gt_handed_over(1);
    gt_base_fill(1, entry);
    for (int k : {0, 10, 15}) assert(!aside(k, entry));
    assert(aside(0, shop));
    // The record of a look as it was kept, and the outfit the game put on at the next entry.
    g_wear = {};
    g_wear.kinds = {{0, {{0xedb94a31, 1}}}, {10, {{0x97b29bb9, 1}}}, {15, {{0xf3a281f3, 1}}}, {2, {}}, {17, {}}};
    g_wear.base = {{0, {}}, {10, {}}, {15, {{0xd2d63048, 1}, {0xaf3b792a, 1}}}};
    const std::vector<Item> story{{0x18cd978d, 1}, {0xdaf6ac13, 1}, {0xdc09f658, 1}};
    g_gt_game[1].pieces = story;
    for (int k : {0, 10, 15}) assert(aside(k, story));  // what was seen: the three gave way
    gt_handed_over(1);
    for (int k : {0, 10, 15, 2, 17}) assert(!aside(k, story));
    puts("PASS the handed-over clothes stay over the entry's outfit, a shop's piece still wins");
}
'''
vc = r'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
with tempfile.TemporaryDirectory() as tmp:
    (Path(tmp) / 'over.cpp').write_text(host, encoding='utf-8')
    (Path(tmp) / 'over.bat').write_text(f'@call "{vc}" >nul 2>nul\n@cl /nologo /std:c++20 /EHsc /utf-8 over.cpp /Fe:over.exe && .\\over.exe\n')
    sys.exit(subprocess.run(['cmd', '/c', r'.\over.bat'], cwd=tmp).returncode)
