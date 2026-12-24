"""The longest tick is said with its parts, also the one that opened F5; and small steps share one budget (one_budget).

The shipped timer runs on a simulated clock. A tick of 110 ms opens F5: up to 0.42.2 the numbers began anew at that
moment and the tick was in none of them. The budget: a job that goes on in small steps gets its whole step in a cheap
tick and half of it in a dear one, so that it always comes to its end.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / "source/src/plugin.cpp").read_text()
timer = source[source.index("struct TkPart {"):source.index("// nopoll counters")]
NEW = "struct TkLong {" in source
say = source[source.index("void tk_long_say()"):source.index("// Reading memory that is gone costs far more")] if NEW else "void tk_long_say() {}\n"
code = r'''
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
union LARGE_INTEGER { int64_t QuadPart; };
double now_ms = 5000;
void QueryPerformanceCounter(LARGE_INTEGER* t) { t->QuadPart = static_cast<int64_t>(now_ms * 10000); }
void QueryPerformanceFrequency(LARGE_INTEGER* f) { f->QuadPart = 10000000; }
double g_now = 1;
std::string said;
int lines = 0;
void logf(const char* f, ...) { char b[1000]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); said += std::string(b) + "\n"; ++lines; }
int wrong = 0;
void check(bool ok, const char* what) { if (!ok) ++wrong, printf("FAILED: %s\n", what); }
''' + timer + say + r'''
void tick(std::initializer_list<std::pair<const char*, double>> parts, bool change = false, bool open = true)
{
    if (change) tk_reset();  // (tick_steps: F5 opened or closed)
''' + ("    g_tkl.open = open;\n" if NEW else "") + r'''
    tk_begin(tk_qpc());
    tk_long_say();
    for (const auto& [name, ms] : parts) now_ms += ms, tk_lap(name);
    tk_end();
    now_ms += 18;
}
int main()
{
    for (int i = 0; i < 100; ++i) tick({{"tick setup", 0.1}, {"rows", 0.2}}, false, false);
    tick({{"tick setup", 0.1}, {"editor camera", 88.0}, {"rows", 4.0}, {"editor: the rest", 18.0}, {"fit", 0.3}}, true);
    for (int i = 0; i < 400; ++i) tick({{"tick setup", 0.1}, {"rows", i % 50 ? 0.2 : 9.0}}, i == 0);
    printf("%s", said.c_str());
    check(said.find("the longest 110.4 ms with F5 open: editor camera 88.0, editor: the rest 18.0, rows 4.0") != std::string::npos, "the tick that opened F5 is said, with its dearest parts");
    check(lines == 1, "one line for five seconds with long ticks");
    const int before = lines;
    for (int i = 0; i < 1000; ++i) tick({{"tick setup", 0.1}, {"rows", 0.2}});
    check(lines <= before + 1, "no long tick: no line");
    for (int i = 0; i < 300; ++i) { tk_begin(tk_qpc()); tk_long_say(); for (int k = 0; k < 200; ++k) now_ms += 0.1, tk_lap("a"); tk_end(); }
''' + (r'''
    check(said.rfind("over 16 ms; the longest 20.0") != std::string::npos, "more laps than there is room for: the time is right all the same");
    // the budget
    check(tick_room(2.0, 0.5, true) == 2.0 && tick_room(2.0, 3.0, true) == 1.0 && tick_room(2.0, 2.5, true) == 1.5 && tick_room(2.0, 50, true) == 1.0, "a whole step, what is left, or half a step");
    check(tick_room(2.0, 50, false) == 2.0, "one_budget=0: a whole step");
    check(tick_spent() == 0, "outside a tick nothing is spent");
    // the catalogue (300 ms of work in steps of 2 ms) beside other work of 6 ms in every third tick
    for (const bool shared : {false, true}) {
        double left = 300, worst = 0;
        int ticks = 0;
        for (; left > 0; ++ticks) {
            tk_begin(tk_qpc());
            now_ms += ticks % 3 ? 0.5 : 6.0;
            const double room = tick_room(2.0, tick_spent(), shared);
            now_ms += room, left -= room;
            worst = std::max(worst, tick_spent());
            tk_end();
            now_ms += 18;
        }
        printf("  a list of clothes read beside other work, one_budget=%d: %d ticks, the longest %.1f ms\n", int(shared), ticks, worst);
        check(shared ? worst < 7.1 && ticks < 185 : worst == 8.0 && ticks == 150, "the long tick gets shorter and the list still comes to its end");
    }
''' if NEW else "") + r'''
    if (wrong) { printf("%d failed\n", wrong); return 1; }
    puts("PASS the longest tick is said, small steps share a budget");
}
'''
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / "long_ticks"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-x", "c++", "-", "-o", str(exe)], input=code, text=True, check=True)
    subprocess.run([exe], check=True)
