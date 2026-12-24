// Synthetic standing actor with a head and two bent legs. hatframes.py supplies
// the editor callbacks. Only the game clock, rig update and frame capture are fake.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <immintrin.h>

namespace vise { struct NativeHandle {}; }
struct LARGE_INTEGER { long long QuadPart; };
long long ticks = 1000000;
void QueryPerformanceCounter(LARGE_INTEGER* t) { t->QuadPart = ticks; }
void QueryPerformanceFrequency(LARGE_INTEGER* t) { t->QuadPart = 1000000; }
uint32_t GetCurrentThreadId() { return 0; }

constexpr int bones = 9, head = 8, translation = 4 * bones, z = translation + 2;
constexpr int global = bones + 1;
constexpr uintptr_t owner = 0x100010;
constexpr float base = 0.3125f, headHeight = 0.68f;
struct alignas(16) Frame { float data[translation + 4]{}; };
Frame work[129], state, hair, raw;
alignas(16) float buf[2 * bones + 1][12]{};
uint16_t table[bones][6]{}, alternate[bones][6]{};
struct Skeleton {
    uintptr_t p = uintptr_t(buf);
    char pad[0x1d8 - sizeof(uintptr_t)]{};
    int n = bones;
} sk;
uintptr_t skel = uintptr_t(&sk), mapaddr = uintptr_t(table);
Frame* current = work;
bool capture = true;
bool hl_job_frame(uintptr_t s, uintptr_t& f, uintptr_t& m)
{
    if (s != skel || !capture) return false;
    f = uintptr_t(current);
    m = mapaddr;
    return true;
}
void update(uintptr_t);
uintptr_t g_base = uintptr_t(&update);
struct { uintptr_t rva = 0; } S_SKEL_UPDATE;
std::atomic<bool> g_knee_fix{true};

// PRODUCTION CALLBACKS

const char* scenario;
int tick = 0;
void check(bool ok, const char* what)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL %s at frame %d, %s\n", scenario, tick, what);
        std::exit(1);
    }
}
void expect(float actual, float wanted, const char* what)
{
    if (!(std::fabs(actual - wanted) < 0.00001f)) {
        std::fprintf(stderr, "FAIL %s at frame %d, %s expected %.3f mm, saw %.3f mm\n",
                     scenario, tick, what, wanted * 1000., actual * 1000.);
        std::exit(1);
    }
}
void update(uintptr_t)
{
    constexpr int parents[bones] = {-1, 0, 1, 2, 3, 1, 5, 6, 1};
    std::memcpy(buf[global], buf[0], sizeof buf[0]);
    for (int j = 1; j < bones; ++j) {
        float* out = buf[global + j];
        const float* p = buf[global + parents[j]];
        hl_qmul(p, buf[j], out);
        st_qrot(p, buf[j] + 4, out + 4);
        for (int k = 4; k <= 6; ++k) out[k] += p[k];
    }
}
void copy_frame(Frame& to, const Frame& from, uintptr_t who = owner)
{
    to = from;
    uintptr_t job[12]{};
    job[5] = uintptr_t(&to);
    job[6] = uintptr_t(&from);
    job[8] = 1;
    job[10] = sizeof(Frame);
    job[11] = who;
    hl_copyjob(uintptr_t(job));
}
void publish(uintptr_t map)
{
    uintptr_t job[9]{};
    job[5] = uintptr_t(current);
    job[6] = skel;
    job[7] = map;
    job[8] = owner;
    hl_posejob(uintptr_t(job));
}
void pose(float root = base)
{
    ticks += 16667;
    for (int j = 0; j < bones; ++j)
        std::memcpy(buf[j], current->data + 4 * j, 4 * sizeof(float));
    buf[0][6] = root;
    update(skel);
    hl_pose(skel);
    publish(mapaddr);
}
void expect_body(float lift)
{
    expect(buf[0][6] - base, lift, "body root lift");
    expect(buf[global + head][6] - base - headHeight, lift, "head lift");
}
void setup()
{
    auto& b = g_hlb[0];
    b.skel = skel;
    b.slot = 0;
    b.off = .217f;
    b.pelvis = 1;
    for (int i = 0; i < bones; ++i) {
        table[i][1] = 4 * i;
        raw.data[4 * i + 3] = 1;
    }
    table[0][0] = translation;
    std::memcpy(alternate, table, sizeof table);
    raw.data[z] = base;
    buf[head][6] = headHeight;
    for (int k = 0; k < 2; ++k) {
        const int thigh = k * 3 + 2;
        for (int j = 0; j < 3; ++j) {
            b.leg[k][j] = b.legb[k][j] = thigh + j;
            const float angle = j == 1 ? -.63f : .315f;
            raw.data[(thigh + j) * 4] = std::sin(angle);
            raw.data[(thigh + j) * 4 + 3] = std::cos(angle);
        }
        buf[thigh + 1][6] = -.50f;
        buf[thigh + 2][6] = -.48f;
    }
    state = *current = raw;
    pose();
    const float lift = b.now.load();
    check(lift > .05f, "fixture must start standing tall");
    expect_body(lift);
    expect(current->data[z] - base, lift, "initial frame lift");
}
void playback(bool rotate)
{
    const float fixed = g_hlb[0].now.load();
    // The first tick uses a known buffer to establish the state input.
    // Later ticks either keep it or rotate through 128 addresses twice.
    for (tick = 0; tick <= 256; ++tick) {
        if (rotate && tick) current = &work[1 + (tick - 1) % 128];
        const float previous = g_hlb[0].now.load();
        copy_frame(*current, state);
        expect(current->data[z], base, "movement input must be unraised");
        check(!std::memcmp(current->data, raw.data, translation * sizeof(float)),
              "leg rotations leaked into input");
        const Frame untouched = *current;
        copy_frame(state, *current);
        copy_frame(hair, *current);
        check(!std::memcmp(&untouched, current, sizeof(Frame)), "source changed during copy");
        expect(state.data[z] - base, previous, "stored lift");
        expect(hair.data[z] - base, previous, "hair lift");
        pose();
        expect_body(fixed);
        expect(current->data[z] - base, fixed, "posed working frame lift");
    }
}
int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    scenario = argv[1];
    const auto is = [](const char* s) { return !std::strcmp(scenario, s); };
    setup();
    if (is("stable") || is("rotating") || is("jobs")) {
        if (is("jobs")) capture = false;
        playback(!is("stable"));
    } else if (is("stale") || is("wrong-source")) {
        *current = raw;
        capture = false;
        if (is("stale")) {
            copy_frame(hair, *current);
            publish(mapaddr);
        } else {
            work[2] = raw;
            copy_frame(hair, work[2]);
        }
        pose();
        expect_body(0);
    } else if (is("owner") || is("map")) {
        *current = raw;
        if (is("map")) publish(uintptr_t(alternate));
        copy_frame(hair, *current, is("owner") ? owner + 1 : owner);
        check(!std::memcmp(&hair, &raw, sizeof(Frame)), "unrelated copy changed");
    } else if (is("capture") || is("mismatch")) {
        *current = raw;
        capture = !is("capture");
        if (is("mismatch")) current->data[z] += .033f;
        const Frame before = *current;
        pose();
        expect_body(0);
        check(!std::memcmp(&before, current, sizeof(Frame)), "unverified frame changed");
        capture = true;
        *current = raw;
        pose();
        check(g_hlb[0].now.load() > .002f, "no recovery on a valid pose");
        expect_body(current->data[z] - base);
    } else if (is("duplicate")) {
        const float prior = g_hlb[0].now.load();
        capture = false;
        hl_pose(skel);
        expect_body(prior);
        expect(g_hlb[0].now.load(), prior, "duplicate pose lift");
    } else {
        return 2;
    }
    std::printf("PASS %s\n", scenario);
}
