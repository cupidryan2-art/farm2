#include <doctest/doctest.h>

#include <cmath>
#include <string>

#include "view/SpriteDir.h"

using farm::view::kDir8Keys;
using farm::view::pickSpriteDir;

TEST_CASE("pickSpriteDir: cardinal and diagonal headings (screen space, y down)") {
    CHECK(std::string(kDir8Keys[pickSpriteDir(1, 0).index]) == "right");
    CHECK(std::string(kDir8Keys[pickSpriteDir(0, 1).index]) == "down");
    CHECK(std::string(kDir8Keys[pickSpriteDir(-1, 0).index]) == "left");
    CHECK(std::string(kDir8Keys[pickSpriteDir(0, -1).index]) == "up");
    CHECK(std::string(kDir8Keys[pickSpriteDir(1, -1).index]) == "up_right");
    CHECK(std::string(kDir8Keys[pickSpriteDir(-1, 1).index]) == "down_left");
}

TEST_CASE("pickSpriteDir: residual never exceeds 22.5° and reconstructs the heading") {
    for (int d = -1800; d <= 1800; ++d) {
        const float deg = static_cast<float>(d) * 0.1f;
        const float rad = deg * 3.14159265f / 180.f;
        const auto pick = pickSpriteDir(std::cos(rad), std::sin(rad));
        CHECK(std::abs(pick.residualDeg) <= 22.5f + 1e-3f);
        float rebuilt = static_cast<float>(pick.index) * 45.f + pick.residualDeg;
        float diff = std::fmod(rebuilt - deg + 720.f, 360.f);
        if (diff > 180.f) diff -= 360.f;
        CHECK(std::abs(diff) < 1e-2f);
    }
}
