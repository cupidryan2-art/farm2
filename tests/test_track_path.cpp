#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <string>

#include "core/board/TrackPath.h"

using namespace farm;

TEST_CASE("TrackPath: arc-length parameterisation of a polyline") {
    TrackPath p({{0, 0}, {10, 0}, {10, 10}});
    CHECK(p.length() == doctest::Approx(20));
    CHECK(p.positionAt(5).x == doctest::Approx(5));
    CHECK(p.positionAt(15).y == doctest::Approx(5));
    CHECK(p.positionAt(-3) == Vec2f{0, 0});            // clamped
    CHECK(p.positionAt(99).y == doctest::Approx(10));  // clamped
    CHECK(p.tangentAt(2).x == doctest::Approx(1));
    CHECK(p.tangentAt(12).y == doctest::Approx(1));
}

TEST_CASE("TrackPath: extracted centerline loads and is consistent with the Ω shape") {
    std::string err;
    const float scale = 0.75f;
    const Vec2f offset{9.75f, 420.f};
    auto p = TrackPath::loadCenterline(std::string(FARM2_ASSET_DIR) + "/route_centerline.json",
                                       scale, offset, &err);
    REQUIRE_MESSAGE(p.has_value(), err);
    // sampled every 4 source px -> consecutive points ~3 logical px apart, no gaps
    const auto& pts = p->points();
    for (size_t i = 1; i < pts.size(); ++i) CHECK(distance(pts[i - 1], pts[i]) < 3.2f);
    // starts at the left leg, ends at the right leg, at roughly the same height
    CHECK(pts.front().x < p->loop().center.x - 300.f);
    CHECK(pts.back().x > p->loop().center.x + 300.f);
    CHECK(std::abs(pts.front().y - pts.back().y) < 5.f);
    // loop section is inside the path and its points stay close to the fitted circle
    const auto& loop = p->loop();
    REQUIRE(loop.sBegin > 0.f);
    REQUIRE(loop.sEnd < p->length());
    for (float s = loop.sBegin; s <= loop.sEnd; s += 10) {
        const float r = distance(p->positionAt(s), loop.center);
        CHECK(std::abs(r - loop.radius) < 0.08f * loop.radius);
    }
    // travel is clockwise on screen: at the top of the loop the car moves right (+x)
    float sTop = loop.sBegin, yMin = 1e9f;
    for (float s = loop.sBegin; s <= loop.sEnd; s += 2) {
        if (p->positionAt(s).y < yMin) { yMin = p->positionAt(s).y; sTop = s; }
    }
    CHECK(p->tangentAt(sTop).x > 0.95f);
    CHECK(p->halfWidth() > 40.f);
}
