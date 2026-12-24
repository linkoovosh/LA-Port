"""A garment's own colour picture in the game (garment_picture=1), offline. No game data: tables, files and code bytes are
made here.

1. core/garment_name.hpp on tables of its own, against the game's search and insert written here a second time after the
   game's code (game+257ffc0, +2582010, +2582600): our row is found by that search and every row that was there still is; a
   search in the middle of the three writes sees no row or the whole row; the game goes on adding and growing the table
   after it; a full table, a name that is taken, a table that reads wrong and a failed write change nothing that a search
   can see; undo; the copied item names our picture in every state and nothing else of it changes.
2. The real garment_picture.inc (with the pool code of iris_live.inc it uses) on a small game: pool loader, texture search,
   name table, locks, a worn body. Every step that is refused gives its reason and leaves the table as it was; the note for
   the next start (trying.txt); a second Wear mounts nothing again; what the worn piece really shows.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import os
import re
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
src = root / 'source/src'
FLAGS = ['clang++', '-std=c++20', '-O1', '-g', '-I', str(src), '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
         '-Wall', '-Wextra', '-Wshadow', '-Werror']


def cut(text, start, end, inclusive=False):
    i = text.index(start)
    j = text.index(end, i)
    return text[i:j + (len(end) if inclusive else 0)]


iris = (src / 'iris_live.inc').read_text()
picture = (src / 'garment_picture.inc').read_text()
plugin = (src / 'plugin.cpp').read_text()
stream = (src / 'characters/trial_stream.inc').read_text()

# the code bytes both files ask for, laid into the small game at their places (what stands there in the real game is
# compared once per game version, not here)
rvas = {m[1]: int(m[2], 16) for m in re.finditer(r'\b(RVA_\w+) = (0x[0-9a-fA-F]+)', cut(iris, 'namespace cat {', 'struct Cat {') +
                                                cut(iris, 'namespace pool {', 'int g_mounts'))}
sigs = []
for text in (cut(iris, 'namespace pool {', 'uintptr_t seh_find('), cut(picture, 'bool abi(std::string& why)', '\n}\n')):
    for m in re.finditer(r'sig\(((?:cat::)?RVA_\w+|0x[0-9a-f]+), \{([^}]*)\}\)', text):
        at = rvas[m[1].split('::')[-1]] if 'RVA' in m[1] else int(m[1], 16)
        sigs.append((at, [int(b, 16) for b in m[2].replace('\n', ' ').split(',')]))
for text, name in ((plugin, 'S_LOCK_ENTER'), (picture, 'S_NAME')):
    m = re.search(r'const Site ' + name + r'\{(0x[0-9a-fA-F]+), \{([^}]*)\}\};', text)
    sigs.append((int(m[1], 16), [int(b, 16) for b in m[2].split(',')]))
assert len(sigs) >= 15, len(sigs)
code_table = 'const std::vector<std::pair<uintptr_t, std::vector<uint8_t>>> CODE = {\n' + ''.join(
    '    {0x%x, {%s}},\n' % (at, ', '.join('0x%02x' % b for b in bytes_)) for at, bytes_ in sigs) + '};\n'

common = r'''
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#define CHECK(x) ((x) ? void() : (printf("FAIL line %d: %s\n", __LINE__, #x), exit(1)))
// ---- the game's table of picture names, by its offsets (nothing of garment_name.hpp in here)
struct Table {
    uint32_t groups = 0, size = 0;
    std::vector<uint8_t*> old;  // (the game frees a table it has outgrown; kept here so that a stale address shows)
    uint8_t* rows = nullptr;
    alignas(16) uint8_t head[16] = {};
    ~Table() { for (auto* p : old) ::operator delete(p, std::align_val_t(16)); if (rows) ::operator delete(rows, std::align_val_t(16)); }
    Table() = default;
    Table(const Table&) = delete;
    Table& operator=(const Table&) = delete;
    static uint8_t* fresh(uint32_t n)
    {
        auto* p = static_cast<uint8_t*>(::operator new(size_t(n) * 0x390, std::align_val_t(16)));
        memset(p, 0xEE, size_t(n) * 0x390);  // (an empty place holds anything)
        for (uint32_t g = 0; g < n; ++g) memset(p + size_t(g) * 0x390, 0x80, 16);
        return p;
    }
    void store() { memcpy(head, &groups, 4), memcpy(head + 4, &size, 4), memcpy(head + 8, &rows, 8); }
    void load() { uint8_t* r; memcpy(&groups, head, 4), memcpy(&size, head + 4, 4), memcpy(&r, head + 8, 8); CHECK(r == rows); }
    void start(uint32_t n) { groups = n, size = 0, rows = fresh(n), store(); }
};
// game+257ffc0: the address behind the name of a row, or 0
uintptr_t game_search(uint64_t name, uint32_t groups, uintptr_t rows)
{
    if (!name || !groups) return 0;
    uint32_t g = uint32_t(name) >> 7;
    for (uint32_t turn = 0;; ++turn, ++g) {
        CHECK(turn < groups);  // (the game would never come back)
        g &= groups - 1;
        const auto* p = reinterpret_cast<const uint8_t*>(rows) + size_t(g) * 0x390;
        bool empty = false;
        for (int k = 0; k < 16; ++k) {
            if (p[k] == uint8_t(name & 0x7f)) {
                uint64_t n;
                memcpy(&n, p + 0x10 + k * 0x38, 8);
                if (n == name) return uintptr_t(p + 0x10 + k * 0x38 + 8);
            }
            empty |= p[k] == 0x80;
        }
        if (empty) return 0;
    }
}
// game+2582010 (insert) and +2582600 (grow)
void game_place(uint8_t* rows, uint32_t groups, const uint8_t* row)
{
    uint64_t name;
    memcpy(&name, row, 8);
    for (uint32_t g = uint32_t(name) >> 7;; ++g) {
        g &= groups - 1;
        uint8_t* p = rows + size_t(g) * 0x390;
        for (int k = 0; k < 16; ++k)
            if (p[k] == 0x80) {
                memcpy(p + 0x10 + k * 0x38, row, 0x38);
                p[k] = uint8_t(name & 0x7f);
                return;
            }
    }
}
void game_insert(Table& t, uint64_t name, uint64_t kind = 1, uint16_t count = 0, uint16_t cap = 0, uint64_t items = 0, uint64_t x = 0xffffffffff000002ull)
{
    t.load();
    if (uint32_t(t.groups * 0x570u) / 100u < t.size + 1) {
        uint8_t* bigger = Table::fresh(t.groups * 2);
        for (uint32_t g = 0; g < t.groups; ++g)
            for (int k = 0; k < 16; ++k)
                if (t.rows[size_t(g) * 0x390 + k] != 0x80) game_place(bigger, t.groups * 2, t.rows + size_t(g) * 0x390 + 0x10 + k * 0x38);
        t.old.push_back(t.rows);
        t.rows = bigger, t.groups *= 2;
    }
    uint8_t row[0x38] = {};
    memcpy(row, &name, 8), memcpy(row + 8, &name, 8), memcpy(row + 0x10, &kind, 8), memcpy(row + 0x18, &items, 8);
    memcpy(row + 0x20, &count, 2), memcpy(row + 0x22, &cap, 2), memcpy(row + 0x28, &x, 8);
    game_place(t.rows, t.groups, row);
    ++t.size;
    t.store();
}
uintptr_t search(Table& t, uint64_t name) { t.load(); return game_search(name, t.groups, uintptr_t(t.rows)); }
// what a search can see of the table: size, and every row behind a tag
std::string visible(Table& t)
{
    t.load();
    std::string s(reinterpret_cast<const char*>(t.head), 16);
    for (uint32_t g = 0; g < t.groups; ++g) {
        s.append(reinterpret_cast<const char*>(t.rows + size_t(g) * 0x390), 16);
        for (int k = 0; k < 16; ++k)
            if (t.rows[size_t(g) * 0x390 + k] != 0x80) s.append(reinterpret_cast<const char*>(t.rows + size_t(g) * 0x390 + 0x10 + k * 0x38), 0x38);
    }
    return s;
}
constexpr uint64_t BLACK = 0x2e67967223889f9dull, FLAT = 0x3ab6c12cf7dc2514ull, CLOTH = 0x1ae6110bb539ea97ull;
'''

first = common + r'''
#include "core/garment_name.hpp"
namespace gn = garment_name;
struct Mem {
    std::vector<std::pair<uint64_t, size_t>> writes;
    int bad_write = -1, bad_read = -1, tries = 0, reads = 0;
    std::function<void()> after;
    bool read(uint64_t at, void* out, size_t n)
    {
        if (reads++ == bad_read) return false;
        memcpy(out, reinterpret_cast<const void*>(at), n);
        return true;
    }
    bool write(uint64_t at, const void* p, size_t n)
    {
        if (tries++ == bad_write) return false;
        memcpy(reinterpret_cast<void*>(at), p, n);
        writes.push_back({at, n});
        if (after) after();
        return true;
    }
};
std::mt19937_64 rnd(20261222);
uint64_t name64() { uint64_t v; do v = rnd(); while (!v); return v; }

void tables()
{
    int crowded = 0, wrapped = 0;
    for (const uint32_t groups : {1u, 2u, 8u, 64u, 512u})
        for (int turn = 0; turn < (groups > 64 ? 6 : 40); ++turn) {
            Table t;
            t.start(groups);
            const uint32_t room = uint32_t(groups * 0x570u) / 100u;
            CHECK(gn::room(groups) == room);
            std::vector<uint64_t> names{BLACK};
            const uint32_t fill = turn % 2 ? room - 1 : uint32_t(rnd() % room);
            const uint64_t near_ = rnd();  // every other table: names that all start at a few groups, so that groups overflow
            while (names.size() < std::max(1u, fill)) {
                uint64_t n = name64();
                if (turn % 4 > 1) n = (n & ~0xffffffffull) | (uint32_t(near_) + uint32_t(n % 3 * 128 + n % 127));
                if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
            }
            std::shuffle(names.begin(), names.end(), rnd);
            for (uint64_t n : names) n == BLACK ? game_insert(t, n) : game_insert(t, n, 1 + rnd() % 3, uint16_t(rnd() % 4), uint16_t(4), rnd());
            CHECK(t.groups == groups && t.size == names.size());
            if (t.size >= room) continue;
            uint64_t own = name64();
            if (turn % 4 > 1) own = (own & ~0xffffffffull) | uint32_t(near_);
            const std::string before = visible(t);
            Mem m;
            int steps = 0;
            m.after = [&] {  // another thread's search between the writes: no row, or all of it
                ++steps;
                const uintptr_t at = search(t, own);
                CHECK(steps < 3 ? !at : at != 0);
                for (size_t i = 0; i < names.size(); i += 1 + names.size() / 9) CHECK(search(t, names[i]));
            };
            gn::Added a;
            const std::string why = gn::add(m, uintptr_t(t.head), BLACK, own, a);
            CHECK(why.empty() && steps == 3 && m.writes.size() == 3);
            CHECK(m.writes[0].second == 0x38 && m.writes[1].second == 4 && m.writes[1].first == uintptr_t(t.head) + 4 && m.writes[2].second == 1);
            t.load();
            CHECK(t.size == names.size() + 1);
            const uintptr_t at = search(t, own);
            CHECK(at && at == a.row + 8);
            uint8_t row[0x38], like[0x38];
            memcpy(row, reinterpret_cast<void*>(at - 8), sizeof row), memcpy(like, reinterpret_cast<void*>(search(t, BLACK) - 8), sizeof like);
            CHECK(!memcmp(row, &own, 8) && !memcmp(row + 8, &own, 8) && !memcmp(row + 0x10, like + 0x10, 0x28) && !memcmp(row + 0x18, "\0\0\0\0\0\0\0\0\0\0\0", 12));
            for (uint64_t n : names) CHECK(search(t, n));
            crowded += (a.group - uintptr_t(t.rows)) / 0x390 != (uint32_t(own) >> 7 & (groups - 1));
            wrapped += (a.group - uintptr_t(t.rows)) / 0x390 < (uint32_t(own) >> 7 & (groups - 1));
            // once more: taken
            gn::Added b;
            m.after = nullptr;
            CHECK(gn::add(m, uintptr_t(t.head), BLACK, own, b) == (t.size >= room ? "the table of picture names is full (" + std::to_string(t.size) + " of " + std::to_string(room) + ")"
                                                                                  : std::string("the name is in the table already")) && !b.head && m.writes.size() == 3);
            if (turn % 3 == 0) {  // undo: as if it had never been there
                CHECK(gn::undo(m, a) && visible(t) == before && !search(t, own));
                CHECK(!gn::undo(m, a));  // (only once)
                for (uint64_t n : names) CHECK(search(t, n));
                continue;
            }
            // the game goes on with its table: more names, and it grows
            std::vector<uint64_t> more;
            for (uint32_t i = 0; i < room; ++i) more.push_back(name64()), game_insert(t, more.back());
            CHECK(t.groups > groups && t.size == names.size() + 1 + more.size() && search(t, own));
            for (uint64_t n : names) CHECK(search(t, n));
            for (uint64_t n : more) CHECK(search(t, n));
            CHECK(!gn::undo(m, a));  // (not after someone else)
        }
    CHECK(crowded > 5 && wrapped > 0);
    puts("PASS our row is found by the game's search, before, between and after the writes; the rows that were there stay; the game's own inserts and growth go on");
}

void refusals()
{
    Table t;
    t.start(8);
    game_insert(t, BLACK);
    const uint64_t two = 0x1111, listed = 0x2222, other = 0x3333, own = 0x4444;
    game_insert(t, two, 2), game_insert(t, listed, 1, 3, 4, 0x700000000000), game_insert(t, other, 1, 0, 0, 0, 5);
    const std::string before = visible(t);
    const uint64_t head = uintptr_t(t.head);
    auto no = [&](uint64_t like, uint64_t name, const char* why) {
        Mem m;
        gn::Added a;
        const std::string w = gn::add(m, head, like, name, a);
        if (w != why) printf("  got: %s\n", w.c_str());
        return w == why && m.writes.empty() && !a.head && visible(t) == before;
    };
    CHECK(no(BLACK, 0, "no name of its own") && no(BLACK, BLACK, "no name of its own") && no(BLACK, two, "the name is in the table already"));
    CHECK(no(0x5555, own, "no plain picture's row to copy") && no(two, own, "no plain picture's row to copy") && no(listed, own, "no plain picture's row to copy") &&
          no(other, own, "no plain picture's row to copy"));
    // a table that does not read as the game's
    const char* wrong = "the table of picture names does not read as in 1.0.2.1";
    auto head_with = [&](uint32_t groups, uint32_t size, uint64_t rows) {
        uint8_t kept[16];
        memcpy(kept, t.head, 16);
        memcpy(t.head, &groups, 4), memcpy(t.head + 4, &size, 4), memcpy(t.head + 8, &rows, 8);
        Mem m;
        gn::Added a;
        const std::string w = gn::add(m, head, BLACK, own, a);
        memcpy(t.head, kept, 16);
        return m.writes.empty() ? w : "written";
    };
    const uint64_t rows = uintptr_t(t.rows);
    CHECK(head_with(0, 4, rows) == wrong && head_with(6, 4, rows) == wrong && head_with(0x20000, 4, rows) == wrong && head_with(8, 4, 0) == wrong &&
          head_with(8, 4, rows + 8) == wrong && head_with(8, 112, rows) == wrong);
    CHECK(head_with(8, 111, rows) == "the table of picture names is full (111 of 111)");
    // reads and writes that fail, one after the other: nothing a search can see changes
    int reads = 0, writes = 0;
    for (int i = 0; i < 200; ++i) {
        Mem m;
        m.bad_read = i;
        gn::Added a;
        const std::string w = gn::add(m, head, BLACK, own, a);
        if (m.reads <= i) { Mem good; CHECK(w.empty() && gn::undo(good, a) && visible(t) == before); break; }
        CHECK(!w.empty() && visible(t) == before && !search(t, own));
        ++reads;
    }
    for (int i = 0; i < 3; ++i) {
        Mem m;
        m.bad_write = i;
        gn::Added a;
        CHECK(!gn::add(m, head, BLACK, own, a).empty() && visible(t) == before && !search(t, own));
        ++writes;
    }
    CHECK(reads > 5 && writes == 3);
    // full to the last row the game itself takes
    Table f;
    f.start(2);
    game_insert(f, BLACK);
    while (f.size < gn::room(2)) game_insert(f, name64());
    CHECK(f.groups == 2);
    Mem m;
    gn::Added a;
    const std::string full = visible(f);
    CHECK(gn::add(m, uintptr_t(f.head), BLACK, own, a) == "the table of picture names is full (27 of 27)" && visible(f) == full);
    puts("PASS a full table, a taken name, no plain pattern, a table that reads wrong and any failed read or write change nothing");
}

void items()
{
    std::vector<uint8_t> item(gn::ITEM), states(gn::STATE * 3);
    for (auto& b : item) b = uint8_t(rnd());
    for (auto& b : states) b = uint8_t(rnd());
    const auto item0 = item, states0 = states;
    const uint32_t n = 3;
    memcpy(item.data() + 8, &n, 4);
    auto seen = item0;
    memcpy(seen.data() + 8, &n, 4);
    gn::Look k;
    CHECK(!k);
    k.picture = 0x0123456789abcdefull, k.normal = FLAT, k.material = CLOTH;
    CHECK(bool(k));
    gn::dress(item.data(), states.data(), n, k);
    for (size_t i = 0; i < item.size(); ++i)
        CHECK(item[i] == seen[i] || (i >= 0x10 && i < 0x18) || (i >= 0x1c && i < 0x23) || (i >= 0x24 && i < 0x28));
    for (size_t i = 0; i < states.size(); ++i) CHECK(states[i] == states0[i] || (i % gn::STATE >= 0x10 && i % gn::STATE < 0x28));
    uint64_t at;
    memcpy(&at, item.data() + 0x10, 8);
    CHECK(at == uintptr_t(states.data()));
    for (uint32_t s = 0; s < n; ++s) {
        uint64_t v[3];
        memcpy(v, states.data() + s * gn::STATE + 0x10, 24);
        CHECK(v[0] == k.picture && v[1] == FLAT && v[2] == CLOTH);
    }
    CHECK(!memcmp(item.data() + 0x1c, "\0\0\0\0\xff\xff\xff", 7) && !memcmp(item.data() + 0x24, "\0\0\0\0", 4));
    Mem m;
    CHECK(gn::check(m, uintptr_t(item.data()), n, k).empty());
    CHECK(!gn::check(m, uintptr_t(item.data()), 2, k).empty());
    for (const size_t i : {size_t(0x1c), size_t(0x21), size_t(0x24)}) {
        item[i] ^= 1;
        CHECK(gn::check(m, uintptr_t(item.data()), n, k) == "the new item does not hold what was asked for");
        item[i] ^= 1;
    }
    for (const size_t i : {size_t(0x10), size_t(0x18), gn::STATE * 2 + 0x20}) {
        states[i] ^= 1;
        CHECK(gn::check(m, uintptr_t(item.data()), n, k) == "a state of the new item names another picture");
        states[i] ^= 1;
    }
    // the donor's normal map and material stay when the game does not know the plain ones
    states = states0;
    k.normal = k.material = 0;
    gn::dress(item.data(), states.data(), n, k);
    for (size_t i = 0; i < states.size(); ++i) CHECK(states[i] == states0[i] || (i % gn::STATE >= 0x10 && i % gn::STATE < 0x18));
    CHECK(gn::check(m, uintptr_t(item.data()), n, k).empty());
    for (int i = 0; i < 4; ++i) {
        Mem b;
        b.bad_read = i;
        CHECK(!gn::check(b, uintptr_t(item.data()), n, k).empty());
    }
    // a donor whose parent has a tint: the bytes of the game's own painted pieces (rows of 255 would ask that parent)
    item = item0, states = states0;
    memcpy(item.data() + 8, &n, 4);
    k.palette = gn::PAINTED;
    CHECK(!gn::check(m, uintptr_t(item.data()), n, k).empty());
    gn::dress(item.data(), states.data(), n, k);
    CHECK(!memcmp(item.data() + 0x1c, "\xe3\x23\xef\xfc\0\0\0", 7) && !memcmp(item.data() + 0x24, "\0\0\0\0", 4) && item[0x23] == item0[0x23]);
    CHECK(gn::check(m, uintptr_t(item.data()), n, k).empty());
    for (const size_t i : {size_t(0x1c), size_t(0x1f), size_t(0x20), size_t(0x22), size_t(0x24)}) {
        item[i] ^= 0xff;
        CHECK(gn::check(m, uintptr_t(item.data()), n, k) == "the new item does not hold what was asked for");
        item[i] ^= 0xff;
    }
    gn::Look none = k;  // (one form is never taken for the other)
    none.palette = 0;
    CHECK(gn::check(m, uintptr_t(item.data()), n, none) == "the new item does not hold what was asked for");
    puts("PASS the copied item names our picture in every state, without a tint of its own or of a parent; nothing else of it changes, and what the game made of it is read back");
}
int main()
{
    tables();
    refusals();
    items();
}
'''

second = common + r'''
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "core/garment_name.hpp"
#include "garment_studio/gs_material.hpp"
#include "garment_studio/gs_picnote.hpp"
#include "garment_studio/gs_pool.hpp"
#define __try try
#define __except(x) catch (...)
#define CORE_VERSION "9.9.9"
#define WINAPI
using DWORD = uint32_t;
constexpr unsigned CP_UTF8 = 65001;  // (by which name the loader is asked: tests/pool_names.py)
int MultiByteToWideChar(unsigned, DWORD, const char*, int, wchar_t*, int) { return 0; }
DWORD GetLastError() { return 0; }
void SetLastError(DWORD) {}
using BOOL = int; constexpr BOOL FALSE = 0; constexpr DWORD MAX_PATH = 260;
struct FILETIME { DWORD low, high; };
struct WIN32_FILE_ATTRIBUTE_DATA { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow; };
enum { GetFileExInfoStandard };
int WideCharToMultiByte(unsigned, DWORD, const wchar_t*, int, char*, int, const char*, BOOL*) { return 0; }
DWORD GetTempPathW(DWORD, wchar_t*) { return 0; }  // (no temp folder: no copy)
BOOL CreateDirectoryW(const wchar_t*, void*) { return 0; }
BOOL GetFileAttributesExW(const wchar_t*, int, void*) { return 0; }
BOOL CopyFileW(const wchar_t*, const wchar_t*, BOOL) { return 0; }
''' + code_table + r'''
// ---- the small game
uintptr_t g_base = 0;  // its image: zero but for the code bytes above and what a case puts there
constexpr size_t IMAGE = 0xab60000;
constexpr uintptr_t MANAGER = 0x9dc62c8, NAME_LOCK = 0x764a7a8, POOL_LOCK = 0x98cc238, DEVICE = 0x9c3e068, STORAGE = 0x78f5e80, POOLS = 0x929cf18, RECORDS = 0x929cf20;
template <class T> void poke(uintptr_t rva, const T& v) { memcpy(reinterpret_cast<void*>(g_base + rva), &v, sizeof v); }
struct Game {
    std::array<Table, 4> names;  // colour pictures, normal maps, materials, one more
    struct Record { alignas(8) uint8_t b[0x40] = {}; std::vector<uint64_t> keys; };
    std::deque<Record> records;
    std::deque<uint64_t> entries;
    std::map<uint64_t, uint64_t*> pool;  // key -> its entry
    std::set<std::string> paths;
    alignas(16) uint8_t manager[0x60] = {};
    std::vector<uintptr_t> held;  // the locks, in the order they were taken
    int loads = 0, finds = 0, searches = 0, locks = 0;
    bool load_refuses = false, load_faults = false, loses = false, search_blind = false, search_faults = false;
    void add_pool(const std::vector<uint64_t>& keys)
    {
        auto& r = records.emplace_back();
        r.keys = keys;
        const uint64_t kp = uintptr_t(r.keys.data());
        const uint32_t n = uint32_t(keys.size());
        memcpy(r.b + 0x10, &kp, 8), memcpy(r.b + 0x20, &n, 4), r.b[0x30] = 1;
        const uint32_t count = uint32_t(records.size());
        poke(RECORDS + 8 * (count - 1), uint64_t(uintptr_t(r.b)));
        poke(POOLS, count);
        for (uint64_t k : keys) pool[k] = &entries.emplace_back(0x634 | uint64_t(count - 1) << 32);
    }
}* game = nullptr;
void enter(void* l) { game->held.push_back(uintptr_t(l)), ++game->locks; }
void leave(void* l) { CHECK(!game->held.empty() && game->held.back() == uintptr_t(l)); game->held.pop_back(); }
bool holds(uintptr_t rva) { return std::find(game->held.begin(), game->held.end(), g_base + rva) != game->held.end(); }
uintptr_t find_picture(uint64_t key)
{
    ++game->finds;
    const auto it = game->pool.find(key);
    return it == game->pool.end() ? 0 : uintptr_t(it->second);
}
uint8_t load_pool(const char* path)
{
    ++game->loads;
    CHECK(holds(POOL_LOCK));
    if (game->load_faults) throw 1;
    if (game->load_refuses || !game->paths.insert(path).second) return 0;
    const auto bytes = mgs::read_file(path, mgs::picnote::MOST);
    CHECK(mgs::pool::read(bytes).size() == 10);  // (the real loader checks nothing: a damaged file must never come this far)
    const auto f = mgs::pool::head(bytes);
    if (game->loses) game->add_pool({1, 2, 3, 4, 5});
    else game->add_pool({f.keys.begin(), f.keys.end()});
    return 1;
}
uintptr_t search_name(uint64_t name, uint32_t groups, uintptr_t rows)
{
    ++game->searches;
    CHECK(holds(NAME_LOCK));
    if (game->search_faults) throw 1;
    return game->search_blind ? 0 : game_search(name, groups, rows);
}
const std::map<uintptr_t, uintptr_t> CALLS = {{0x4b40, uintptr_t(&enter)}, {0x4d9dab0, uintptr_t(&leave)}, {0x3bdd340, uintptr_t(&load_pool)},
                                              {0x4f66ac0, uintptr_t(&find_picture)}, {0x257ffc0, uintptr_t(&search_name)}};
uintptr_t IRIS_AT(uintptr_t rva) { const auto it = CALLS.find(rva); return it == CALLS.end() ? g_base + rva : it->second; }

// ---- what the plugin gives (plugin.cpp)
int g_pipe[2];
bool safe_read(uintptr_t at, void* out, size_t n)
{
    for (const auto& [rva, f] : CALLS) if (at == f) at = g_base + rva;  // (a function of the game is read as its code bytes)
    return n && n <= 4096 && syscall(SYS_write, g_pipe[1], at, n) == long(n) && read(g_pipe[0], out, n) == ssize_t(n);  // (an address nobody owns: EFAULT)
}
template <class T> bool rd(uintptr_t at, T& v) { return at > 0x10000 && safe_read(at, &v, sizeof v); }
struct Site { uintptr_t rva; std::vector<uint8_t> bytes; };
bool stands(const Site& s, size_t from) { uint8_t b[32]; return safe_read(g_base + s.rva, b, s.bytes.size()) && !memcmp(b + from, s.bytes.data() + from, s.bytes.size() - from); }
bool site_ok(const Site& s) { return stands(s, 0); }
bool site_fronted(const Site& s) { uint8_t b = 0; return rd(g_base + s.rva, b) && b == 0xe9 && stands(s, 5); }
struct { bool garment_picture = true; } g_cfg;
std::filesystem::path g_dir;
double g_now = 100;
std::vector<std::string> g_lines;
__attribute__((format(printf, 1, 2))) void logf(const char* f, ...)
{
    char b[2048];
    va_list a;
    va_start(a, f), vsnprintf(b, sizeof b, f, a), va_end(a);
    g_lines.push_back(b);
}
bool said(const std::string& s) { return std::any_of(g_lines.begin(), g_lines.end(), [&](const std::string& l) { return l.find(s) != std::string::npos; }); }
'''
second += cut(plugin, 'const Site S_LOCK_ENTER{', '\n', True) + cut(plugin, 'std::string trim(std::string s)\n', '\n}\n', True)
second += cut(stream, 'std::vector<std::string> sc_split(', '\n}\n', True)
second += '#pragma clang diagnostic push\n#pragma clang diagnostic ignored "-Wunused-const-variable"\n'
second += 'namespace iris_live {\nnamespace cat {\n' + cut(iris, 'constexpr uintptr_t RVA_CATS', 'struct Cat {') + '}\n'
second += 'namespace pool {\n' + cut(iris, 'constexpr uintptr_t RVA_LOAD', 'bool resolves(uint64_t key)') + '}\n'
second += r'''
#pragma clang diagnostic pop
std::string probe_text() { return "bytes"; }
std::string utf8(const std::filesystem::path& p) { return p.string(); }
bool g_odd_path = false;
std::string narrow(const std::filesystem::path& p) { return g_odd_path ? std::string() : p.string(); }
namespace tex {
struct State { uint64_t key = 0; };
State read(uint64_t k) { return {k}; }
std::string text(const State& s) { return "state of " + mgs::hex64(s.key); }
}
}
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "garment_picture.inc"
#pragma clang diagnostic pop
namespace gp = garment_picture;
namespace fs = std::filesystem;

fs::path g_tmp;
mgs::pool::File g_file;
mgs::picnote::Note g_note;
void write(const fs::path& p, const std::string& t) { std::ofstream(p, std::ios::binary | std::ios::trunc).write(t.data(), std::streamsize(t.size())); }
fs::path kit()
{
    static int n = 0;
    const auto d = g_tmp / ("kit" + std::to_string(++n));
    fs::create_directories(d);
    write(d / "picture.ttpf", std::string(g_file.bytes.begin(), g_file.bytes.end()));
    write(d / "picture.txt", mgs::picnote::text(g_note));
    return d;
}
// a game that has just started; keep: the player's folder of the session before
void fresh(bool keep = false)
{
    static int n = 0;
    delete game;
    game = new Game;
    if (g_base) munmap(reinterpret_cast<void*>(g_base), IMAGE);
    void* p = mmap(nullptr, IMAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    CHECK(p != MAP_FAILED);
    g_base = uintptr_t(p);
    for (const auto& [rva, bytes] : CODE) memcpy(reinterpret_cast<void*>(g_base + rva), bytes.data(), bytes.size());
    for (size_t k = 0; k < 4; ++k) game->names[k].start(8);
    for (uint64_t i = 1; i <= 60; ++i) game_insert(game->names[0], i * 0x9e3779b97f4a7c15ull);
    game_insert(game->names[0], BLACK), game_insert(game->names[1], FLAT), game_insert(game->names[2], CLOTH);
    for (size_t k = 0; k < 4; ++k) {  // the four heads stand inside the manager
        auto& t = game->names[k];
        t.load();
        memcpy(game->manager + 0x10 * (k + 1), t.head, 16);
    }
    poke(MANAGER, uint64_t(uintptr_t(game->manager)));
    poke(DEVICE, uint64_t(g_base + STORAGE));
    for (uint64_t i = 0; i < 3; ++i) game->add_pool({i * 16 + 0x100, i * 16 + 0x101});
    gp::g_mounts = 0, gp::g_off = false, gp::g_off_why.clear(), gp::g_latch = 0, gp::g_ended_there = 0, gp::g_tried_at = 0;
    iris_live::pool::g_fault = false, iris_live::g_odd_path = false;
    g_cfg.garment_picture = true, g_now = 100, g_lines.clear();
    if (!keep) g_dir = g_tmp / ("game" + std::to_string(++n)), fs::create_directories(g_dir);
}
// the colour pictures' head as the manager holds it now
std::string now_visible()
{
    auto& t = game->names[0];
    memcpy(t.head, game->manager + 0x10, 16);
    return visible(t);
}
bool named(uint64_t key) { now_visible(); return search(game->names[0], key) != 0; }
fs::path latch() { return g_dir / "modmee_garments/live/pictures/trying.txt"; }
fs::path copy() { return g_dir / "modmee_garments/live/pictures" / (mgs::hex64(g_note.key()) + ".ttpf"); }
// one Wear; the reason must hold `want` ("": it works)
gn::Look g_look;
bool wear(const std::string& want, const fs::path& from, uint64_t donors = BLACK)
{
    std::string why;
    const bool ok = gp::ready(from, "Denim jacket", donors, g_look, why);
    CHECK(game->held.empty());
    if (ok != want.empty() || (!ok && why.find(want) == std::string::npos)) return printf("  ready: %d, why: %s\n", int(ok), why.c_str()), false;
    return ok == bool(g_look);
}
// a refused Wear: nothing in the table changed
bool refused(const std::string& want, const fs::path& from, uint64_t donors = BLACK)
{
    const std::string before = now_visible();
    return wear(want, from, donors) && now_visible() == before && !named(g_note.key()) && !fs::exists(latch());
}

void works()
{
    fresh();
    const auto k = kit();
    CHECK(wear("", k) && g_look.picture == g_note.key() && g_look.normal == FLAT && g_look.material == CLOTH);
    CHECK(!g_look.palette && said("tint none"));  // (the shared picture: a donor under untinted pieces, proven in the game)
    CHECK(named(g_note.key()) && game->loads == 1 && game->searches == 2 && gp::g_mounts == 1 && game->records.size() == 4);
    CHECK(said("garment picture: mounted ") && said(" named in the game's table (row 62 of 111") && said("shows its own picture " + mgs::hex64(g_note.key())));
    CHECK(mgs::read_file(copy(), 1 << 24) == g_file.bytes);
    CHECK(fs::exists(latch()) && mgs::read_text(latch(), 4096) == "9.9.9\nDenim jacket\n1\n");
    gp::seen_on();
    CHECK(!fs::exists(latch()) && gp::g_latch == 1);
    const std::string before = now_visible();
    CHECK(wear("", k) && now_visible() == before && game->loads == 1 && game->searches == 2);  // again: nothing is done twice
    CHECK(wear("", kit()) && now_visible() == before && game->loads == 1);                     // the same picture in another garment
    // a second game: the copy of the last session is used as it is
    fresh(true);
    const auto when = fs::last_write_time(copy());
    CHECK(fs::remove(latch()));  // (the last Wear above was not seen on)
    CHECK(wear("", k) && fs::last_write_time(copy()) == when && game->loads == 1);
    // the game does not know the plain normal map or material: the donor's stay
    fresh();
    game->names[1].start(8), game->names[2].start(8);
    for (size_t i : {size_t(1), size_t(2)}) memcpy(game->manager + 0x10 * (i + 1), game->names[i].head, 16);
    CHECK(wear("", k) && g_look.picture == g_note.key() && !g_look.normal && !g_look.material && said("normal map the donor's, material the donor's"));
    // no black picture there: the donor's own row is the pattern
    fresh();
    game->names[0].start(8), memcpy(game->manager + 0x10, game->names[0].head, 16);
    CHECK(refused("no plain picture's row to copy", k) && refused("no plain picture's row to copy", k, 0x777));
    now_visible(), game_insert(game->names[0], 0x777), memcpy(game->manager + 0x10, game->names[0].head, 16);
    CHECK(wear("", k, 0x777) && named(g_note.key()) && said("like 0000000000000777"));
    CHECK(g_look.palette == garment_name::PAINTED && said("tint of the game's painted pieces"));  // (its parents may have a tint)
    // an imported character is worn: its hook stands in front of the game's search
    fresh();
    poke(0x257ffc0, uint8_t(0xe9));
    CHECK(wear("", k) && named(g_note.key()) && !game->searches && said("the game's search is hooked: not asked"));
    puts("PASS mounted once, named once, found again by a second Wear and by another garment with the same picture");
}

void refusals()
{
    const auto k = kit();
    fresh();
    g_cfg.garment_picture = false;
    CHECK(refused("garment_picture=0", k) && !game->loads && !game->locks && !fs::exists(copy()));
    // other code than 1.0.2.1's, at any of the places
    int places = 0;
    for (const auto& [rva, bytes] : CODE) {
        fresh();
        poke(rva + bytes.size() - 1, uint8_t(bytes.back() ^ 1));
        CHECK(refused("is not the one of 1.0.2.1 (+" + mgs::hex64(rva).substr(8) + " bytes)", k) && !game->loads && !game->locks);
        ++places;
    }
    CHECK(places == int(CODE.size()));
    // the files
    fresh();
    const auto bad = kit();
    std::string b(g_file.bytes.begin(), g_file.bytes.end());
    b[b.size() / 2] ^= 1, write(bad / "picture.ttpf", b);
    CHECK(refused("picture.ttpf: its checksum changed", bad) && !fs::exists(copy()));
    write(bad / "picture.ttpf", b.substr(0, 100)), CHECK(refused("picture.ttpf: its size changed", bad));
    fs::remove(bad / "picture.ttpf"), CHECK(refused("picture.ttpf: the file is missing", bad));
    const auto note = kit();
    write(note / "picture.txt", "Modmee garment picture 1\nfile picture.ttpf 5 00000000\nend\n"), CHECK(refused("note is incomplete", note));
    write(note / "picture.txt", "something"), CHECK(refused("not a garment's picture note", note));
    fs::remove(note / "picture.txt"), CHECK(refused("picture.txt: the file is missing", note) && !game->loads);
    fs::create_directories(copy().parent_path()), write(copy(), b);
    CHECK(refused("the copy in live\\pictures: its checksum changed", k) && !game->loads);
    // the pools
    fresh(), game->load_refuses = true;
    CHECK(refused("the game's loader refused the file", k) && game->loads == 1 && !gp::g_off);
    fresh(), iris_live::g_odd_path = true;
    CHECK(refused("its folder's name cannot be given to the game's loader", k) && !game->loads);
    fresh(), poke(DEVICE, uint64_t(g_base + STORAGE + 8));
    CHECK(refused("the game reads its pictures from another device now", k) && !game->loads);
    fresh(), game->add_pool({g_note.keys[0], g_note.keys[3]});
    CHECK(refused("some of its names belong to another picture already (2 of 5)", k) && !game->loads);
    fresh(), game->loses = true;
    CHECK(refused("mounted, but the game does not find it", k) && game->loads == 1);
    fresh();
    while (game->records.size() < 0xe0) game->add_pool({0x100000 + game->records.size()});
    CHECK(refused("there is no room for more pictures until the game is started again (224 pools, 0 garments)", k) && !game->loads);
    fresh(), gp::g_mounts = 48;
    CHECK(refused("there is no room for more pictures", k) && !game->loads);
    // a fault in the loader: no more of it in this game
    fresh(), game->load_faults = true;
    CHECK(refused("the game's pool loader failed on a garment's picture", k) && gp::g_off && iris_live::pool::g_fault && said("FAULT inside the game's pool loader"));
    game->load_faults = false;
    CHECK(refused("the game's pool loader failed on a garment's picture", k) && game->loads == 1);
    fresh(), iris_live::pool::g_fault = true;
    CHECK(refused("the game's texture code failed earlier", k) && !game->loads);
    // the names
    fresh();
    now_visible();
    while (game->names[0].size < 111) game_insert(game->names[0], 0xabcdef0123ull * (game->names[0].size + 7) | 1);
    CHECK(game->names[0].groups == 8);
    memcpy(game->manager + 0x10, game->names[0].head, 16);
    CHECK(refused("the table of picture names is full (111 of 111)", k) && !game->searches);
    for (const bool fault : {false, true}) {
        fresh(), game->search_blind = !fault, game->search_faults = fault;
        CHECK(refused("the game's own search does not find its name", k) && said("row taken out again: yes") && said(", fault") == fault);
    }
    fresh();
    now_visible(), game_insert(game->names[0], g_note.key(), 2), memcpy(game->manager + 0x10, game->names[0].head, 16);
    CHECK(wear("its name stands for another picture already", k));
    fresh(), poke(MANAGER, uint64_t(0));
    CHECK(wear("the game's table of picture names does not read as in 1.0.2.1", k));
    printf("PASS every refusal has its reason and leaves the names as they were; other code bytes are refused at each of %d places\n", places);
}

void latched()
{
    const auto k = kit();
    auto note = [] { return fs::exists(latch()) ? mgs::read_text(latch(), 4096) : std::string(); };
    fresh();
    CHECK(wear("", k) && note() == "9.9.9\nDenim jacket\n1\n");
    // the game ended there, once: closed right after Wear or a crash, nobody knows. One line, and it is tried once more
    fresh(true);
    CHECK(wear("", k) && note() == "9.9.9\nDenim jacket\n2\n" && said("the game ended while 'Denim jacket' was put on with its own picture (closed right after Wear, or a crash)") &&
          game->loads == 1);
    // twice in a row: off
    const std::string off = "the game ended the last two times a garment was put on with its own picture";
    fresh(true);
    CHECK(wear(off, k) && !game->loads && !game->locks && note() == "9.9.9\nDenim jacket\n2\n" && said("OFF - the game ended twice in a row") && said("the last time 'Denim jacket'"));
    CHECK(wear(off, k) && g_lines.size() == 1);  // (one line)
    gp::tick(), gp::seen_on();
    CHECK(fs::exists(latch()));
    fs::remove(latch());  // the player deletes it while the game runs
    CHECK(wear("", k) && note() == "9.9.9\nDenim jacket\n1\n");
    fresh(true), fs::remove(latch());  // or between two games
    CHECK(wear("", k) && note() == "9.9.9\nDenim jacket\n1\n");
    // once, then a game in which nothing is worn, then again: still the second one in a row
    fresh(true), gp::tick(), fresh(true);
    CHECK(wear("", k) && note() == "9.9.9\nDenim jacket\n2\n");
    // a garment seen on in between starts the count again
    gp::seen_on();
    CHECK(!fs::exists(latch()) && wear("", k) && note() == "9.9.9\nDenim jacket\n1\n");
    // the note of a build before this one (two lines), and one that makes no sense
    fresh(true), write(latch(), "9.9.9\nDenim jacket\n"), CHECK(wear("", k) && note() == "9.9.9\nDenim jacket\n2\n");
    fresh(true), write(latch(), "9.9.9"), CHECK(wear("", k) && note() == "9.9.9\nDenim jacket\n2\n" && said("while 'a garment' was put on"));
    fresh(true), write(latch(), "9.9.9\n\n-7\n"), CHECK(wear("", k) && note() == "9.9.9\nDenim jacket\n2\n");
    fresh(true), write(latch(), "9.9.8\nDenim jacket\n2\n");  // another Modmee: a new try
    CHECK(wear("", k) && note() == "9.9.9\nDenim jacket\n1\n");
    // it goes when nothing is looked at any more, 12 s after the last Wear
    g_now += 11, gp::tick(), CHECK(fs::exists(latch()));
    CHECK(wear("", k));
    g_now += 11, gp::tick(), CHECK(fs::exists(latch()));
    g_now += 2, gp::tick(), CHECK(!fs::exists(latch()));
    CHECK(wear("", k) && fs::exists(latch()));  // the next Wear sets it again
    puts("PASS the note for the next start: one game that ended there is tried again, two in a row turn pictures off; free again after a good end, another version or 12 s");
}

// a played body with worn pieces, by the offsets the character module reads
struct Body {
    struct Block { alignas(8) uint8_t b[0x600] = {}; };
    std::deque<Block> mem;
    Block &ped = mem.emplace_back(), &handler = mem.emplace_back(), &look = mem.emplace_back(), &pieces = mem.emplace_back(), &models = mem.emplace_back();
    template <class T> static void set(Block& b, size_t at, const T& v) { memcpy(b.b + at, &v, sizeof v); }
    static uint64_t at(const Block& b) { return uintptr_t(b.b); }
    std::vector<Block*> params;
    explicit Body(uint32_t n)
    {
        set(ped, 0x28, at(handler)), set(handler, 0x150, at(look));
        set(look, 0x1c, n), set(look, 0x20, at(pieces)), set(look, 0x30, at(models));
    }
    void piece(uint32_t i, uint32_t item, const std::vector<uint64_t>& bound)  // one detail level per bound picture
    {
        set(pieces, 0x110 * i + 0x10, item);
        for (size_t l = 0; l < bound.size(); ++l) {
            Block &model = mem.emplace_back(), &group = mem.emplace_back(), &list = mem.emplace_back(), &shader = mem.emplace_back(), &param = mem.emplace_back(),
                  &hold = mem.emplace_back(), &effect = mem.emplace_back(), &names = mem.emplace_back();
            set(models, 80 * i + 24 * l, at(model));
            l == 1 ? set(model, 0x10, at(group)) : set(models, 80 * i + 24 * l + 8, at(group));  // (both ways the game knows)
            set(group, 0x10, at(list)), set(group, 0x18, uint16_t(1)), set(list, 0, at(shader));
            set(shader, 0, at(hold)), set(hold, 0, at(effect)), set(shader, 0x10, at(param));
            set(effect, 4, uint8_t(3)), set(effect, 0x50, at(names));
            const uint32_t id[3] = {0x11111111, mgs::material::COLOUR_PICTURE, 0x22222222};
            const uint8_t kind[3] = {0, 0, 1};
            for (size_t q = 0; q < 3; ++q) set(names, 16 * q, id[q]), set(names, 16 * q + 8, uint16_t(q + 2)), set(names, 16 * q + 12, kind[q]);
            set(param, 8 * 2, uint64_t(0xdead)), set(param, 8 * 3, bound[l]), set(param, 8 * 4, uint64_t(0xbeef));
            params.push_back(&param);
        }
    }
};
void looks()
{
    fresh();
    CHECK(wear("", kit()));
    const uint64_t ours = uint64_t(uintptr_t(game->pool.at(g_note.key()))) | 0x8000000000000000ull;
    std::string how;
    Body a(3);
    a.piece(0, 0x111, {0x8000000000001000ull}), a.piece(1, 0x222, {ours, ours, ours}), a.piece(2, 0x333, {ours, 0x8000000000002000ull, ours});
    CHECK(gp::drawn(uintptr_t(a.ped.b), 0x222, g_note.key(), how) == 1 && how == "3 of 3 detail levels");
    CHECK(gp::drawn(uintptr_t(a.ped.b), 0x333, g_note.key(), how) == 0 && how == "2 of 3 detail levels, another picture at 8000000000002000");
    CHECK(gp::drawn(uintptr_t(a.ped.b), 0x111, g_note.key(), how) == 0 && how == "0 of 1 detail levels, another picture at 8000000000001000");
    CHECK(gp::drawn(uintptr_t(a.ped.b), 0x444, g_note.key(), how) == 0 && how == "it is not among the worn pieces");
    CHECK(gp::drawn(uintptr_t(a.ped.b), 0x222, 0x99, how) == 0 && how == "its picture is not in the game's pools any more");
    Body b(1);
    b.piece(0, 0x222, {});
    CHECK(gp::drawn(uintptr_t(b.ped.b), 0x222, g_note.key(), how) == 0 && how == "the game built nothing for it");
    Body c(1);
    c.piece(0, 0x222, {ours, ours});
    Body::set(c.models, 24 + 0, uint64_t(0x7ff000000000ull));  // a model that is gone
    CHECK(gp::drawn(uintptr_t(c.ped.b), 0x222, g_note.key(), how) == -1 && how == "1 of 2 detail levels, 1 not read");
    CHECK(gp::drawn(0, 0x222, g_note.key(), how) == -1 && gp::drawn(0x7ff000000000ull, 0x222, g_note.key(), how) == -1 && how == "the worn pieces cannot be read");
    Body d(65);
    CHECK(gp::drawn(uintptr_t(d.ped.b), 0x222, g_note.key(), how) == -1);
    CHECK(gp::state(7) == "state of 0000000000000007");
    puts("PASS what the worn piece shows is read from its own material, for every detail level");
}

int main(int argc, char** argv)
{
    CHECK(argc == 2 && !pipe(g_pipe));
    g_tmp = argv[1];
    std::vector<std::vector<uint8_t>> levels;
    for (int l = 0; l < mgs::bc1::LEVELS; ++l) {
        const size_t n = std::max<size_t>(1, (size_t(mgs::bc1::SIDE) >> l) / 4);
        levels.emplace_back(n * n * 8, uint8_t(l * 7 + 1));
    }
    g_file = mgs::pool::write(levels, {});
    g_note = mgs::picnote::of(g_file.bytes, g_file.keys, g_file.own);
    works();
    refusals();
    latched();
    looks();
    delete game;
}
'''
second = second.replace('gn::Look g_look;', 'garment_name::Look g_look;')

env = dict(os.environ, ASAN_OPTIONS='detect_leaks=0', UBSAN_OPTIONS='print_stacktrace=1')
with TemporaryDirectory() as directory:
    d = Path(directory)
    jobs = []
    for name, code in (('table', first), ('game', second)):
        (d / (name + '.cpp')).write_text(code)
        jobs.append((name, subprocess.Popen(FLAGS + [str(d / (name + '.cpp')), '-o', str(d / name)], cwd=d, text=True,
                                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)))
    failed = False
    for name, job in jobs:
        out = job.communicate()[0]
        if job.returncode:
            print(out[-6000:])
            failed = True
    if failed:
        sys.exit('garment name: does not build')
    (d / 'files').mkdir()
    for name, args in (('table', []), ('game', [str(d / 'files')])):
        run = subprocess.run([str(d / name)] + args, cwd=d, env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        print(run.stdout[-6000:], end='')
        if run.returncode:
            sys.exit('garment name: ' + name + ' failed')
print('garment name: PASS')
