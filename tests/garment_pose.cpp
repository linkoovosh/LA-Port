// garment_pose: does an imported garment stay on the lead when the lead moves? The garments are made here and the finished fit is measured
// here, on the body it was fitted to, in five poses. Nothing comes from game files. tests/garment_pose.py builds and drives it:
//   garment_pose make KIND SEX FILE.obj          a jacket in one piece: sleeves that hang, slope or stick out, or none; or shorts, a hat, shoes
//   garment_pose measure SEX FIT.mgf [PLUGINS]   one line per pose
//   garment_pose seat SEX FIT.mgf [PLUGINS]      is it the right size, and does it sit where it is worn?
//   garment_pose legs SEX FIT.mgf [PLUGINS]      are the legs in the trouser legs and the feet in the shoes?
//   garment_pose <any command of the converter>
#include <set>

#define main helper_main
#include "garment_studio/helper_main.cpp"
#undef main

namespace {
using Face = std::array<uint32_t, 3>;

// ---------------------------------------------------------------- the garments
struct Jacket {
    body::Proportions P;
    std::string kind;
    float hem, top, length;  // where the trunk ends, how long a sleeve is
    V3 from, to;             // the left sleeve: shoulder and cuff
    static constexpr float kLoose = 0.03f;

    Jacket(const std::string& k, int sex) : P(body::proportions(sex)), kind(k)
    {
        hem = -0.09f, top = P.neck_z, length = P.upper_arm + P.forearm - 0.02f;
        const float down = k == "hanging" ? 80.f : k == "sloping" ? P.arm_down_deg : 0.f;
        const float a = down * 3.14159265f / 180.f;
        from = {P.shoulder_x + (k == "hanging" ? 0.045f : 0.f), 0, P.shoulder_z - 0.005f};
        to = add(from, {std::cos(a) * length, 0, -std::sin(a) * length});
    }
    bool sleeves() const { return kind != "vest"; }
    float trunk(const V3& p) const
    {
        const auto& t = P.torso;
        size_t i = 0;
        while (i + 2 < t.size() && p[2] > t[i + 1][0])
            ++i;
        const float s = std::clamp((p[2] - t[i][0]) / (t[i + 1][0] - t[i][0]), 0.f, 1.f);
        const float rx = t[i][1] + (t[i + 1][1] - t[i][1]) * s + kLoose, ry = t[i][2] + (t[i + 1][2] - t[i][2]) * s + kLoose;
        return (std::sqrt(p[0] * p[0] / (rx * rx) + p[1] * p[1] / (ry * ry)) - 1) * std::min(rx, ry);
    }
    // how far along the sleeve (metres), and the distance to its cloth
    std::pair<float, float> sleeve(V3 p) const
    {
        p[0] = std::fabs(p[0]);
        const V3 d = unit(sub(to, from));
        const float t = dot(sub(p, from), d), s = std::clamp(t / length, 0.f, 1.f);
        const V3 on = add(from, mul(d, std::max(t, 0.f)));
        return {t, len(sub(p, on)) - (P.arm_r + 0.026f + (P.wrist_r - P.arm_r) * 0.8f * s)};
    }
    float at(const V3& p) const
    {
        const float a = trunk(p);
        if (!sleeves())
            return a;
        const float b = sleeve(p).second, k = 0.02f, h = std::max(k - std::fabs(a - b), 0.f) / k;
        return std::min(a, b) - h * h * k / 4;
    }
    // the openings: hem, neck, cuffs, and the armholes of a vest
    bool open(const V3& p) const
    {
        if (sleeves()) {
            const auto [t, d] = sleeve(p);
            if (d < trunk(p))
                return t > length;
        } else if (std::fabs(p[0]) > P.shoulder_x - 0.01f && p[2] > P.shoulder_z - 0.15f && p[2] < P.shoulder_z + 0.01f)
            return true;
        return p[2] < hem || p[2] > top;
    }
};

// a garment by its distance function: how far from its cloth a place is (below 0: inside), and where nothing closes it
struct Shape {
    std::function<float(const V3&)> at;
    std::function<bool(const V3&)> open;
    V3 lo{-0.86f, -0.24f, -0.30f}, hi{0.86f, 0.24f, 0.60f};
    float cell = 0.0135f, times = 1;  // times: how much larger the file is
    bool z_up = false;                // the file has z up, as Blender and printing programs write it
};
// a thick line from a to b
float line(const V3& p, const V3& a, const V3& b, float r)
{
    const V3 d = sub(b, a);
    return len(sub(p, add(a, mul(d, std::clamp(dot(sub(p, a), d) / dot(d, d), 0.f, 1.f))))) - r;
}
float round_off(float a, float b, float k = 0.02f)
{
    const float h = std::max(k - std::fabs(a - b), 0.f) / k;
    return std::min(a, b) - h * h * k / 4;
}
// what a garment without bones is sized and seated by: the waist of shorts, the head in a hat, the temples of glasses, a pair of boots
Shape shape(const std::string& kind, int sex)
{
    if (kind == "lying" || kind == "lying-trousers") {  // out of a program with z up
        Shape s = shape(kind == "lying" ? "tee" : "trousers", sex);
        s.z_up = true;
        return s;
    }
    if (kind == "ruff")  // a flat collar: its cloth faces up and down too, but the neck goes through it
        return {[](const V3& p) { return std::max(std::fabs(std::hypot(p[0], p[1]) - 0.16f) - 0.08f, std::fabs(p[2] - 0.5f) - 0.02f); }, [](const V3&) { return false; }};
    const auto j = std::make_shared<Jacket>(kind == "flaps" || kind == "hanging" || kind == "sloping" || kind == "tee" ? kind : "vest", sex);
    const auto& P = j->P;
    if (kind == "shorts" || kind == "braces" || kind == "trousers") {  // as a generated model comes: the file says nothing about its size
        const float leg = kind == "trousers" ? 0.70f : 0.20f, top = P.hip_z + 0.12f, hem = P.hip_z - leg, up = kind == "braces" ? 0.30f : 0.f;
        const V3 a{P.hip_x, 0, P.hip_z}, b{P.hip_x + 0.02f, 0, hem - 0.10f};
        return {[=](const V3& p) {
                    const V3 q{std::fabs(p[0]), p[1], p[2]};
                    const float cloth = round_off(std::max({j->trunk(p) + Jacket::kLoose - 0.012f, P.hip_z - 0.05f - p[2], p[2] - top - 0.02f}), line(q, a, b, P.thigh_r * 1.1f + 0.018f));
                    return up > 0 ? std::min(cloth, line({q[0], std::fabs(p[1]), p[2]}, {0.09f, 0.125f, top - 0.02f}, {0.07f, 0.09f, top + up}, 0.016f)) : cloth;
                },
                [=](const V3& p) { return (p[2] > top && std::fabs(p[1]) < 0.05f) || p[2] > top + up || p[2] < hem; }, {-0.26f, -0.20f, hem - 0.04f}, {0.26f, 0.20f, P.hip_z + 0.16f + up}, 0.0135f, 2.1f};
    }
    if (kind == "outfit" || kind == "grown-outfit") {  // trousers and, below them, shoes; the feet stand further apart than the leads' do
        const bool grown = kind == "grown-outfit";       // (all one piece, as a generated model is; otherwise the shoes are pieces of their own)
        const float top = P.hip_z + 0.12f, hem = P.ankle + 0.045f, half = P.foot_len / 2 + 0.02f;
        const V3 a{P.hip_x, 0, P.hip_z}, b{P.hip_x + 0.08f, 0, P.ankle};
        const float wide = P.knee_r + 0.034f;            // the trouser legs, all the way down
        const auto shoe = [=](const V3& q) {
            const V3 d{std::fabs(q[0] - b[0]) - 0.022f, std::fabs(q[1] + half - 0.06f) - half + 0.022f, std::fabs(q[2] - P.floor - 0.034f) - 0.014f};
            const float foot = len({std::max(d[0], 0.f), std::max(d[1], 0.f), std::max(d[2], 0.f)}) + std::min(0.f, std::max({d[0], d[1], d[2]})) - 0.022f;
            const float shaft = line(q, {b[0], 0, P.floor + 0.05f}, {b[0], 0, P.ankle + 0.20f}, 0.044f), r = std::hypot(q[0] - b[0], q[1]);
            const float cuff = grown ? std::max(std::fabs(q[2] - hem - 0.02f) - 0.014f, r - wide) : 1.f;  // (a floor in the hem that holds shoe and leg together)
            return std::min(round_off(foot, shaft), cuff);
        };
        return {[=](const V3& p) {
                    const V3 q{std::fabs(p[0]), p[1], p[2]};
                    const float legs = round_off(std::max({j->trunk(p) + Jacket::kLoose - 0.012f, P.hip_z - 0.05f - p[2], p[2] - top - 0.02f}), line(q, a, b, wide));
                    return std::min(std::max(legs, hem - 0.03f - p[2]), shoe(q));
                },
                [=](const V3& p) {
                    const V3 q{std::fabs(p[0]), p[1], p[2]};
                    if (shoe(q) < line(q, a, b, wide) || p[2] < hem - 0.05f)
                        return p[2] > P.ankle + 0.10f;  // (the shaft ends inside the trouser leg)
                    return p[2] > top || (p[2] < hem && !grown);
                }, {-0.34f, -0.26f, P.floor - 0.02f}, {0.34f, 0.20f, P.hip_z + 0.16f}, 0.0105f, 1.f};
    }
    const auto ball = [](const V3& p, const V3& r) { return (len({p[0] / r[0], p[1] / r[1], p[2] / r[2]}) - 1) * std::min({r[0], r[1], r[2]}); };
    const auto block = [](const V3& p, const V3& c, const V3& half) {
        const V3 d{std::fabs(p[0] - c[0]) - half[0], std::fabs(p[1] - c[1]) - half[1], std::fabs(p[2] - c[2]) - half[2]};
        return len({std::max(d[0], 0.f), std::max(d[1], 0.f), std::max(d[2], 0.f)}) + std::min(0.f, std::max({d[0], d[1], d[2]}));
    };
    if (kind == "hat") {  // a crown with a wide brim, open below, three times too large: sized by its width the crown is far too small
        const V3 r{P.head_r[0] + 0.008f, P.head_r[1] + 0.008f, 0.115f};
        return {[=](const V3& p) {
                    const float round = len({p[0] / r[0], p[1] / r[1], 0});
                    return std::min(std::max(ball(p, r), -p[2]), std::max({std::fabs(p[2]) - 0.007f, (round - 1.6f) * r[0], (0.97f - round) * r[0]}));
                },
                [=](const V3& p) { return p[2] < 0.004f && len({p[0] / r[0], p[1] / r[1], 0}) < 0.96f; }, {-0.16f, -0.19f, -0.02f}, {0.16f, 0.19f, 0.13f}, 0.0085f, 3.f};
    }
    if (kind == "crown") {  // a king's: a band with nothing above it, of an unknown size
        const V3 r{P.head_r[0] + 0.014f, P.head_r[1] + 0.014f, 1};
        return {[=](const V3& p) {
                    const float round = len({p[0] / r[0], p[1] / r[1], 0});
                    return std::max(std::fabs(round - 1) * r[0] - 0.006f, std::fabs(p[2]) - 0.027f);
                },
                [](const V3&) { return false; }, {-0.13f, -0.15f, -0.04f}, {0.13f, 0.15f, 0.04f}, 0.0053f, 3.f};
    }
    if (kind == "helmet") {  // over the whole head, closed all round, open below, of an unknown size
        const V3 r{P.head_r[0] + 0.024f, P.head_r[1] + 0.024f, 0.150f};
        return {[=](const V3& p) { return std::max(ball(p, r), -0.105f - p[2]); }, [](const V3& p) { return p[2] < -0.100f; },
                {-0.13f, -0.15f, -0.13f}, {0.13f, 0.15f, 0.17f}, 0.0085f, 3.f};
    }
    if (kind == "glasses" || kind == "lenses") {  // two lenses, a bridge over the nose, two temples that are closer together than the head is wide; or no temples
        const float half = 0.066f, none = kind == "lenses" ? 1.f : 0.f;
        return {[=](const V3& p) {
                    const V3 q{std::fabs(p[0]), p[1], p[2]};
                    return std::min({block(q, {0.036f, 0, 0}, {0.026f, 0.002f, 0.019f}), block(q, {0, 0, 0.012f}, {0.012f, 0.002f, 0.003f}),
                                     block(q, {half, 0, 0.012f}, {0.006f, 0.002f, 0.003f}), none + block(q, {half + 0.003f, 0.070f, 0.012f}, {0.002f, 0.072f, 0.003f})});
                },
                [](const V3&) { return false; }, {-0.08f, -0.01f, -0.03f}, {0.08f, 0.15f, 0.03f}, 0.0027f, 1.f};
    }
    if (kind == "joined") {  // two shoes that touch, in one piece
        const float x = 0.044f;
        return {[=](const V3& p) {
                    const V3 q{std::fabs(p[0]) - x, p[1], p[2]};
                    return std::min(ball(sub(q, {0, -0.075f, 0.040f}), {0.045f, 0.145f, 0.045f}), line(q, {0, 0, 0.05f}, {0, 0, 0.30f}, 0.038f));
                },
                [](const V3& p) { return p[2] > 0.15f; }, {-0.11f, -0.24f, -0.02f}, {0.11f, 0.09f, 0.18f}, 0.0065f, 1.f};
    }
    if (kind == "boots" || kind == "pairs") {  // two boots with a finger's width between them; or two such pairs in one file
        const float half = 0.040f, x = half + 0.005f, two = kind == "pairs" ? 0.14f : 0.f;
        return {[=](const V3& p) {
                    V3 q{two > 0 ? std::fabs(p[0]) - two : p[0], p[1], p[2]};
                    q[0] = std::fabs(q[0]) - x;
                    const float foot = len({std::max(0.f, std::fabs(q[0]) - 0.012f), std::max(0.f, std::fabs(q[1] + 0.075f) - 0.105f), std::max(0.f, std::fabs(q[2] - 0.035f) - 0.007f)}) - 0.028f;
                    return std::min(foot, line(q, {0, 0, 0.05f}, {0, 0, 0.40f}, half - 0.001f));
                },
                [=](const V3& p) { return p[2] > 0.26f; }, {-(two + x + 0.06f), -0.23f, -0.02f}, {two + x + 0.06f, 0.08f, 0.29f}, 0.0065f, 1.f};
    }
    return {[=](const V3& p) { return j->at(p); }, [=](const V3& p) { return j->open(p); }};
}

// the surface where the distance is 0, as one mesh: every grid cube is six tetrahedra, a point sits on every edge that crosses it
void make(const std::string& kind, int sex, const fs::path& out)
{
    if (kind == "card") {  // glasses drawn on one flat card: they have no depth at all
        std::ofstream o(out);
        o << "o garment\n";
        for (int z = 0; z <= 4; ++z)
            for (int x = 0; x <= 12; ++x)
                o << "v " << (x - 6) * 0.012f << ' ' << z * 0.012f << " 0\n";
        for (int z = 0; z < 4; ++z)
            for (int x = 1; x <= 12; ++x)
                o << "f " << z * 13 + x << ' ' << z * 13 + x + 1 << ' ' << z * 13 + x + 14 << ' ' << z * 13 + x + 13 << '\n';
        printf("made card: 65 points, 96 triangles, 0 joined with a far one\n");
        return;
    }
    const Shape j = shape(kind, sex);
    const float cell = j.cell;
    const V3 lo = j.lo, hi = j.hi;
    const int n[3] = {int((hi[0] - lo[0]) / cell) + 1, int((hi[1] - lo[1]) / cell) + 1, int((hi[2] - lo[2]) / cell) + 1};
    auto id = [&](int x, int y, int z) { return uint32_t((z * (n[1] + 1) + y) * (n[0] + 1) + x); };
    std::vector<float> f(size_t(n[0] + 1) * (n[1] + 1) * (n[2] + 1));
    std::vector<V3> at(f.size());
    for (int z = 0; z <= n[2]; ++z)
        for (int y = 0; y <= n[1]; ++y)
            for (int x = 0; x <= n[0]; ++x) {
                const uint32_t i = id(x, y, z);
                at[i] = {lo[0] + x * cell, lo[1] + y * cell, lo[2] + z * cell};
                f[i] = j.at(at[i]);
            }
    std::vector<V3> pos;
    std::vector<Face> tris;
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> made;
    auto point = [&](uint32_t a, uint32_t b) {
        const auto [it, fresh] = made.try_emplace({std::min(a, b), std::max(a, b)}, uint32_t(pos.size()));
        if (fresh) {
            const float t = std::clamp(f[a] / (f[a] - f[b]), 0.02f, 0.98f);
            pos.push_back(add(at[a], mul(sub(at[b], at[a]), t)));
        }
        return it->second;
    };
    static const int way[6][2] = {{1, 3}, {3, 2}, {2, 6}, {6, 4}, {4, 5}, {5, 1}};  // (corners of the cube: bit 0 x, 1 y, 2 z)
    for (int z = 0; z < n[2]; ++z)
        for (int y = 0; y < n[1]; ++y)
            for (int x = 0; x < n[0]; ++x) {
                uint32_t c[8];
                bool in = false, off = false;
                for (int k = 0; k < 8; ++k)
                    c[k] = id(x + (k & 1), y + (k >> 1 & 1), z + (k >> 2)), (f[c[k]] < 0 ? in : off) = true;
                if (!in || !off)
                    continue;
                for (const auto& w : way) {
                    const uint32_t q[4] = {c[0], c[w[0]], c[w[1]], c[7]};
                    std::vector<uint32_t> inside, outside;
                    for (uint32_t v : q)
                        (f[v] < 0 ? inside : outside).push_back(v);
                    if (inside.empty() || outside.empty())
                        continue;
                    std::vector<uint32_t> ring;
                    if (inside.size() == 2)
                        ring = {point(inside[0], outside[0]), point(inside[0], outside[1]), point(inside[1], outside[1]), point(inside[1], outside[0])};
                    else if (inside.size() == 1)
                        ring = {point(inside[0], outside[0]), point(inside[0], outside[1]), point(inside[0], outside[2])};
                    else
                        ring = {point(inside[0], outside[0]), point(inside[1], outside[0]), point(inside[2], outside[0])};
                    V3 turn{0, 0, 0};
                    for (size_t k = 1; k + 1 < ring.size(); ++k)
                        turn = add(turn, cross(sub(pos[ring[k]], pos[ring[0]]), sub(pos[ring[k + 1]], pos[ring[0]])));
                    if (dot(turn, sub(at[outside[0]], at[inside[0]])) < 0)  // (they face outwards)
                        std::reverse(ring.begin(), ring.end());
                    for (size_t k = 1; k + 1 < ring.size(); ++k) {
                        const Face t{ring[0], ring[k], ring[k + 1]};
                        if (!j.open(mul(add(add(pos[t[0]], pos[t[1]]), pos[t[2]]), 1 / 3.f)))
                            tris.push_back(t);
                    }
                }
            }
    for (V3& p : pos)
        p = mul(p, j.times);
    std::ofstream o(out);
    o << "o garment\n";
    std::vector<uint32_t> to(pos.size(), 0);
    uint32_t used = 0;
    for (const auto& t : tris)
        for (uint32_t v : t)
            if (!to[v]) {
                to[v] = ++used;
                if (j.z_up)
                    o << "v " << pos[v][0] << ' ' << pos[v][1] << ' ' << pos[v][2] << '\n';
                else
                    o << "v " << pos[v][0] << ' ' << pos[v][2] << ' ' << -pos[v][1] << '\n';  // (a model file: metres, y up)
            }
    for (const auto& t : tris)
        o << "f " << to[t[0]] << ' ' << to[t[1]] << ' ' << to[t[2]] << '\n';
    // points of the file the converter takes for one although they lie apart
    Work w;
    w.pos = pos;
    weld(w);
    std::vector<int> one(w.nweld, -1);
    size_t apart = 0;
    for (size_t v = 0; v < pos.size(); ++v)
        if (int& f = one[w.weld[v]]; f < 0)
            f = int(v);
        else
            apart += len(sub(pos[size_t(f)], pos[v])) > 0.0003f;
    printf("made %s: %u points, %zu triangles, %zu joined with a far one\n", kind.c_str(), used, tris.size(), apart);
}

// ---------------------------------------------------------------- the measure
struct Move {
    M3 r{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};  // rows
    V3 t{0, 0, 0};
    V3 turn(const V3& p) const { return {dot(r[0], p), dot(r[1], p), dot(r[2], p)}; }
    V3 operator()(const V3& p) const { return add(turn(p), t); }
};
M3 times(const M3& a, const M3& b)
{
    M3 r{};
    for (size_t i = 0; i < 3; ++i)
        for (size_t k = 0; k < 3; ++k)
            for (size_t m = 0; m < 3; ++m)
                r[i][k] += a[i][m] * b[m][k];
    return r;
}
// the smallest turn that brings one direction onto another
M3 aim(V3 a, V3 b)
{
    a = unit(a), b = unit(b);
    const V3 v = cross(a, b);
    const float c = dot(a, b), k = 1 / (1 + c);
    return {{{v[0] * v[0] * k + c, v[0] * v[1] * k - v[2], v[0] * v[2] * k + v[1]},
             {v[1] * v[0] * k + v[2], v[1] * v[1] * k + c, v[1] * v[2] * k - v[0]},
             {v[2] * v[0] * k - v[1], v[2] * v[1] * k + v[0], v[2] * v[2] * k + c}}};
}

// the first triangle a ray meets within reach (reach: none)
struct Mesh {
    std::vector<V3> p, mid;
    std::vector<float> r;
    const std::vector<Face>* f;
    Mesh(std::vector<V3> at, const std::vector<Face>& faces) : p(std::move(at)), f(&faces)
    {
        for (const auto& t : faces) {
            const V3 m = mul(add(add(p[t[0]], p[t[1]]), p[t[2]]), 1 / 3.f);
            mid.push_back(m);
            r.push_back(std::max({len(sub(p[t[0]], m)), len(sub(p[t[1]], m)), len(sub(p[t[2]], m))}) + 1e-5f);
        }
    }
    float ray(const V3& o, const V3& d, float reach) const
    {
        float best = reach;
        for (size_t i = 0; i < mid.size(); ++i) {
            const V3 m = sub(mid[i], o);
            const float a = dot(m, d);
            if (a < -r[i] || a - r[i] > best || dot(m, m) - a * a > r[i] * r[i])
                continue;
            const Face& t = (*f)[i];
            const V3 e1 = sub(p[t[1]], p[t[0]]), e2 = sub(p[t[2]], p[t[0]]), q = cross(d, e2);
            const float det = dot(e1, q);
            if (std::fabs(det) < 1e-14f)
                continue;
            const V3 s = sub(o, p[t[0]]), w = cross(s, e1);
            const float u = dot(s, q) / det, v = dot(d, w) / det, at = dot(e2, w) / det;
            if (u > -1e-5f && v > -1e-5f && u + v < 1 + 1e-5f && at >= 0 && at < best)
                best = at;
        }
        return best;
    }
    // the last one within reach (the tubes of a body run into each other: the first is not its outside); < 0: none
    float last(const V3& o, const V3& d, float reach) const
    {
        float at = -1;
        for (float from = 0; from < reach;) {
            const float next = ray(add(o, mul(d, from)), d, reach - from);
            if (next >= reach - from)
                break;
            at = from + next, from = at + 1e-4f;
        }
        return at;
    }
};

template <class B>
const body::Joints& turns_at(const B& b)  // (0.42.0 knew no other joints than the ones it measured)
{
    if constexpr (requires { b.rest; })
        return b.rest;
    else
        return b.joints;
}

struct Rig {
    const body::Body& b;
    std::map<uint32_t, int> part;  // joint -> 0 trunk; 1 upper arm L, 2 forearm L, 3 and 4 R; 5 to 8 the legs
    explicit Rig(const body::Body& body) : b(body)
    {
#ifdef POSE_LIMB_PART
        for (uint32_t id : b.known) {
            const auto l = body::limb_part(id);
            part[id] = l.limb ? l.limb * 2 - 1 + l.lower : 0;
        }
#endif
        const char* names[8] = {"BM_L_UpperArm", "BM_L_Forearm SKEL_L_Hand", "BM_R_UpperArm", "BM_R_Forearm SKEL_R_Hand",
                                "BM_L_Thigh", "BM_L_Calf BM_L_Foot", "BM_R_Thigh", "BM_R_Calf BM_R_Foot"};
        for (int i = 0; i < 8; ++i)
            for (const std::string& n : words(names[i]))
                part[joaat(n)] = i + 1;
    }
    V3 at(int joint, int side) const { return turns_at(b).at({joint, side}); }
    std::array<V3, 3> limb(int l) const  // shoulder, elbow, wrist or hip, knee, ankle
    {
        return l < 2 ? std::array<V3, 3>{at(body::Arm, l + 1), at(body::Forearm, l + 1), at(body::Hand, l + 1)}
                     : std::array<V3, 3>{at(body::Thigh, l - 1), at(body::Calf, l - 1), at(body::Foot, l - 1)};
    }
    // (a garment's point may follow more joints than one of the skin)
    template <size_t N>
    std::vector<V3> pose(const std::vector<V3>& p, const std::vector<std::array<uint32_t, N>>& j, const std::vector<std::array<float, N>>& w,
                         const std::array<Move, 9>& m) const
    {
        std::vector<V3> r(p.size(), V3{0, 0, 0});
        for (size_t v = 0; v < p.size(); ++v)
            for (size_t k = 0; k < N; ++k)
                if (w[v][k] > 0) {
                    const auto it = part.find(j[v][k]);
                    r[v] = add(r[v], mul(m[size_t(it == part.end() ? 0 : it->second)](p[v]), w[v][k]));
                }
        return r;
    }
};

// how much of a limb has cloth outside the skin, in percent: 14 places on the line q (0 to 1 its first half, 1 to 2 the second), 24 directions
double inside(const Mesh& skin, const Mesh& over, const V3 (&q)[3], float first, float last)
{
    int on = 0, all = 0;
    for (int i = 0; i < 14; ++i) {
        const float u = first + (last - first) * float(i) / 13;
        const V3 a = q[int(u)], d = unit(sub(q[int(u) + 1], a)), c = add(a, mul(sub(q[int(u) + 1], a), u - std::floor(u)));
        const V3 s1 = unit(cross(d, std::fabs(d[0]) < 0.8f ? V3{1, 0, 0} : V3{0, 1, 0})), s2 = cross(d, s1);
        float r[24], sorted[24];
        for (int k = 0; k < 24; ++k) {
            const V3 o = add(mul(s1, std::cos(k * 0.2617994f)), mul(s2, std::sin(k * 0.2617994f)));
            r[k] = sorted[k] = skin.ray(c, o, 0.16f);
        }
        std::sort(sorted, sorted + 24);
        for (int k = 0; k < 24; ++k) {
            const V3 o = add(mul(s1, std::cos(k * 0.2617994f)), mul(s2, std::sin(k * 0.2617994f)));
            const float here = std::min(r[k], sorted[12] * 1.8f), from = here + 0.12f, hit = over.ray(add(c, mul(o, from)), mul(o, -1), from);
            on += hit < from && from - hit >= here - 0.0005f, ++all;
        }
    }
    return 100.0 * on / all;
}

struct Pose {
    const char* name;
    std::array<std::array<V3, 2>, 4> to;  // the two halves of arm L, arm R, leg L, leg R; x points away from the body, 0 0 0: as built
};
const Pose poses[] = {
    {"built", {}},
    {"standing", {{{{{.30f, .02f, -1}, {.16f, -.18f, -1}}}, {{{.30f, .02f, -1}, {.16f, -.18f, -1}}}}}},
    {"hip", {{{{{.30f, .02f, -1}, {.16f, -.18f, -1}}}, {{{.80f, .25f, -.75f}, {-.75f, -.30f, -.60f}}}}}},
    {"forward", {{{{{.15f, -1, -.15f}, {.05f, -1, -.05f}}}, {{{.15f, -1, -.15f}, {.05f, -1, -.05f}}}}}},
    {"up", {{{{{.45f, -.10f, 1}, {.10f, -.10f, 1}}}, {{{.45f, -.10f, 1}, {.10f, -.10f, 1}}}}}},
    {"walking", {{{{{.25f, -.45f, -1}, {.06f, -.95f, -.80f}}}, {{{.25f, .50f, -1}, {.12f, .10f, -1}}},
                  {{{.05f, .42f, -1}, {.03f, .70f, -1}}}, {{{.05f, -.42f, -1}, {.03f, -.20f, -1}}}}}},
};

void measure(int sex, const fs::path& file, const fs::path& plugins)
{
    const Fitted g = mgf_read(read_file(file, 64 << 20, "fitted garment"));
    std::vector<std::string> notes;
    const body::Body b = plugins.empty() ? body::mannequin(sex) : pipe::body_for(plugins, {}, sex, notes);
    const Rig rig(b);
    std::vector<Face> cloth;
    for (size_t i = 0; i + 2 < g.idx.size(); i += 3)
        cloth.push_back({g.idx[i], g.idx[i + 1], g.idx[i + 2]});
    std::set<std::pair<uint32_t, uint32_t>> edges;
    for (const auto& t : cloth)
        for (size_t k = 0; k < 3; ++k)
            edges.insert(std::minmax(t[k], t[(k + 1) % 3]));
    float hem = 1e9f, top = -1e9f;
    for (const V3& p : g.pos)
        hem = std::min(hem, p[2]), top = std::max(top, p[2]);
    // the body's skin in small pieces: triangle, place in it, area
    struct Spot {
        size_t tri;
        V3 w;
        float area;
        int on;  // 0 trunk, 1 left arm, 2 right arm
    };
    std::vector<Spot> spots;
    {
        const Mesh still(b.pos, b.tris);
        for (size_t t = 0; t < b.tris.size(); ++t) {
            const Face& T = b.tris[t];
            const V3 n = cross(sub(b.pos[T[1]], b.pos[T[0]]), sub(b.pos[T[2]], b.pos[T[0]]));
            const float area = len(n) / 2, side = std::max({len(sub(b.pos[T[1]], b.pos[T[0]])), len(sub(b.pos[T[2]], b.pos[T[0]])), len(sub(b.pos[T[2]], b.pos[T[1]]))});
            const int cut = std::max(1, int(std::ceil(side / 0.03f)));
            for (int x = 0; x < cut; ++x)
                for (int y = 0; x + y < cut; ++y)
                    for (int half = 0; half < (x + y + 1 < cut ? 2 : 1); ++half) {
                        const float u = (float(x) + (half ? 2.f : 1.f) / 3) / cut, v = (float(y) + (half ? 2.f : 1.f) / 3) / cut;
                        const V3 w{1 - u - v, u, v}, p = add(add(mul(b.pos[T[0]], w[0]), mul(b.pos[T[1]], w[1])), mul(b.pos[T[2]], w[2]));
                        const V3 d = unit(n);
                        int on = -1;
                        for (int l = 0; l < 2; ++l) {
                            const auto q = rig.limb(l);
                            const float s = dot(sub(p, q[0]), unit(sub(q[2], q[0]))) / len(sub(q[2], q[0]));
                            if (b.region[T[0]] == body::Arms && (p[0] > 0) == (l == 0))
                                on = s > 0.22f && s < 0.88f ? l + 1 : -2;
                        }
                        if (on == -1 && b.region[T[0]] == body::Torso && p[2] > hem + 0.03f && p[2] < rig.at(body::Arm, 1)[2] - 0.03f)
                            on = 0;
                        // (inside another part of the body nobody sees it, and a hem does not close below)
                        if (on >= 0 && d[2] > -0.6f && still.ray(add(p, mul(d, 0.002f)), d, 0.05f) >= 0.05f)
                            spots.push_back({t, w, area / float(cut * cut), on});
                    }
        }
    }
    for (const Pose& pose : poses) {
        std::array<Move, 9> m;
        for (int l = 0; l < 4; ++l) {
            V3 up = pose.to[size_t(l)][0], low = pose.to[size_t(l)][1];
            if (len(up) == 0)
                continue;
            if (l % 2)
                up[0] = -up[0], low[0] = -low[0];
            const auto q = rig.limb(l);
            Move &u = m[size_t(l * 2 + 1)], &d = m[size_t(l * 2 + 2)];
            u.r = aim(sub(q[1], q[0]), up);
            u.t = sub(q[0], u.turn(q[0]));
            d.r = times(aim(u.turn(sub(q[2], q[1])), low), u.r);
            d.t = sub(u(q[1]), d.turn(q[1]));
        }
        const Mesh skin(rig.pose(b.pos, b.joint, b.weight, m), b.tris), over(rig.pose(g.pos, g.joint, g.weight, m), cloth);
        printf("%s", pose.name);
        if (const char* dir = std::getenv("MODMEE_POSE_DUMP")) {  // (to look at it: the posed body and cloth as model files)
            for (const auto& [name, mesh] : {std::pair<std::string, const Mesh*>{"body", &skin}, {"cloth", &over}}) {
                std::ofstream o(fs::path(dir) / (std::string(pose.name) + "-" + name + ".obj"));
                for (const V3& p : mesh->p)
                    o << "v " << p[0] << ' ' << p[2] << ' ' << -p[1] << '\n';
                for (const Face& t : *mesh->f)
                    o << "f " << t[0] + 1 << ' ' << t[1] + 1 << ' ' << t[2] + 1 << '\n';
            }
        }
        for (int l = 0; l < 2; ++l) {  // from below the armpit to above the wrist
            const auto rest = rig.limb(l);
            const V3 q[3] = {m[size_t(l * 2 + 1)](rest[0]), m[size_t(l * 2 + 1)](rest[1]), m[size_t(l * 2 + 2)](rest[2])};
            printf(" arm%c %.1f", l ? 'R' : 'L', inside(skin, over, q, 0.36f, 1.76f));
        }
        // skin in front of the outermost cloth, and skin with no cloth over it, in square centimetres; trunk and arms
        double through[2] = {}, bare[2] = {}, whole[2] = {};
        for (const Spot& s : spots) {
            const Face& T = b.tris[s.tri];
            const V3 d = unit(cross(sub(skin.p[T[1]], skin.p[T[0]]), sub(skin.p[T[2]], skin.p[T[0]])));
            const V3 p = add(add(mul(skin.p[T[0]], s.w[0]), mul(skin.p[T[1]], s.w[1])), mul(skin.p[T[2]], s.w[2]));
            const float hit = over.ray(add(p, mul(d, 0.10f)), mul(d, -1), 0.15f);
            const size_t at = s.on > 0;
            (hit >= 0.15f ? bare : hit > 0.1003f ? through : whole)[at] += s.area * 1e4;
        }
        size_t torn = 0;
        float longest = 0;
        for (const auto& [a, c] : edges) {
            const float was = len(sub(g.pos[a], g.pos[c])), is = len(sub(over.p[a], over.p[c]));
            torn += is > 2 * was && is > was + 0.01f, longest = std::max(longest, is);
        }
        printf(" trunk through %.1f bare %.1f of %.0f arms through %.1f bare %.1f of %.0f torn %.2f edge %.1f\n", through[0], bare[0], through[0] + bare[0] + whole[0],
               through[1], bare[1], through[1] + bare[1] + whole[1], 100.0 * double(torn) / double(std::max<size_t>(edges.size(), 1)), double(longest) * 100);
    }
}

// Standing as built: the gap between skin and cloth all round (cm: average and least), and how many of 24 directions have cloth.
void seat(int sex, const fs::path& file, const fs::path& plugins)
{
    const Fitted g = mgf_read(read_file(file, 64 << 20, "fitted garment"));
    std::vector<std::string> notes;
    const body::Body b = plugins.empty() ? body::mannequin(sex) : pipe::body_for(plugins, {}, sex, notes);
    std::vector<Face> faces, trunk;
    for (size_t i = 0; i + 2 < g.idx.size(); i += 3)
        faces.push_back({g.idx[i], g.idx[i + 1], g.idx[i + 2]});
    for (const Face& t : b.tris)
        if (b.region[t[0]] != body::Arms)
            trunk.push_back(t);
    const Mesh skin(b.pos, trunk), cloth(g.pos, faces);
    // from the middle outwards in 24 directions: the skin, then the cloth over it
    auto all_round = [&](const char* name, const V3& c, float reach) {  // (reach: so far out the skin is looked for)
        double gap = 0, least = 99;
        int on = 0;
        for (int k = 0; k < 24; ++k) {
            const V3 o{std::cos(k * 0.2617994f), std::sin(k * 0.2617994f), 0};
            const float in = skin.last(c, o, reach), hit = cloth.last(c, o, reach + 0.3f);
            if (in > 0 && hit > 0)
                ++on, gap += double(hit - in) * 100, least = std::min(least, double(hit - in) * 100);
        }
        printf("%s on %d gap %.1f least %.1f ", name, on, on ? gap / on : 99., on ? least : 99.);
    };
    Box all;
    for (const V3& p : g.pos)
        all.add(p);
    if (g.kind == Kind::Hat) {
        const V3 c{0, -0.012f, b.top - 0.06f};
        all_round("head", c, 0.25f);
        const float up = skin.last(c, {0, 0, 1}, 0.3f), over = cloth.last(c, {0, 0, 1}, 0.6f);
        printf("over the top %.1f edge %.1f below the top", up > 0 && over > 0 ? double(over - up) * 100 : 99., double(b.top - all.lo[2]) * 100);
    } else if (g.kind == Kind::Glasses) {
        double lens = 99, beside = 99;
        for (const V3& p : g.pos) {
            const float deep = (p[1] - all.lo[1]) / std::max(all.size()[1], 1e-6f);
            if (deep < 0.05f && std::fabs(p[0]) > 0.02f && std::fabs(p[0]) < 0.05f) {  // (a lens: how far before the face)
                if (const float in = skin.last({p[0], 0, p[2]}, {0, -1, 0}, 0.3f); in > 0)
                    lens = std::min(lens, double(-p[1] - in) * 100);
            } else if (deep > 0.2f && deep < 0.6f)  // (a temple: how far beside the head)
                if (const float in = skin.last({0, p[1], p[2]}, {p[0] > 0 ? 1.f : -1.f, 0, 0}, 0.3f); in > 0)
                    beside = std::min(beside, double(std::fabs(p[0]) - in) * 100);
        }
        printf("before the face %.1f beside the head %.1f height %.1f below the top", lens, beside, double(b.top - all.centre()[2]) * 100);
    } else if (g.kind == Kind::Shoes) {
        std::vector<uint32_t> up(g.pos.size());
        std::iota(up.begin(), up.end(), 0u);
        auto top = [&](uint32_t i) {
            while (up[i] != i)
                i = up[i] = up[up[i]];
            return i;
        };
        for (const Face& t : faces)
            for (size_t k = 1; k < 3; ++k)
                up[top(g.weld[t[k]])] = top(g.weld[t[0]]);
        std::set<uint32_t> pieces;
        for (const Face& t : faces)
            pieces.insert(top(g.weld[t[0]]));
        printf("%zu shoes ", pieces.size());
        for (int side : {1, 2}) {
            const V3 f = b.joints.at({body::Foot, side});
            all_round(side == 1 ? "left" : "right", {f[0], f[1], f[2] + 0.05f}, 0.075f);
            const V3 sole{f[0], f[1], b.floor + 0.03f};
            const float toe = skin.last(sole, {0, -1, 0}, 0.4f), tip = cloth.last(sole, {0, -1, 0}, 0.5f);
            printf("toe %.1f ", toe > 0 && tip > 0 ? double(tip - toe) * 100 : -99.);
        }
    } else
        all_round("waist", {0, 0, all.hi[2] - 0.03f}, 0.4f);
    printf("\n");
}

// Standing as built: how much of each leg (from below the crotch to above the ankle) and of each foot (heel to toes) has the cloth outside.
void legs(int sex, const fs::path& file, const fs::path& plugins)
{
    const Fitted g = mgf_read(read_file(file, 64 << 20, "fitted garment"));
    std::vector<std::string> notes;
    const body::Body b = plugins.empty() ? body::mannequin(sex) : pipe::body_for(plugins, {}, sex, notes);
    const Rig rig(b);
    std::vector<Face> cloth;
    for (size_t i = 0; i + 2 < g.idx.size(); i += 3)
        cloth.push_back({g.idx[i], g.idx[i + 1], g.idx[i + 2]});
    const Mesh skin(b.pos, b.tris), over(g.pos, cloth);
    for (int l = 0; l < 2; ++l) {
        const auto r = rig.limb(l + 2);
        const V3 leg[3] = {r[0], r[1], r[2]};
        const auto along = [&](float y) { return V3{r[2][0], r[2][1] - y, b.floor + 0.045f}; };
        const V3 foot[3] = {along(-0.02f), along(0.06f), along(0.14f)};
        printf("leg%c %.1f foot%c %.1f ", l ? 'R' : 'L', inside(skin, over, leg, 0.35f, 1.85f), l ? 'R' : 'L', inside(skin, over, foot, 0, 1.999f));
    }
    printf("\n");
}

// joints NAME ...: what the converter takes every bone of one skeleton for
void joints(int n, char** names)
{
    static const char* const what[] = {"Hips", "Spine", "Neck", "Head", "Clavicle", "Arm", "Forearm", "Hand", "Thigh", "Calf", "Foot", "Toe"};
#ifdef POSE_JOINTS_OF
    const auto all = fit::joints_of(std::vector<std::string>(names, names + n));
#else
    std::vector<std::optional<body::Key>> all;
    for (int i = 0; i < n; ++i)
        all.push_back(fit::joint(names[i]));
#endif
    for (const auto& k : all)
        printf("%s%s ", k ? what[k->first] : "-", !k || !k->second ? "" : k->second == 1 ? "L" : "R");
    printf("\n");
}
}  // namespace

int main(int argc, char** argv)
{
    const std::string what = argc > 1 ? argv[1] : "";
    try {
        if (what == "make" && argc == 5)
            return make(argv[2], atoi(argv[3]), argv[4]), 0;
        if (what == "measure" && argc >= 4)
            return measure(atoi(argv[2]), argv[3], argc > 4 ? argv[4] : ""), 0;
        if (what == "seat" && argc >= 4)
            return seat(atoi(argv[2]), argv[3], argc > 4 ? argv[4] : ""), 0;
        if (what == "legs" && argc >= 4)
            return legs(atoi(argv[2]), argv[3], argc > 4 ? argv[4] : ""), 0;
        if (what == "joints")
            return joints(argc - 2, argv + 2), 0;
    } catch (const std::exception& e) {
        printf("FAIL %s\n", e.what());
        return 1;
    }
    return helper_main(argc, argv);
}
