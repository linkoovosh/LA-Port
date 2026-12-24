// LinkoArts (fork): core/editor_link.hpp without the game.
//   cl /nologo /std:c++20 /EHsc /utf-8 /I source\src tests\editor_link.cpp /Fe:editor_link.exe && editor_link.exe
#include "core/editor_link.hpp"

#include <thread>

using namespace modmee::link;

static int g_failed = 0, g_checked = 0;
// (the line only: MSVC cannot put a raw string into quotes again)
#define CHECK(x) (++g_checked, (x) ? void() : (++g_failed, void(printf("line %d\n", __LINE__))))

static bool reads(const char* t, Json& j) { return j = Json{}, Reader(t, strlen(t)).read(j); }
static int32_t push(Desk& d, const std::string& t) { return d.push(t.data(), static_cast<uint32_t>(t.size())); }
static std::string answer(Desk& d, int32_t t, int32_t* state = nullptr)
{
    char b[4096];
    uint32_t n = 0;
    const int32_t s = d.poll(t, b, sizeof b, &n);
    if (state) *state = s;
    return s == 1 ? std::string(b, n) : std::string();
}

static void picture()
{
    // The camera stands 2 m in front of the character (who looks to +x) and sees the head above the middle.
    View v;
    v.target[2] = 1, v.dist = 2;
    double x = 0, y = 0;
    const float middle[3] = {0, 0, 1}, head[3] = {0, 0, 1.4f}, hand[3] = {0, 0.4f, 1}, behind[3] = {5, 0, 1};
    CHECK(on_picture(v, 16.f / 9, middle, x, y) && std::fabs(x - 0.5) < 1e-6 && std::fabs(y - 0.5) < 1e-6);
    CHECK(on_picture(v, 16.f / 9, head, x, y) && std::fabs(x - 0.5) < 1e-6 && y > 0.1 && y < 0.2);
    CHECK(on_picture(v, 16.f / 9, hand, x, y) && x > 0.6 && std::fabs(y - 0.5) < 1e-6);  // +y is to the right of one who looks along -x
    CHECK(!on_picture(v, 16.f / 9, behind, x, y));
    // The window takes the left 0.42 of the picture: the character stands in the middle of what is left.
    const float clear[4] = {0.42f, 0, 1, 1}, aspect = 16.f / 9;
    v.side = -std::tan(v.fov * 0.5f * 0.01745329f) * free_ratio(clear, aspect);
    CHECK(on_picture(v, aspect, middle, x, y) && std::fabs(x - 0.71) < 1e-3);
}

static void json()
{
    Json j;
    CHECK(reads(R"( {"op":"try","id":"p:7c8f0011","n":-1.5e1,"on":true,"off":false,"x":null,"a":["b","c",3],"o":{"net":true}} )", j));
    CHECK(j.str("op") == "try" && j.num("n") == -15 && j.yes("on") && !j.yes("off", true));
    CHECK(j.list("a") == (std::vector<std::string>{"b", "c"}));
    CHECK(j.get("o") && j.get("o")->yes("net") && !j.get("none"));
    CHECK(j.str("n", "z") == "z" && j.num("op", 7) == 7);
    CHECK(reads(R"({"q":"\u043a\u0435\u043f\u043a\u0430 \"x\" \\ \n \ud83d\ude00"})", j));
    CHECK(j.str("q") == "\xD0\xBA\xD0\xB5\xD0\xBF\xD0\xBA\xD0\xB0 \"x\" \\ \n \xF0\x9F\x98\x80");
    for (const char* bad : {"", "{", "{\"a\"}", "{\"a\":}", "{\"a\":1,}", "[1 2]", "{\"a\":1} x", "{\"a\":\"\\x\"}", "{\"a\":\"\\ud800\"}", "{\"a\":nan}", "{\"a\":1e999}", "tru"})
        CHECK(!reads(bad, j));
    std::string deep(200, '[');
    CHECK(!reads(deep.c_str(), j));
    const std::string odd = std::string("a\"b\\c\nd\x01") + "\xD0\xBA";
    CHECK(reads(("{\"t\":" + quote(odd) + "}").c_str(), j) && j.str("t") == odd);
    CHECK(Object().yes("ok", true).num("n", -3).real("v", 0.05).real("z", -0.00001).str("s", "x").raw("a", array({"1", "2"})).done() ==
          R"({"ok":true,"n":-3,"v":0.05,"z":0,"s":"x","a":[1,2]})");
    CHECK(Object().real("v", 100).done() == R"({"v":100})");
}

static void desk()
{
    Desk d;
    Request r;
    CHECK(push(d, "") == -1 && push(d, "[]") == -1 && push(d, "{\"id\":1}") == -1);
    const int32_t a = push(d, R"({"op":"open"})");
    int32_t s = 9;
    answer(d, a, &s);
    CHECK(a > 0 && s == 0);
    CHECK(d.take(r, 1) && r.ticket == a && r.op == "open");
    answer(d, a, &s);
    CHECK(s == 0);  // being carried out
    d.finish(a, fine());
    uint32_t n = 0;
    char small[4];
    CHECK(d.poll(a, small, sizeof small, &n) == -2 && n == 11);  // too small: the answer stays
    CHECK(answer(d, a) == "{\"ok\":true}");
    answer(d, a, &s);
    CHECK(s == -1);  // taken

    // only the last hover counts; a click after a hover takes its place, but never the other way round
    const int32_t t1 = push(d, R"({"op":"try","id":"p:1"})"), t2 = push(d, R"({"op":"try","id":"p:2"})"), k = push(d, R"({"op":"keep","id":"p:2"})");
    const int32_t t3 = push(d, R"({"op":"try","id":"p:3"})");
    CHECK(answer(d, t1).find("skipped") != std::string::npos && answer(d, t2).find("skipped") != std::string::npos);
    CHECK(d.take(r, 1) && r.ticket == k);
    CHECK(d.take(r, 1) && r.ticket == t3);
    CHECK(!d.take(r, 1));

    // a drag: the values between go, its end stays
    const int32_t s1 = push(d, R"({"op":"set","id":"s:a","v":1,"end":false})"), s2 = push(d, R"({"op":"set","id":"s:a","v":2,"end":true})");
    const int32_t s3 = push(d, R"({"op":"set","id":"s:a","v":3,"end":false})"), s4 = push(d, R"({"op":"set","id":"s:b","v":4,"end":false})");
    CHECK(answer(d, s1).find("skipped") != std::string::npos);
    CHECK(d.take(r, 1) && r.ticket == s2);
    CHECK(d.take(r, 1) && r.ticket == s3);
    CHECK(d.take(r, 1) && r.ticket == s4);

    // a look goes on for seconds, the camera is turned meanwhile: the long one is still under way, not unknown
    const int32_t slow = push(d, R"({"op":"keep","id":"m:cs_mia"})"), quick = push(d, R"({"op":"cam","turn":5})");
    CHECK(d.take(r, 1) && r.ticket == slow && d.take(r, 1) && r.ticket == quick);
    d.finish(quick, fine());
    answer(d, slow, &s);
    CHECK(s == 0);
    d.finish(slow, fail("seam"));
    CHECK(answer(d, slow) == fail("seam"));

    const int32_t w = push(d, R"({"op":"text"})");
    d.clear("closed");
    CHECK(answer(d, w) == fail("closed"));

    for (size_t i = 0; i < Desk::MOST_WAITING; ++i) CHECK(push(d, R"({"op":"undo"})") > 0);
    CHECK(push(d, R"({"op":"undo"})") == -3);
    d.clear("closed");

    d.finish(999, "x");
    d.take(r, 1 + Desk::KEEP + 1);
    answer(d, 999, &s);
    CHECK(s == -1);  // nobody came for it

    std::vector<std::thread> many;
    for (int i = 0; i < 4; ++i)
        many.emplace_back([&] { for (int c = 0; c < 200; ++c) { push(d, R"({"op":"undo"})"); Request q; if (d.take(q, 100)) d.finish(q.ticket, fine()); } });
    for (auto& th : many) th.join();
}

static void rules()
{
    Json j;
    reads(R"({"net":true,"own":false,"kinds":["hair","beard"],"people":["m:cs_mia"]})", j);
    const Rules r = Rules::from(&j);
    CHECK(r.net && !r.own && r.page("face") && r.kind("hair") && !r.kind("tops") && r.person("m:cs_mia") && !r.person("m:cs_zach"));
    const Rules all = Rules::from(nullptr);
    CHECK(!all.net && all.own && all.kind("tops") && all.person("m:cs_zach"));
}

static void sums()
{
    CHECK(slug("Hair colour") == "hair_colour" && slug("Tops") == "tops");
    uint32_t h = 0;
    CHECK(id_hex("p:", 0x7c8f0011) == "p:7c8f0011" && hex_of("p:7c8f0011", "p:", h) && h == 0x7c8f0011);
    CHECK(!hex_of("p:7c8f001", "p:", h) && !hex_of("g:7c8f0011", "p:", h) && !hex_of("p:7c8f00zz", "p:", h));
    const float whole[4] = {0, 0, 1, 1}, right[4] = {0.5f, 0, 1, 1}, left[4] = {0, 0, 0.5f, 1}, none[4] = {0.5f, 0, 0.55f, 1};
    CHECK(free_ratio(whole, 16.f / 9) == 0 && std::fabs(free_ratio(right, 2.f) - 1.f) < 1e-5f && std::fabs(free_ratio(left, 2.f) + 1.f) < 1e-5f);
    CHECK(free_ratio(none, 2.f) == 0 && free_ratio(right, 0) == 0);
    CHECK(share(0, -0.12, 0.12) == 0.5f && share(9, 0, 1) == 1 && share(1, 1, 1) == 0);
    Lease l;
    CHECK(!l.lost(100, 10));
    l.renew(100);
    CHECK(!l.lost(110, 10) && l.lost(110.1, 10));
}

int main()
{
    json(), picture(), desk(), rules(), sums();
    printf("editor_link: %d checks, %d failed\n", g_checked, g_failed);
    return g_failed != 0;
}
