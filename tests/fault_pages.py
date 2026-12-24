"""safe_read: memory that is gone costs one fault, not one per tick (#123).

The runners write a report of every access violation, also of those the plugin handles itself. The production function
runs here on a small model of memory: reads of a page that is gone are counted as faults (the guarded copy) or as plain
questions (ReadProcessMemory). Run python3 tests/fault_pages.py.
"""
from pathlib import Path
import subprocess
import tempfile

text = (Path(__file__).resolve().parents[1] / "source/src/plugin.cpp").read_text()
first = "std::atomic<uintptr_t> g_fault_pages[1024];"
start = text.index(first if first in text else "bool safe_read(uintptr_t a, void* out, size_t n)\n")
body = text[start:text.index("enum class PoolResult", start)]
copy = "memcpy(out, reinterpret_cast<const void*>(a), n);"
assert body.count(copy) == 1
body = body.replace(copy, "model_copy(a, out, n);")
code = r"""
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <set>
#define __try try
#define __except(x) catch (...)
#define EXCEPTION_EXECUTE_HANDLER 1
using SIZE_T = size_t;
std::set<uintptr_t> gone;  // pages that cannot be read
int faults, questions;
uint8_t byte_at(uintptr_t a) { return uint8_t(a * 31 + (a >> 12)); }
bool there(uintptr_t a, size_t n)
{
    for (uintptr_t p = a >> 12; p <= (a + n - 1) >> 12; ++p)
        if (!p || gone.count(p)) return false;
    return true;
}
void fill(uintptr_t a, void* out, size_t n) { for (size_t i = 0; i < n; ++i) static_cast<uint8_t*>(out)[i] = byte_at(a + i); }
void model_copy(uintptr_t a, void* out, size_t n) { if (!n) return; if (!there(a, n)) { ++faults; throw 1; } fill(a, out, n); }
void* GetCurrentProcess() { return nullptr; }
int ReadProcessMemory(void*, const void* a, void* out, size_t n, SIZE_T* got)
{
    ++questions;
    if (!there(reinterpret_cast<uintptr_t>(a), n)) { *got = 0; return 0; }
    fill(reinterpret_cast<uintptr_t>(a), out, n);
    *got = n;
    return 1;
}
std::atomic<uint32_t> g_read_faults{0};
""" + body + r"""
int fails;
void check(const char* name, bool ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", name); fails += !ok; }
bool right(uintptr_t a, size_t n)
{
    uint8_t buf[9000];
    memset(buf, 0, sizeof buf);
    if (!safe_read(a, buf, n)) return false;
    for (size_t i = 0; i < n; ++i) if (buf[i] != byte_at(a + i)) return false;
    return true;
}
int main()
{
    uint64_t v = 0;
    const uintptr_t dead = 0x7ff612345000, live = 0x7ff612400000;
    gone.insert(dead >> 12);
    for (int i = 0; i < 1000; ++i) if (rd(dead + 8 * (i % 500), v)) return 2;
    check("a dead page read 1000 times: one fault", faults == 1);
    printf("  %d faults, %d plain questions\n", faults, questions);
    faults = questions = 0;
    for (int i = 0; i < 1000; ++i) if (!right(live + i * 4, 8)) return 3;
    check("memory that is there: no fault, and only the plain copy", !faults && !questions);
    gone.erase(dead >> 12);
    check("the page is back: read right", right(dead + 16, 8));
    questions = 0;
    for (int i = 0; i < 100; ++i) if (!right(dead + 16, 64)) return 4;
    check("... and from then on by the plain copy again", !faults && questions <= 1);
    gone.insert(dead >> 12);
    faults = 0;
    for (int i = 0; i < 100; ++i) if (safe_read(dead - 4, &v, 8)) return 5;
    check("a read across the edge into it: one fault", faults == 1);
    check("... the good side of the edge is still read right", right(dead - 64, 32));
    faults = 0;
    for (int i = 0; i < 100; ++i) if (safe_read(dead - 4, &v, 8)) return 6;
    check("... and the edge costs no second fault for it", faults == 0);
    faults = 0;
    for (int i = 0; i < 100; ++i) if (safe_read(0x18, &v, 8) || safe_read(0, &v, 1)) return 7;
    check("a null pointer never faults", faults == 0);
    check("nothing to read: true, nothing touched", safe_read(dead, &v, 0) && !faults);
    // the same answers as a plain guarded copy, whatever comes: 400 pages that come and go
    std::mt19937_64 rng(5);
    bool same = true;
    int plain = 0;
    faults = 0;
    for (int i = 0; i < 200000; ++i) {
        const auto page = [&] { return live / 4096 + rng() % 400; };
        if (i % 500 == 0) { const uintptr_t p = page(); if (!gone.erase(p)) gone.insert(p); }
        const uintptr_t at = page() * 4096 + rng() % 4096;
        const size_t n = 1 + rng() % (rng() % 40 ? 64 : 8900);
        uint8_t buf[9000];
        const bool want = there(at, n);
        plain += !want;
        same = same && (want ? right(at, n) : !safe_read(at, buf, n));
    }
    check("200000 random reads while pages come and go: the same answers", same);
    printf("  %d faults for %d reads of memory that was gone\n", faults, plain);
    check("... and far fewer faults", faults < plain / 5);
    return fails != 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "fault_pages"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined", "-x", "c++", "-", "-o", exe], input=code, text=True, check=True)
    raise SystemExit(subprocess.run([exe]).returncode)
