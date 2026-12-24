#include "../source/src/sunny_spot.hpp"
#include <algorithm>
#include <cstdio>
#include <vector>
using sunny::P;
struct Box { P lo, hi; };
// The nearest point where the line enters a box (as the game's probe answers).
static int cast(const std::vector<Box>& w, const P& a, const P& b, P* at)
{
    float best = 2.f;
    for (const Box& x : w) {
        float t0 = 0, t1 = 1;
        for (int i = 0; i < 3; ++i) {
            const float d = b[i] - a[i];
            if (std::fabs(d) < 1e-6f) { if (a[i] < x.lo[i] || a[i] > x.hi[i]) t1 = -1; continue; }
            const float p = (x.lo[i] - a[i]) / d, q = (x.hi[i] - a[i]) / d;
            t0 = std::max(t0, std::min(p, q)), t1 = std::min(t1, std::max(p, q));
        }
        if (t0 <= t1) best = std::min(best, t0);
    }
    if (best > 1.f) return 0;
    if (at) for (int i = 0; i < 3; ++i) (*at)[i] = a[i] + (b[i] - a[i]) * best;
    return 1;
}
int main()
{
    int bad = 0;
    const auto is = [&](bool ok, const char* what) { if (!ok) ++bad, std::printf("NO: %s\n", what); };
    const Box street{{-500, -500, -1}, {500, 500, 0}};
    const auto look = [](const std::vector<Box>& w) { return sunny::find({0, 0, 1}, [&](const P& a, const P& b, P* at) { return cast(w, a, b, at); }); };
    auto s = look({street});
    is(s.found && s.x == 0 && s.y == 0, "in the open they stay in their own place");
    // A roof over the player, open street to the south.
    const Box roof{{-60, -10, 6}, {60, 80, 7}};
    s = look({street, roof});
    is(s.found && s.y < -10, "under a roof: out from under it");
    is(s.found && std::hypot(s.x, s.y) < 30, "and not far");
    is(std::fabs(s.up) < 0.01f, "on the same ground");
    // The open side is the north: the roof is between them and the sun there, close to its edge.
    s = look({street, {{-60, -80, 6}, {60, 10, 7}}});
    is(s.found && s.y > 10 + 7, "the sun has to reach them past the edge of the roof");
    s = look({street, {{-90, -90, 6}, {90, 90, 7}}});
    is(!s.found, "a roof everywhere: nowhere, they stay in their own place");
    s = look({street, roof, {{-90, -90, 0}, {90, -11, 5}}});
    is(!s.found, "nor on top of a building");
    // A wall right behind the nearest place, a calm one a little further.
    s = look({street, {{-3, 6, 0}, {3, 7, 9}}});
    is(s.found && (s.x != 0 || s.y != 0) && std::hypot(s.x, s.y) < 20, "a calm background is worth a few steps");
    s = sunny::find({0, 0, 1}, [](const P&, const P&, P*) { return -1; });
    is(!s.found && s.rays == 1 && s.mute == 1, "no answer from the game: nothing is tried further");
    s = look({street, roof});
    is(s.rays < 1500, "not many rays");
    is(sunny::lamp(12, false) > sunny::lamp(12, true) && sunny::lamp(12, true) > sunny::lamp(23, false), "the shade of the day needs the most, the night the least");
    std::printf("%s, rays under a roof: %d\n", bad ? "NO" : "ok", s.rays);
    return bad != 0;
}
