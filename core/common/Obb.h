#pragma once
// Oriented rectangle (car body) and a separating-axis overlap test. Pure math.
#include <algorithm>
#include <array>

#include "core/common/Vec2f.h"

namespace farm {

struct Obb {
    Vec2f c;            // center
    Vec2f u{1, 0};      // unit axis along the length
    float length = 0, width = 0;
    Vec2f v() const { return {-u.y, u.x}; }
    std::array<Vec2f, 4> corners() const {
        const Vec2f a = u * (length * 0.5f), b = v() * (width * 0.5f);
        return {c + a + b, c + a - b, c - a - b, c - a + b};
    }
};

// Axis-aligned rectangle as an Obb.
inline Obb rectObb(float x0, float y0, float x1, float y1) {
    return {{(x0 + x1) * 0.5f, (y0 + y1) * 0.5f}, {1, 0}, x1 - x0, y1 - y0};
}

inline bool overlaps(const Obb& p, const Obb& q) {
    const Vec2f axes[4] = {p.u, p.v(), q.u, q.v()};
    const auto pc = p.corners(), qc = q.corners();
    for (const Vec2f& ax : axes) {
        float pmin = 1e30f, pmax = -1e30f, qmin = 1e30f, qmax = -1e30f;
        for (const Vec2f& x : pc) { const float d = x.dot(ax); pmin = std::min(pmin, d); pmax = std::max(pmax, d); }
        for (const Vec2f& x : qc) { const float d = x.dot(ax); qmin = std::min(qmin, d); qmax = std::max(qmax, d); }
        if (pmax <= qmin || qmax <= pmin) return false;  // separating axis
    }
    return true;
}

} // namespace farm
