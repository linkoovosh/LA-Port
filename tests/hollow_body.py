"""hollow_fix (worker uo5s 12-19, hollow-mission-1219/ROOT-CAUSE.md): a story or mission outfit must never leave Jason or
Lucia hollow (no face, head, torso or legs) while every garment stays on. Synthetic lists, no game.

Part 1 (pure, production story_body.inc + orig.inc's OrigGuard and orig_rebuilt):
  (c) hollow(): the real #54 row (0.31.19 09:30:27, 35 pieces: stripped=0, hollow=1, 14 own pieces), Jason's equivalent,
      every refusal; bodyless() at level 0 equals the old stripped().
  (b) fill(): the stock pieces (or the selected look's) added after an untouched row, garments kept.
  (a) the played one's stored appearance record: OrigGuard rebuilds a hollow record (or one holding the chosen whole look)
      once per dress event and record state, at most 3 per actor and load; orig_rebuilt() keeps every other piece.
      Level 0 = live/main: the #54 record is never rebuilt (G2/G6).
  (d) both_leads (#40): a record with no body and pieces of both leads is rebuilt as this character's own; every other list
      with the other lead's pieces stays refused; both_leads=0 = before. hollow_no() names the reason of every refusal.
Part 2 (the played one, production story_repair.inc on the tests/story_visibility.cpp fixture): a #54-style hollow mission
  outfit on the played Lucia and Jason is repaired with the own body, every garment kept, also with a look selected;
  never during a cut (the played repair stays out of cuts), right after it.
Both parts run at hollow_fix 1 (default) and 0 (live/main).
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / 'source/src'
orig = (src / 'orig.inc').read_text()


def section(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


def function(text, start):
    return section(text, start, '\n}\n') + '\n}\n'


# 0.31.19 #54 (issue-review-040-2202/logs/54-1.0.txt 60730): the 44 pieces of the whole look Modmee put on played Lucia at
# 09:30:27.073; the game's re-dress 1.2 s later dropped the nine pieces in DROPPED (eyes, head, torso, legs, lashes, make-up).
WANT54 = """41102f7b:44e21c90 343c3d48:44e21c90 9df06b83:44e21c90 c4a50ff5:44e21c90 5ba5864b:44e21c90 49400ca6:44e21c90
446b58a5:44e21c90 57a44e85:44e21c90 6b138f66:44e21c90 568c336a:44e21c90 311dcee0:44e21c90 20b0fcc8:44e21c90
117d2b10:44e21c90 09ee558b:44e21c90 3556a951:44e21c90 c59b1098:44e21c90 c803c0b1:c9da2588 7b90f9bb:44e21c90
9a1984a4:44e21c90 d78bf30c:44e21c90 d3dd051d:44e21c90 4a597a36:44e21c90 ab917c53:44e21c90 4a5d14d7:44e21c90
9a20772d:44e21c90 adb206b7:44e21c90 de78ce50:44e21c90 81ba8d7b:44e21c90 a6506f23:44e21c90 25931df4:44e21c90
60a6fbe1:44e21c90 535c3858:44e21c90 4a8df156:44e21c90 3845e72b:44e21c90 55bc168d:44e21c90 01f83d44:44e21c90
9187134f:44e21c90 9c73231c:44e21c90 c16b785b:44e21c90 0a4780c5:44e21c90 72c83830:44e21c90 c569f606:44e21c90
1dacd69d:44e21c90 3fb391e1:44e21c90""".split()
DROPPED = "4a5d14d7 de78ce50 4a597a36 ab917c53 81ba8d7b a6506f23 60a6fbe1 1dacd69d 3fb391e1".split()
want54 = 'const List want54{' + ','.join('{0x%s,0x%s}' % tuple(t.split(':')) for t in WANT54) + '};\n'
dropped = 'const std::vector<uint32_t> dropped54{' + ','.join('0x' + h for h in DROPPED) + '};\n'
assert len(WANT54) == 44 and len(DROPPED) == 9

common = r"""
#include <algorithm>
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
"""

pure = common + r"""
#include "zrox_tables.hpp"
constexpr uint32_t PERSCHAR_LUCIA = 0xd058819f, PERSCHAR_JASON = 0x072b3ff4;
struct Item { uint32_t h = 0, v = 0; bool operator==(const Item&) const = default; };
using List = std::vector<Item>;
template<size_t N> bool in(const uint32_t (&a)[N], uint32_t h) { return std::binary_search(a, a+N, h); }
bool is_wearable(uint32_t h) { return in(zt::WARDROBE,h) || in(zt::CLOTHING,h); }
bool contains(const List& v, uint32_t h) { return std::any_of(v.begin(), v.end(), [=](Item i){return i.h == h;}); }
uint32_t wd_slot(uint32_t) { return 0; }
#include "story_body.inc"
std::vector<std::string> logs;
void logf(const char* f, ...) { char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); logs.push_back(b); }
const char* orig_name(uint32_t w) { return w == PERSCHAR_LUCIA ? "Lucia" : "Jason"; }
""" + section(orig, 'struct OrigGuard {', 'OrigGuard g_orig_guard;') + \
    function(orig, 'std::vector<Item> orig_rebuilt(') + want54 + dropped + r"""
using namespace story_body;
constexpr uint32_t L = PERSCHAR_LUCIA, J = PERSCHAR_JASON;
int total = 0, fails = 0;
std::string level_name;
void check(const std::string& what, bool ok)
{
    ++total;
    fails += !ok;
    printf("%s %s%s\n", ok ? "PASS" : "FAIL", level_name.c_str(), what.c_str());
}
List parts(uint32_t w)
{
    List v;
    const auto add = [&](const auto& t) { for (const Part& p : t) v.push_back({p.h, p.variant}); };
    if (w == L) add(lucia); else add(jason);
    return v;
}
List without_anatomy(List v) { std::erase_if(v, [](Item i) { return essential(place(i.h)); }); return v; }
List minus(List v, std::initializer_list<uint32_t> hs)
{
    std::erase_if(v, [&](Item i) { return std::find(hs.begin(), hs.end(), i.h) != hs.end(); });
    return v;
}
List plus(List v, const List& more) { v.insert(v.end(), more.begin(), more.end()); return v; }
bool prefix(const List& a, const List& b) { return b.size() >= a.size() && std::equal(a.begin(), a.end(), b.begin()); }
List tail(const List& v, size_t from) { return from <= v.size() ? List(v.begin() + from, v.end()) : List{}; }
List stock_anatomy(uint32_t w)
{
    List v;
    const auto add = [&](const auto& t) { for (const Part& p : t) if (essential(p.place)) v.push_back({p.h, p.variant}); };
    if (w == L) add(lucia); else add(jason);
    return v;
}
const auto clothing = [](const Item& i) { return is_wearable(i.h); };
// another person's head, torso and legs (tests/story_selection.py's donor)
const List donor{{0xda41b1ae, base}, {0x806b7d17, base}, {0x2d338191, base}};
const List mission{{0x18cd978d, base}, {0xdc09f658, 0x1e2f0834}};
// A piece the baked people catalogue knows as this place - one the live catalogue misses when there is one (100 of
// the 244 baked heads; every baked torso and legs piece is also catalogued).
uint32_t baked_piece(uint32_t slot)
{
    uint32_t any = 0;
    for (const auto& row : ps::PIECES) {
        if (row.slot != slot || in(zt::CHILD_ITEMS, row.h)) continue;
        if (!place(row.h)) return row.h;
        if (!any) any = row.h;
    }
    return any;
}
// The story outfit of `w` with its anatomy gone and the garments of a mission inside it (one mid-list, one at the end).
List mission_row(uint32_t w)
{
    auto row = without_anatomy(parts(w));
    row.insert(row.begin() + 2, mission[0]);
    row.push_back(mission[1]);
    return row;
}
uint32_t shape_piece(uint32_t w) { return w == L ? 0x9d40f390u : 0x8595c4c1u; }

void detection(uint32_t w, const List& row, const List& rowN, const char* n)
{
    const std::string who = std::string(n) + ": ";
    const uint32_t other = w == L ? J : L;
    check(who + "(c) stock remnants (stripped=1) and one replaced (#54 stripped=0): both hollow",
          stripped(w, row) && hollow(w, row) && !stripped(w, rowN) && hollow(w, rowN));
    check(who + "(c) own legs kept: not hollow (WorldGap / the played repair ask the record first)",
          !hollow(w, plus(rowN, {stock_item(w, lower)})) && !hollow(w, plus(rowN, {stock_item(w, upper)})));
    check(who + "(c) the other lead's legs (a switch read): not hollow", !hollow(w, plus(rowN, {stock_item(other, lower)})));
    check(who + "(c) a bare head (torso and legs kept elsewhere): not hollow", !hollow(w, plus(rowN, {stock_item(w, head)})));
    check(who + "(c) under 8 pieces (streaming): not hollow", !hollow(w, List(rowN.begin(), rowN.begin() + 7)));
    check(who + "(c) an empty or a child item: not hollow",
          !hollow(w, plus(rowN, {{0, 0}})) && !hollow(w, plus(rowN, {{zt::CHILD_ITEMS[0], base}})));
    const uint32_t bh = baked_piece(head), bu = baked_piece(upper), bl = baked_piece(lower);
    check(who + "(c) a head only the baked catalogue knows (and a baked torso / legs): not hollow",
          bh && !place(bh) && bu && bl && !hollow(w, plus(rowN, {{bh, base}})) && !hollow(w, plus(rowN, {{bu, base}})) &&
          !hollow(w, plus(rowN, {{bl, base}})));
    List garments;
    for (uint32_t h : zt::WARDROBE) if (garments.size() < 12 && !place(h)) garments.push_back({h, base});
    check(who + "(c) garments only (under 2 own pieces): not hollow", garments.size() == 12 && !hollow(w, garments));
    check(who + "(c) not a story character: not hollow", !hollow(0x12345678, rowN));
    const Item face = stock_item(w, story_body::face);
    bool faces = hollow(w, plus(rowN, {face})) && !hollow(w, plus(rowN, {{face.h, 0x12345678}}));
    if (w == J)
        faces = faces && hollow(w, plus(rowN, {{face.h, 0x6fa34840}})) && hollow(w, plus(rowN, {{face.h, 0xb8ccc339}}));
    check(who + "(c) the own eyes (Jason: base, 6fa34840, b8ccc339) still hollow, other variants not", faces);
    check(who + "(c) a look with head, torso and legs worn as chosen: not hollow; the row without it: hollow",
          !hollow(w, plus(rowN, donor), &donor) && hollow(w, rowN, &donor));
    const List headless{donor[1], donor[2]};
    check(who + "(c) a look with no head either catalogue sees cannot be judged: not hollow", !hollow(w, rowN, &headless));
    g_hollow_fix = 0;
    bool same = true;
    for (const auto& r : {row, rowN, plus(rowN, donor), parts(w)}) same = same && bodyless(w, r) == stripped(w, r);
    check(who + "(c) level 0: bodyless() is exactly the old stripped()", same && !bodyless(w, rowN));
    g_hollow_fix = 1;
    check(who + "(c) level 1: bodyless() also takes the #54 shape", bodyless(w, rowN) && bodyless(w, row) && !bodyless(w, parts(w)));
}

void completion(uint32_t w, const List& rowN, const char* n)
{
    const std::string who = std::string(n) + ": ";
    const auto st = fill(w, rowN, nullptr, true, clothing);
    check(who + "(b) stock fill: the row untouched, then the stock face, head, torso and legs (stock-table order)",
          prefix(rowN, st) && tail(st, rowN.size()) == stock_anatomy(w) && own(w, inspect(st)) && !hollow(w, st));
    const auto lf = fill(w, rowN, &donor, true, clothing);
    const auto g = inspect(lf);
    check(who + "(b) look fill (body meshes): the row untouched, the look's head, torso and legs",
          prefix(rowN, lf) && g.h == donor[0] && g.u == donor[1] && g.l == donor[2] && !g.mixed(w) && !hollow(w, lf, &donor));
    const auto lf0 = fill(w, rowN, &donor, false, clothing);
    const auto g0 = inspect(lf0);
    check(who + "(b) look fill (no body meshes): the look's head, the own torso and legs",
          prefix(rowN, lf0) && g0.h == donor[0] && g0.u == stock_item(w, upper) && g0.l == stock_item(w, lower));
    check(who + "(b) nothing for a row that is not hollow",
          fill(w, plus(rowN, {stock_item(w, lower)}), nullptr, true, clothing).empty() &&
          fill(w, parts(w), nullptr, true, clothing).empty());
}

void record(uint32_t w, const List& rec, const List& lookRec, const List& strippedRec, const List& lookList, const char* n)
{
    const std::string who = std::string(n) + ": ";
    const uint32_t slot = 0x9d26590d, other = w == L ? J : L;
    const List good = plus(parts(w), mission);
    const auto twice = [&](OrigGuard& g, const List& app, uint32_t seq, bool sel) {
        const auto a = g.inspect(slot, app, mission, seq, false, sel);
        return std::make_pair(a, g.inspect(slot, app, mission, seq, false, sel));
    };
    // own_anatomy: what a record without a good one becomes
    const auto oa = own_anatomy(w, lookRec);
    List kept;
    for (const auto& i : lookRec)
        if (!essential(place(i.h)) && !essential(appearance_slots::baked_slot(i.h))) kept.push_back(i);
    check(who + "(a) own_anatomy: every non-anatomy piece in order, then the own face, head, torso and legs",
          prefix(kept, oa) && tail(oa, kept.size()) == stock_anatomy(w) && own(w, inspect(oa)));
    check(who + "(a) own_anatomy refuses the other lead's pieces, a child item, someone else",
          own_anatomy(w, plus(rec, {stock_item(other, upper)})).empty() &&
          own_anatomy(w, plus(rec, {{zt::CHILD_ITEMS[0], base}})).empty() && own_anatomy(0x12345678, rec).empty());
    // review 12-19, finding 4: with the chosen look known, the look's own pieces leave the record too (not only its
    // anatomy); a place only a look piece held gets the stock piece back; garments and every other piece stay in order
    {
        const auto ol = own_anatomy(w, lookRec, &lookList);
        List keptN;
        for (const auto& i : lookRec)
            if (!essential(place(i.h)) && !essential(appearance_slots::baked_slot(i.h)) &&
                (is_wearable(i.h) || !contains(lookList, i.h)))
                keptN.push_back(i);
        bool noLook = true, placesBack = true;
        for (const auto& i : ol)
            if (!is_wearable(i.h) && contains(lookList, i.h) && !contains(parts(w), i.h)) noLook = false;
        for (const auto& x : lookList) {
            const auto sl = place(x.h);
            if (!sl || is_wearable(x.h) || !contains(lookRec, x.h)) continue;
            const auto ps = parts(w);
            const bool stockHas = std::any_of(ps.begin(), ps.end(), [&](Item p) { return place(p.h) == sl; });
            if (stockHas && std::none_of(ol.begin(), ol.end(), [&](Item o) { return place(o.h) == sl; })) placesBack = false;
        }
        const size_t lookPieces = size_t(std::count_if(lookRec.begin(), lookRec.end(), [&](Item i) {
            return !is_wearable(i.h) && contains(lookList, i.h) && !essential(place(i.h)) &&
                   !essential(appearance_slots::baked_slot(i.h));
        }));
        check(who + "(a) own_anatomy with the chosen look: its pieces dropped, every other piece in order, the own body, "
                    "each place it held filled (" + std::to_string(lookPieces) + " look pieces)",
              !ol.empty() && prefix(keptN, ol) && own(w, inspect(ol)) && noLook && placesBack &&
              (w != L || (lookPieces > 0 && ol != oa)));
        check(who + "(a) orig_rebuilt with the chosen look: that list (no good record seen), a good record unchanged",
              orig_rebuilt(w, {}, lookRec, &lookList) == ol && orig_rebuilt(w, good, lookRec, &lookList) == good &&
              orig_rebuilt(w, {}, lookRec) == oa);
    }
    g_hollow_fix = 1;
    {
        OrigGuard g;
        g.scope(w, 0x1000, 1);
        const auto [a, b] = twice(g, rec, 5, false);
        const auto out = orig_rebuilt(w, g.good, rec);
        check(who + "(a) hollow record, no good one seen on this actor: rebuilt after two equal reads",
              a == OrigGuard::Observe && b == OrigGuard::Rebuild && g.hollowTries == 1);
        check(who + "(a) the rebuilt record: every piece kept, the own anatomy added",
              prefix(rec, out) && out.size() == rec.size() + 4 && own(w, inspect(out)));
        check(who + "(a) the same record and dress event again: no second rebuild", g.inspect(slot, rec, mission, 5, false, false) == OrigGuard::Skip);
        const auto r2 = twice(g, rec, 6, false), r3 = twice(g, rec, 7, false);
        logs.clear();
        const auto r4 = twice(g, rec, 8, false), r5 = twice(g, rec, 9, false);
        check(who + "(a) one rebuild per dress event, at most 3 on this actor in this load, one log at the cap",
              r2.second == OrigGuard::Rebuild && r3.second == OrigGuard::Rebuild && r4.second == OrigGuard::Skip &&
              r5.second == OrigGuard::Skip && g.hollowTries == 3 && logs.size() == 1);
        g.scope(w, 0x2000, 1);
        check(who + "(a) a new actor: rebuilt again", twice(g, rec, 9, false).second == OrigGuard::Rebuild && g.hollowTries == 1);
    }
    {
        OrigGuard g;
        g.scope(w, 0x1000, 1);
        const auto a = twice(g, good, 5, false), b = twice(g, rec, 6, false);
        check(who + "(a) a good record seen on this actor first: exactly that record goes back",
              a.second == OrigGuard::Remember && b.second == OrigGuard::Rebuild && orig_rebuilt(w, g.good, rec) == good);
    }
    {
        OrigGuard g;
        g.scope(w, 0x1000, 1);
        const auto a = twice(g, lookRec, 5, true);
        check(who + "(a) a record holding the chosen whole look: the own anatomy, the look's other pieces kept",
              a.second == OrigGuard::Rebuild && orig_rebuilt(w, g.good, lookRec) == oa);
        OrigGuard h;
        h.scope(w, 0x1000, 1);
        check(who + "(a) the same look record while no look is chosen (a person's own record): left as it is",
              twice(h, lookRec, 5, false).second == OrigGuard::Skip);
    }
    {
        OrigGuard g;
        g.scope(w, 0x1000, 1);
        check(who + "(a) a record with the other lead's pieces (a switch read): not rebuilt",
              twice(g, plus(rec, {stock_item(other, lower)}), 5, false).second == OrigGuard::Skip);
        OrigGuard r;
        r.scope(w, 0x1000, 1);
        r.request(w, 1);
        check(who + "(a) an explicit Repair keeps its own path", twice(r, rec, 5, false).second == OrigGuard::Skip);
    }
    g_hollow_fix = 0;
    {
        OrigGuard g;
        g.scope(w, 0x1000, 1);
        const auto a = twice(g, rec, 5, false);
        const auto b = twice(g, good, 6, false), c = twice(g, rec, 7, false);
        check(who + "(a) level 0 (live/main): the #54 record is never rebuilt, with or without a good one (G2/G6)",
              a.second == OrigGuard::Skip && b.second == OrigGuard::Remember && c.second == OrigGuard::Skip);
        check(who + "(a) level 0 (live/main): a stripped record after a good one: the old one-time restore",
              twice(g, strippedRec, 8, false).second == OrigGuard::Restore && twice(g, strippedRec, 9, false).second == OrigGuard::Skip);
    }
    g_hollow_fix = 1;
}

// #40: no eyes, head, torso or legs, and `n` places both leads fill taken by the other lead's piece.
bool salon(Item i) { return place(i.h) == hair || place(i.h) == colour; }  // says nothing about whose list it is
List mixture(uint32_t w, size_t n)
{
    auto row = without_anatomy(parts(w));
    const auto theirs = without_anatomy(parts(w == L ? J : L));
    for (auto& i : row)
        for (const auto& t : theirs)
            if (n && place(t.h) == place(i.h) && !salon(i)) {
                i = t;
                --n;
                break;
            }
    return row;
}
void both(uint32_t w, const char* n)
{
    const std::string who = std::string(n) + ": (d) ";
    const uint32_t slot = 0x9d26590d, other = w == L ? J : L;
    const auto mine = parts(w), theirs = parts(other);
    const auto foreign = [&](const List& v) {  // pieces of the other lead, their hair and dye too
        return std::count_if(v.begin(), v.end(), [&](Item i) { return contains(theirs, i.h) || (w == J && i.h == 0xc3705dc9); });
    };
    const auto twice = [&](OrigGuard& g, const List& app, uint32_t seq) {
        const auto a = g.inspect(slot, app, mission, seq, false, false);
        return std::make_pair(a, g.inspect(slot, app, mission, seq, false, false));
    };
    for (const auto& i : mine) assert(!contains(theirs, i.h));
    // one shared place taken, about half of them, all of them, and the other lead's whole list with one piece of this one
    auto nearly = without_anatomy(theirs);
    nearly.push_back(*std::find_if(mine.begin(), mine.end(), [](Item i) { return !salon(i) && !essential(place(i.h)); }));
    const List alien{{0x5e5e5e01, 0x11}, {0x18cd978d, 0x22}, {0xdc09f658, 0x1e2f0834}};  // a piece no list knows, garments
    int k = 0;
    for (auto rec : {mixture(w, 1), mixture(w, 6), mixture(w, 99), nearly}) {
        const std::string at = who + "list " + std::to_string(++k) + " (" + std::to_string(foreign(rec)) + " of " +
                               std::to_string(rec.size()) + " theirs) ";
        rec.insert(rec.begin() + 3, alien[0]);
        rec.push_back(alien[1]);
        rec.push_back(alien[2]);
        const auto no = hollow_no(w, rec);
        check(at + "is this damage, hollow() says why not", both_leads(w, rec) && !hollow(w, rec) && no &&
              std::string(no) == "pieces of both leads" && !bodyless(w, rec) == !stripped(w, rec));
        const auto out = own_from_both(w, rec);
        List kept, stay;  // what stays, in the record and in the result
        for (const auto& i : rec) if (!contains(theirs, i.h)) kept.push_back(i);
        for (const auto& i : out) if (contains(rec, i.h)) stay.push_back(i);
        bool once = true;
        for (const auto& p : mine)
            once = once && std::count_if(out.begin(), out.end(), [&](Item i) { return place(i.h) == place(p.h); }) == 1;
        check(at + "becomes their own: nothing of the other lead, every own place once, the rest in order and variant",
              own(w, inspect(out)) && !foreign(out) && once && stay == kept && out.size() == mine.size() + alien.size());
        const auto bare = own_without_body(w, rec);
        const auto full = fill(w, bare, nullptr, true, clothing);
        check(at + "without the body a plain hollow list, and fill() completes it", hollow(w, bare) && !both_leads(w, bare) &&
              prefix(bare, full) && own(w, inspect(full)) && full.size() == out.size());
        OrigGuard g;
        g.scope(w, 0x1000, 1);
        const auto r = twice(g, rec, 5);
        check(at + "the record: rebuilt after two equal reads, once per dress event",
              r.first == OrigGuard::Observe && r.second == OrigGuard::Rebuild && orig_rebuilt(w, g.good, rec) == out &&
              g.inspect(slot, rec, mission, 5, false, false) == OrigGuard::Skip);
        const auto r2 = twice(g, rec, 6), r3 = twice(g, rec, 7), r4 = twice(g, rec, 8);
        check(at + "at most 3 times on this actor in this load", r2.second == OrigGuard::Rebuild &&
              r3.second == OrigGuard::Rebuild && r4.second == OrigGuard::Skip);
        OrigGuard h;  // a good record seen first: exactly that one goes back
        h.scope(w, 0x1000, 1);
        const auto good = plus(parts(w), mission);
        const auto a = twice(h, good, 5), b = twice(h, rec, 6);
        check(at + "after a good record: exactly the good one", a.second == OrigGuard::Remember &&
              b.second == OrigGuard::Rebuild && orig_rebuilt(w, h.good, rec) == good);
        OrigGuard q;  // Repair pressed: its own path, which waits for the native body
        q.scope(w, 0x1000, 1);
        q.request(w, 1);
        q.scope(w, 0x1000, 1);
        const auto c = twice(q, rec, 5);
        const auto d = q.inspect(slot, rec, mission, 5, true, false);
        check(at + "Repair pressed: its own path as before", c.second == OrigGuard::Skip && d == OrigGuard::Reset);
        // the switch: nothing is touched, as in 0.41.2
        for (const int off : {0, 1}) {
            (off ? g_hollow_fix = 0, 0 : (g_both_leads = false, 0));
            OrigGuard o;
            o.scope(w, 0x1000, 1);
            const auto x = twice(o, rec, 5), y = twice(o, good, 6), z = twice(o, rec, 7), z2 = twice(o, rec, 8);
            check(at + (off ? "hollow_fix=0" : "both_leads=0") + ": never rebuilt; the old one-time restore after a good one",
                  !both_leads(w, rec) && own_from_both(w, rec).empty() && x.second == OrigGuard::Skip &&
                  y.second == OrigGuard::Remember && z.second == OrigGuard::Restore && z2.second == OrigGuard::Skip);
            g_both_leads = true;
            g_hollow_fix = 1;
        }
    }
    // with a chosen look known: its non-garment pieces leave the record too
    const auto rec = mixture(w, 6);
    const List lookList{{0xe722b0a5, base}, {0x3e070a78, base}, {0x18cd978d, 0x22}};
    const auto with = own_from_both(w, plus(rec, {{0x3e070a78, base}, {0x18cd978d, 0x22}}), &lookList);
    check(who + "the chosen look's own pieces leave the record, its garments stay",
          own(w, inspect(with)) && !contains(with, 0x3e070a78) && contains(with, 0x18cd978d) == is_wearable(0x18cd978d));
    // what is no such damage: a read during a switch has a head or a body of one of them
    bool clean = true;
    for (const uint32_t sl : {face, head, upper, lower})
        for (const uint32_t p : {w, other}) clean = clean && !both_leads(w, plus(rec, {stock_item(p, sl)}));
    check(who + "a list with eyes, head, torso or legs of either lead (a read during a switch): not touched", clean);
    clean = true;
    for (const uint32_t sl : {face, head, upper, lower})
        if (const auto p = baked_piece(sl)) clean = clean && !both_leads(w, plus(rec, {{p, base}}));
    check(who + "a head or body only the people list knows: not touched", clean);
    check(who + "one lead's pieces only, an empty piece, a child's, under 8, somebody else: not touched",
          !both_leads(w, without_anatomy(mine)) && !both_leads(w, without_anatomy(theirs)) && !both_leads(w, plus(rec, {{0, 0}})) &&
          !both_leads(w, plus(rec, {{zt::CHILD_ITEMS[0], base}})) && !both_leads(w, List(rec.begin(), rec.begin() + 7)) &&
          !both_leads(0x12345678, rec));
    // a stripped list whose garments are fine stays with the old rules
    const auto rowN = minus(mission_row(w), {shape_piece(w)});
    const auto says = [&](uint32_t id, const List& v, const char* text, const List* look = nullptr) {
        const auto no = hollow_no(id, v, look);
        const bool ok = no && std::string(no) == text && !hollow(id, v, look);
        if (!ok) printf("  wanted '%s', got '%s'\n", text, no ? no : "(hollow)");
        return ok;
    };
    const List headless{{0x18cd978d, base}};
    List worn = rowN;
    worn.push_back({0x3e070a78, base});
    const List chosen{{baked_piece(head), base}, {0x18cd978d, base}};
    bool told = !hollow_no(w, rowN) && hollow(w, rowN);
    told &= says(0x12345678, rowN, "not Lucia or Jason");
    told &= says(w, List(rowN.begin(), rowN.begin() + 7), "too few or too many pieces");
    told &= says(w, List(256, rowN[0]), "too few or too many pieces");
    told &= says(w, plus(rowN, {{0, 0}}), "an empty piece");
    told &= says(w, plus(rowN, {{zt::CHILD_ITEMS[0], base}}), "a child's piece");
    told &= says(w, plus(rowN, {{baked_piece(head), base}}), "a head, torso or legs of the people list");
    told &= says(w, rec, "pieces of both leads");
    told &= says(w, plus(rowN, {stock_item(w, head)}), "a head, torso or legs");
    told &= says(w, plus(rowN, {{stock_item(w, face).h, 0x12345678}}), "somebody else's eyes");
    told &= says(w, List(12, {0x18cd978d, base}), "fewer than two own pieces");
    told &= says(w, rowN, "the chosen look has no known head", &headless);
    check(who + "hollow_no() names every reason", told);
}

int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    for (const auto& d : donor) assert(!place(d.h) || essential(place(d.h)));
    assert(place(donor[0].h) == head && place(donor[1].h) == upper && place(donor[2].h) == lower);
    // the real #54 row
    List row54;
    for (const auto& i : want54)
        if (std::find(dropped54.begin(), dropped54.end(), i.h) == dropped54.end()) row54.push_back(i);
    List look54;
    for (const auto& i : want54)
        if (!identity_piece(lucia, i.h) && !contains(parts(L), i.h) && !is_wearable(i.h)) look54.push_back(i);
    check("#54 09:30:27 Lucia: the 35-piece row: stripped=0, hollow=1, 14 own pieces",
          row54.size() == 35 && !stripped(L, row54) && hollow(L, row54) && own_marks(lucia, row54) == 14);
    const auto st = fill(L, row54, nullptr, true, clothing);
    check("#54 Lucia (b): stock fill = the 35 pieces untouched + her stock face, head, legs, torso",
          st.size() == 39 && prefix(row54, st) && tail(st, 35) == stock_anatomy(L) && own(L, inspect(st)));
    const auto lf = fill(L, row54, &look54, true, clothing);
    const auto g = inspect(lf);
    check("#54 Lucia (b): with the chosen look (29 pieces): the nine dropped pieces come back, nothing else changes",
          look54.size() == 29 && hollow(L, row54, &look54) && lf.size() == 44 && prefix(row54, lf) &&
          g.h.h == 0xde78ce50 && g.u.h == 0x4a597a36 && g.l.h == 0xab917c53 && !hollow(L, lf, &look54));
    const auto lf0 = fill(L, row54, &look54, false, clothing);
    const auto g0 = inspect(lf0);
    check("#54 Lucia (b): the look without body meshes: its head, her own torso and legs",
          prefix(row54, lf0) && g0.h.h == 0xde78ce50 && g0.u.h == 0x492eee75 && g0.l.h == 0x07d27af3);
    check("#54 Lucia (c): the whole look worn as chosen is never hollow", !hollow(L, want54, &look54) && !hollow(L, want54));
    for (int level : {1, 0}) {
        g_hollow_fix = level;
        level_name = "level " + std::to_string(level) + " ";
        check("#54 Lucia: bodyless(the 35-piece row)", bodyless(L, row54, &look54) == (level > 0));
    }
    level_name.clear();
    g_hollow_fix = 1;
    for (const uint32_t w : {L, J}) {
        const char* n = w == L ? "Lucia" : "Jason";
        const auto row = mission_row(w);
        const auto rowN = minus(row, {shape_piece(w)});
        detection(w, row, rowN, n);
        completion(w, rowN, n);
        // the record: the #54 shape (Lucia: the real 35 pieces; Jason: his equivalent), the whole look's record (Lucia: the
        // real 44 pieces; Jason: the donor's head, torso and legs on his outfit), a stripped record (the old rule's case)
        record(w, w == L ? row54 : rowN, w == L ? want54 : plus(rowN, donor), row, w == L ? look54 : donor, n);
        both(w, n);
    }
    {   // finding 4 for Jason with a look that also holds non-anatomy pieces (the shared ones of the #54 look): dropped
        List extra;
        for (const auto& i : look54)
            if (!essential(place(i.h)) && !is_wearable(i.h) && !identity_piece(jason, i.h) &&
                !identity_piece(lucia, i.h) && !essential(appearance_slots::baked_slot(i.h)) && extra.size() < 4)
                extra.push_back(i);
        const auto rowJ = minus(mission_row(J), {shape_piece(J)});
        const auto lookJ = plus(donor, extra);
        const auto out = own_anatomy(J, plus(rowJ, lookJ), &lookJ);
        List keptJ;
        for (const auto& i : rowJ)
            if (!essential(place(i.h)) && !essential(appearance_slots::baked_slot(i.h))) keptJ.push_back(i);
        bool ok = !extra.empty() && !out.empty() && own(J, inspect(out)) && prefix(keptJ, out);
        for (const auto& x : extra)
            ok = ok && !contains(out, x.h) &&
                 (!place(x.h) || std::any_of(out.begin(), out.end(), [&](Item o) { return place(o.h) == place(x.h); }));
        check("Jason: (a) own_anatomy with a look holding " + std::to_string(extra.size()) +
                  " shared non-anatomy pieces: those dropped, each place still held, his own body",
              ok && extra.size() > 0 && orig_rebuilt(J, {}, plus(rowJ, lookJ), &lookJ) == out);
    }
    printf("%d/%d hollow body checks passed\n", total - fails, total);
    return fails != 0;
}
"""

fixture = (root / 'tests/story_visibility.cpp').read_text().split('int main()')[0]
assert 'e.stripped_on=story_body::stripped(who,v) ? 123 : 0;' in fixture
# the production gate (dressgate.inc gt_note_game): a hollow incoming outfit counts as stripped at level 1
fixture = fixture.replace('void gt_note_game(uint32_t who, List v, bool) {',
                          'const std::vector<Item>* story_look(uint32_t who);\n'
                          'void gt_note_game(uint32_t who, List v, bool) {')
fixture = fixture.replace('e.stripped_on=story_body::stripped(who,v) ? 123 : 0;',
                          'e.stripped_on=story_body::bodyless(who,v,story_look(who)) ? 123 : 0;')

played = fixture + want54 + dropped + r"""
int main()
{
    using namespace story_body;
    setvbuf(stdout, nullptr, _IONBF, 0);
    int total = 0, fails = 0;
    const List mission{{0x18cd978d, base}, {0xdc09f658, 0x1e2f0834}};
    const List donor{{0xda41b1ae, base}, {0x806b7d17, base}, {0x2d338191, base}};
    const auto garments = [](const List& v) {
        List o;
        for (const auto& i : v) if (is_wearable(i.h) || i.h == 0x18cd978d || i.h == 0xdc09f658) o.push_back(i);
        return o;
    };
    for (const int level : {1, 0}) {
        g_hollow_fix = level;
        for (const uint32_t w : {PERSCHAR_LUCIA, PERSCHAR_JASON}) {
            const bool lucia_ = w == PERSCHAR_LUCIA;
            const auto clean = story_restore(w, mission, {});
            auto bare = clean;
            std::erase_if(bare, [](Item i) { return essential(place(i.h)); });
            auto hol = bare;
            std::erase_if(hol, [&](Item i) { return i.h == (lucia_ ? 0x9d40f390u : 0x8595c4c1u); });
            assert(stripped(w, bare) && !stripped(w, hol) && hollow(w, hol) && garments(hol) == mission);
            int before = 0;
            const auto check = [&](const char* what, bool ok) {
                ++total;
                fails += !ok;
                printf("%s level %d %s: %s (writes=%d own=%d garments=%d look=%d)\n", ok ? "PASS" : "FAIL", level,
                       lucia_ ? "Lucia" : "Jason", what, writes - before, own(w, inspect(worn)),
                       garments(worn) == garments(hol), cc_look_now() != -1);
            };
            const auto reset = [&] {
                g_story_fix = {};
                g_gt_game.clear();
                ++g_load_over_gen;
                g_who_played = g_cc_who = w;
                model = lucia_ ? g_lucia_model : CC_DOLL_JASON;
                g_cfg.enabled = false;
                g_ol = {};
                g_src_items.clear();
                app.clear();
                alpha = 255, visible = 1, cut = false, refused = lost = waiting = false;
                worn = clean;
                advance(20);  // settled on the own body
                before = writes;
            };
            const auto dress = [&](const List& r) {
                worn = r;
                gt_note_game(w, r, true);
                ++g_story_dresses;
            };
            const auto choose = [&](const List& look) {
                if (lucia_) g_cfg.enabled = true, g_src_items = look;
                else g_ol.who = w, g_ol.st = OlState::On, g_ol.items = look;
            };
            const auto whole = [&] { return own(w, inspect(worn)) && garments(worn) == garments(hol); };
            reset();
            dress(hol);
            advance(60);
            check("P1 #54-shape mission outfit (stripped=0), no look, outside a cut: own body, garments kept",
                  whole() && writes - before == 1);
            reset();
            choose(donor);
            dress(hol);
            advance(60);
            check("P2 the same with a look chosen: own body for the mission outfit, the look stays chosen",
                  whole() && writes - before == 1 && cc_look_now() != -1);
            reset();
            cut = true;
            dress(hol);
            advance(60);
            const bool quiet = writes == before && worn == hol;
            cut = false;
            advance(60);
            check("P3 stripped during a cut: no write in the cut (the played repair stays out of cuts), whole right after",
                  quiet && whole() && writes - before == 1);
            reset();
            dress(bare);
            advance(60);
            check("P4 the old shape (stock remnants, stripped=1): own body, garments kept", whole() && writes - before == 1);
            if (lucia_) {
                // the #54 rows themselves: 09:30:28 (the look chosen) and the same without a look
                List row54;
                for (const auto& i : want54)
                    if (std::find(dropped54.begin(), dropped54.end(), i.h) == dropped54.end()) row54.push_back(i);
                List look54;
                for (const auto& i : want54)
                    if (!identity_piece(lucia, i.h) && !is_wearable(i.h)) look54.push_back(i);
                const auto real = [&](bool chosen) {
                    reset();
                    if (chosen) choose(look54);
                    dress(row54);
                    advance(60);
                    bool kept = true;
                    for (const auto& i : row54) if (is_wearable(i.h)) kept = kept && contains(worn, i.h) &&
                        std::find(worn.begin(), worn.end(), i) != worn.end();
                    return own(w, inspect(worn)) && kept && writes - before == 1;
                };
                check("P5 #54 09:30:28 replay, the look chosen: own body, every garment kept", real(true));
                check("P6 #54 row, no look chosen: own body, every garment kept", real(false));
            }
        }
    }
    printf("%d/%d played body checks passed\n", total - fails, total);
    return fails != 0;
}
"""


def run(name, program):
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / name
        subprocess.run(['clang++', '-std=c++20', '-O1', '-fsanitize=address,undefined', '-I', src,
                        '-x', 'c++', '-', '-o', exe], input=program, cwd=tmp, text=True, check=True)
        result = subprocess.run([exe], cwd=tmp, text=True, stdout=subprocess.PIPE)
        print(result.stdout, end='')
        result.check_returncode()
        return result.stdout


if __name__ == '__main__':
    out = run('hollow_pure', pure)
    assert 'FAIL' not in out and ' hollow body checks passed' in out
    out = run('hollow_played', played)
    assert 'FAIL' not in out and ' played body checks passed' in out
    print('PASS hollow_body')
