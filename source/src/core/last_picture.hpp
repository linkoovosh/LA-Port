#pragma once
// What the window of F5 shows, as Windows was last given it (panel_dirty). A redraw compares its picture with this one and
// hands over the rectangle that differs, or nothing. Own memory only, no Windows (tests/panel_part.py).
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
namespace modmee {
struct PicBox {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // x1, y1: one past the last
    bool empty() const { return x0 >= x1 || y0 >= y1; }
    int64_t points() const { return empty() ? 0 : static_cast<int64_t>(x1 - x0) * (y1 - y0); }
};
class LastPicture {
    std::vector<uint32_t> px;
    int W = 0, H = 0;

public:
    bool fits(int w, int h) const { return w == W && h == H && !px.empty(); }
    void forget()
    {
        std::vector<uint32_t>().swap(px);
        W = H = 0;
    }
    // The smallest rectangle around every point that differs, looked for in the columns before `cols` only (the caller
    // drew nothing right of them); empty: the same picture. Without a kept picture of this size: all of it.
    PicBox changed(const uint32_t* now, int w, int h, int cols) const
    {
        if (!now || w <= 0 || h <= 0)
            return {};
        if (!fits(w, h))
            return {0, 0, w, h};
        cols = std::clamp(cols, 0, w);
        const auto differs = [&](int y, int a, int b) {
            const size_t at = static_cast<size_t>(y) * w + a;
            return b > a && std::memcmp(now + at, px.data() + at, static_cast<size_t>(b - a) * 4) != 0;
        };
        int top = 0, bottom = h;
        while (top < h && !differs(top, 0, cols))
            ++top;
        if (top == h)
            return {};
        while (!differs(bottom - 1, 0, cols))
            --bottom;
        int left = cols, right = 0;
        for (int y = top; y < bottom; ++y) {  // only what lies outside the box so far can make it wider
            const uint32_t *a = now + static_cast<size_t>(y) * w, *b = px.data() + static_cast<size_t>(y) * w;
            if (differs(y, 0, left)) {
                int x = 0;
                while (a[x] == b[x])
                    ++x;
                left = x;
            }
            if (differs(y, right, cols)) {
                int x = cols;
                while (a[x - 1] == b[x - 1])
                    --x;
                right = x;
            }
        }
        return {left, top, right, bottom};
    }
    // This part of the picture is on the screen now. A picture of another size is kept whole.
    void keep(const uint32_t* now, int w, int h, const PicBox& box)
    {
        if (!fits(w, h)) {
            px.assign(now, now + static_cast<size_t>(w) * h);
            W = w, H = h;
            return;
        }
        for (int y = box.y0; y < box.y1; ++y) {
            const size_t at = static_cast<size_t>(y) * w + box.x0;
            std::memcpy(px.data() + at, now + at, static_cast<size_t>(box.x1 - box.x0) * 4);
        }
    }
};
}  // namespace modmee
