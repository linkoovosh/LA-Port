"""What the menu of F5 hands to Windows (panel_dirty).

The menu is a window as large as the game's. The shipped loop of its thread, the shipped hand-over and the shipped rules
for "draw again" run against a simulated window: every call that gives Windows a picture is carried out on a picture of
our own, so after each step the window must show exactly what was drawn. Counted: pictures drawn, points drawn and points
handed over, while the menu comes up, a row lights up, the list moves, the curtain stands, RESET is armed, and while
nothing changes at all.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "source/src"
creator = (src / "creator.inc").read_text()
shop = (src / "shopui.inc").read_text()
panel = (src / "core/panel.hpp").read_text()
NEW = "struct SuShown {" in shop


def between(text, start, end, last=False):
    a = text.index(start)
    b = text.index(end, a)
    return text[a:b + (len(end) if last else 0)]


presentation = between(panel, "struct Presentation {", "\n};", True)
anim = between(shop, "struct SuAnim {", "} g_sua;", True) + "\nbool g_su_still = false;\n"
if NEW:
    anim += between(shop, "constexpr double SU_STEP_MS", "// Wait for the next picture")
    anim += between(shop, "void su_again_at(ULONGLONG t)", "\n}", True) + "\n"
spin = between(shop, "int su_spin_phase()", "\n}" if NEW else "\n", True) + "\n"
present = between(shop, "struct SuShown {" if NEW else "// put the bitmap on the window", "// the same picture as a PNG" if "// the same picture as a PNG" in shop else "bool su_save_png(")
present = present[:present.rindex("}\n") + 2]
# the curtain and RESET: what they ask for (their pictures are drawn by the stand-in below)
curtain = between(shop, "        const double tn = su_motion_ms();\n        const float dt = g_sua.curtain_t" if NEW else
                  "        const ULONGLONG tn = GetTickCount64();\n        const float dt = g_sua.curtain_t", "            const float ca = ") + "        }\n"
reset = between(shop, "        if (armed) {  // (drawn again when" if NEW else "        if (armed)\n            g_sua.busy = true;", "        }\n" if NEW else ";", True)
# the thread's loop, from the fade to the end of a drawn picture
loop = between(creator, "        static ULONGLONG fade_t0 = 0;", "        if (fg == game) {  // open and the game")
loop += between(creator, "        if (g_sua.again &&" if NEW else "        if (frame.due(v.ver,", "            if (!presented) {")
tail = between(creator, "            if (g_sua.busy)  // the list" if not NEW else "            if (!g_sua.busy && !g_sua.covered", "                // (review: not while a slider")
loop += tail + "                ++rehovers;\n            }\n        }\n"
if NEW:
    loop += between(creator, "        else if (g_cfg.panel_dirty && frame.ready && alpha", "        if (!frame.ready) continue;")
wait = between(creator, "        if (!moving || !shown ||" if NEW else "        MsgWaitForMultipleObjects(0, nullptr", "        MSG m;")
slid = between(creator, "void cc_slid(CcWin& w)", "\n}", True) if NEW else "void cc_slid(CcWin& w) { w.dirty = true; }"

code = r'''
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>
''' + ('#include "core/last_picture.hpp"\n' if NEW else "") + r'''
using ULONGLONG = uint64_t;
using LONGLONG = int64_t;
using BYTE = uint8_t;
using BOOL = int;
using HWND = int;
using HDC = int;
using HANDLE = int;
struct LARGE_INTEGER { LONGLONG QuadPart; };
struct POINT { long x, y; };
struct SIZE { long cx, cy; };
struct RECT { long left, top, right, bottom; };
struct BLENDFUNCTION { BYTE op, flags, SourceConstantAlpha, format; };
struct UPDATELAYEREDWINDOWINFO { uint32_t cbSize; HDC hdcDst; const POINT* pptDst; const SIZE* psize; HDC hdcSrc; const POINT* pptSrc; uint32_t crKey; const BLENDFUNCTION* pblend; uint32_t dwFlags; const RECT* prcDirty; };
constexpr int AC_SRC_OVER = 0, AC_SRC_ALPHA = 1, ULW_ALPHA = 2, HWND_TOPMOST = -1, SWP_NOACTIVATE = 16, SWP_SHOWWINDOW = 64;
constexpr bool FALSE = false;
#define nullptr_dc 0
double now_ms = 1000;
ULONGLONG GetTickCount64() { return static_cast<ULONGLONG>(std::floor(std::floor(now_ms / 15.625) * 15.625)); }
int QueryPerformanceFrequency(LARGE_INTEGER* f) { f->QuadPart = 10000000; return 1; }
int QueryPerformanceCounter(LARGE_INTEGER* t) { t->QuadPart = static_cast<LONGLONG>(now_ms * 10000); return 1; }
struct { bool smooth_motion = true, panel_dirty = true; } g_cfg;
void logf(const char*, ...) {}
int wrong = 0;
void check(bool ok, const std::string& what) { if (!ok) ++wrong, printf("FAILED: %s\n", what.c_str()); }

// ---- the picture being drawn, and the window as Windows shows it
int W = 1920, H = 1080;
struct { HDC mem = 5; void* bits = nullptr; int W = 0, H = 0; } g_su;
std::vector<uint32_t> bitmap, screen;
int screen_alpha = -1, screen_x = 0, screen_y = 0;
bool refuse_part = false, refuse_alpha = false, deaf_alpha = false, refuse_all = false;
uint64_t handed = 0, painted_points = 0;
int calls_whole = 0, calls_part = 0, calls_alpha = 0, drawn = 0, rehovers = 0;
HDC GetDC(HWND) { return 7; }
void ReleaseDC(HWND, HDC) {}
void GdiFlush() {}
BOOL UpdateLayeredWindow(HWND, HDC, const POINT* dst, const SIZE* size, HDC mem, const POINT*, uint32_t, const BLENDFUNCTION* bf, uint32_t)
{
    if (!mem) {  // only how see-through it is
        ++calls_alpha;
        if (refuse_alpha) return 0;
        if (!deaf_alpha) screen_alpha = bf->SourceConstantAlpha;
        return 1;
    }
    if (refuse_all) return 0;
    ++calls_whole, handed += static_cast<uint64_t>(size->cx) * size->cy;
    screen = bitmap, screen_alpha = bf->SourceConstantAlpha, screen_x = dst->x, screen_y = dst->y;
    return 1;
}
BOOL UpdateLayeredWindowIndirect(HWND, const UPDATELAYEREDWINDOWINFO* u)
{
    if (refuse_part || refuse_all) return 0;
    assert(u->cbSize == sizeof *u && u->psize->cx == W && u->psize->cy == H && screen.size() == bitmap.size());
    const RECT r = *u->prcDirty;
    assert(r.left >= 0 && r.top >= 0 && r.right <= W && r.bottom <= H && r.left < r.right && r.top < r.bottom);
    for (long y = r.top; y < r.bottom; ++y)
        std::copy_n(bitmap.data() + y * W + r.left, r.right - r.left, screen.data() + y * W + r.left);
    screen_alpha = u->pblend->SourceConstantAlpha, screen_x = u->pptDst->x, screen_y = u->pptDst->y;
    ++calls_part, handed += static_cast<uint64_t>(r.right - r.left) * (r.bottom - r.top);
    return 1;
}
struct CcView { uint32_t ver = 1; int load = 0, load_slot = 0, load_ms = 0; uint32_t load_key = 0; std::string load_who, load_how; int text = 0; } g_view;
struct CcWin { int W = 0, H = 0, scroll = 0, hover_row = -1; bool dirty = true, slid = false, rehover = false, interactive = false; ULONGLONG reset_arm = 0; } g_ccw;
''' + slid + "\n" + anim + "\n" + spin + presentation + r'''
struct { std::atomic<float> panel_ratio{0}; } g_ccui;
constexpr int PANEL = 741;  // the left part with its soft edge, at 1080 points
int su_list_cols(int w) { return std::min(PANEL, w); }
''' + present + r'''
void box(int x0, int y0, int x1, int y1, uint32_t colour, int cols)
{
    for (int y = std::max(0, y0); y < std::min(H, y1); ++y)
        for (int x = std::max(0, x0); x < std::min({W, x1, cols}); ++x)
            bitmap[static_cast<size_t>(y) * W + x] = colour;
}
// The menu in short: the list (rows of 58 points, one lit), the note, the buttons on the right, the curtain with its spinner,
// RESET. What it asks for next is the shipped code's word.
bool su_render(const CcView& v, CcWin& w, int, int, int cols = 0)
{
    if (!cols) cols = W;
    ++drawn, painted_points += static_cast<uint64_t>(cols) * H;
    if (static_cast<int>(bitmap.size()) != W * H) bitmap.assign(W * H, 0);
    g_su.W = W, g_su.H = H, g_su.bits = bitmap.data();
''' + ("    g_sua.over = g_sua.covered = false, g_sua.again = 0;\n" if NEW else "") + r'''
    g_sua.busy = false;
    box(0, 0, W, H, 0, cols);  // (Clear)
    if (std::fabs(static_cast<float>(w.scroll) - g_sua.scroll) >= 0.5f)
        g_sua.scroll += (static_cast<float>(w.scroll) - g_sua.scroll) * 0.3f, g_sua.busy = true;
    else
        g_sua.scroll = static_cast<float>(w.scroll);
    const int at = static_cast<int>(g_sua.scroll);
    for (int i = at / 58; i * 58 - at < H - 300; ++i)
        box(20, 140 + i * 58 - at, 700, 140 + i * 58 - at + 54, i == w.hover_row ? 0xff705030u : 0xff202028u + static_cast<uint32_t>(i % 200), cols);
    box(20, H - 100, 700, H - 60, 0xff000000u + static_cast<uint32_t>(v.text), cols);
    box(W - 400, H - 90, W - 40, H - 40, 0xff334455u, cols);
    {
''' + curtain + r'''
        if (g_sua.curtain > 0) {
            box(PANEL - 27, 0, W, H, 0xff000000u + static_cast<uint32_t>(g_sua.curtain * 200), cols);
            if (v.load > 0) box(1300 + su_spin_phase() * 12, 500, 1310 + su_spin_phase() * 12, 510, 0xffd0a040u, cols);
        }
    }
    const bool armed = w.reset_arm && GetTickCount64() < w.reset_arm + 4000;
    {
''' + reset + r'''
    }
    if (armed) box(W - 400, H - 90, W - 300, H - 40, 0xffff3344u, cols);
    now_ms += 1.0 + 3.0 * cols / W;  // (what drawing takes)
    return true;
}
void SetWindowPos(HWND, int, int, int, int, int, int) {}
// ---- the thread
const HWND wnd = 3;
const HANDLE pace = 9;
Presentation frame;
bool shown = false, moving = false;
int lw = 0, lh = 0, lx = 0, ly = 0, x = 0, y = 0;
double painted = 0, pause = 0;  // (named rest below: C has a function called so)
constexpr int QS_ALLINPUT = 0;
bool input = false;  // a message is there already: no wait
void MsgWaitForMultipleObjects(int, const HANDLE*, bool, int ms, int) { if (!input) now_ms += ms; input = false; }
bool su_pace(HANDLE, double ms) { if (!input) now_ms += std::clamp(ms, 0.5, 15.0); input = false; return true; }
struct { struct { bool open = true; uint32_t ver = 1; } v; } g_open;
void turn()
{
    #define g_ccw g_open
''' + wait + r'''
    #undef g_ccw
    const CcView& v = g_view;
    const bool moved = !shown || W != lw || H != lh || x != lx || y != ly;
    for (bool once = true; once; once = false) {
''' + loop + r'''
    }
}
void same(const char* where)
{
    if (frame.ready && (screen != bitmap || screen_x != x || screen_y != y))  // (a refused picture comes a little later)
        check(false, std::string("the window shows what was drawn: ") + where);
}
struct Count { int drawn; uint64_t painted, handed; double ms; };
template <class F>
Count run(const char* what, double ms, F each)
{
    drawn = 0, painted_points = 0, handed = 0, calls_whole = calls_part = calls_alpha = 0;
    const double from = now_ms;
    for (int i = 0; now_ms - from < ms; ++i) {
        each(i, now_ms - from);
        turn();
        same(what);
    }
    printf("  %-46s %4d pictures drawn, %6.1f million points drawn, %6.2f million handed over (%d whole, %d in part, %d fade steps)\n", what, drawn, painted_points / 1e6, handed / 1e6,
           calls_whole, calls_part, calls_alpha);
    return {drawn, painted_points, handed, now_ms - from};
}
void settle() { for (int i = 0; i < 120; ++i) turn(); }
int main()
{
    const double whole = 1920.0 * 1080;
    const auto none = [](int, double) {};
    Count c = run("the menu comes up (0.3 s)", 300, none);
    check(screen_alpha == 255, "after 0.3 s it stands there in full");
    check(c.handed <= 2 * whole && c.drawn <= 2, "coming up is one picture that gets less see-through, not a new one in every step (" + std::to_string(c.drawn) + " drawn)");
    settle();
    c = run("nothing changes (5 s)", 5000, none);
    check(c.drawn == 0 && c.handed == 0, "nothing changes: nothing is drawn");
    c = run("the same rows come again (5 times)", 1000, [](int i, double) { if (i % 12 == 0 && i < 60) ++g_view.ver; });
    check(c.handed == 0, "a picture like the last one is not handed over (" + std::to_string(c.handed) + " points were)");
    c = run("the mouse goes over 20 rows (1 s)", 1000, [](int i, double) {
        if (i % 3 == 0 && i < 60) { g_ccw.hover_row = i / 3 % 12; cc_slid(g_ccw); input = true; } });
    check(c.handed < (1 + 20 * 0.06) * whole, "a row that lights up hands over its row, not the whole window (" + std::to_string(c.handed / 1000000) + " million points for 20 rows)");
    check(c.painted < 20 * 0.42 * whole, "and only the list is drawn for it");
    g_ccw.hover_row = -1;
    c = run("the wheel moves the list 10 times (2 s)", 2000, [](int i, double t) {
        static int turns = 0;
        if (i == 0) turns = 0;
        if (t >= turns * 200.0 && turns < 10) { ++turns; g_ccw.scroll += 174; cc_slid(g_ccw); input = true; } });
    check(c.handed / std::max(1, c.drawn) < 0.40 * whole, "a moving list hands over the list, not the window");
    check(c.painted / std::max(1, c.drawn) < 0.42 * whole, "and nothing right of it is drawn");
    settle();
    g_view.load = 1, ++g_view.ver;
    c = run("the curtain stands (3 s)", 3000, none);
    check(c.drawn <= 34, "the curtain stands: a picture for each step of its spinner, not as many as there can be (" + std::to_string(c.drawn) + " in 3 s)");
    check(c.handed < 2 * whole, "and only the spinner is handed over (" + std::to_string(c.handed / 1000000) + " million points)");
    check(rehovers <= 12, "no made-up mouse movement under the curtain");
    const int r0 = rehovers;
    g_view.load = 0, ++g_view.ver;
    c = run("it lifts (0.4 s)", 400, none);
    check(g_sua.curtain == 0 && c.drawn >= 8, "it lifts in many small steps");
    check(rehovers == r0 + 1, "and then the row under the mouse is lit once");
    settle();
    g_ccw.reset_arm = GetTickCount64(), g_ccw.dirty = true;
    c = run("RESET waits for its second press (5 s)", 5000, none);
    check(c.drawn == 2, "RESET is drawn when it is pressed and when its time is up (" + std::to_string(c.drawn) + ")");
    g_ccw.reset_arm = 0;
    // the window moves, changes its size, is hidden and comes again
    x = 100, y = 50;
    run("the game's window is moved", 100, none);
    W = 1600, H = 900;
    run("and gets another size", 100, none);
    check(static_cast<int>(screen.size()) == W * H, "the window has the new size");
    W = 1920, H = 1080, x = y = 0;
    settle();
    shown = false;
''' + ("    g_sush.pic.forget();\n" if NEW else "") + r'''
    screen.assign(static_cast<size_t>(W) * H, 0x12345678u);  // (whatever Windows kept of a hidden window)
    c = run("it is hidden and comes again", 300, none);
    check(screen_alpha == 255, "and stands there in full again");
''' + (r'''
    // Windows says no: everything goes the old way, and the picture is still right
    refuse_part = true;
    c = run("Windows takes no parts: 5 rows light up", 500, [](int i, double) { if (i % 6 == 0 && i < 30) { g_ccw.hover_row = 31 + i / 6; cc_slid(g_ccw); } });
    check(calls_whole == 5, "then the whole picture goes, as before");
    refuse_part = false, g_sush.refused = 0;
    g_ccw.hover_row = -1, cc_slid(g_ccw);
    settle();
    shown = false, g_sush.pic.forget(), refuse_alpha = true;
    run("Windows takes no fade steps", 400, none);
    check(screen_alpha == 255, "then the menu still stands there in full");
    shown = false, g_sush.pic.forget(), refuse_alpha = false, deaf_alpha = true;
    run("Windows says yes to them and does nothing", 400, none);
    check(screen_alpha == 255, "then too");
    deaf_alpha = false;
    refuse_all = true, g_ccw.hover_row = 32, g_ccw.dirty = true;
    turn(), turn();
    check(!frame.ready, "a refused picture is known as one");
    refuse_all = false;
    run("Windows takes nothing for a while", 700, [](int, double) {});
    check(frame.ready, "and drawn again");
    // every 5 s in which something changes the whole picture goes once
    c = run("a line changes twice a second (20 s)", 20000, [](int, double t) { static int n = 0; if (static_cast<int>(t / 500) != n) n = static_cast<int>(t / 500), ++g_view.ver, ++g_view.text; });
    check(calls_whole >= 3 && calls_whole <= 5, "the whole picture goes every five seconds (" + std::to_string(calls_whole) + ")");
    // the switch
    g_cfg.panel_dirty = false;
    g_ccw.hover_row = 33, cc_slid(g_ccw);
    c = run("panel_dirty=0: a row lights up", 200, none);
    check(calls_part == 0 && calls_whole == c.drawn && c.drawn >= 1 && c.painted == static_cast<uint64_t>(c.drawn * whole), "panel_dirty=0: the whole window, as before");
    // the comparison itself, against a search of every point
    std::mt19937 rng(7);
    for (int round = 0; round < 4000; ++round) {
        const int w = 1 + static_cast<int>(rng() % 40), h = 1 + static_cast<int>(rng() % 24), cols = static_cast<int>(rng() % (w + 3));
        std::vector<uint32_t> a(static_cast<size_t>(w) * h), b;
        for (auto& p : a) p = rng() % 3;
        b = a;
        for (int k = static_cast<int>(rng() % 6); k > 0; --k) b[rng() % b.size()] = rng() % 3;
        modmee::LastPicture L;
        const auto first = L.changed(a.data(), w, h, cols);
        if (first.x0 || first.y0 || first.x1 != w || first.y1 != h) { check(false, "nothing kept: all of it"); break; }
        L.keep(a.data(), w, h, first);
        int x0 = w, y0 = h, x1 = 0, y1 = 0;
        for (int yy = 0; yy < h; ++yy)
            for (int xx = 0; xx < std::min(cols, w); ++xx)
                if (a[yy * w + xx] != b[yy * w + xx]) x0 = std::min(x0, xx), x1 = std::max(x1, xx + 1), y0 = std::min(y0, yy), y1 = std::max(y1, yy + 1);
        const auto got = L.changed(b.data(), w, h, cols);
        if (x0 >= x1 ? !got.empty() : got.x0 != x0 || got.x1 != x1 || got.y0 != y0 || got.y1 != y1) { check(false, "the smallest rectangle around what differs"); break; }
        if (!got.empty()) L.keep(b.data(), w, h, got);
        if (!L.changed(b.data(), w, h, cols).empty()) { check(false, "kept is kept"); break; }
    }
''' if NEW else "") + r'''
    if (wrong) { printf("%d failed\n", wrong); return 1; }
    puts("PASS only what changed is drawn and handed over");
}
'''
code = code.replace("GetDC(nullptr)", "GetDC(0)").replace("pause", "rest").replace("ReleaseDC(nullptr,", "ReleaseDC(0,").replace("HWND wnd = nullptr;", "HWND wnd = 0;")
code = code.replace("UpdateLayeredWindow(wnd, nullptr, nullptr, nullptr, nullptr, nullptr, 0,", "UpdateLayeredWindow(wnd, 0, nullptr, nullptr, 0, nullptr, 0,")
with tempfile.TemporaryDirectory() as d:
    (Path(d) / "t.cpp").write_text(code)
    exe = Path(d) / "panel_part"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-Wall", "-Wno-unused-variable", "-Wno-unused-function", "-Wno-unused-but-set-variable", "-Wno-misleading-indentation", "-Wno-dangling-else",
                    "-fsanitize=address,undefined", "-fno-sanitize-recover=all", f"-I{src}", str(Path(d) / "t.cpp"), "-o", str(exe)], check=True)
    subprocess.run([exe], check=True)
