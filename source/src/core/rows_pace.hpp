#pragma once
#include <cstdint>
#include <string>
#include <type_traits>

// When the rows of F5 are built again (rows_once). To build them is the dearest thing the open menu does: a clothes
// page has up to a thousand of them, and up to 0.42.2 they were built twice in every picture, once more for every
// movement of the mouse, and compared with what was there - to find nothing new in nearly all of them.
//
// Now a tick that was asked for nothing leaves the rows alone. They are built again
//   - at once, when anything was asked: a key, a button, a click (whatever that does stands on the screen in the same tick);
//   - at once, when one of the things in the sign changed (cc_rows_sign: the character, the page, the note, the wardrobe's
//     count of changes, the try-on, the curtain ...);
//   - and 0.1 s after the last time in any case: a line that changes by itself is never older than that.
namespace modmee {
struct RowsPace {
    static constexpr double EVERY = 0.1;  // s
    double made = -1;    // when the rows on the screen were built
    uint64_t sign = 0;   // the state they were built from
    bool held = true;    // a key or button was down when the keys were read last: that it was let go has to be read too
    uint32_t builds = 0, ticks = 0;  // (the log: how often the rows were built, in how many ticks)
    // may the rows stay as they are? due: a moment something waits for (a piece rested on is tried on after 0.3 s)
    bool rest(double now, uint64_t s, bool asked, double due = 0) const
    {
        return !asked && made >= 0 && s == sign && now >= made && now - made < EVERY && !(due > made && now >= due);
    }
    void built(double now, uint64_t s) { made = now, sign = s; }
    void forget() { made = -1; }
};
// What the rows were built from, as one number (FNV-1a over the values given).
struct RowsSign {
    uint64_t value = 1469598103934665603ull;
    void bytes(const void* p, size_t n)
    {
        for (const auto* b = static_cast<const unsigned char*>(p); n; --n, ++b)
            value = (value ^ *b) * 1099511628211ull;
    }
    template <class T>
    RowsSign& operator<<(const T& x)
    {
        if constexpr (std::is_convertible_v<const T&, const std::string&>) {
            const std::string& s = x;
            bytes(s.data(), s.size());
            value = (value ^ 0xffu) * 1099511628211ull;  // (the end of a text counts: "ab" "c" is not "a" "bc")
        } else {
            static_assert(std::is_arithmetic_v<T> || std::is_enum_v<T>);
            bytes(&x, sizeof x);
        }
        return *this;
    }
};
}
