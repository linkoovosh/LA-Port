"""What a look's text says of the clothes that are not there (lookapi.inc pinned), on the real code. MSVC."""
import subprocess, sys, tempfile
from pathlib import Path
text = (Path(__file__).resolve().parent.parent / 'source/src/lookapi.inc').read_text(encoding='utf-8')
i = text.index('WearSet pinned(')
pinned = text[i:text.index('\n}\n', i) + 3]
j = text.index('std::vector<Item> theirs_missing(')
pinned += text[j:text.index('\n}\n', j) + 3]
host = r'''#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <map>
#include <vector>
struct Item { uint32_t h, v; };
struct WearSet { std::map<int, std::vector<Item>> kinds; bool has(int k) const { return kinds.count(k) != 0; } };
constexpr int WD_N = 43;
int wd_kind_of(uint32_t h) { return static_cast<int>(h / 100); }  // piece 102 is of kind 1
bool wd_in_kind(int k, uint32_t h) { return wd_kind_of(h) == k; }
bool wd_can_none(int k) { return k != 31; }
bool wd_item_in(const std::vector<Item>& v, uint32_t h) { return std::any_of(v.begin(), v.end(), [&](Item i) { return i.h == h; }); }
std::vector<Item> wd_worn_in(const std::vector<Item>& w, int k) { std::vector<Item> o; for (auto i : w) if (wd_in_kind(k, i.h)) o.push_back(i); return o; }
// A top (0) is worn in place of a shirt (1), trousers (10) in place of shorts (11): what the game's places give.
std::vector<Item> wd_merge(const std::vector<Item>& cur, const WearSet& w) {
    std::vector<Item> o;
    for (auto i : cur) {
        const int k = wd_kind_of(i.h);
        if (!w.has(k) && !(k == 1 && w.has(0)) && !(k == 11 && w.has(10))) o.push_back(i);
    }
    for (const auto& [k, row] : w.kinds) o.insert(o.end(), row.begin(), row.end());
    return o;
}
''' + pinned + r'''
int main() {
    const std::vector<Item> person{{101, 1}, {1101, 1}, {1501, 1}, {3101, 1}};  // brings a shirt, shorts, shoes, hair
    WearSet s = pinned({}, person, person);
    assert(!s.has(1) && !s.has(11) && !s.has(15));       // all of their own on: they bring it
    assert(s.has(17) && s.kinds[17].empty());            // no hat
    WearSet picked;                                      // a top and trousers picked: the shirt and the shorts are off
    picked.kinds[0] = {{5, 1}}, picked.kinds[10] = {{1005, 1}};
    s = pinned(picked, {{5, 1}, {1005, 1}, {1501, 1}, {3101, 1}}, person);
    assert(s.has(1) && s.kinds[1].empty() && s.has(11) && s.kinds[11].empty());
    assert(!s.has(15) && s.kinds[0].size() == 1 && !s.has(31));
    // A look saved before "off" was said (a top, trousers and shoes over the person's own): the shirt and the shorts are
    // not missed, their hair would be.
    picked.kinds[15] = {{1502, 1}};
    assert(theirs_missing(person, {{5, 1}, {1005, 1}, {1502, 1}, {3101, 1}}, picked).empty());
    const auto bald = theirs_missing(person, {{5, 1}, {1005, 1}, {1502, 1}}, picked);
    assert(bald.size() == 1 && bald[0].h == 3101);
    s = pinned({}, {{102, 1}, {1101, 1}, {1501, 1}, {3101, 1}}, person);  // another shirt, put on by the game
    assert(s.kinds[1].size() == 1 && s.kinds[1][0].h == 102);
    puts("PASS what the person brings, what is picked, what is off");
}
'''
vc = r'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
with tempfile.TemporaryDirectory() as tmp:
    (Path(tmp) / 'off.cpp').write_text(host, encoding='utf-8')
    (Path(tmp) / 'off.bat').write_text(f'@call "{vc}" >nul 2>nul\n@cl /nologo /std:c++20 /EHsc /utf-8 off.cpp /Fe:off.exe && .\\off.exe\n')
    sys.exit(subprocess.run(['cmd', '/c', r'.\off.bat'], cwd=tmp).returncode)
