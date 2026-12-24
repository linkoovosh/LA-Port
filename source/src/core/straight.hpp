#pragma once
// LinkoArts (fork): the head looks straight ahead in the editor, or a face cannot be set up. The pose is held at a calm
// moment (editor_pose.inc) and the held head is turned here. Quaternions are x, y, z, w. GPL-3.0-or-later.
#include <array>
#include <cmath>
namespace modmee::straight {
using Quat = std::array<float, 4>;
using Vec = std::array<float, 3>;
inline Quat mul(const Quat& a, const Quat& b)
{
    return {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
            a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
}
inline Quat back(const Quat& q) { return {-q[0], -q[1], -q[2], q[3]}; }
inline Vec turn(const Quat& q, const Vec& v)
{
    const Quat r = mul(mul(q, {v[0], v[1], v[2], 0}), back(q));
    return {r[0], r[1], r[2]};
}
inline float dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vec cross(const Vec& a, const Vec& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
inline bool unit(Quat& q)
{
    const float n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!std::isfinite(n) || n < 0.5f || n > 2.f) return false;
    for (float& x : q) x /= n;
    return true;
}
struct Head {
    bool ok = false;
    Vec ahead{}, up{};        // the bone's own axes that point there, whatever bone it is
    float yaw = 0, pitch = 0, roll = 0;  // how it stands to the body, degrees: to the left, up, to the side
};
// `facing`: where the body looks, radians in the world. Not ok: turned so far that its axes cannot be told apart.
inline Head read(Quat world, float facing)
{
    Head h;
    if (!unit(world)) return h;
    const Vec f{std::cos(facing), std::sin(facing), 0}, z{0, 0, 1}, left{-f[1], f[0], 0};
    float bf = 0, bu = 0;
    for (int a = 0; a < 3; ++a)
        for (const float s : {1.f, -1.f}) {
            Vec e{};
            e[static_cast<size_t>(a)] = s;
            const Vec w = turn(world, e);
            if (dot(w, f) > bf) bf = dot(w, f), h.ahead = e;
            if (dot(w, z) > bu) bu = dot(w, z), h.up = e;
        }
    if (bf < 0.6f || bu < 0.6f || std::fabs(dot(h.ahead, h.up)) > 0.01f) return h;
    const Vec a = turn(world, h.ahead), u = turn(world, h.up);
    constexpr float D = 57.2957795f;
    h.yaw = std::atan2(dot(a, left), dot(a, f)) * D;
    h.pitch = std::asin(std::fmin(1.f, std::fmax(-1.f, a[2]))) * D;
    h.roll = std::asin(std::fmin(1.f, std::fmax(-1.f, dot(u, left)))) * D;
    h.ok = true;
    return h;
}
// The head's rotation to its parent bone with which it looks ahead, `pitch` degrees up.
inline bool ahead(Quat parent, const Head& h, float facing, float pitch, Quat& local)
{
    if (!h.ok || !unit(parent)) return false;
    const float p = pitch / 57.2957795f, cp = std::cos(p), sp = std::sin(p), cf = std::cos(facing), sf = std::sin(facing);
    const Vec f{cf * cp, sf * cp, sp}, u{-cf * sp, -sf * sp, cp}, s = cross(f, u), as = cross(h.ahead, h.up);
    float m[3][3];
    for (size_t r = 0; r < 3; ++r)
        for (size_t c = 0; c < 3; ++c) m[r][c] = f[r] * h.ahead[c] + u[r] * h.up[c] + s[r] * as[c];
    Quat q{};
    const float t = m[0][0] + m[1][1] + m[2][2];
    if (t > 0) {
        const float k = std::sqrt(t + 1) * 2;
        q = {(m[2][1] - m[1][2]) / k, (m[0][2] - m[2][0]) / k, (m[1][0] - m[0][1]) / k, k / 4};
    } else {
        const size_t i = m[0][0] > m[1][1] ? (m[0][0] > m[2][2] ? 0u : 2u) : (m[1][1] > m[2][2] ? 1u : 2u), j = (i + 1) % 3, k = (i + 2) % 3;
        const float n = std::sqrt(m[i][i] - m[j][j] - m[k][k] + 1) * 2;
        q[i] = n / 4, q[j] = (m[j][i] + m[i][j]) / n, q[k] = (m[k][i] + m[i][k]) / n, q[3] = (m[k][j] - m[j][k]) / n;
    }
    local = mul(back(parent), q);
    return unit(local);
}
}  // namespace modmee::straight
