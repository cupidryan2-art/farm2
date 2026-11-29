#pragma once
// Car sprites exist in 8 directions only. Pick the nearest one for a heading and return the
// residual angle (|residual| <= 22.5°) that the renderer applies as a rotation, so turning
// never shows a sprite jump. Pure math, no raylib — unit tested in tests/test_sprite_dir.cpp.
#include <cmath>

namespace farm::view {

// Index order matches kDir8Keys. Screen angles (y down): right = 0°, down = 90°, up = -90°.
inline constexpr const char* kDir8Keys[8] = {"right", "down_right", "down", "down_left",
                                             "left",  "up_left",    "up",   "up_right"};

struct SpriteDirPick {
    int index = 0;         // into kDir8Keys
    float residualDeg = 0; // rotate the sprite by this much (clockwise on screen)
};

inline SpriteDirPick pickSpriteDir(float headingX, float headingY) {
    constexpr float kPi = 3.14159265358979f;
    const float deg = std::atan2(headingY, headingX) * 180.f / kPi;  // (-180, 180]
    const float k = std::round(deg / 45.f);
    int index = static_cast<int>(k) % 8;
    if (index < 0) index += 8;
    return {index, deg - k * 45.f};
}

} // namespace farm::view
