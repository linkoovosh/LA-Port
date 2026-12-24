// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: shared helpers. Game independent, header only, no third-party code.
// Used by the hidden converter (modmee_garment.exe), the F5 glue and the offline tests.
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <ctime>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <new>
#include <numeric>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mgs {
namespace fs = std::filesystem;

// ---------------------------------------------------------------- errors, progress, cancel
// A message for the player: short, without paths.
struct Error : std::runtime_error {
    explicit Error(const std::string& m) : std::runtime_error(m) {}
};
struct Cancelled : std::runtime_error {
    Cancelled() : std::runtime_error("cancelled") {}
};
[[noreturn]] inline void fail(const std::string& m) { throw Error(m); }
// What stopped a step that has another way open, in words for the player.
inline std::string reason(const std::exception& e)
{
    if (dynamic_cast<const std::bad_alloc*>(&e))
        return "it needs more memory than allowed";
    return dynamic_cast<const Error*>(&e) ? e.what() : std::string("internal error: ") + e.what();
}
inline void require(bool ok, const char* m)
{
    if (!ok)
        throw Error(m);
}

struct Job {
    std::function<void(int, const std::string&)> progress;  // pct 0..100, step text
    const std::atomic<bool>* cancel = nullptr;
    void step(int pct, const std::string& text) const
    {
        check();
        if (progress)
            progress(std::clamp(pct, 0, 100), text);
    }
    void check() const
    {
        if (cancel && cancel->load(std::memory_order_relaxed))
            throw Cancelled();
    }
};

// ---------------------------------------------------------------- vectors
using V3 = std::array<float, 3>;
using V2 = std::array<float, 2>;
inline V3 add(const V3& a, const V3& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
inline V3 sub(const V3& a, const V3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
inline V3 mul(const V3& a, float k) { return {a[0] * k, a[1] * k, a[2] * k}; }
inline V3 mid(const V3& a, const V3& b) { return {(a[0] + b[0]) * 0.5f, (a[1] + b[1]) * 0.5f, (a[2] + b[2]) * 0.5f}; }
inline float dot(const V3& a, const V3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline V3 cross(const V3& a, const V3& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
inline float len(const V3& a) { return std::sqrt(dot(a, a)); }
inline float dist2(const V3& a, const V3& b)
{
    const V3 d = sub(a, b);
    return dot(d, d);
}
inline V3 unit(const V3& a)
{
    const float l = len(a);
    return l > 1e-20f ? mul(a, 1.f / l) : V3{0, 0, 1};
}
inline bool finite(const V3& a) { return std::isfinite(a[0]) && std::isfinite(a[1]) && std::isfinite(a[2]); }

struct Box {
    V3 lo{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    V3 hi{-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()};
    void add(const V3& p)
    {
        for (int k = 0; k < 3; ++k)
            lo[k] = std::min(lo[k], p[k]), hi[k] = std::max(hi[k], p[k]);
    }
    bool empty() const { return lo[0] > hi[0]; }
    V3 size() const { return empty() ? V3{0, 0, 0} : sub(hi, lo); }
    V3 centre() const { return empty() ? V3{0, 0, 0} : mid(lo, hi); }
    float most() const
    {
        const V3 s = size();
        return std::max({s[0], s[1], s[2]});
    }
};
template <class It>
Box box_of(It a, It b)
{
    Box r;
    for (; a != b; ++a)
        r.add(*a);
    return r;
}

// 4x4 in glTF's column-major order: m[col*4+row]
struct Mat4 {
    std::array<float, 16> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static Mat4 identity() { return {}; }
    float at(int row, int col) const { return m[col * 4 + row]; }
    float& at(int row, int col) { return m[col * 4 + row]; }
};
inline Mat4 operator*(const Mat4& a, const Mat4& b)
{
    Mat4 r;
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col) {
            double s = 0;
            for (int k = 0; k < 4; ++k)
                s += double(a.at(row, k)) * b.at(k, col);
            r.at(row, col) = float(s);
        }
    return r;
}
// (not called "apply": V3 is a std::array, so an unqualified apply(m, v) would also find std::apply)
inline V3 xform(const Mat4& a, const V3& p)
{
    V3 r;
    for (int row = 0; row < 3; ++row)
        r[row] = a.at(row, 0) * p[0] + a.at(row, 1) * p[1] + a.at(row, 2) * p[2] + a.at(row, 3);
    return r;
}
inline V3 apply_dir(const Mat4& a, const V3& d)
{
    V3 r;
    for (int row = 0; row < 3; ++row)
        r[row] = a.at(row, 0) * d[0] + a.at(row, 1) * d[1] + a.at(row, 2) * d[2];
    return r;
}
// normals: the inverse transpose of the upper 3x3 (cofactors; the scale does not matter, the result is normalised)
inline V3 apply_normal(const Mat4& a, const V3& n)
{
    const float a00 = a.at(0, 0), a01 = a.at(0, 1), a02 = a.at(0, 2);
    const float a10 = a.at(1, 0), a11 = a.at(1, 1), a12 = a.at(1, 2);
    const float a20 = a.at(2, 0), a21 = a.at(2, 1), a22 = a.at(2, 2);
    const float c00 = a11 * a22 - a12 * a21, c01 = a12 * a20 - a10 * a22, c02 = a10 * a21 - a11 * a20;
    const float c10 = a02 * a21 - a01 * a22, c11 = a00 * a22 - a02 * a20, c12 = a01 * a20 - a00 * a21;
    const float c20 = a01 * a12 - a02 * a11, c21 = a02 * a10 - a00 * a12, c22 = a00 * a11 - a01 * a10;
    const float det = a00 * c00 + a01 * c01 + a02 * c02;
    V3 r{c00 * n[0] + c10 * n[1] + c20 * n[2], c01 * n[0] + c11 * n[1] + c21 * n[2], c02 * n[0] + c12 * n[1] + c22 * n[2]};
    if (det < 0)
        r = mul(r, -1.f);
    return unit(r);
}
inline Mat4 trs(const V3& t, const std::array<float, 4>& q, const V3& s)
{
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    Mat4 r;
    r.at(0, 0) = (1 - 2 * (y * y + z * z)) * s[0];
    r.at(1, 0) = (2 * (x * y + z * w)) * s[0];
    r.at(2, 0) = (2 * (x * z - y * w)) * s[0];
    r.at(0, 1) = (2 * (x * y - z * w)) * s[1];
    r.at(1, 1) = (1 - 2 * (x * x + z * z)) * s[1];
    r.at(2, 1) = (2 * (y * z + x * w)) * s[1];
    r.at(0, 2) = (2 * (x * z + y * w)) * s[2];
    r.at(1, 2) = (2 * (y * z - x * w)) * s[2];
    r.at(2, 2) = (1 - 2 * (x * x + y * y)) * s[2];
    r.at(0, 3) = t[0], r.at(1, 3) = t[1], r.at(2, 3) = t[2];
    r.at(3, 0) = r.at(3, 1) = r.at(3, 2) = 0, r.at(3, 3) = 1;
    return r;
}
// 3x3 rotation rows; r * v
using M3 = std::array<V3, 3>;
inline V3 turned(const M3& r, const V3& v) { return {dot(r[0], v), dot(r[1], v), dot(r[2], v)}; }
inline constexpr M3 straight() { return M3{V3{1, 0, 0}, V3{0, 1, 0}, V3{0, 0, 1}}; }
// the rotation taking direction a to b the shortest way (Rodrigues)
inline M3 turn_to(V3 a, V3 b)
{
    a = unit(a), b = unit(b);
    const V3 v = cross(a, b);
    const float c = dot(a, b);
    if (c < -0.9999f) {
        // half a turn about an axis across a
        V3 axis = std::fabs(a[0]) < 0.9f ? unit(cross(a, V3{1, 0, 0})) : unit(cross(a, V3{0, 1, 0}));
        M3 r;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                r[i][j] = 2 * axis[i] * axis[j] - (i == j ? 1.f : 0.f);
        return r;
    }
    const float k = 1.f / (1.f + c);
    const float x[3][3] = {{0, -v[2], v[1]}, {v[2], 0, -v[0]}, {-v[1], v[0], 0}};
    M3 r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            float s = 0;
            for (int q = 0; q < 3; ++q)
                s += x[i][q] * x[q][j];
            r[i][j] = (i == j ? 1.f : 0.f) + x[i][j] + k * s;
        }
    return r;
}
inline M3 rot_euler(float yaw_deg, float pitch_deg, float roll_deg)
{
    // clothing space: x side, y depth (front -y), z up. yaw about z, pitch about x, roll about y
    const float a = yaw_deg * 3.14159265f / 180.f, b = pitch_deg * 3.14159265f / 180.f, c = roll_deg * 3.14159265f / 180.f;
    const M3 z{V3{std::cos(a), -std::sin(a), 0}, V3{std::sin(a), std::cos(a), 0}, V3{0, 0, 1}};
    const M3 x{V3{1, 0, 0}, V3{0, std::cos(b), -std::sin(b)}, V3{0, std::sin(b), std::cos(b)}};
    const M3 y{V3{std::cos(c), 0, std::sin(c)}, V3{0, 1, 0}, V3{-std::sin(c), 0, std::cos(c)}};
    auto mm = [](const M3& p, const M3& q) {
        M3 r;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                r[i][j] = p[i][0] * q[0][j] + p[i][1] * q[1][j] + p[i][2] * q[2][j];
        return r;
    };
    return mm(z, mm(x, y));
}

// ---------------------------------------------------------------- bounded little-endian reads
struct Bytes {
    const uint8_t* p = nullptr;
    size_t n = 0;
    Bytes() = default;
    Bytes(const uint8_t* a, size_t b) : p(a), n(b) {}
    explicit Bytes(const std::vector<uint8_t>& v) : p(v.data()), n(v.size()) {}
    bool has(size_t at, size_t k) const { return at <= n && k <= n - at; }
    template <class T>
    T get(size_t at) const
    {
        if (!has(at, sizeof(T)))
            throw Error("the file ends early or an offset points outside it");
        T v;
        memcpy(&v, p + at, sizeof v);
        return v;
    }
    uint8_t u8(size_t at) const { return get<uint8_t>(at); }
    uint16_t u16(size_t at) const { return get<uint16_t>(at); }
    uint32_t u32(size_t at) const { return get<uint32_t>(at); }
    uint64_t u64(size_t at) const { return get<uint64_t>(at); }
    float f32(size_t at) const { return get<float>(at); }
    Bytes sub(size_t at, size_t k) const
    {
        if (!has(at, k))
            throw Error("a block points outside the file");
        return Bytes(p + at, k);
    }
};
template <class T>
inline void put(std::vector<uint8_t>& d, size_t at, T v)
{
    if (at > d.size() || sizeof(T) > d.size() - at)
        throw Error("internal write outside a block");
    memcpy(d.data() + at, &v, sizeof v);
}
template <class T>
inline void push(std::vector<uint8_t>& d, T v)
{
    const size_t at = d.size();
    d.resize(at + sizeof v);
    memcpy(d.data() + at, &v, sizeof v);
}

// ---------------------------------------------------------------- hashes
// The game's string hash of the lower-case name (Jenkins one-at-a-time), as ai::joaat and autokit.joaat.
inline uint32_t joaat(const std::string& s)
{
    uint32_t h = 0;
    for (unsigned char c : s) {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<unsigned char>(c - 'A' + 'a');
        h += c;
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}
// name64 = MurmurHash3 x64 128 (seed 0), low 64 bits of h1+h2, of the lower-case name (tools name64.py)
inline uint64_t name64(const std::string& name)
{
    std::string s = name;
    for (auto& c : s)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    const uint64_t C1 = 0x87c37b91114253d5ull, C2 = 0x4cf5ad432745937full;
    auto rotl = [](uint64_t x, int r) { return (x << r) | (x >> (64 - r)); };
    auto fmix = [](uint64_t k) {
        k ^= k >> 33;
        k *= 0xff51afd7ed558ccdull;
        k ^= k >> 33;
        k *= 0xc4ceb9fe1a85ec53ull;
        return k ^ (k >> 33);
    };
    auto word = [&](size_t at, size_t n) {
        uint64_t v = 0;
        for (size_t i = 0; i < n; ++i)
            v |= uint64_t(static_cast<unsigned char>(s[at + i])) << (8 * i);
        return v;
    };
    uint64_t h1 = 0, h2 = 0;
    const size_t blocks = s.size() / 16;
    for (size_t i = 0; i < blocks; ++i) {
        uint64_t k1 = word(i * 16, 8), k2 = word(i * 16 + 8, 8);
        h1 ^= rotl(k1 * C1, 31) * C2;
        h1 = rotl(h1, 27) + h2;
        h1 = h1 * 5 + 0x52dce729;
        h2 ^= rotl(k2 * C2, 33) * C1;
        h2 = rotl(h2, 31) + h1;
        h2 = h2 * 5 + 0x38495ab5;
    }
    const size_t tail = blocks * 16, left = s.size() - tail;
    if (left > 8)
        h2 ^= rotl(word(tail + 8, left - 8) * C2, 33) * C1;
    if (left)
        h1 ^= rotl(word(tail, std::min<size_t>(left, 8)) * C1, 31) * C2;
    h1 ^= s.size();
    h2 ^= s.size();
    h1 += h2;
    h2 += h1;
    h1 = fmix(h1);
    h2 = fmix(h2);
    return h1 + h2;
}
inline uint32_t crc32(const uint8_t* p, size_t n, uint32_t c = 0)
{
    static const auto table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t v = i;
            for (int k = 0; k < 8; ++k)
                v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            t[i] = v;
        }
        return t;
    }();
    c = ~c;
    for (size_t i = 0; i < n; ++i)
        c = table[(c ^ p[i]) & 255] ^ (c >> 8);
    return ~c;
}
inline uint32_t adler32(const uint8_t* p, size_t n, uint32_t start = 1)
{
    uint32_t a = start & 0xffff, b = start >> 16;
    while (n) {
        size_t k = std::min<size_t>(n, 5552);
        n -= k;
        while (k--) {
            a += *p++;
            b += a;
        }
        a %= 65521;
        b %= 65521;
    }
    return (b << 16) | a;
}
struct Sha256 {
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    uint8_t buf[64] = {};
    size_t fill = 0;
    uint64_t total = 0;
    static uint32_t r(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    void block(const uint8_t* p)
    {
        static const uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
            0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
            0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
            0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
            0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
            0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = uint32_t(p[i * 4]) << 24 | uint32_t(p[i * 4 + 1]) << 16 | uint32_t(p[i * 4 + 2]) << 8 | p[i * 4 + 3];
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = r(w[i - 15], 7) ^ r(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = r(w[i - 2], 17) ^ r(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t S1 = r(e, 6) ^ r(e, 11) ^ r(e, 25);
            const uint32_t ch = (e & f) ^ (~e & g);
            const uint32_t t1 = hh + S1 + ch + k[i] + w[i];
            const uint32_t S0 = r(a, 2) ^ r(a, 13) ^ r(a, 22);
            const uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t t2 = S0 + mj;
            hh = g, g = f, f = e, e = d + t1, d = c, c = b, b = a, a = t1 + t2;
        }
        h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e, h[5] += f, h[6] += g, h[7] += hh;
    }
    void update(const uint8_t* p, size_t n)
    {
        total += n;
        while (n) {
            const size_t k = std::min(n, size_t(64) - fill);
            memcpy(buf + fill, p, k);
            fill += k, p += k, n -= k;
            if (fill == 64)
                block(buf), fill = 0;
        }
    }
    std::string hex()
    {
        const uint64_t bits = total * 8;
        const uint8_t one = 0x80, zero = 0;
        update(&one, 1);
        while (fill != 56)
            update(&zero, 1);
        uint8_t len_be[8];
        for (int i = 0; i < 8; ++i)
            len_be[i] = uint8_t(bits >> (56 - 8 * i));
        update(len_be, 8);
        static const char* d = "0123456789abcdef";
        std::string s;
        for (uint32_t v : h)
            for (int i = 28; i >= 0; i -= 4)
                s += d[(v >> i) & 15];
        return s;
    }
};
inline std::string sha256_hex(const uint8_t* p, size_t n)
{
    Sha256 s;
    s.update(p, n);
    return s.hex();
}
inline std::string sha256_hex(const std::vector<uint8_t>& v) { return sha256_hex(v.data(), v.size()); }
inline std::string sha256_hex(const std::string& v) { return sha256_hex(reinterpret_cast<const uint8_t*>(v.data()), v.size()); }

// ---------------------------------------------------------------- strings
inline std::string lower(std::string s)
{
    for (auto& c : s)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return s;
}
inline std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n'))
        ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n'))
        --b;
    return s.substr(a, b - a);
}
inline std::vector<std::string> split(const std::string& s, char c)
{
    std::vector<std::string> r;
    size_t a = 0;
    for (;;) {
        const size_t b = s.find(c, a);
        r.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos)
            return r;
        a = b + 1;
    }
}
inline std::vector<std::string> words(const std::string& s)
{
    std::vector<std::string> r;
    std::string w;
    for (char c : s) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (!w.empty())
                r.push_back(w), w.clear();
        } else
            w += c;
    }
    if (!w.empty())
        r.push_back(w);
    return r;
}
inline std::string hex32(uint32_t v)
{
    char b[16];
    snprintf(b, sizeof b, "%08x", v);
    return b;
}
inline std::string hex64(uint64_t v)
{
    char b[24];
    snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(v));
    return b;
}
inline std::string rgb_hex(uint32_t rgb)
{
    char b[16];
    snprintf(b, sizeof b, "%06X", rgb & 0xffffffu);
    return b;
}
inline bool parse_hex(const std::string& s, uint64_t& out)
{
    if (s.empty() || s.size() > 16)
        return false;
    uint64_t v = 0;
    for (char c : s) {
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0)
            return false;
        v = v << 4 | uint64_t(d);
    }
    out = v;
    return true;
}
// a short ASCII name from any text: a-z 0-9 and single dashes, at most n characters
inline std::string slug(const std::string& in, size_t n = 24)
{
    std::string s;
    for (unsigned char c : in) {
        if (s.size() >= n)
            break;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            s += char(c);
        else if (c >= 'A' && c <= 'Z')
            s += char(c - 'A' + 'a');
        else if (!s.empty() && s.back() != '-')
            s += '-';
    }
    while (!s.empty() && s.back() == '-')
        s.pop_back();
    return s.empty() ? std::string("garment") : s;
}
// a label for F5: printable ASCII, no field separators
inline std::string label_text(const std::string& in, size_t n = 40)
{
    std::string s;
    for (unsigned char c : in) {
        if (s.size() >= n)
            break;
        if (c >= 32 && c < 127 && c != '|' && c != '\t')
            s += char(c);
        else if (c == '_' || c == '\t')
            s += ' ';
    }
    s = trim(s);
    return s.empty() ? std::string("Garment") : s;
}
// Path <-> UTF-8 without exceptions: on Windows a name with a lone UTF-16 surrogate makes path::u8string() throw,
// and these run on the game's thread (F5's file list). Bad units become U+FFFD instead.
inline std::string u8(const fs::path& p)
{
#ifdef _WIN32
    const std::wstring& w = p.native();
    if (w.empty() || w.size() > 0x7fffffff)
        return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0)
        return {};
    std::string s(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
#else
    const auto s = p.u8string();
    return std::string(reinterpret_cast<const char*>(s.data()), s.size());
#endif
}
inline fs::path from_u8(const std::string& s)
{
#ifdef _WIN32
    if (s.empty() || s.size() > 0x7fffffff)
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    if (n <= 0)
        return {};
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return fs::path(w);
#else
    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size()));
#endif
}
inline std::string fmt(const char* f, double v)
{
    char b[64];
    snprintf(b, sizeof b, f, v);
    return b;
}
// A short tag that differs between calls and runs, for new folder names (which are then made with "create new").
// Not std::random_device: in a static Windows CRT it imports a crypto DLL that modmee_core.dll's release contract
// (tools/release_pe.py) does not allow. Seconds first, so names sort by time.
inline std::string unique_tag()
{
    static std::atomic<uint32_t> calls{0};
    const uint64_t t = uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());
    const uint64_t mix = (t ^ (t >> 21) ^ (uint64_t(calls.fetch_add(1) + 1) * 0x9E3779B97F4A7C15ull)) * 0xff51afd7ed558ccdull;
    return std::to_string(uint64_t(std::time(nullptr))) + "-" + std::to_string((mix >> 40) & 0xffffff);
}

// ---------------------------------------------------------------- files
// OneDrive marks its files and folders as reparse points, too (IO_REPARSE_TAG_CLOUD, _1 to _F). Those are the real ones, and
// on many PCs Documents and the Desktop are among them. What is online only stays out: reading it would wait for a download
// (FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS).
constexpr bool cloud_copy(uint32_t attributes, uint32_t tag) { return (tag & 0xffff0fffu) == 0x9000001au && !(attributes & 0x400000u); }
// A link, junction or other reparse point is refused: we read only what the player picked.
inline bool is_link(const fs::path& p)
{
    std::error_code ec;
    if (fs::is_symlink(fs::symlink_status(p, ec)))
        return true;
#ifdef _WIN32
    const DWORD a = GetFileAttributesW(p.c_str());
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT)) {
        WIN32_FIND_DATAW d{};
        const HANDLE h = FindFirstFileW((p.has_filename() ? p : p.parent_path()).c_str(), &d);
        if (h == INVALID_HANDLE_VALUE)
            return true;
        FindClose(h);
        return !cloud_copy(a | d.dwFileAttributes, d.dwReserved0);
    }
#endif
    return false;
}
inline std::vector<uint8_t> read_file(const fs::path& p, uint64_t limit, const char* what = "file")
{
    std::error_code ec;
    if (is_link(p) || !fs::is_regular_file(p, ec))
        fail(std::string("the ") + what + " is missing or is a link");
    const uint64_t n = fs::file_size(p, ec);
    if (ec)
        fail(std::string("the ") + what + " cannot be read");
    if (n > limit)
        fail(std::string("the ") + what + " is larger than " + std::to_string(limit >> 20) + " MiB");
    std::vector<uint8_t> d(static_cast<size_t>(n));
#ifdef _WIN32
    FILE* f = _wfopen(p.c_str(), L"rb");
#else
    FILE* f = fopen(p.c_str(), "rb");
#endif
    if (!f)
        fail(std::string("the ") + what + " cannot be opened");
    const size_t got = n ? fread(d.data(), 1, d.size(), f) : 0;
    const bool more = fgetc(f) != EOF;
    fclose(f);
    if (got != d.size() || more)
        fail(std::string("the ") + what + " changed while it was read");
    return d;
}
inline std::string read_text(const fs::path& p, uint64_t limit)
{
    const auto d = read_file(p, limit);
    return std::string(d.begin(), d.end());
}
inline bool replace_file(const fs::path& from, const fs::path& to)
{
#ifdef _WIN32
    return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::error_code ec;
    fs::rename(from, to, ec);
    return !ec;
#endif
}
// Write a sibling, flush and close it, read it back, then replace. The old file stays on any failure.
inline void write_file_atomic(const fs::path& p, const uint8_t* data, size_t n)
{
    static std::atomic<unsigned> counter{0};
    fs::path tmp = p;
    tmp += ".tmp" + std::to_string(++counter);
#ifdef _WIN32
    // (CreateFileW, not a C "x" mode: the CRT's checks of a mode string end the process, here possibly the game's)
    const HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        fail("a file could not be written in the Modmee folder");
    bool ok = true;
    for (size_t done = 0; ok && done < n;) {
        const DWORD want = DWORD(std::min<size_t>(n - done, size_t(1) << 30));
        DWORD wrote = 0;
        ok = WriteFile(h, data + done, want, &wrote, nullptr) && wrote == want;
        done += wrote;
    }
    ok = FlushFileBuffers(h) && ok;
    ok = CloseHandle(h) && ok;
#else
    FILE* f = fopen(tmp.c_str(), "wbx");
    if (!f)
        fail("a file could not be written in the Modmee folder");
    bool ok = (n == 0 || fwrite(data, 1, n, f) == n) && fflush(f) == 0;
    ok = fclose(f) == 0 && ok;
#endif
    std::error_code ec;
    if (ok) {
        const auto back = read_file(tmp, n + 1, "new file");
        ok = back.size() == n && (n == 0 || memcmp(back.data(), data, n) == 0);
    }
    if (!ok || !replace_file(tmp, p)) {
        fs::remove(tmp, ec);
        fail("a file could not be written in the Modmee folder");
    }
}
inline void write_file_atomic(const fs::path& p, const std::vector<uint8_t>& d) { write_file_atomic(p, d.data(), d.size()); }
inline void write_text_atomic(const fs::path& p, const std::string& s)
{
    write_file_atomic(p, reinterpret_cast<const uint8_t*>(s.data()), s.size());
}
// p must lie inside root (both made absolute, no '..' left); used before any delete or rename
inline bool inside(const fs::path& root, const fs::path& p)
{
    std::error_code ec;
    const fs::path a = fs::weakly_canonical(fs::absolute(root, ec), ec), b = fs::weakly_canonical(fs::absolute(p, ec), ec);
    if (ec)
        return false;
    const auto rel = b.lexically_relative(a);
    return !rel.empty() && rel != fs::path(".") && !rel.is_absolute() && *rel.begin() != fs::path("..");
}
}  // namespace mgs
