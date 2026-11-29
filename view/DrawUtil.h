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

// Oriented box hit test: point inside a box of the given half extents along heading / its normal.
bool insideOriented(Vec2f p, Vec2f center, Vec2f heading, float halfLength, float halfWidth);

} // namespace farm::view
