#pragma once
// Small raylib drawing helpers shared by the scene views.
#include <raylib.h>

#include <string>

#include "core/common/Types.h"
#include "core/common/Vec2f.h"

namespace farm::view {

inline Vector2 rv(Vec2f v) { return {v.x, v.y}; }
inline Vec2f fv(Vector2 v) { return {v.x, v.y}; }

// Texture centered at `center`, uniformly scaled, rotated clockwise by rotationDeg.
void drawSpriteScaled(const Texture2D& t, Vector2 center, float scale, float rotationDeg = 0.f, Color tint = WHITE);
// Rounded rectangle with a soft drop shadow below it (radius in px).
void roundedPanel(Rectangle r, float radius, Color fill, Color shadow);
Color withAlpha(Color c, float alpha);
// Global UI alpha (1 by default): popups fading out set it while they draw; text, sprites and the
// skin multiply their colors by it (ua).
float& uiAlpha();
inline Color ua(Color c) { return withAlpha(c, uiAlpha()); }

const char* sizeKey(VehicleSize s);  // "s" / "m" / "l" (sprite file names)

// Buttons and panels: view/Skin.h (D33).

// Text with an outline (drawn as offset copies) and an optional drop shadow, centred.
void drawTextOutlined(const Font& font, const char* text, Vector2 center, float size, float spacing, Color fill,
                      Color outline, float thickness, bool shadow = true);

inline float easeOutBack(float t) {
    const float c1 = 1.70158f, c3 = c1 + 1.f, u = t - 1.f;
    return 1.f + c3 * u * u * u + c1 * u * u;
}
inline float easeOutCubic(float t) {
    const float u = 1.f - t;
    return 1.f - u * u * u;
}

// Oriented box hit test: point inside a box of the given half extents along heading / its normal.
bool insideOriented(Vec2f p, Vec2f center, Vec2f heading, float halfLength, float halfWidth);

} // namespace farm::view
