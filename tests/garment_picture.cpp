// The picture an imported garment gets of its own, and what the converter does when one of its steps fails (run by
// tests/garment_picture.py). The converter's own source is compiled in. MODMEE_TEST_FAULT="<step> <kind>" makes a step fail:
// limbs (the new way of fitting; kind lost: it ends well, but a point is no number), bake (making the picture), recolour (the
// player's colours in it).
#include "garment_studio/gs_limbs.hpp"
#include <cstdlib>
#include <iostream>

static std::string asked(const char* step)
{
    const char* set = std::getenv("MODMEE_TEST_FAULT");
    const std::string want = set ? set : "", kind = want.substr(std::min(want.size(), want.find(' ') + 1));
    return want == std::string(step) + " " + kind ? kind : "";
}
static void fault(const char* step)
{
    const std::string kind = asked(step);
    if (kind.empty() || kind == "lost")
        return;
    if (kind == "range")
        throw std::out_of_range("test");
    if (kind == "memory")
        throw std::bad_alloc();
    if (kind == "cancel")
        throw mgs::Cancelled();
    mgs::fail("test");
}
namespace mgs::limbs {
template <class... A>
auto net_or_fault(A&&... a)
{
    fault("limbs");
    return net_of(std::forward<A>(a)...);
}
}  // namespace mgs::limbs
#define net_of net_or_fault
#include "garment_studio/gs_fit.hpp"
namespace mgs::fit {
template <class... A>
void on_limbs_or_lost(Work& w, A&&... a)
{
    on_limbs(w, std::forward<A>(a)...);
    if (asked("limbs") == "lost")
        w.pos.at(0)[2] = std::numeric_limits<float>::quiet_NaN();
}
}  // namespace mgs::fit
#define on_limbs on_limbs_or_lost
#include "garment_studio/gs_atlas.hpp"
namespace mgs::atlas {
template <class... A>
auto bake_or_fault(A&&... a)
{
    fault("bake");
    return bake(std::forward<A>(a)...);
}
template <class... A>
auto recolour_or_fault(A&&... a)
{
    fault("recolour");
    return recolour(std::forward<A>(a)...);
}
}  // namespace mgs::atlas
#define bake bake_or_fault
#define recolour recolour_or_fault
#define main converter
#include "garment_studio/helper_main.cpp"
#undef main

namespace {
using namespace mgs;
constexpr uint32_t SIDE = atlas::SIDE;
int wrong = 0;
void check(bool ok, const std::string& what)
{
    std::cout << (ok ? "PASS " : "FAIL ") << what << "\n" << std::flush;
    wrong += !ok;
}

// soft colours that go on over the edges, so that a small shift changes little
image::Picture soft(uint32_t w, uint32_t h, float turn)
{
    image::Picture p;
    p.w = w, p.h = h, p.px.resize(size_t(w) * h);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            const float a = (float(x) + .5f) / float(w) * 6.2831853f, b = (float(y) + .5f) / float(h) * 6.2831853f;
            auto c = [](float v) { return uint8_t(std::lround(128 + 90 * v)); };
            p.px[size_t(y) * w + x] = {c(std::sin(a + turn)), c(std::cos(b + turn)), c(std::sin(a + b + turn)), 255};
        }
    return p;
}

struct Cloth {
    Work w;
    std::vector<image::Picture> pictures;
    colour::Input in;
    Cloth() { w.any_uv = true; }
    uint16_t part(int picture, std::array<uint8_t, 3> colour)
    {
        in.picture_of_part.push_back(picture), in.colour_of_part.push_back(colour);
        return uint16_t(in.colour_of_part.size() - 1);
    }
    uint32_t point(const V3& p, const V2& uv, uint16_t part)
    {
        w.pos.push_back(p), w.nrm.push_back({0, 1, 0}), w.uv.push_back(uv), w.part.push_back(part);
        return uint32_t(w.pos.size() - 1);
    }
    // a flat piece of n by n squares, half a metre wide, that shows the picture from lo to hi
    void sheet(uint16_t part, int n, V2 lo, V2 hi, float x)
    {
        const uint32_t first = uint32_t(w.pos.size());
        for (int j = 0; j <= n; ++j)
            for (int i = 0; i <= n; ++i) {
                const float a = float(i) / float(n), b = float(j) / float(n);
                point({x + a / 2, 0, 1 + b / 2}, {lo[0] + (hi[0] - lo[0]) * a, lo[1] + (hi[1] - lo[1]) * b}, part);
            }
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i) {
                const uint32_t a = first + uint32_t(j * (n + 1) + i), b = a + 1, c = a + uint32_t(n) + 1, d = c + 1;
                for (uint32_t v : {a, b, c, b, d, c})
                    w.idx.push_back(v);
            }
    }
    // `n` faces of their own, each over (nearly) all of the picture's part from lo to hi
    void stack(uint16_t part, int n, V2 lo, V2 hi)
    {
        for (int i = 0; i < n; ++i) {
            const float s = float(i % 97) * 1e-5f, x = float(i % 200) * .004f, z = 1 + float(i / 200) * .004f;
            const V2 q[4] = {{lo[0] + s, lo[1]}, {hi[0], lo[1] + s}, {hi[0] - s, hi[1]}, {lo[0], hi[1] - s}};
            const uint32_t a = point({x, 0, z}, q[i % 4], part);
            point({x + .004f, 0, z}, q[(i + 1) % 4], part), point({x, 0, z + .004f}, q[(i + 2) % 4], part);
            w.idx.insert(w.idx.end(), {a, a + 1, a + 2});
        }
    }
    void tint(size_t from, size_t to, std::array<uint8_t, 3> c)
    {
        w.tint.resize(w.pos.size(), {255, 255, 255});
        std::fill(w.tint.begin() + long(from), w.tint.begin() + long(to), c);
    }
    bc1::Picture bake(std::string& how, const Job& job = {})  // (the name goes through the switch above)
    {
        in.pictures = &pictures;
        colour::sample(w, in);
        return atlas::bake(w, in, job, how);
    }
};

// How far the picture is from what the file paints, at three places in each triangle from `from` on: the mean and the worst, of 255
std::array<double, 2> off(const Cloth& c, const Work& was, const bc1::Picture& im, size_t from = 0, size_t to = SIZE_MAX)
{
    double sum = 0, worst = 0;
    size_t n = 0;
    for (size_t t = from; t < std::min(to, was.triangles()); ++t)
        for (const V3& B : {V3{.34f, .33f, .33f}, V3{.7f, .2f, .1f}, V3{.1f, .2f, .7f}}) {
            V2 a{0, 0}, b{0, 0};
            const uint32_t *T = &was.idx[t * 3], *N = &c.w.idx[t * 3];
            for (size_t i = 0; i < 3; ++i)
                for (size_t k = 0; k < 2; ++k)
                    a[k] += was.uv[T[i]][k] * B[i], b[k] += c.w.uv[N[i]][k] * B[i];
            const auto* pic = colour::picture(was, c.in, T[0], true);
            const auto shows = pic ? pic->at(a[0], a[1]) : std::array<uint8_t, 4>{255, 255, 255, 255};
            const V3 tint = was.tint.empty() ? V3{1, 1, 1} : colour::tint_at(was, T, B.data());
            const auto& mine = im[size_t(std::clamp(int(b[1] * SIDE), 0, int(SIDE) - 1)) * SIDE + size_t(std::clamp(int(b[0] * SIDE), 0, int(SIDE) - 1))];
            double d = 0;
            for (size_t k = 0; k < 3; ++k)
                d += std::fabs(double(bc1::stored(bc1::linear(shows[k]) * bc1::linear(c.in.colour_of_part[was.part[T[0]]][k]) * bc1::linear(uint8_t(std::lround(tint[k] * 255))))) - mine[k]) / 3;
            sum += d, worst = std::max(worst, d), ++n;
        }
    return {sum / double(std::max<size_t>(n, 1)), worst};
}
std::string said(const std::array<double, 2>& d) { return " (off by " + fmt("%.1f", d[0]) + " of 255, at most " + fmt("%.1f", d[1]) + ")"; }

void layouts()
{
    std::string how;
    {
        Cloth c;
        c.pictures = {soft(256, 256, 0)};
        c.sheet(c.part(0, {255, 255, 255}), 30, {0, 0}, {1, 1}, 0);
        const Work was = c.w;
        const auto im = c.bake(how);
        const auto d = off(c, was, im);
        check(im.size() == size_t(SIDE) * SIDE && d[0] < 2 && d[1] < 8 && how == "the file's own picture" && c.w.uv == was.uv, "one picture, its layout inside it: kept as it is" + said(d));
    }
    {
        Cloth c;
        c.pictures = {soft(128, 128, 1)};
        c.sheet(c.part(0, {200, 255, 120}), 30, {-1.5f, 2.25f}, {3.5f, 5.25f}, 0);
        const Work was = c.w;
        const auto im = c.bake(how);
        const auto d = off(c, was, im);
        check(!im.empty() && d[0] < 3 && d[1] < 12, "a picture repeated five times across and three times up" + said(d));
    }
    {
        Cloth c;
        c.pictures = {soft(256, 128, 0), soft(64, 64, 2), soft(300, 200, 4)};
        c.sheet(c.part(0, {255, 255, 255}), 20, {0, 0}, {1, 1}, 0);
        c.sheet(c.part(1, {255, 180, 90}), 20, {0, 0}, {4, 4}, 1);
        c.sheet(c.part(2, {255, 255, 255}), 20, {.2f, .3f}, {.6f, .9f}, 2);
        c.sheet(c.part(-1, {30, 160, 60}), 20, {0, 0}, {1, 1}, 3);
        c.tint(21 * 21, 2 * 21 * 21, {90, 200, 255});
        const Work was = c.w;
        const auto im = c.bake(how);
        const auto d = off(c, was, im);
        check(!im.empty() && d[0] < 3 && d[1] < 16, "three pictures, one of them under painted points, and a plain colour side by side" + said(d));
    }
}

// Files in which every face shows all of the picture: the step that went over each face's place took minutes.
void stacked()
{
    constexpr int N = 30000;
    std::string how;
    {
        Cloth c;
        c.pictures = {soft(256, 256, 0)};
        c.stack(c.part(0, {255, 255, 255}), N, {0, 0}, {1, 1});
        const Work was = c.w;
        const auto im = c.bake(how);
        const auto d = off(c, was, im);
        check(!im.empty() && d[0] < 2 && d[1] < 8, "30000 faces that each show the whole picture: shown as in the file" + said(d));
        Fitted f;
        f.uv = c.w.uv, f.idx = c.w.idx, f.region.assign(f.uv.size(), 0);
        f.auto_colours = {{128, 128, 128}}, f.colours = {{60, 120, 200}};
        auto other = im;
        check(atlas::recolour(other, f) && other != im, "another colour for all of them");
    }
    {
        // two hundred small faces beside them, painted: the small ones are painted first
        Cloth c;
        c.pictures = {soft(256, 256, 0)};
        const uint16_t p = c.part(0, {255, 255, 255});
        c.sheet(p, 10, {.70f, .10f}, {.95f, .35f}, 0);
        const size_t small = c.w.pos.size(), faces = c.w.triangles();
        c.stack(p, N, {0, 0}, {.6f, 1});
        c.tint(0, small, {255, 120, 40});
        c.tint(small, c.w.pos.size(), {60, 220, 255});
        const Work was = c.w;
        const auto im = c.bake(how);
        const auto d = off(c, was, im, 0, faces);
        check(!im.empty() && d[0] < 3 && d[1] < 12, "painted faces over each other: the small ones beside them show their paint" + said(d));
        // another colour: what lies beyond the faces that were looked at stays
        Fitted f;
        f.uv = c.w.uv, f.idx = c.w.idx, f.region.assign(f.uv.size(), 0);
        f.auto_colours = {{128, 128, 128}}, f.colours = {{60, 120, 200}};
        auto other = im;
        const bool any = atlas::recolour(other, f);
        const size_t beyond = size_t(SIDE) * 1800 + 2000, on = size_t(SIDE) * 1000 + 600;
        check(any && other[beyond] == im[beyond] && other[on] != im[on], "a place that no face was looked at for keeps its colour");
    }
}

void order()
{
    auto small = [](size_t t, std::array<V2, 3>& p) {
        const float x = float(t % 100) * 20, y = float(t / 100) * 20;
        p = {V2{x, y}, V2{x + 15, y}, V2{x, y + 15}};
        return t % 7 != 0;
    };
    bool all = false;
    const auto a = atlas::in_time(5000, 3, small, all);
    check(all && a.size() == 5000 - 715 && std::is_sorted(a.begin(), a.end()), "ordinary faces: every one, in their order");
    auto mixed = [](size_t t, std::array<V2, 3>& p) {
        const float s = t % 2 ? float(SIDE) : 10.f + float(t % 90);
        p = {V2{0, 0}, V2{s, 0}, V2{0, s}};
        return true;
    };
    const auto b = atlas::in_time(4000, 0, mixed, all);
    double looks = 0;
    std::array<V2, 3> p{};
    size_t little = 0;
    for (const size_t t : b)
        mixed(t, p), looks += atlas::frame_of(p, 0).size(), little += t % 2 == 0;
    check(!all && little == 2000 && b.size() > 2050 && b.size() < 2100 && looks <= atlas::MOST_LOOKS, "faces over faces: all small ones and as many large ones as the time allows (" + std::to_string(b.size()) + " of 4000)");
}

void colours()
{
    Cloth c;
    c.pictures = {soft(256, 256, 0)};
    const uint16_t p = c.part(0, {255, 255, 255});
    c.sheet(p, 12, {.05f, .05f}, {.40f, .95f}, 0);
    const size_t first = c.w.pos.size(), faces = c.w.triangles();
    c.sheet(p, 12, {.60f, .05f}, {.95f, .95f}, 1);
    std::string how;
    const auto im = c.bake(how);
    Fitted f;
    f.uv = c.w.uv, f.idx = c.w.idx, f.region.assign(f.uv.size(), 0);
    std::fill(f.region.begin() + long(first), f.region.end(), uint8_t(1));
    f.auto_colours = {{128, 128, 128}, {128, 128, 128}}, f.colours = f.auto_colours;
    auto other = im;
    check(!atlas::recolour(other, f) && other == im, "no colour chosen: the picture stays");
    f.colours[1] = {60, 90, 200};
    check(atlas::recolour(other, f), "a colour chosen for one of two regions");
    size_t same = 0, moved = 0;
    double worst = 0;
    const V3 by = sub(colour::seen(f.colours[1]), colour::seen(f.auto_colours[1]));
    for (size_t t = 0; t < f.triangles(); ++t) {
        V2 at{0, 0};
        for (size_t i = 0; i < 3; ++i)
            for (size_t k = 0; k < 2; ++k)
                at[k] += f.uv[f.idx[t * 3 + i]][k] / 3;
        const size_t i = size_t(at[1] * SIDE) * SIDE + size_t(at[0] * SIDE);
        if (t < faces)
            same += other[i] == im[i];
        else {
            moved += other[i] != im[i];
            const auto want = atlas::from_seen(add(colour::seen(im[i]), by));
            for (size_t k = 0; k < 3; ++k)
                worst = std::max(worst, std::fabs(double(want[k]) - other[i][k]));
        }
    }
    check(same == faces && moved == f.triangles() - faces && worst <= 1, "only that region changes, by the same step everywhere");
    // the file the game reads: what is written comes back, damaged ones are refused
    Job job;
    const auto levels = bc1::levels(other, job);
    const auto file = pool::write(levels, job);
    const auto back = pool::read(file.bytes);
    const auto seen = bc1::decode(back[0], SIDE);
    double d = 0;
    for (size_t i = 0; i < seen.size(); ++i)
        for (size_t k = 0; k < 3; ++k)
            d += std::fabs(double(seen[i][k]) - other[i][k]);
    d /= double(seen.size() * 3);
    check(back == levels && d < 3, "the picture file gives back what was written, close to the picture (" + fmt("%.1f", d) + " of 255)");
    size_t refused = 0, harmless = 0, taken = 0;
    std::mt19937 dice(7);
    for (int i = 0; i < 160; ++i) {
        auto bad = file.bytes;
        if (i % 4 == 3)
            bad.resize(dice() % bad.size());
        else {
            const size_t where = i % 4 == 0 ? dice() % 4096 : dice() % bad.size();
            for (size_t k = 0; k < (i % 4 == 2 ? 4u : 1u) && where + k < bad.size(); ++k)
                bad[where + k] = uint8_t(bad[where + k] ^ (1u << dice() % 8));
        }
        try {
            const auto got = pool::read(bad);
            ++(got == levels ? harmless : taken);
        } catch (const Error&) {
            ++refused;
        }
    }
    check(!taken && refused > 100, "160 damaged picture files: " + std::to_string(refused) + " refused, " + std::to_string(harmless) + " damaged where nothing is read");
}

void stops()
{
    Cloth c;
    c.pictures = {soft(64, 64, 0)};
    c.sheet(c.part(0, {255, 255, 255}), 8, {0, 0}, {1, 1}, 0);
    std::atomic<bool> stop{true};
    Job job;
    job.cancel = &stop;
    std::string how;
    bool seen = false;
    try {
        c.bake(how, job);
    } catch (const Cancelled&) {
        seen = true;
    }
    check(seen, "cancelled while the picture is made");
    check(reason(std::bad_alloc()) == "it needs more memory than allowed" && reason(Error("why")) == "why" && reason(std::out_of_range("x")) == "internal error: x", "what a failed step says");
}
}  // namespace

int main(int n, char** a)
{
    const std::string what = n > 1 ? a[1] : "";
    const std::map<std::string, void (*)()> cases{{"layouts", layouts}, {"stacked", stacked}, {"order", order}, {"colours", colours}, {"stops", stops}};
    if (const auto it = cases.find(what); it != cases.end()) {
        it->second();
        return wrong ? 1 : 0;
    }
    return converter(n, a);
}
