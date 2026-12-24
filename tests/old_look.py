"""A character of an older LinkoArts server made a text of today (old_look.inc), on the real code. MSVC."""
import subprocess, sys, tempfile
from pathlib import Path
src = Path(__file__).resolve().parent.parent / 'source/src'
real = (src / 'old_look.inc').read_text(encoding='utf-8')
host = r'''#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "core/document.hpp"
struct Item { uint32_t h, v; };
constexpr float CC_MIN_SIZE = 0.942f, CC_MAX_SIZE = 1.25f, CC_MIN_CTL = -0.5f, CC_MAX_CTL = 1.5f;
''' + real + r'''
int catalogue(uint32_t h) { return h == 0xad9d1171u ? 13 : h == 0x99f3dad5u ? 31 : h == 0xaf0fc2f3u || h == 0xaf0fc2f4u ? 38 : -1; }
int named(uint32_t h) { return h == 0x11111111u ? 10 : h == 0x44444444u ? 32 : h == 0x66666666u ? 36 : h == 0x77777777u ? 30 : -1; }
int placed(uint32_t h) { return h == 0x22222222u ? 15 : h == 0x33333333u ? 35 : -1; }
bool offered(uint32_t id) { return id == 0x4748bbcu || id == 0x9afd383u; }
bool heros(uint32_t h) { return h == 0x144e6ee3u || h == 0x22222222u || h == 0x99f3dad5u; }
std::string made(const old_look::Given& g) { return old_look::compose(g, named, catalogue, placed, offered, heros); }
bool has(const std::string& t, const char* line) { return ("\n" + t).find("\n" + std::string(line) + "\n") != std::string::npos; }
bool reads(const std::string& t) { modmee::Document d; return d.parse(t, 43); }
int main() {
    Item i{};
    assert(old_look::piece("84AD9A62C3A087DC", i) && i.h == 0xc3a087dcu && i.v == 0x84ad9a62u);
    assert(!old_look::piece("84AD9A62", i) && !old_look::piece("84AD9A6200000000", i) && !old_look::piece("84AD9A62C3A087DZ", i));
    // No text kept: the person, the pieces by their kinds, the body.
    old_look::Given g;
    g.person = "cs_mandy";
    g.worn = {{0xad9d1171u, 0x44e21c90u}, {0x55555555u, 1}, {0x11111111u, 2}, {0x22222222u, 3}, {0x33333333u, 4}, {0x44444444u, 5},
              {0xaf0fc2f3u, 6}, {0xaf0fc2f4u, 7}, {0xaf0fc2f3u, 6}};
    g.body = "-14|1c90897:0,4748bbc:750,9afd383:9000";
    std::string t = made(g);
    assert(t.rfind("look cs_mandy\n", 0) == 0 && has(t, "size 0.9860") && has(t, "c 04748bbc 0.7500") && has(t, "c 09afd383 1.5000"));
    assert(t.find("01c90897") == t.npos);  // no slider of the editor's: the game moves it itself
    assert(has(t, "wear 13 ad9d1171:44e21c90") && has(t, "wear 10 11111111:00000002") && has(t, "wear 15 22222222:00000003"));
    assert(has(t, "wear 32 44444444:00000005") && has(t, "wear 38 af0fc2f3:00000006 af0fc2f4:00000007"));
    assert(t.find("33333333") == t.npos && t.find("55555555") == t.npos);  // brows by their place alone, and a piece of no kind
    assert(reads(t));
    // Read before the base was on: the hero's body, clothes and makeup stay with the hero, what was picked is taken,
    // named by the catalogue or not.
    for (const Item& i : {Item{0x144e6ee3u, 0x44e21c90u}, Item{0x66666666u, 8}, Item{0x77777777u, 9}, Item{0x99f3dad5u, 10}}) g.worn.push_back(i);
    t = made(g);
    assert(has(t, "wear 13 ad9d1171:44e21c90") && has(t, "wear 38 af0fc2f3:00000006 af0fc2f4:00000007"));
    assert(has(t, "wear 10 11111111:00000002") && has(t, "wear 32 44444444:00000005") && has(t, "wear 30 77777777:00000009") && has(t, "wear 31 99f3dad5:0000000a"));
    assert(t.find("22222222") == t.npos && t.find("66666666") == t.npos && t.find("144e6ee3") == t.npos);
    // The profile of this PC, when it is of the same character: its face and colours, not its clothes or sliders.
    old_look::Given p = g;
    p.body = "-14|1c90897:0,4748bbc:750,9afd383:300,7608fb2:-200,83e8443:0";
    const std::string mine = "# Modmee profile 2\nfull_look 95460bfdb3907738\nhead 144e6ee3\nsize 0.9860\nwet 55\nhaircol 0 1 34 0 0 1 306 100 19 0\r\n"
        "c 04748bbc 0.7500\nc 07608fb2 -0.2000\nc 09afd383 0.3000\nc 0b8484e2 0.4000\nface head_w -0.03000\nwear 0\nwear 13 ad9d1171:44e21c90 01020304:44e21c90\nwear 4 ad9d1172:44e21c90\nwear 31 af0fc2f3:44e21c90\nwear 36 0df15204:44e21c90\nwear 38 af0fc2f4:44e21c90\nwearwas 0 61ad21ef:44e21c90\n";
    p.own = old_look::own_lines(p, mine);
    assert(p.own == "wet 55\nhaircol 0 1 34 0 0 1 306 100 19 0\nface head_w -0.03000\n"
        "wear 13 ad9d1171:44e21c90 01020304:44e21c90\nwear 4 ad9d1172:44e21c90\nwear 31 af0fc2f3:44e21c90\nwear 36 0df15204:44e21c90\nwear 38 af0fc2f4:44e21c90\n");
    t = made(p);
    // What was picked where the server had only the hero's own; a kind it had nothing of stays bare.
    assert(has(t, "wear 36 0df15204:44e21c90") && has(t, "wear 31 af0fc2f3:44e21c90") && t.find("wear 4 ") == t.npos && t.find("99f3dad5") == t.npos);
    assert(has(t, "face head_w -0.03000") && has(t, "wear 13 ad9d1171:44e21c90") && t.find("01020304") == t.npos && t.find("full_look") == t.npos && reads(t));
    const auto other = [&](const char* was, const char* is) {
        std::string s = mine;
        s.replace(s.find(was), strlen(was), is);
        return old_look::own_lines(p, s);
    };
    assert(other("0.7500", "0.7000").empty() && other("0.9860", "1.0000").empty());  // another body
    assert(other("ad9d1171:44e21c90 01020304:44e21c90", "ad9d1172:44e21c90 01020304:44e21c90").empty());  // other clothes
    assert(other("c 07608fb2 -0.2000\n", "").empty());                                  // too little to tell by
    assert(old_look::own_lines(p, "").empty());
    // With the text of that time: the base in place of nobody, its lines as they were, and what it did not say.
    g.text = "# Modmee character creator: what you chose on F5.\r\nlook \r\nsize 1.0200\r\nskin 7\nc 04748bbc 0.2500\nface fb_nose 0.01000\nwear 13\n"
             "wearwas 13 ad9d1171:44e21c90\nxwear 0 01020304:44e21c90\n";
    t = made(g);
    assert(t.rfind("look cs_mandy\n", 0) == 0 && t.find("look ", 3) == t.npos && has(t, "size 1.0200") && t.find("size 0.98") == t.npos);
    assert(has(t, "skin 7") && has(t, "c 04748bbc 0.2500") && t.find("c 09afd383") == t.npos && has(t, "face fb_nose 0.01000"));
    assert(has(t, "wear 13") && t.find("\nwear 13 ") == t.npos);  // taken off in the editor: not put back from the pieces
    assert(has(t, "wearwas 13 ad9d1171:44e21c90") && has(t, "xwear 0 01020304:44e21c90") && has(t, "wear 38 af0fc2f3:00000006 af0fc2f4:00000007"));
    assert(reads(t));
    // A person picked in the editor is the person; a hero, or one it did not know, is the base.
    g.text = "look cs_kat\nheadfrom cs_alex\nsize 0.0000\n";
    t = made(g);
    assert(t.rfind("look cs_kat\n", 0) == 0 && has(t, "headfrom cs_alex") && t.find("cs_mandy") == t.npos);
    for (const char* who : {"look\n", "look ?\n", "look player_story000_00\n"}) {
        g.text = who;
        assert(made(g).rfind("look cs_mandy\n", 0) == 0);
    }
    g = {}, g.person = "cs_artim", g.body = "-|";
    assert(made(g) == "look cs_artim\nsize 0.0000\n" && reads(made(g)));
    puts("PASS a character of an older server is made whole: the person, the picked and the bought, the body");
}
'''
vc = r'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
with tempfile.TemporaryDirectory() as tmp:
    (Path(tmp) / 'old.cpp').write_text(host, encoding='utf-8')
    (Path(tmp) / 'old.bat').write_text(f'@call "{vc}" >nul 2>nul\n@cl /nologo /std:c++20 /EHsc /utf-8 /D_CRT_SECURE_NO_WARNINGS /I"{src}" old.cpp /Fe:old.exe && .\\old.exe\n')
    sys.exit(subprocess.run(['cmd', '/c', r'.\old.bat'], cwd=tmp).returncode)
