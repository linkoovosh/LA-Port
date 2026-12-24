// Hair collision inputs for 1.0.2.1. Also compiled by tests/hat_hair.cpp.
// All addresses are read through rd/safe_read. No native calls, mutable wardrobe maps
// or script state on the animation threads.
namespace hairbound {
constexpr size_t bytes = 0x90;
constexpr uint32_t hats = 0x9925c067, helmets = 0x119f1244; // joaat("hats"), joaat("helmets")

// Use the draw handler's equipped array. The mask at appearance +0x384
// selects strand-bearing pieces in hc_walk. The MID Modern Cap has no
// strands and its bit stays clear even while the cap is being drawn.
uint32_t headwear(uintptr_t handler)
{
    uintptr_t app = 0, pieces = 0;
    uint32_t n = 0;
    if (handler < 0x10000 || !rd(handler + 0x150, app) || app < 0x10000 ||
        !rd(app + 0x1C, n) || !n || n > 224 || !rd(app + 0x20, pieces) || pieces < 0x10000)
        return 0;
    for (uint32_t i = 0; i < n; ++i) {
        const uintptr_t piece = pieces + size_t(i) * 0x110;
        uint32_t slot = 0, item = 0;
        if (!rd(piece + 0x1C, slot)) return 0;
        if (slot != hats && slot != helmets && slot != 0xb8f8d0ae) continue;
        if (!rd(piece + 0x10, item)) return 0;
        if (!item || item == 0xffffffffu) continue;
        uint32_t place = slot;
        if (place == 0xb8f8d0ae) { // shared with masks. Require a known hat in this slot.
            for (const auto& p : wd::PIECES)
                if (p.h == item && p.cat == 17) {
                    place = hats;
                    break;
                }
        }
        if (place != hats && place != helmets) continue;
        uintptr_t live = 0, array = 0;
        uint32_t count = 0, liveSlot = 0, liveItem = 0;
        if (rd(handler + 0x150, live) && live == app && rd(app + 0x20, array) && array == pieces &&
            rd(app + 0x1C, count) && count == n && rd(piece + 0x1C, liveSlot) && liveSlot == slot &&
            rd(piece + 0x10, liveItem) && liveItem == item)
            return place;
        return 0;
    }
    return 0;
}

float value(const uint8_t* p, size_t off)
{
    float v;
    memcpy(&v, p + off, sizeof v);
    return v;
}

// SKEL_Head in defaultmale_mr1_000_bounds and defaultfemale_fr1_000_bounds.
// Match all three original dimensions, not just a common 10 cm radius.
// In particular the female small radius is 77.5 mm, not the rounded 78.
bool head(float rp, float rn, float length)
{
    return (rp == 0.100f && rn == 0.080f && length == 0.090f) ||
           (rp == 0.095f && rn == 0.0775f && length == 0.080f);
}

// Construct a private input for one synchronous game call. The game owns the
// destination, orientation, translation, bone scale and choice of hair variant.
bool make(uint8_t* out, uintptr_t cap, int kind, float size, uintptr_t handler, uint32_t& worn)
{
    worn = 0;
    if (!(size >= 0.8f && size <= 1.25f) || size == 1.f || cap < 0x10000 ||
        (kind != 1 && kind != 2) || !safe_read(cap, out, bytes) || out[0x10] != kind)
        return false;
    const float rp = value(out, kind == 2 ? 0x70 : 0x2C);
    const float rn = value(out, kind == 2 ? 0x74 : 0x2C);
    if (!(rp > 0.005f && rp < 0.5f && rn > 0.005f && rn < 0.5f)) return false;
    auto mul = [&](size_t off) {
        const float v = value(out, off) * size;
        memcpy(out + off, &v, sizeof v);
    };
    mul(0x14);
    for (int k = 0; k < 3; ++k) {
        mul(0x20 + 4*k);
        mul(0x30 + 4*k);
    }
    if (kind == 1) {
        mul(0x2C);
    } else {
        mul(0x70);
        mul(0x74);
        // +0x4EE46A6..46DE calculates axial span from rp + rn + length,
        // then subtracts the scaled radii. Scaling only the radii leaves
        // the ends at stock separation under the hat. Keep bare hair as-is.
        if (handler && head(rp, rn, value(out, 0x78))) {
            worn = headwear(handler);
            if (worn) mul(0x78);
        }
    }
    return true;
}

// The script thread publishes only on a target change. Never pair a previous
// person's size with a new pointer. A rebuild in flight skips one substitution.
struct Target {
    std::atomic<unsigned> seq{0};
    std::atomic<uintptr_t> ped{0}, draw{0};
    std::atomic<float> scale{0};

    void set(uintptr_t p, float s)
    {
        uintptr_t h = 0;
        if (!p || !(s >= 0.8f && s <= 1.25f) || s == 1.f || !rd(p + 0x28, h) || h < 0x10000) {
            p = h = 0;
            s = 0;
        }
        if (ped.load() == p && draw.load() == h && scale.load() == s) return;
        ++seq;
        ped.store(p);
        draw.store(h);
        scale.store(s);
        ++seq;
    }

    float get(uintptr_t p, uintptr_t h) const
    {
        const unsigned before = seq.load();
        if ((before & 1) || !p || !h || ped.load() != p || draw.load() != h) return 0;
        const float s = scale.load();
        return seq.load() == before ? s : 0;
    }
};
} // namespace hairbound
