#pragma once
#include <algorithm>
#include <iterator>
#include "people_slots.inc"

// A captured slot can identify a missing part. It never authorizes inserting
// that part, changing its owner or treating an unknown model as an adult.
namespace appearance_slots {
inline uint32_t baked_slot(uint32_t h)
{
    const auto end = std::end(ps::PIECES);
    const auto it = std::lower_bound(std::begin(ps::PIECES), end, h,
                                    [](const auto& row, uint32_t key) { return row.h < key; });
    return it != end && it->h == h ? it->slot : 0;
}
}
