"""Replay a late bone map on a stable skeleton through the real Bounce tick and pose."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / "source/src"


def section(file, start, stop):
    text = (src / file).read_text(encoding="utf-8")
    first = text.index(start)
    return text[first:text.index(stop, first)]


code = r'''
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
''' + section("jiggle.inc", "struct JgCtl {", "void jg_fault(") + r'''
// Five local transforms, root and five world transforms. Slot 4 is the parent.
struct Buffer {
    float pose[11][12]{};
    int16_t map[5]{0,1,2,3,4};
} buf;
struct Skeleton {
    uintptr_t data = uintptr_t(&buf);
    char pad[0x1d8 - sizeof(uintptr_t)]{};
    int32_t slots = 5;
} skel;
static_assert(offsetof(Skeleton, slots) == 0x1d8);
struct StSkel {
    uintptr_t obj = uintptr_t(&skel);
    int count = 5, n = 5;
    uintptr_t slot_tab() const { return uintptr_t(buf.map); }
};
bool g_bs_on = false, available = false;
struct { bool on = false, cross = false; } g_subj;
double g_now = 0;
int lookups = 0, logs = 0;
void logf(const char*, ...) { ++logs; }
void hl_ev_tick() {}
uintptr_t player_ptr() { return 1; }
bool st_open(uintptr_t p, StSkel&) { return p == 1; }
int S_BONE_ID_TO_IDX;
bool site_ok(int) { return true; }
int st_bone_id(const char* name) {
    ++lookups;
    for (int i = 0; i < 4; ++i)
        if (g_jg_bone[i/2][i%2] == name) return i;
    return -1;
}
int un_bone_idx(uintptr_t, int id) { return available ? id : -1; }
int fs_parent(StSkel&, int) { return 4; }
bool rd(uintptr_t p, int16_t& v) { v = *reinterpret_cast<int16_t*>(p); return true; }
std::string st_hook_install() { return {}; }
void st_hook_attach() {}
void update(uintptr_t) {}
uintptr_t g_base = uintptr_t(update);
struct { uintptr_t rva = 0; } S_SKEL_UPDATE;
struct LARGE_INTEGER { long long QuadPart; };
void QueryPerformanceFrequency(LARGE_INTEGER* v) { v->QuadPart = 60000; }
void QueryPerformanceCounter(LARGE_INTEGER* v) { v->QuadPart = std::llround(g_now * 60000); }
''' + section("posehook.inc", "inline void st_qrot(", "constexpr uint64_t ST_HOOK_MAGIC") + section(
    "sculpt.inc", "bool pose_base(", "void fs_adjust("
) + section("jiggle.inc", "void jg_fault(", "// Hip height.") + section(
    "jiggle.inc", "bool jg_active(", "// Before this DLL"
) + r'''
void tick(int frame) {
    g_now = 1 + frame / 60.0;
    jg_tick();
    for (int i = 0; i < 4; ++i) buf.pose[i][6] = 0;
    buf.pose[10][6] = .015f * std::sin(6.2831853 * (frame % 30) / 30);
    jg_pose(uintptr_t(&skel));
}
auto trace(int start) {
    std::array<float, 240> result{};
    for (int i = 0; i < 240; ++i) {
        tick(start + i);
        assert(g_jg_live.load() && g_jg_live.load()->n == 4);
        result[i] = buf.pose[0][6];
        for (int j = 1; j < 4; ++j) assert(buf.pose[j][6] == result[i]);
    }
    const auto [low, high] = std::minmax_element(result.begin(), result.end());
    std::printf("240 frames, range %.5f to %.5f mm\n", *low * 1000, *high * 1000);
    assert(std::max(-*low, *high) > .005f);
    return result;
}
int main() {
    for (auto& p : buf.pose) p[3] = p[8] = p[9] = p[10] = 1; // identity rotation and scale
    g_jg_v[0] = g_jg_v[1] = 1;
    bool throttled = true;
    for (int i = 0; i < 600; ++i) {
        tick(i);
        assert(g_jg_live.load() && g_jg_live.load()->n == 0);
        throttled &= lookups == 4 * (1 + i/60);
        for (int j = 0; j < 4; ++j) assert(buf.pose[j][6] == 0);
    }
    assert(logs == 2); // initial binding and the three-second diagnostic
    available = true;
    const auto recovered = trace(600);
    assert(throttled && lookups == 44 && logs == 2 && !g_jg_dirty);
    assert(g_jg_v[0] == 1 && g_jg_v[1] == 1);
    g_jg_v[0] = g_jg_v[1] = 0;
    g_jg_dirty = true;
    for (int i = 840; i < 960; ++i) {
        tick(i);
        assert(!g_jg_live.load() && lookups == 44);
    }
    g_jg_v[0] = g_jg_v[1] = 1;
    g_jg_dirty = true;
    assert(trace(960) == recovered && lookups == 48);
    puts("PASS 10 scans in 600 missing frames, silent recovery, 240 matching poses, disabled idle");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "bounce_retry"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all", "-x", "c++", "-", "-o", exe],
                   input=code, text=True, check=True)
    subprocess.run([exe], cwd=tmp, check=True)
