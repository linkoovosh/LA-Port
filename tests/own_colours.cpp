// LinkoArts (fork): the dye of worn pieces and the iris in the look's text (source/src/own_colours.inc). GPL-3.0-or-later.
//   cl /nologo /std:c++20 /W4 /EHsc /utf-8 /Isource\src tests\own_colours.cpp /Fe:own_colours.exe && own_colours.exe
#define _CRT_SECURE_NO_WARNINGS
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "core/document.hpp"
#include "core/wardrobe.hpp"
#include "core/straight.hpp"

static double g_now = 100;
#include "own_colours.inc"
static std::map<uint32_t, int> g_iris;
int ownlook::iris_of(uint32_t who) { const auto it = g_iris.find(who); return it == g_iris.end() ? -1 : it->second; }
void ownlook::iris_put(uint32_t who, int rgb) { g_iris[who] = rgb; }

static int g_checked = 0, g_failed = 0;
#define CHECK(x) (++g_checked, (x) ? (void)0 : (void)(++g_failed, printf("FAILED line %d: %s\n", __LINE__, #x)))
constexpr uint32_t HER = 1, HIM = 2;

static modmee::Document text_of(uint32_t who, bool slot, bool& ok)
{
    FILE* f = tmpfile();
    fprintf(f, "%s\nsize 0.9500\n", modmee::Document::header);
    ownlook::write(f, who, slot);
    fprintf(f, "%s\n", modmee::Document::trailer);
    rewind(f);
    modmee::Document d;
    ok = d.read(f, 43);  // (closes it)
    return d;
}
static int read_as(const modmee::Document& d, uint32_t who, bool slot)  // how many of its lines were ours
{
    int ours = 0;
    ownlook::read_begin(who);
    for (const auto& row : d.lines) ours += ownlook::read_line(row.c_str(), who);
    ownlook::read_end(who, slot);
    return ours;
}

// What is picked is seen: a piece worn further out comes off, an open jacket stays, legs and chest do not touch each other.
static void layers()
{
    using modmee::wardrobe::covers;
    CHECK(covers(1, 0) && covers(3, 0) && covers(2, 1) && covers(3, 2));  // a shirt or a hoodie over the top picked
    CHECK(!covers(0, 1) && !covers(0, 3) && !covers(1, 1));               // the top under it stays
    CHECK(!covers(4, 0) && !covers(5, 0) && !covers(4, 3));               // a jacket, a vest: open
    CHECK(covers(0, 6) && covers(1, 6) && covers(10, 13) && covers(10, 14) && !covers(13, 10));
    CHECK(!covers(10, 6) && !covers(3, 13) && !covers(8, 13) && !covers(15, 0));  // legs, chest; a dress is left alone
}
// The game dresses its character again by itself, in what it had: no choice. Other clothes are one.
static void other_outfit()
{
    struct Piece { uint32_t h, v; };
    using Outfit = std::vector<Piece>;
    const auto kind = [](uint32_t h) { return h >= 900 ? -1 : static_cast<int>(h / 10); };  // 0..30 clothes, 31 and up hair and the rest
    const auto other = [&](const Outfit& a, const Outfit& b) { return modmee::wardrobe::other_clothes(a, b, kind); };
    const Outfit was{{5, 1}, {105, 1}, {315, 1}, {950, 1}};
    CHECK(!other(was, was) && !other(was, {{950, 2}, {315, 1}, {105, 1}, {5, 1}}));  // the same; another order, a body part
    CHECK(!other(was, {{5, 1}, {105, 1}, {319, 1}}));                                // the barber
    CHECK(other(was, {{6, 1}, {105, 1}, {315, 1}}));                                  // another top
    CHECK(other(was, {{5, 2}, {105, 1}, {315, 1}}));                                  // the same one in another colour
    CHECK(other(was, {{5, 1}, {315, 1}}) && other(was, {{5, 1}, {105, 1}, {155, 1}, {315, 1}}));  // one less, one more
    CHECK(!other({}, was) && !other(was, {}));                                        // nothing to compare with
}
// The head looks ahead whatever the neck does, whichever of the bone's axes points forward.
static void straight_head()
{
    using namespace modmee::straight;
    const auto spin = [](const Vec& n, float deg) { const float a = deg / 114.591559f, s = std::sin(a); return Quat{n[0] * s, n[1] * s, n[2] * s, std::cos(a)}; };
    const Quat bones[] = {{0, 0, 0, 1}, mul(spin({0, 1, 0}, 90), spin({1, 0, 0}, 90)), spin({0, 1, 0}, -90)};
    for (const Quat& bone : bones)
        for (const float body : {0.f, 130.f, -75.f}) {
            const float facing = (body + 90) / 57.2957795f;                                       // (a body turned by nothing looks along y)
            const Quat neck = mul(spin({0, 0, 1}, body + 12), spin({1, 0, 0}, 9));
            const Quat now = mul(mul(mul(spin({0, 0, 1}, body + 35), spin({1, 0, 0}, -20)), spin({0, 1, 0}, 8)), bone);  // away and down
            const Head h = read(now, facing);
            CHECK(h.ok && std::fabs(h.yaw - 35) < 1 && std::fabs(h.pitch + 20) < 2 && std::fabs(h.roll) > 4);
            Quat local;
            CHECK(ahead(neck, h, facing, 0, local));
            const Head fixed = read(mul(neck, local), facing);
            CHECK(fixed.ok && std::fabs(fixed.yaw) < 0.1f && std::fabs(fixed.pitch) < 0.1f && std::fabs(fixed.roll) < 0.1f);
            CHECK(ahead(neck, h, facing, 6, local) && std::fabs(read(mul(neck, local), facing).pitch - 6) < 0.1f);
        }
    CHECK(!read({0, 0, 0, 0}, 0).ok);
}
int main()
{
    straight_head();
    layers();
    other_outfit();
    using namespace ownlook;
    bool ok = false;
    dye_put(HER, 0x7c8f0011, 0x5, 0xff8000), dye_put(HER, 0x11112222, 0x9, 0x000000), dye_put(HER, 0x7c8f0011, 0x5, 0x123456);
    g_iris[HER] = 0x00a0ff;
    CHECK(dyes(HER).size() == 2 && dyes(HER)[0].rgb == 0x123456 && g_hurry > g_now);
    const auto saved = dyes(HER);
    const auto look = text_of(HER, true, ok);
    CHECK(ok);
    // onto another character, over what was there
    dye_put(HIM, 1, 1, 1), g_iris[HIM] = 5;
    CHECK(read_as(look, HIM, true) == 3);
    CHECK(dyes(HIM) == saved && iris_of(HIM) == 0x00a0ff);
    // a look without colours of its own takes them off
    dyes(HER).clear(), g_iris[HER] = -1;
    const auto plain = text_of(HER, true, ok);
    CHECK(ok && read_as(plain, HIM, true) == 0 && dyes(HIM).empty() && iris_of(HIM) == -1);
    // the character's own file: one from before the fork says nothing of the iris, a newer one says "none"
    g_iris[HIM] = 7;
    CHECK(read_as(plain, HIM, false) == 0 && iris_of(HIM) == 7);
    const auto own = text_of(HER, false, ok);
    CHECK(ok && read_as(own, HIM, false) == 1 && iris_of(HIM) == -1);
    // broken lines give nothing, and are nobody else's
    read_begin(HER);
    CHECK(read_line("dye 7c8f0011 00000005", HER) && read_line("dye zz 1 2", HER) && read_line("dye 00000000 00000005 ffffff", HER) &&
          read_line("dye 7c8f0011 00000005 ffffff more", HER) && dyes(HER).empty());
    CHECK(!read_line("wear 0 7c8f0011:00000000", HER) && !read_line("dyed 1 1 1", HER));
    // never more than fits: the newest stay
    for (uint32_t i = 1; i <= MOST + 3; ++i) dye_put(HER, i, 0, static_cast<int>(i));
    CHECK(dyes(HER).size() == MOST && dyes(HER).front().item == 4 && dyes(HER).back().item == MOST + 3);
    dye_put(HER, 4, 0, -1);
    CHECK(dyes(HER).size() == MOST - 1 && dyes(HER).front().item == 5);
    printf("own_colours: %d checks, %d failed\n", g_checked, g_failed);
    return g_failed != 0;
}
