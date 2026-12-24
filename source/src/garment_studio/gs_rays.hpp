// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: straight lines through a set of triangles (is there cloth over this place of the skin?), by a uniform grid.
#pragma once
#include "gs_util.hpp"

#include <array>
#include <cmath>
#include <vector>

namespace mgs {

class Rays {
public:
    using Tri = std::array<uint32_t, 3>;
    // both lists have to live as long as this
    void build(const std::vector<V3>& pos, const std::vector<Tri>& tri, float cell = 0.02f)
    {
        pos_ = &pos, tri_ = &tri;
        Box b;
        for (const auto& t : tri)
            for (uint32_t i : t)
                b.add(pos[i]);
        if (tri.empty())
            b.add({0, 0, 0});
        size_t cells = 0;
        for (cell_ = cell;; cell_ *= 1.5f) {
            cells = 1;
            for (size_t k = 0; k < 3; ++k) {
                lo_[k] = b.lo[k] - cell_ * 0.5f;
                dim_[k] = std::max(1, int(std::min(4000.f, std::ceil((b.hi[k] - lo_[k]) / cell_ + 0.5f))));
                cells *= size_t(dim_[k]);
            }
            if (cells <= 1'500'000)
                break;
        }
        first_.assign(cells + 1, 0);
        auto each = [&](auto&& take) {
            for (uint32_t t = 0; t < tri.size(); ++t) {
                Box q;
                for (uint32_t i : tri[t])
                    q.add(pos[i]);
                int a[3], z[3];
                for (size_t k = 0; k < 3; ++k)
                    a[k] = coord(q.lo[k] - 1e-5f, k), z[k] = coord(q.hi[k] + 1e-5f, k);
                for (int zz = a[2]; zz <= z[2]; ++zz)
                    for (int y = a[1]; y <= z[1]; ++y)
                        for (int x = a[0]; x <= z[0]; ++x)
                            take(index(x, y, zz), t);
            }
        };
        each([&](size_t c, uint32_t) { ++first_[c + 1]; });
        for (size_t i = 1; i < first_.size(); ++i)
            first_[i] += first_[i - 1];
        list_.resize(first_.back());
        std::vector<uint32_t> fill(first_.begin(), first_.end() - 1);
        each([&](size_t c, uint32_t t) { list_[fill[c]++] = t; });
        seen_.assign(tri.size(), 0), turn_ = 0;
    }
    // every place where the line from a to b passes a triangle: take(how far along, 0..1; the triangle)
    template <class Take>
    void through(const V3& a, const V3& b, Take&& take)
    {
        if (!tri_ || tri_->empty())
            return;
        const V3 d = sub(b, a);
        // the stretch inside the grid
        float from = 0, to = 1;
        for (size_t k = 0; k < 3; ++k) {
            const float lo = lo_[k], hi = lo_[k] + cell_ * float(dim_[k]);
            if (std::fabs(d[k]) < 1e-9f) {
                if (a[k] < lo || a[k] > hi)
                    return;
                continue;
            }
            float x = (lo - a[k]) / d[k], y = (hi - a[k]) / d[k];
            if (x > y)
                std::swap(x, y);
            from = std::max(from, x), to = std::min(to, y);
        }
        if (!(from <= to))
            return;
        if (++turn_ == 0) {
            std::fill(seen_.begin(), seen_.end(), 0);
            turn_ = 1;
        }
        int c[3], step[3];
        float next[3], one[3];
        const V3 s = add(a, mul(d, from));
        for (size_t k = 0; k < 3; ++k) {
            c[k] = coord(s[k], k);
            step[k] = d[k] > 0 ? 1 : -1;
            if (std::fabs(d[k]) < 1e-9f) {
                next[k] = one[k] = 1e30f;
                continue;
            }
            next[k] = (lo_[k] + cell_ * float(c[k] + (step[k] > 0 ? 1 : 0)) - a[k]) / d[k];
            one[k] = cell_ / std::fabs(d[k]);
        }
        for (int guard = 0; guard < 20000; ++guard) {
            const size_t at = index(c[0], c[1], c[2]);
            for (uint32_t i = first_[at]; i < first_[at + 1]; ++i) {
                const uint32_t t = list_[i];
                if (seen_[t] == turn_)
                    continue;
                seen_[t] = turn_;
                float where;
                if (cross_tri(a, d, (*tri_)[t], where))
                    take(where, t);
            }
            const int k = next[0] < next[1] ? (next[0] < next[2] ? 0 : 2) : (next[1] < next[2] ? 1 : 2);
            if (next[k] > to)
                break;
            c[k] += step[k], next[k] += one[k];
            if (c[k] < 0 || c[k] >= dim_[k])
                break;
        }
    }

private:
    const std::vector<V3>* pos_ = nullptr;
    const std::vector<Tri>* tri_ = nullptr;
    float cell_ = 0.02f;
    V3 lo_{0, 0, 0};
    int dim_[3] = {1, 1, 1};
    std::vector<uint32_t> first_, list_, seen_;
    uint32_t turn_ = 0;
    int coord(float v, size_t k) const
    {
        const float c = (v - lo_[k]) / cell_;
        return std::isfinite(c) ? int(std::clamp(std::floor(c), 0.f, float(dim_[k] - 1))) : 0;
    }
    size_t index(int x, int y, int z) const { return (size_t(z) * size_t(dim_[1]) + size_t(y)) * size_t(dim_[0]) + size_t(x); }
    bool cross_tri(const V3& a, const V3& d, const Tri& t, float& where) const
    {
        const V3 &p = (*pos_)[t[0]], e1 = sub((*pos_)[t[1]], p), e2 = sub((*pos_)[t[2]], p);
        const V3 h = cross(d, e2);
        const float det = dot(e1, h);
        if (std::fabs(det) < 1e-14f)
            return false;
        const V3 s = sub(a, p);
        const float u = dot(s, h) / det;
        if (u < -1e-4f || u > 1.0001f)
            return false;
        const V3 q = cross(s, e1);
        const float v = dot(d, q) / det;
        if (v < -1e-4f || u + v > 1.0001f)
            return false;
        where = dot(e2, q) / det;
        return where >= 0 && where <= 1;
    }
};

}  // namespace mgs
