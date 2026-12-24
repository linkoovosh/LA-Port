#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// The game can keep an imported character's own maximum even when a new
// maximum is requested. Entry copied health in points. Return only the change
// in those points, respecting any current story value and its own limit.
inline int bs_return_hp(int storyHp, int storyMax, int bodyHp, int bodyMax, int importStartHp)
{
    if (importStartHp > 0 && storyHp > 0) {
        const int64_t changed = int64_t(storyHp) + bodyHp - importStartHp;
        return static_cast<int>(std::clamp<int64_t>(changed, 1, storyMax));
    }
    return std::clamp(static_cast<int>(std::lround(static_cast<double>(bodyHp) * storyMax / bodyMax)), 1, storyMax);
}
