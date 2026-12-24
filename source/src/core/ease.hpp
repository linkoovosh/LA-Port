#pragma once
// Movement by time (smooth_motion). The camera of F5 went a fixed share of its way in every picture: quick at 120
// pictures a second, slow at 30, and a picture that came late moved no further than one that came early, so an uneven
// picture rate was seen twice, in the pictures and in the movement. This is the share for the time that really passed:
// two short pictures go as far as one long one. Pure, no Windows (tests/smooth_motion.py).
#include <algorithm>
#include <cmath>
namespace modmee {
constexpr double EASE_RATE = 60.0;  // at this many pictures a second a share means what it says
constexpr double EASE_LONGEST = 0.25;  // seconds: after a longer stop the movement goes on from there, it does not jump
inline float share_of(float share, double seconds)
{
    if (share >= 1.f)
        return 1.f;
    if (!(share > 0.f) || !(seconds > 0.0))
        return 0.f;
    return static_cast<float>(1.0 - std::pow(1.0 - static_cast<double>(share), std::min(seconds, EASE_LONGEST) * EASE_RATE));
}
}  // namespace modmee
