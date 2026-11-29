#include "view/DrawUtil.h"

#include <algorithm>
#include <cmath>

#include "view/TextUtil.h"

namespace farm::view {

void drawSpriteScaled(const Texture2D& t, Vector2 center, float scale, float rotationDeg, Color tint) {
    const float w = static_cast<float>(t.width) * scale, h = static_cast<float>(t.height) * scale;
    DrawTexturePro(t, {0, 0, static_cast<float>(t.width), static_cast<float>(t.height)}, {center.x, center.y, w, h},
                   {w * 0.5f, h * 0.5f}, rotationDeg, ua(tint));
}

void roundedPanel(Rectangle r, float radius, Color fill, Color shadow) {
    const float rr = radius / std::min(r.width, r.height) * 2.f;
    DrawRectangleRounded({r.x, r.y + 6, r.width, r.height}, rr, 10, shadow);
    DrawRectangleRounded(r, rr, 10, fill);
}

float& uiAlpha() {
    static float a = 1.f;
    return a;
}

Color withAlpha(Color c, float alpha) {
    c.a = static_cast<unsigned char>(std::clamp(alpha, 0.f, 1.f) * static_cast<float>(c.a));
    return c;
}

const char* sizeKey(VehicleSize s) {
    switch (s) {
        case VehicleSize::Small: return "s";
        case VehicleSize::Medium: return "m";
        case VehicleSize::Large: return "l";
    }
    return "m";
}

void drawTextOutlined(const Font& font, const char* text, Vector2 c, float size, float spacing, Color fill, Color outline,
                      float t, bool shadow) {
    if (shadow) drawTextCentered(font, text, {c.x, c.y + t + 3.f}, size, spacing, withAlpha(outline, 0.45f));
    for (int k = 0; k < 12; ++k) {
        const float a = static_cast<float>(k) * 3.14159265f / 6.f;
        drawTextCentered(font, text, {c.x + std::cos(a) * t, c.y + std::sin(a) * t}, size, spacing, outline);
    }
    drawTextCentered(font, text, c, size, spacing, fill);
}

bool insideOriented(Vec2f p, Vec2f center, Vec2f heading, float halfLength, float halfWidth) {
    const Vec2f d = p - center, n{-heading.y, heading.x};
    return std::abs(d.dot(heading)) <= halfLength && std::abs(d.dot(n)) <= halfWidth;
}

} // namespace farm::view
