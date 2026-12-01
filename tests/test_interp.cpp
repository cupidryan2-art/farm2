#include <initializer_list>

#include <doctest/doctest.h>

#include "view/Interp.h"

using namespace farm;
using namespace farm::view;

TEST_CASE("lerpHeading: shorter arc, unit length, endpoints exact") {
    const Vec2f right{1, 0}, up{0, -1}, left{-1, 0};
    for (float t : {0.f, 0.25f, 0.5f, 0.75f, 1.f}) CHECK(lerpHeading(right, up, t).length() == doctest::Approx(1.f));
    CHECK(lerpHeading(right, up, 0.f).x == doctest::Approx(1.f));
    CHECK(lerpHeading(right, up, 1.f).y == doctest::Approx(-1.f));
    const Vec2f mid = lerpHeading(right, up, 0.5f);  // 45° up-right, not through down
    CHECK(mid.x == doctest::Approx(0.7071f).epsilon(1e-3));
    CHECK(mid.y == doctest::Approx(-0.7071f).epsilon(1e-3));
    // across the ±180° seam: from just above "left" to just below it stays near "left"
    const Vec2f a{-1.f, -0.05f}, b{-1.f, 0.05f};
    CHECK(lerpHeading(a.normalized(), b.normalized(), 0.5f).x == doctest::Approx(-1.f).epsilon(1e-3));
    // a 180° flip still gives a unit vector
    CHECK(lerpHeading(right, left, 0.5f).length() == doctest::Approx(1.f));
}

TEST_CASE("interpolate: lerps position, snaps on appear / disappear / teleport") {
    const Pose p0{{0, 0}, {1, 0}, true}, p1{{10, 0}, {1, 0}, true};
    CHECK(interpolate(p0, p1, 0.5f, 100.f).pos.x == doctest::Approx(5.f));
    const Pose hidden{{0, 0}, {1, 0}, false};
    CHECK(interpolate(hidden, p1, 0.5f, 100.f).pos.x == doctest::Approx(10.f));
    const Pose far{{500, 0}, {1, 0}, true};
    CHECK(interpolate(p0, far, 0.5f, 100.f).pos.x == doctest::Approx(500.f));
}
