// cl /nologo /std:c++20 /W4 /EHsc /utf-8 /Isource\src tests\other_person.cpp /Fe:other_person.exe && other_person.exe
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>
#include "zrox_tables.hpp"
constexpr uint32_t PERSCHAR_LUCIA = 0xd058819f, PERSCHAR_JASON = 0x072b3ff4;
struct Item { uint32_t h = 0, v = 0; bool operator==(const Item&) const = default; };
using List = std::vector<Item>;
template<size_t N> bool in(const uint32_t (&a)[N], uint32_t h) { return std::binary_search(a, a+N, h); }
bool is_wearable(uint32_t h) { return in(zt::WARDROBE, h) || in(zt::CLOTHING, h); }
bool contains(const List& v, uint32_t h) { return std::any_of(v.begin(), v.end(), [=](Item i){ return i.h == h; }); }
uint32_t wd_slot(uint32_t) { return 0; }
#include "story_body.inc"
static int bad = 0;
static void ok(bool good, const char* what)
{
    if (!good) ++bad, printf("FAILED: %s\n", what);
}
template<size_t N> static List whole(const story_body::Part (&parts)[N])
{
    List out;
    for (const auto& p : parts) out.push_back({p.h, p.variant});
    return out;
}
int main()
{
    using namespace story_body;
    // What Jason wore as a newcomer's editor opened: a man of the world put on him by the online mod.
    const List man{
        {0x08444f3e, 0x44e21c90}, {0x2199dbd1, 0x44e21c90}, {0x2a354438, 0x44e21c90}, {0x2bf65238, 0x44e21c90},
        {0x31d42910, 0x44e21c90}, {0x4a5de794, 0x44e21c90}, {0x4c6328d1, 0x44e21c90}, {0x5a5dabec, 0xf9c6ddd4},
        {0x5aa59e75, 0x44e21c90}, {0x6e642a0a, 0x44e21c90}, {0x72c83830, 0x44e21c90}, {0x77b2ae74, 0x44e21c90},
        {0x9bb292b4, 0x44e21c90}, {0x9c8fc481, 0xcef342b1}, {0xa1cb9e68, 0x44e21c90}, {0xa40e9906, 0x44e21c90},
        {0xaa5069a9, 0x44e21c90}, {0xac0cf1b6, 0x44e21c90}, {0xbf43d9dd, 0x44e21c90}, {0xdb9fed5f, 0x44e21c90},
        {0xf5c74a48, 0x44e21c90}, {0xf63c6e35, 0x44e21c90}};
    ok(inspect(man).mixed(PERSCHAR_JASON), "his lash colour is one Lucia has too");
    ok(other_person(PERSCHAR_JASON, man), "a man of the world on Jason is a person, not a switch half done");
    ok(!inspect(whole(jason)).mixed(PERSCHAR_JASON) && !other_person(PERSCHAR_JASON, whole(jason)), "Jason himself");
    ok(!other_person(PERSCHAR_LUCIA, whole(lucia)), "Lucia herself");
    ok(!other_person(PERSCHAR_JASON, whole(lucia)), "Lucia's body under Jason's name: the switch is not over");
    List half = whole(jason);
    half.push_back({0x72c83830, base});
    ok(inspect(half).mixed(PERSCHAR_JASON) && !other_person(PERSCHAR_JASON, half), "his own body with a piece of hers");
    List both = man;
    both.push_back({0x492eee75, base});
    ok(!other_person(PERSCHAR_JASON, both), "her torso among a man's pieces");
    List bare = man;
    std::erase_if(bare, [](Item i) { return place(i.h) == lower; });
    ok(!other_person(PERSCHAR_JASON, bare), "a body still without legs");
    puts(bad ? "bad" : "ok");
    return bad;
}
