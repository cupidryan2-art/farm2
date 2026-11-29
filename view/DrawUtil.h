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

const char* sizeKey(VehicleSize s);  // "s" / "m" / "l" (sprite file names)

// Chunky 3D button: soft shadow, a darker "thickness" edge below, the face on top. `press` in
// [0, 1] sinks the face onto the edge (pressed), negative values lift it (spring back).
struct ButtonStyle {
    Color face, edge, highlight;
};
inline constexpr ButtonStyle kBtnGreen{{110, 200, 80, 255}, {60, 140, 50, 255}, {170, 235, 140, 255}};
inline constexpr ButtonStyle kBtnCream{{255, 244, 222, 255}, {214, 186, 146, 255}, {255, 252, 242, 255}};
inline constexpr ButtonStyle kBtnBlue{{90, 170, 240, 255}, {48, 108, 186, 255}, {160, 210, 255, 255}};
inline constexpr ButtonStyle kBtnOrange{{255, 160, 70, 255}, {204, 100, 40, 255}, {255, 205, 140, 255}};
inline constexpr ButtonStyle kBtnGrey{{214, 208, 200, 255}, {166, 158, 148, 255}, {232, 228, 222, 255}};
// Draws the button and returns the face rectangle (for placing its content).
Rectangle drawButton3D(Rectangle r, float radius, const ButtonStyle& st, float press = 0.f);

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
