#pragma once
// Minimal 2D vector in logical coordinates (1080x1920, y down). No engine types in core.
#include <cmath>

namespace farm {

struct Vec2f {
    float x = 0.f;
    float y = 0.f;

    constexpr Vec2f() = default;
    constexpr Vec2f(float x_, float y_) : x(x_), y(y_) {}

    constexpr Vec2f operator+(Vec2f o) const { return {x + o.x, y + o.y}; }
    constexpr Vec2f operator-(Vec2f o) const { return {x - o.x, y - o.y}; }
    constexpr Vec2f operator*(float s) const { return {x * s, y * s}; }
    constexpr Vec2f operator/(float s) const { return {x / s, y / s}; }
    Vec2f& operator+=(Vec2f o) { x += o.x; y += o.y; return *this; }
    Vec2f& operator-=(Vec2f o) { x -= o.x; y -= o.y; return *this; }
    constexpr bool operator==(Vec2f o) const { return x == o.x && y == o.y; }
    constexpr bool operator!=(Vec2f o) const { return !(*this == o); }

    constexpr float dot(Vec2f o) const { return x * o.x + y * o.y; }
    constexpr float cross(Vec2f o) const { return x * o.y - y * o.x; }
    float length() const { return std::sqrt(x * x + y * y); }
    constexpr float lengthSq() const { return x * x + y * y; }
    Vec2f normalized() const {
        const float l = length();
        return l > 0.f ? Vec2f{x / l, y / l} : Vec2f{};
    }
};

inline Vec2f lerp(Vec2f a, Vec2f b, float t) { return a + (b - a) * t; }
inline float distance(Vec2f a, Vec2f b) { return (b - a).length(); }

} // namespace farm
