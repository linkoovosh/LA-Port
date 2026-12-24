// teeth_fit.inc - the teeth in the mouth of the head worn (head_bones, 12-15). Pure: no game reads, no state; compiled by
// tests/headsteal.py.
//
// A copied face can expose the original teeth through the nose or lips.
//
// Why: the face skin is not on bones (sculpt.inc) - the head mesh carries the face where its own shape puts it. The teeth
// (a piece of their own, place 96edae5c) sit on the body's own mouth bones fb_teeth_root_top / fb_teeth_root_bot, where
// the character's OWN head has its mouth. Another person's head has its mouth elsewhere, so the teeth are left where hers
// was. The earlier fix (sculpt.inc fs_jaw_weight + fs_landmarks) keeps the skin around the teeth still when the jaw and chin
// sliders reshape a head; this is its other half: the teeth go to the mouth of the head worn.
//
// How: both heads are measured the way fs_landmarks measures a head (heads of this kind share one layout: model X side,
// Y with the face looking to -Y, Z up, metres): the nose tip (most forward point), the menton (the chin's lowest front
// point on the middle line), and from that height the mouth, the upper-teeth and lower-teeth bands at the same parts of it
// as fs_landmarks (subZ 0.21, mouthZ 0.43, pogZ 0.80). The front of the face on the middle line is read in each band. All
// of it is taken from the eye line (the nasion: the deepest point of the front profile between the nose and the forehead),
// because the eyes sit on the body's own eye bones under any head (the shot: the eyes are right, the mouth is not).
// GUESS (T-HB2): the head mesh is placed so that its eye line meets the body's eyes; the difference of the two heads'
// mouths from the eye line is where the teeth have to go. The numbers are logged, and the Teeth sliders (Up / down,
// Forward / back, Size) correct on top of it.
// ------------------------------------------------------------------------------------------------
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
namespace teethfit {
constexpr float MID = 0.006f;     // the middle line: |x| below this
constexpr float BAND = 0.0025f;   // half a band's height
constexpr float CAP = 0.015f;     // the most the teeth are moved by Auto on one axis (15 mm)
constexpr float SMALL = 0.0005f;  // less than half a millimetre: not moved

struct Mouth {
    bool ok = false;
    float tipY = 0, tipZ = 0, mZ = 0;  // nose tip, menton (as fs_landmarks)
    float selY = 0, selZ = 0;          // the nasion (eye line)
    float upY = 0, upZ = 0;            // the front of the face where the upper teeth are (upper lip band)
    float loY = 0, loZ = 0;            // the front of the face where the lower teeth are (lower lip and chin band)
};
// the most forward point of the middle line in the band around z (only the front of the head: y < ymax). false: none
inline bool front_at(const std::vector<double>& P, uint32_t n, float z, float ymax, float& y)
{
    bool any = false;
    float best = 1e9f;
    for (uint32_t i = 0; i < n; ++i) {
        const float x = static_cast<float>(P[3 * i]), yy = static_cast<float>(P[3 * i + 1]), zz = static_cast<float>(P[3 * i + 2]);
        if (std::fabs(x) < MID && std::fabs(zz - z) < BAND && yy < ymax && yy < best)
            best = yy, any = true;
    }
    if (any)
        y = best;
    return any;
}
// A head's mouth and eye line (P: decoded positions, 3 per vertex, as FmHead::P). ok false: not a face of this kind.
inline Mouth measure(const std::vector<double>& P, uint32_t n)
{
    Mouth m;
    if (n < 100 || P.size() != size_t(n) * 3)
        return m;
    uint32_t t = 0;
    for (uint32_t i = 1; i < n; ++i)
        if (P[3 * i + 1] < P[3 * t + 1])
            t = i;
    m.tipY = static_cast<float>(P[3 * t + 1]), m.tipZ = static_cast<float>(P[3 * t + 2]);
    float mZ = 1e9f;
    for (uint32_t i = 0; i < n; ++i) {
        const float x = static_cast<float>(P[3 * i]), y = static_cast<float>(P[3 * i + 1]), z = static_cast<float>(P[3 * i + 2]);
        if (std::fabs(x) < MID && y < m.tipY + 0.035f && z < m.tipZ && z < mZ)
            mZ = z;
    }
    const float L = m.tipZ - mZ;
    if (!(L > 0.05f && L < 0.13f))
        return m;  // (as fs_landmarks)
    m.mZ = mZ;
    const float front = m.tipY + 0.06f;
    const float subZ = m.tipZ - 0.21f * L, mouthZ = m.tipZ - 0.43f * L, pogZ = m.tipZ - 0.80f * L;
    m.upZ = 0.5f * (subZ + mouthZ), m.loZ = 0.5f * (mouthZ + pogZ);
    if (!front_at(P, n, m.upZ, front, m.upY) || !front_at(P, n, m.loZ, front, m.loY))
        return m;
    // the nasion: the deepest point of the front profile from just above the nose tip up to the brow
    bool any = false;
    float deep = -1e9f, deepZ = 0;
    int at = -1, bins = 0;
    for (float z = m.tipZ + 0.012f; z <= m.tipZ + 0.062f; z += 0.001f, ++bins) {
        float y = 0;
        if (front_at(P, n, z, front, y) && y > deep)
            deep = y, deepZ = z, any = true, at = bins;
    }
    if (!any || at <= 0 || at >= bins - 1)
        return m;  // no dip between the nose and the brow: not read
    m.selY = deep, m.selZ = deepZ;
    m.ok = true;
    return m;
}
// Where the teeth go: from the own head's mouth to the worn head's, both from their eye lines. up: + up, fwd: + forward
// (the face looks to -Y). Each axis capped at CAP, below SMALL nothing.
struct Fit {
    float top_up = 0, top_fwd = 0, bot_up = 0, bot_fwd = 0;
    bool capped = false;
    // headmesh (12-15, GUESS T-HM4, modmee.ini teeth_tuck): the teeth, gums and tongue made this much smaller (-0.35 = 35 %
    // smaller) so they stay inside a closed mouth they cannot be moved into (0: their size)
    float tuck = 0;
    bool on() const { return top_up != 0 || top_fwd != 0 || bot_up != 0 || bot_fwd != 0 || tuck != 0; }
    bool operator==(const Fit& o) const
    {
        return top_up == o.top_up && top_fwd == o.top_fwd && bot_up == o.bot_up && bot_fwd == o.bot_fwd && tuck == o.tuck;
    }
    bool close_to(const Fit& o, float tol = 0.0002f) const
    {
        return std::fabs(top_up - o.top_up) <= tol && std::fabs(top_fwd - o.top_fwd) <= tol && std::fabs(bot_up - o.bot_up) <= tol &&
               std::fabs(bot_fwd - o.bot_fwd) <= tol && tuck == o.tuck;
    }
};
inline float clip(float v, bool& capped)
{
    if (!std::isfinite(v) || std::fabs(v) < SMALL)
        return 0;
    if (std::fabs(v) > CAP)
        capped = true;
    return std::clamp(v, -CAP, CAP);
}
inline Fit fit(const Mouth& own, const Mouth& worn)
{
    Fit f;
    if (!own.ok || !worn.ok)
        return f;
    f.top_up = clip((worn.upZ - worn.selZ) - (own.upZ - own.selZ), f.capped);
    f.top_fwd = clip(-((worn.upY - worn.selY) - (own.upY - own.selY)), f.capped);
    f.bot_up = clip((worn.loZ - worn.selZ) - (own.loZ - own.selZ), f.capped);
    f.bot_fwd = clip(-((worn.loY - worn.selY) - (own.loY - own.selY)), f.capped);
    return f;
}
// headmesh variant (GUESS T-HM2b, modmee.ini head_mesh=2): the worn head's mouth where it SITS in the body's model space,
// not from its eye line - right if a head is drawn where its own model space puts it on the body (heads made for the same
// body rig: the eye lines meet anyway and both ways agree). The story heads' eye lines are 101.6 mm apart in it (Jason's
// higher, measured offline 12-15 from the memory dumps), so for a head of the other rig only the eye-line fit is sane.
inline Fit fit_abs(const Mouth& own, const Mouth& worn)
{
    Fit f;
    if (!own.ok || !worn.ok)
        return f;
    f.top_up = clip(worn.upZ - own.upZ, f.capped);
    f.top_fwd = clip(-(worn.upY - own.upY), f.capped);
    f.bot_up = clip(worn.loZ - own.loZ, f.capped);
    f.bot_fwd = clip(-(worn.loY - own.loY), f.capped);
    return f;
}
// "6.2 mm lower and 3.1 mm further back" (v: metres; up and fwd as in Fit)
inline std::string say_move(float up, float fwd)
{
    char b[96];
    std::string s;
    if (up != 0) {
        snprintf(b, sizeof b, "%.1f mm %s", std::fabs(up) * 1000.f, up < 0 ? "lower" : "higher");
        s = b;
    }
    if (fwd != 0) {
        snprintf(b, sizeof b, "%.1f mm %s", std::fabs(fwd) * 1000.f, fwd < 0 ? "further back" : "further forward");
        s += (s.empty() ? "" : " and ") + std::string(b);
    }
    return s.empty() ? "where" : s;
}
// the log line: "Andy's mouth is 6.2 mm lower and 3.1 mm further back than Lucia's own (from the eye line) - teeth moved:
// upper +0.0/-6.2 mm ..."
inline std::string describe(const std::string& head, const std::string& who, const Fit& f)
{
    const float up = 0.5f * (f.top_up + f.bot_up), fwd = 0.5f * (f.top_fwd + f.bot_fwd);
    const std::string where = say_move(up, fwd);
    char b[200];
    snprintf(b, sizeof b, " - teeth moved: upper %+.1f mm up, %+.1f mm forward; lower %+.1f mm up, %+.1f mm forward%s", f.top_up * 1000.f, f.top_fwd * 1000.f,
             f.bot_up * 1000.f, f.bot_fwd * 1000.f, f.capped ? " (capped at 15 mm)" : "");
    char t[120] = "";
    if (f.tuck != 0)
        snprintf(t, sizeof t, "; teeth, gums and tongue %.0f %% smaller inside the closed mouth (GUESS T-HM4, teeth_tuck)", -f.tuck * 100.f);
    if (where == "where")
        return head + "'s mouth is where " + who + "'s own is (from the eye line) - teeth stay" + t;
    return head + "'s mouth is " + where + " than " + who + "'s own (from the eye line)" + b + t;
}

// ---- headmesh (12-15): a head of ANY kind, read from its own vertex blob ------------------------------------------------
// Test22/23 (12-15): the face-mesh finder (facemesh.inc) only ever lists the two story heads (their 8983-vertex stream
// table, FM_SIG_L0), so a copied NPC head (Andy's, Ali's) was never measured and the stand-in T-HB5 was all Auto had: for a
// woman's head on Lucia the teeth never moved and her gums showed at the head's nostrils and below its lips. facemesh.inc
// fm_worn_head reads every piece the body wears and hands the vertex blobs here: decode() for any axis mode, measure_at()
// with the head's own middle line, pick_head() for the piece that is the head.
//
// A blob's positions: 8 bytes per vertex from +0x80 - slot 0 24-bit, slot 1 24-bit, slot 2 16-bit (bits as facemesh.inc
// fm_dec), metres = base[slot] + step[slot] * q. Which model axis each slot holds is the blob's axis mode (u32 +0x6C; SixNG
// drawable.rs and the clothes editor's FINDINGS): the 16-bit slot holds axis `mode` - 0: slots z, y, x (the story heads,
// as fm_decode_all), 1: z, x, y (clothing), 2: x, y, z. Other modes are not read (false).
inline bool axes(uint32_t mode, int& sx, int& sy, int& sz)
{
    switch (mode) {
    case 0: sx = 2, sy = 1, sz = 0; return true;
    case 1: sx = 1, sy = 2, sz = 0; return true;
    case 2: sx = 0, sy = 1, sz = 2; return true;
    default: return false;
    }
}
// words -> P (model X side, Y with the face to -Y, Z up; 3 per vertex) and the box lo / hi (X, Y, Z). false: mode unknown,
// no vertices, or a value that is not a number
inline bool decode(const uint64_t* words, uint32_t n, const float base[3], const float step[3], uint32_t mode, std::vector<double>& P, float lo[3], float hi[3])
{
    int s[3];
    if (!words || !n || !axes(mode, s[0], s[1], s[2]))
        return false;
    for (int k = 0; k < 3; ++k)
        if (!std::isfinite(base[k]) || !std::isfinite(step[k]))
            return false;
    P.assign(size_t(n) * 3, 0.0);
    for (int k = 0; k < 3; ++k)
        lo[k] = 1e9f, hi[k] = -1e9f;
    for (uint32_t i = 0; i < n; ++i) {
        const uint64_t q = words[i];
        const uint32_t qa = static_cast<uint32_t>((((q >> 16) & 0xffff) << 8) | (q & 0xff));
        const uint32_t qb = static_cast<uint32_t>((((q >> 32) & 0xffff) << 8) | ((q >> 8) & 0xff));
        const uint32_t qc = static_cast<uint32_t>(q >> 48);
        const double v[3] = {double(base[0]) + double(step[0]) * qa, double(base[1]) + double(step[1]) * qb, double(base[2]) + double(step[2]) * qc};
        for (int k = 0; k < 3; ++k) {
            const double x = v[s[k]];
            P[3 * size_t(i) + k] = x;
            lo[k] = std::min(lo[k], static_cast<float>(x)), hi[k] = std::max(hi[k], static_cast<float>(x));
        }
    }
    return true;
}
// The box of a head with its neck (the story heads: 0.176 wide, 0.21 deep, 0.29 high), with room for bigger and smaller
// heads. Hair, bodies, garments, eyes and teeth are other sizes (or no face: measure() fails on them).
inline bool head_box(const float lo[3], const float hi[3])
{
    const float w = hi[0] - lo[0], d = hi[1] - lo[1], h = hi[2] - lo[2];
    return w > 0.11f && w < 0.32f && d > 0.12f && d < 0.40f && h > 0.15f && h < 0.55f;
}
// measure() with the head's own middle line: a head whose box is not centred on x = 0 is measured as if it were
// (cx: the centre taken off). The story heads are centred (x -0.088..0.088): measured as before.
inline Mouth measure_at(const std::vector<double>& P, uint32_t n, const float lo[3], const float hi[3], float& cx)
{
    cx = 0.5f * (lo[0] + hi[0]);
    if (!std::isfinite(cx) || std::fabs(cx) < 0.0005f) {
        cx = 0;
        return measure(P, n);
    }
    std::vector<double> Q = P;
    for (size_t i = 0; i + 2 < Q.size(); i += 3)
        Q[i] -= cx;
    return measure(Q, n);
}
// one blob of a piece the body wears
struct Cand {
    uint32_t n = 0;
    int piece = -1;          // its place in the body's list of pieces
    bool own = false;        // the character's own story head (not the head copied onto it)
    float lo[3] = {}, hi[3] = {};
    float cx = 0;
    Mouth m;                 // measured (measure_at)
};
// the same head (a mouth measured from the same words): every distance from the eye line within tol. Other heads differ by
// millimetres (Lucia's and Jason's story heads in memory vs the game files: 1-4 mm; her two details: 2-3 mm)
inline bool same_shape(const Mouth& a, const Mouth& b, float tol = 0.0003f)
{
    return a.ok && b.ok && std::fabs((a.selZ - a.upZ) - (b.selZ - b.upZ)) <= tol && std::fabs((a.selY - a.upY) - (b.selY - b.upY)) <= tol &&
           std::fabs((a.selZ - a.loZ) - (b.selZ - b.loZ)) <= tol && std::fabs((a.selY - a.loY) - (b.selY - b.loY)) <= tol &&
           std::fabs((a.tipZ - a.mZ) - (b.tipZ - b.mZ)) <= tol;
}
inline bool is_head(const Cand& c) { return c.m.ok && !c.own && c.n >= 800 && head_box(c.lo, c.hi); }
// The head among the blobs the body wears: shaped like a head (measured, head-sized), not the own story head, the most
// vertices (the highest detail) among those whose eye line is within 2 cm of the one nearest to the own head's eye line
// (own measured; GUESS T-HM2: one body's pieces share its model space) - else the most vertices. -1: none.
inline int pick_head(const std::vector<Cand>& c, const Mouth& own)
{
    float best_d = 1e9f;
    for (const Cand& x : c)
        if (is_head(x) && own.ok)
            best_d = std::min(best_d, std::hypot(x.m.selZ - own.selZ, x.m.selY - own.selY));
    int pick = -1;
    for (size_t i = 0; i < c.size(); ++i) {
        const Cand& x = c[i];
        if (!is_head(x))
            continue;
        if (own.ok && std::hypot(x.m.selZ - own.selZ, x.m.selY - own.selY) > best_d + 0.02f)
            continue;
        if (pick < 0 || x.n > c[size_t(pick)].n)
            pick = static_cast<int>(i);
    }
    return pick;
}
// "mouth band 63.1 mm below the eye line, 18.0 mm in front of it (upper teeth), 81.0 / 12.0 mm (lower)"
inline std::string say_band(const Mouth& m)
{
    char b[160];
    snprintf(b, sizeof b, "mouth band %.1f mm below the eye line, %.1f mm in front of it (upper teeth), %.1f / %.1f mm (lower)", (m.selZ - m.upZ) * 1000.f,
             (m.selY - m.upY) * 1000.f, (m.selZ - m.loZ) * 1000.f, (m.selY - m.loY) * 1000.f);
    return b;
}
// GUESS T-HM4 (modmee.ini teeth_tuck): when the teeth cannot be moved into the head's mouth - 1: the fit needs more than
// CAP on an axis (capped), 2: under any other head - they are made smaller inside the closed mouth (TUCK). 0: never.
constexpr float TUCK = -0.35f;
inline bool tuck(Fit& f, int mode)
{
    f.tuck = (mode == 1 && f.capped) || mode == 2 ? TUCK : 0.f;
    return f.tuck != 0;
}
}  // namespace teethfit
