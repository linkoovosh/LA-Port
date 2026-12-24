#pragma once
// Whose body a look's text was made on. The text does not say it itself: the person it sits on does, and with nobody
// chosen, the pieces made for one sex only.
namespace look_body {
struct Count {
    int person = 0;          // the person's sex: 1 a woman, 2 a man, 0 nobody or not known
    int hers = 0, his = 0;   // pieces only she, only he can wear
};
// 1 a woman's, 2 a man's, 0 it cannot be told. One piece of the other sex tells nothing: it can be picked on purpose.
constexpr int of(const Count& c)
{
    if (c.person) return c.person;
    return c.hers >= c.his + 2 ? 1 : c.his >= c.hers + 2 ? 2 : 0;
}
constexpr bool other(const Count& c, int played) { return of(c) && played && of(c) != played; }
}  // namespace look_body
