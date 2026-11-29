#pragma once
// Interpolation between two logic ticks (the view renders between the pose before the last
// step and the pose after it). Pure math, no raylib — unit tested in tests/test_interp.cpp.
#include <cmath>

#include "core/common/Vec2f.h"

namespace farm::view {

// Unit heading between a and b along the shorter arc (t in [0, 1]); never passes through a
// zero vector, so a car turning 180° in one tick (reverse -> forward) does not collapse.
inline Vec2f lerpHeading(Vec2f a, Vec2f b, float t) {
    constexpr float kPi = 3.14159265358979f;
    const float a0 = std::atan2(a.y, a.x), a1 = std::atan2(b.y, b.x);
    float d = a1 - a0;
    while (d > kPi) d -= 2.f * kPi;
    while (d <= -kPi) d += 2.f * kPi;
    const float ang = a0 + d * t;
    return {std::cos(ang), std::sin(ang)};
}

struct Pose {
    Vec2f pos;
    Vec2f heading{0, -1};
    bool visible = false;
    float scale = 1.f;  // drawing scale (1 everywhere; the stashed car is shown smaller)
};

// Interpolated pose. A pose that appears, disappears or jumps farther than snapDistance in
// one tick (teleports such as the claw) is not interpolated: the newer pose is shown.
inline Pose interpolate(const Pose& prev, const Pose& cur, float alpha, float snapDistance) {
    if (!prev.visible || !cur.visible || distance(prev.pos, cur.pos) > snapDistance) return cur;
    return {lerp(prev.pos, cur.pos, alpha), lerpHeading(prev.heading, cur.heading, alpha), true,
            prev.scale + (cur.scale - prev.scale) * alpha};
}

inline float clamp01(float t) { return t < 0.f ? 0.f : (t > 1.f ? 1.f : t); }

} // namespace farm::view
