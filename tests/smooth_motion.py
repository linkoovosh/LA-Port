"""The view of F5 and its list move by time, not by pictures (smooth_motion).

The shipped camera callback and the shipped gliding of the list run on a simulated clock: an exact one, and Windows'
GetTickCount64 that goes in steps of 15.6 ms. The same movement is asked for at 30 to 150 pictures a second and with
pictures of uneven length. After the same time the camera has to stand in the same place, a turn has to run at an even
speed, and a list on its way must not stand still in one picture and take two steps in the next.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "source/src"
creator = (src / "creator.inc").read_text()
shop = (src / "shopui.inc").read_text()
NEW = "double cv_since_last()" in creator


def block(text, start, end="\n}"):
    a = text.index(start)
    return text[a:text.index(end, a) + len(end)] + "\n"


camera = block(creator, "struct CvShared {", "} g_cv;") + block(creator, "struct CvLamps {", "} g_cvl;") + block(creator, "struct CvRack {", "} g_cvr;")
if NEW:
    camera += block(creator, "double cv_since_last()\n")
camera += block(creator, "void cv_frame_cb(uintptr_t F)\n")
clock = block(shop, "constexpr double SU_STEP_MS", "bool su_pace(").rsplit("// Wait for the next picture", 1)[0] if NEW else ""
settle = creator[creator.index("        const float raw_tall = std::clamp((hd[2]"):]
settle = settle[:settle.index("        st_pp = pp;")]
glide = shop[shop.index("    {  // motion: about 45 ms"):]
glide = glide[:glide.index("        const bool barred = ")] + "    }\n"

code = r'''
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
''' + ('#include "core/ease.hpp"\n' if NEW else "") + r'''
using ULONGLONG = uint64_t;
using LONGLONG = int64_t;
struct LARGE_INTEGER { LONGLONG QuadPart; };
double now_ms = 1000;  // the real time
ULONGLONG GetTickCount64() { return static_cast<ULONGLONG>(std::floor(std::floor(now_ms / 15.625) * 15.625)); }
int QueryPerformanceFrequency(LARGE_INTEGER* f) { f->QuadPart = 10000000; return 1; }
int QueryPerformanceCounter(LARGE_INTEGER* t) { t->QuadPart = static_cast<LONGLONG>(now_ms * 10000); return 1; }
struct { bool smooth_motion = true; } g_cfg;
uintptr_t g_base = 0;
struct { uintptr_t rva = 0; } S_LOCK_ENTER, S_LOCK_LEAVE;
bool cvl_game_thread() { return true; }
bool cvl_draw(...) { return true; }
void pc_frame(uintptr_t) {}
int wrong = 0;
void check(bool ok, const char* what) { if (!ok) ++wrong, printf("FAILED: %s\n", what); }
''' + camera + clock + r'''
float frame[44] = {};
void picture(double ms) { now_ms += ms; cv_frame_cb(reinterpret_cast<uintptr_t>(frame)); }
// where the camera looks from, as an angle around the character
float heading() { return std::atan2(-frame[5], -frame[4]); }
void start_view()
{
    now_ms += 5000;  // (it was closed: the first picture stands at once)
    g_cv.on = 1, g_cv.head = 0.f, g_cv.pitch = 0.f, g_cv.dist = 3.f, g_cv.fov = 50.f, g_cv.tx = 0.f, g_cv.ty = 0.f, g_cv.tz = 0.f;
    picture(0);
    picture(16);
}
// the point the camera circles, followed once a tick (cc_cam_tick)
double g_now = 0;
float g_ccam_settle = 0.02f;
float settled(double tick_s, double for_s)
{
    float st_t[3] = {}, st_tall = 1;
    float raw[3] = {0, 0, 0};
    const float hd[3] = {0, 0, 0.64f}, pel[3] = {0, 0, 0};
    const void *pp = &g_now, *st_pp = &g_now;
    for (double t = -tick_s; t < for_s - 1e-9; t += tick_s) {  // (one tick with the point where it is, then it is 0.5 m away)
        g_now += tick_s;
''' + settle + r'''
        raw[0] = 0.5f;
    }
    return st_t[0];
}
struct { float scroll = 0, bar_y = -1, bar_h = 0; ''' + ("double" if NEW else "ULONGLONG") + r''' t = 0; bool busy = false; } g_sua;
bool g_su_still = false;
void list_step(int target)
{
    struct { int scroll; int sdrag = -1; } w{target};
    const bool to_top = false;
''' + glide + r'''
}
int main()
{
    char b[300];
    // 1. a turn of 1 rad, seen 100 ms later
    float lo = 9, hi = -9, lo_at = 0, hi_at = 0;
    for (const double rate : {30., 50., 60., 90., 120., 150.}) {
        start_view();
        g_cv.head = 1.f;
        for (int i = 0; i < std::lround(rate / 10); ++i)
            picture(1000. / rate);
        const float h = heading();
        printf("  a turn of 1 rad, 100 ms later, %3.0f pictures a second: %.3f\n", rate, h);
        if (h < lo) lo = h, lo_at = rate;
        if (h > hi) hi = h, hi_at = rate;
    }
    for (const auto& uneven : std::vector<std::vector<double>>{{40, 10, 10, 40}, {5, 5, 60, 5, 25}, {10, 30, 10, 30, 10, 10}}) {
        start_view();
        g_cv.head = 1.f;
        for (const double ms : uneven)
            picture(ms);
        const float h = heading();
        printf("  the same with uneven pictures: %.3f\n", h);
        lo = std::min(lo, h), hi = std::max(hi, h);
    }
    snprintf(b, sizeof b, "after the same time the camera stands in the same place (between %.3f at %.0f pictures a second and %.3f at %.0f)", lo, lo_at, hi, hi_at);
    check(hi - lo < 0.01f, b);
    check(std::fabs(hi - (1 - std::pow(0.7f, 6.f))) < 0.02f, "at 60 pictures a second the view moves as it always did");

    // 2. a turn that goes on at an even speed while the pictures come unevenly (13 and 26 ms in turns): how far the
    //    view gets in a picture, for each millisecond of it
    start_view();
    float before = 0, slow = 9, fast = -9;
    double asked = 0;
    for (int i = 0; i < 80; ++i) {
        const double ms = i % 2 ? 26 : 13;
        asked += ms * 0.001;  // 1 rad a second
        g_cv.head = static_cast<float>(asked);
        picture(ms);
        const float h = heading(), speed = (h - before) / static_cast<float>(ms) * 1000.f;
        before = h;
        if (i > 40)
            slow = std::min(slow, speed), fast = std::max(fast, speed);
    }
    printf("  an even turn in uneven pictures: %.2f to %.2f rad a second\n", slow, fast);
    snprintf(b, sizeof b, "an even turn is seen at an even speed (%.2f to %.2f rad a second)", slow, fast);
    check(fast / slow < 1.35f, b);

    // 3. the point the camera circles: the same after half a second at 30, 60 and 120 ticks a second
    const float s30 = settled(1 / 30., 0.5), s60 = settled(1 / 60., 0.5), s120 = settled(1 / 120., 0.5);
    printf("  the point it circles, 0.5 m away, after half a second: %.3f / %.3f / %.3f at 30 / 60 / 120 ticks a second\n", s30, s60, s120);
    snprintf(b, sizeof b, "the point the camera circles is followed by time (%.3f, %.3f, %.3f m)", s30, s60, s120);
    check(std::max({s30, s60, s120}) - std::min({s30, s60, s120}) < 0.005f, b);
    check(std::fabs(s60 - 0.5f * (1 - std::pow(0.98f, 30.f))) < 0.003f, "at 60 ticks a second it is followed as it always was");

    // 4. the list: 600 points to go, a picture every 11 ms. Each picture should close the same share of what is left.
    now_ms += 1003.3;
    g_sua = {};
    list_step(0);
    int stood = 0, n = 0;
    float least = 1, most = 0;
    while (g_sua.scroll < 590 && n < 200) {
        now_ms += 11;
        const float was = g_sua.scroll;
        list_step(600);
        const float share = (g_sua.scroll - was) / (600 - was);
        ++n, stood += share < 0.001f, least = std::min(least, share), most = std::max(most, share);
    }
    printf("  the list on its way: %d pictures, %d of them without a movement, each closes %.0f to %.0f %% of the rest\n", n, stood, least * 100, most * 100);
    snprintf(b, sizeof b, "a list on its way moves in every picture (%d of %d did not)", stood, n);
    check(stood == 0, b);
    snprintf(b, sizeof b, "and by an even share (%.0f to %.0f %%)", least * 100, most * 100);
    check(most - least < 0.02f, b);
''' + (r'''
    // 5. the next picture of a movement: 7 ms later; a slow one is given time, never more than the 15 ms of before
    check(su_step_ms(1) == 7 && su_step_ms(3) == 7 && su_step_ms(6) == 12 && su_step_ms(15) == 30 && su_step_ms(40) == 55, "the pause after a picture follows from what it cost");
    // 6. the switch: with 0 a share is a share of each picture, whatever its length
    g_cfg.smooth_motion = false;
    for (const double rate : {30., 120.}) {
        start_view();
        g_cv.head = 1.f;
        picture(1000. / rate);
        check(std::fabs(heading() - 0.3f) < 0.002f, "smooth_motion=0: 0.30 of the way in every picture, as before");
    }
    check(su_motion_ms() == static_cast<double>(GetTickCount64()), "smooth_motion=0: the list's old clock");
    // 7. numbers nobody should ever see
    using modmee::share_of;
    check(share_of(0.3f, 0) == 0 && share_of(0.3f, -1) == 0 && share_of(1.f, 0) == 1 && share_of(0.f, 1) == 0 && share_of(NAN, 1) == 0 && share_of(0.3f, NAN) == 0 &&
              share_of(0.02f, 1e9) == share_of(0.02f, 0.25) && share_of(0.3f, 1e-6) > 0 && std::fabs(share_of(0.3f, 1 / 60.) - 0.3f) < 1e-6f, "share_of at its edges");
''' if NEW else "") + r'''
    if (wrong) { printf("%d failed\n", wrong); return 1; }
    puts("PASS the view and the list move by time");
}
'''
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / "smooth_motion"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-Wall", "-Wno-unused-variable", "-Wno-unused-function", "-Wno-unused-but-set-variable", "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all", f"-I{src}", "-x", "c++", "-", "-o", str(exe)], input=code, text=True, check=True)
    subprocess.run([exe], check=True)
