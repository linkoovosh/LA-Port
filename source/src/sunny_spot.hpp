#pragma once
// LinkoArts (fork): where the editor's copy stands. In the played character's own place it stood under a roof, in the
// shade, before a bright street. Near by is looked for level ground under the open sky, clear towards the noon sun (in
// this map it is in the south), with room for the camera. No natives here: the caller gives the ray.
#include <array>
#include <cmath>
#include <functional>
namespace sunny {
using P = std::array<float, 3>;
// The first thing on the way from a to b: 1 and where, 0 nothing, -1 the game gave no answer.
using Ray = std::function<int(const P& a, const P& b, P* at)>;
constexpr float SOUTH = 3.14159265f;  // the heading that looks there, radians (0: north)
// How much stronger than the editor's own the lamps have to be: next to the day they were not to be seen, and at night
// that much would burn the face out.
inline float lamp(int hour, bool sun) { return hour < 7 || hour >= 19 ? 1.f : sun ? 4.f : 12.f; }
struct Spot {
    bool found = false;
    float x = 0, y = 0, up = 0;  // up: its ground above the player's
    int rays = 0, mute = 0;
};
inline Spot find(const P& me, const Ray& ask, float most = 48.f)
{
    Spot s;
    const auto ray = [&](const P& a, const P& b, P* at = nullptr) {
        const int r = ask(a, b, at);
        ++s.rays, s.mute += r < 0;
        return r;
    };
    const auto ground = [&](float x, float y, float from, float to, float& z) {
        P at{};
        if (ray({x, y, from}, {x, y, to}, &at) != 1) return false;
        z = at[2];
        return true;
    };
    float mine = 0;
    if (!ground(me[0], me[1], me[2] + 0.3f, me[2] - 4.f, mine)) return s;
    const auto good = [&](float x, float y, float& z, bool calm) {
        // From high above, so that a roof is what is met; a roof, a car, a hill or the sea bed is not level with the player.
        if (!ground(x, y, mine + 40.f, mine - 6.f, z) || std::fabs(z - mine) > 1.5f) return false;
        for (const auto& d : {P{1.2f, 0, 0}, P{-1.2f, 0, 0}, P{0, 1.2f, 0}, P{0, -1.2f, 0}}) {
            float n = 0;
            if (!ground(x + d[0], y + d[1], z + 4.f, z - 2.f, n) || std::fabs(n - z) > 0.25f) return false;
        }
        const P head{x, y, z + 1.65f}, waist{x, y, z + 0.8f};
        const auto clear = [&](const P& from, float dx, float dy, float dz) { return ray(from, {from[0] + dx, from[1] + dy, from[2] + dz}) == 0; };
        // The sky towards the sun, wide enough for an hour or two either way.
        for (const auto& d : {P{0, -5, 40}, P{0, -23, 33}, P{0, -35, 20}, P{-20, -20, 28}, P{20, -20, 28}, P{25, 0, 31}, P{-25, 0, 31}})
            if (!clear(head, d[0], d[1], d[2])) return false;
        // The camera: in front, and round.
        for (const auto& d : {P{0, -7, 0}, P{-3, -6, 0}, P{3, -6, 0}, P{3, 0, 0}, P{-3, 0, 0}, P{0, 3, 0}})
            if (!clear(head, d[0], d[1], d[2]) || !clear(waist, d[0], d[1], d[2])) return false;
        // What is behind them: nothing close.
        return !calm || (clear(head, 0, 14, 0) && clear(head, -5, 13, 0) && clear(head, 5, 13, 0));
    };
    float last = most;
    for (float r = 0; r <= last; r += 4.f) {
        const int around = r == 0 ? 1 : 16;
        for (int i = 0; i < around; ++i) {
            const float a = static_cast<float>(i) * 6.2831853f / static_cast<float>(around);
            const float x = me[0] + std::sin(a) * r, y = me[1] + std::cos(a) * r;
            float z = 0;
            const bool calm = good(x, y, z, true);
            if (!calm && (s.found || !good(x, y, z, false))) continue;
            s.found = true, s.x = x, s.y = y, s.up = z - mine;
            if (calm) return s;
            last = std::fmin(most, r + 16.f);  // the nearest one will do, unless a calm background is some steps away
        }
    }
    return s;
}
}  // namespace sunny
