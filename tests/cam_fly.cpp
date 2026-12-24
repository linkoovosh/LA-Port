// cl /nologo /std:c++20 /W4 /EHsc /utf-8 /Isource\src tests\cam_fly.cpp /Fe:cam_fly.exe && cam_fly.exe
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "cam_fly.inc"
static int bad = 0;
static void ok(bool good, const char* what)
{
    if (!good) ++bad, printf("FAILED: %s\n", what);
}
static bool same(const CamAt& a, const CamAt& b)
{
    for (int i = 0; i < 6; ++i)
        if (std::fabs(a.v[i] - b.v[i]) > .001f && !(i == 3 && std::fabs(std::remainder(a.v[i] - b.v[i], 360.f)) < .001f)) return false;
    return true;
}
int main()
{
    const CamAt body{{10, 20, 1, 180, 6, 3.7f}}, face{{10, 20, 1.7f, 180, 2, 1.f}}, back{{10, 20, 1, 0, 6, 3.7f}};
    CamFly f;
    f.asked = true;
    ok(same(f.go(body, 0), body), "the first picture is where it belongs, nothing to come from");
    f.asked = true;
    CamAt was = f.go(face, 1);
    ok(same(was, body), "a new framing: it leaves from where it stood");
    float most = 0;
    for (double t = 1.016; t < 1.7; t += .016) {
        const CamAt at = f.go(face, t);
        ok(at.v[5] <= was.v[5] + .0001f && at.v[2] >= was.v[2] - .0001f, "straight to it, never back");
        most = std::max(most, was.v[5] - at.v[5]);
        was = at;
    }
    ok(most < .2f, "no jump between two pictures");
    ok(same(was, face), "it arrives");
    ok(same(f.go(body, 2), body), "not asked: the player's own zoom is followed at once");
    f.asked = true;
    f.go(face, 3);
    f.go(face, 3.284);
    const CamAt half = f.go(face, 3.3);
    f.asked = true;
    ok(same(f.go(body, 3.3), half), "another section on the way: on from there");
    ok(f.go(body, 3.316).v[2] > half.v[2] + .01f, "and at the speed it had, no stop between");
    ok(same(f.go(body, 4), body), "and it arrives there");
    CamAt near_{{10, 20, 1, 170, 6, 3.7f}}, over{{10, 20, 1, -170, 6, 3.7f}};
    f.go(near_, 5), f.asked = true, f.go(over, 5);
    ok(std::fabs(std::remainder(f.go(over, 5.3).v[3] - 180.f, 360.f)) < 1.f, "the short way round");
    f.go(body, 6), f.asked = true;
    CamAt away = body;
    away.v[0] += 50;
    ok(same(f.go(away, 6), away), "another place: at once");
    f.go(back, 7), f.stop(), f.asked = true;
    ok(same(f.go(body, 8), body), "opened again: at once");
    printf(bad ? "%d failed\n" : "ok\n", bad);
    return bad != 0;
}
