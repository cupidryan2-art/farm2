#pragma once
// Geometry helpers for tests: car footprints as oriented rectangles.
#include <algorithm>
#include <cmath>
#include <vector>

#include "core/common/Vec2f.h"

namespace farm::test {

struct Obb {  // oriented rectangle: center, unit axis along the length, full length / width
    Vec2f c, u;
    float length = 0, width = 0;
    Vec2f v() const { return {-u.y, u.x}; }
    std::vector<Vec2f> corners() const {
        const Vec2f a = u * (length * 0.5f), b = v() * (width * 0.5f);
        return {c + a + b, c + a - b, c - a - b, c - a + b};
    }
};

inline bool overlap(const Obb& p, const Obb& q, float margin = 0.f) {
    const Vec2f axes[4] = {p.u, p.v(), q.u, q.v()};
    const auto pc = p.corners(), qc = q.corners();
    for (const Vec2f& ax : axes) {
        float pmin = 1e30f, pmax = -1e30f, qmin = 1e30f, qmax = -1e30f;
        for (const Vec2f& x : pc) { const float d = x.dot(ax); pmin = std::min(pmin, d); pmax = std::max(pmax, d); }
        for (const Vec2f& x : qc) { const float d = x.dot(ax); qmin = std::min(qmin, d); qmax = std::max(qmax, d); }
        if (pmax + margin <= qmin || qmax + margin <= pmin) return false;  // separating axis
    }
    return true;
}

// Rounded outline points (corner radius 30% of the width) for clearance measurements.
inline std::vector<Vec2f> outline(const Obb& o) {
    const float r = o.width * 0.3f, hl = o.length * 0.5f - r, hw = o.width * 0.5f - r;
    const Vec2f v = o.v();
    std::vector<Vec2f> pts;
    const Vec2f corners[4] = {{hl, hw}, {-hl, hw}, {-hl, -hw}, {hl, -hw}};
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i <= 6; ++i) {
            const float a = (static_cast<float>(k) * 90.f + static_cast<float>(i) * 15.f) * 3.14159265f / 180.f;
            const Vec2f local = corners[k] + Vec2f{std::cos(a), std::sin(a)} * r;
            pts.push_back(o.c + o.u * local.x + v * local.y);
        }
    for (int i = 1; i < 10; ++i) {
        const float x = -hl + 2.f * hl * static_cast<float>(i) / 10.f;
        pts.push_back(o.c + o.u * x + v * (hw + r));
        pts.push_back(o.c + o.u * x - v * (hw + r));
    }
    return pts;
}

} // namespace farm::test
