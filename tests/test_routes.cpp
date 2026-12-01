#include <doctest/doctest.h>

#include <algorithm>
#include <initializer_list>
#include <ostream>
#include <string>
#include <vector>

#include "TestGeometry.h"
#include "core/board/RingLayout.h"
#include "core/game/LayoutConfig.h"
#include "core/game/LevelConfig.h"
#include "core/game/LevelLot.h"
#include "core/game/RouteNetwork.h"
#include "core/parking/ParkingGenerator.h"

namespace farm {
inline std::ostream& operator<<(std::ostream& os, const Vec2f& v) { return os << "(" << v.x << "," << v.y << ")"; }
} // namespace farm

using namespace farm;
using farm::test::Obb;

namespace {
const std::string kAssets = FARM2_ASSET_DIR;

struct Net {
    LayoutConfig layout;
    RouteNetwork net;
    RingLayout rings;
    Net() {
        std::string err;
        auto l = loadLayoutConfig(kAssets + "/layout.json", &err);
        REQUIRE_MESSAGE(l.has_value(), err);
        layout = *l;
        auto n = RouteNetwork::build(kAssets + "/route_centerline.json", layout, &err);
        REQUIRE_MESSAGE(n.has_value(), err);
        net = *n;
        RingLayoutParams p = layout.rings;
        p.ringCount = 3;
        REQUIRE(rings.build(net.track(), p));
    }
    Obb parked(int stall, VehicleSize size = VehicleSize::Large) const {
        return {net.stallCenter(stall), net.stallHeading(), net.carLength(size), net.carWidth(size)};
    }
};

struct Clearance {
    float fruit = 1e9f, road = 1e9f;
    int stallHits = 0, lotHits = 0;
    Vec2f worstFruitAt, worstRoadAt, firstStallHitAt, firstLotHitAt;
};


// Drives a large car along the route and measures what it comes close to.
Clearance sweep(const Net& n, const Route& r, int ownStall, const std::vector<Obb>& lotCars,
                VehicleSize size = VehicleSize::Large) {
    Clearance c;
    const float len = n.net.carLength(size), wid = n.net.carWidth(size);
    const Vec2f m = n.net.mergePoint(), d = n.net.divergePoint();
    for (float s = 0.f; s <= r.path.length(); s += 6.f) {
        const Obb car{r.path.positionAt(s), r.headingAt(s), len, wid};
        for (const Vec2f& q : farm::test::outline(car)) {
            for (const auto& cell : n.rings.cells()) {
                const float g = distance(q, cell.center) - n.rings.fruitSize(cell.ring) * 0.5f;
                if (g < c.fruit) { c.fruit = g; c.worstFruitAt = car.c; }
            }
            const bool nearJunction = distance(car.c, m) < n.layout.mergeZone || distance(car.c, d) < n.layout.mergeZone;
            if (!nearJunction) {
                const float g = projectOntoTrack(n.net.track(), q).distance - n.net.track().halfWidth();
                if (g < c.road) { c.road = g; c.worstRoadAt = car.c; }
            }
        }
        for (int k = 0; k < n.layout.stallMax; ++k)
            if (k != ownStall && farm::test::overlap(car, n.parked(k), 2.f) && c.stallHits++ == 0) c.firstStallHitAt = car.c;
        for (const Obb& o : lotCars)
            if (farm::test::overlap(car, o, 0.f) && c.lotHits++ == 0) c.firstLotHitAt = car.c;
    }
    return c;
}
} // namespace

TEST_CASE("Junctions: merge on the left leg at ~15% width, diverge on the right leg at ~85%, both on screen") {
    Net n;
    const Vec2f m = n.net.mergePoint(), d = n.net.divergePoint();
    MESSAGE("merge " << m.x << "," << m.y << " (s " << n.net.mergeS() << "), diverge " << d.x << "," << d.y << " (s "
                     << n.net.divergeS() << "), loop " << n.net.loopBeginS() << ".." << n.net.loopEndS());
    CHECK(m.x == doctest::Approx(0.15f * n.layout.screenW).epsilon(0.03));
    CHECK(d.x == doctest::Approx(0.85f * n.layout.screenW).epsilon(0.03));
    CHECK(n.net.joinS() < n.net.loopBeginS());
    CHECK(n.net.leaveS() > n.net.loopEndS());
    // the extended track takes leaving cars fully off screen
    const Vec2f end = n.net.track().positionAt(n.net.track().length());
    CHECK(end.x - n.net.carLength(VehicleSize::Large) * 0.5f > n.layout.screenW + 20.f);
}

TEST_CASE("Stall routes: in from the diverge point, out to the merge point; no fruit, road or other-stall conflicts") {
    Net n;
    for (int i = 0; i < n.layout.stallMax; ++i) {
        const Route in = n.net.divertToStall(i), out = n.net.stallToMerge(i);
        // endpoints and headings
        CHECK(distance(in.path.positionAt(0.f), n.net.track().positionAt(n.net.leaveS())) < 1.f);
        CHECK(in.path.tangentAt(0.f).dot(n.net.track().tangentAt(n.net.leaveS())) > 0.99f);
        CHECK(distance(in.path.positionAt(in.path.length()), n.net.stallCenter(i)) < 1.f);
        CHECK(in.headingAt(in.path.length()).dot(n.net.stallHeading()) > 0.99f);
        CHECK(distance(out.path.positionAt(0.f), n.net.stallCenter(i)) < 1.f);
        CHECK(out.headingAt(0.f).dot(n.net.stallHeading()) > 0.99f);  // reversing out: nose stays put
        CHECK(distance(out.path.positionAt(out.path.length()), n.net.track().positionAt(n.net.joinS())) < 1.f);
        CHECK(out.headingAt(out.path.length()).dot(n.net.track().tangentAt(n.net.joinS())) > 0.98f);
        for (const Route* r : {&in, &out}) {
            const Clearance c = sweep(n, *r, i, {});
            CAPTURE(i);
            INFO("fruit " << c.fruit << " at " << c.worstFruitAt << ", road " << c.road << " at " << c.worstRoadAt
                          << ", stall hit at " << c.firstStallHitAt << std::string(r == &in ? " [in]" : " [out]"));
            CHECK(c.fruit >= 4.f);      // never touches a fruit
            CHECK(c.road >= 0.f);       // off the asphalt except at the merge / diverge zones
            CHECK(c.stallHits == 0);    // never drives through another parked car
        }
    }
}

TEST_CASE("Lot exit routes (L1, L2): every car reaches the merge point without hitting fruits, stalls or lot cars") {
    Net n;
    std::string err;
    auto colors = loadColorTable(kAssets + "/color_table.json", &err);
    REQUIRE(colors.has_value());
    for (const char* id : {"L1", "L2", "L3"}) {
        auto level = loadLevelConfig(kAssets + "/levels/" + id + ".json", *colors, n.layout.rings.perRing, &err);
        REQUIRE_MESSAGE(level.has_value(), err);
        auto gen = levelParking(kAssets, *level, n.layout, colors->keys.size(), nullptr, &err);
        REQUIRE_MESSAGE(gen.has_value(), err);
        ParkingLot lot = gen->lot;
        float worstFruit = 1e9f, worstRoad = 1e9f;
        // leave in a legal order; each car only has to avoid the cars still parked
        for (VehicleId carId : exitOrder(lot)) {
            const ParkingCar car = *lot.find(carId);
            lot.remove(carId);
            std::vector<Obb> others;
            for (const auto& o : lot.cars()) {
                const bool vertical = o.dir == Dir4::Up;
                others.push_back({n.net.lotCarCenter(o), vertical ? Vec2f{0, -1} : Vec2f{1, 0},
                                  static_cast<float>(vertical ? o.height() : o.width()) * n.layout.halfCell() - 2.f,
                                  static_cast<float>(vertical ? o.width() : o.height()) * n.layout.halfCell() - 2.f});
            }
            const Route r = n.net.lotExit(car);
            CHECK(distance(r.path.positionAt(r.path.length()), n.net.track().positionAt(n.net.joinS())) < 1.f);
            const Clearance c = sweep(n, r, -1, others, car.size);
            CAPTURE(carId);
            INFO("fruit " << c.fruit << " at " << c.worstFruitAt << ", road " << c.road << " at " << c.worstRoadAt
                          << ", stall hit at " << c.firstStallHitAt << ", lot hit at " << c.firstLotHitAt);
            CHECK(c.stallHits == 0);
            CHECK(c.lotHits == 0);
            worstFruit = std::min(worstFruit, c.fruit);
            worstRoad = std::min(worstRoad, c.road);
        }
        MESSAGE(std::string(id) << ": worst fruit clearance " << worstFruit << ", worst road clearance " << worstRoad);
        CHECK(worstFruit >= 4.f);
        CHECK(worstRoad >= 0.f);
    }
}

TEST_CASE("Speed button (D42): left of the stalls, clear of the road, parked cars, bay lines and every off-track route") {
    Net n;
    const Vec2f c = n.layout.speedButtonCenter;
    const float size = n.layout.speedButtonSize;
    const Obb button{c, {1, 0}, size, size};  // the round button's bounding square
    // left of the stall row, on screen
    CHECK(c.x + size * 0.5f < n.net.stallCenter(0).x);
    CHECK(c.x - size * 0.5f >= 8.f);
    // off the asphalt (circle edge)
    const float road = projectOntoTrack(n.net.track(), c).distance - n.net.track().halfWidth() - size * 0.5f;
    // the first bay's left line and every parked car (all 7 stalls, longest car)
    const Vec2f u = n.net.stallHeading();
    const Obb line{n.net.stallCenter(0) - Vec2f{n.layout.stallPitch * 0.5f, 0.f}, u, n.layout.stallLineLength,
                   n.layout.stallLineWidth};
    CHECK_FALSE(farm::test::overlap(button, line, 8.f));
    for (int k = 0; k < n.layout.stallMax; ++k) CHECK_FALSE(farm::test::overlap(button, n.parked(k), 8.f));
    // no route drives over it: stall routes in / out and the lot exits of every level (all sizes)
    auto clearOf = [&](const Route& r, VehicleSize size_) {
        for (float s = 0.f; s <= r.path.length(); s += 4.f) {
            const Obb car{r.path.positionAt(s), r.headingAt(s), n.net.carLength(size_), n.net.carWidth(size_)};
            if (farm::test::overlap(car, button, 4.f)) return false;
        }
        return true;
    };
    int routes = 0;
    for (int i = 0; i < n.layout.stallMax; ++i)
        for (VehicleSize sz : {VehicleSize::Small, VehicleSize::Medium, VehicleSize::Large}) {
            CHECK(clearOf(n.net.divertToStall(i), sz));
            CHECK(clearOf(n.net.stallToMerge(i), sz));
            routes += 2;
        }
    std::string err;
    auto colors = loadColorTable(kAssets + "/color_table.json", &err);
    REQUIRE(colors.has_value());
    for (const char* id : {"L1", "L2", "L3"}) {
        auto level = loadLevelConfig(kAssets + "/levels/" + id + ".json", *colors, n.layout.rings.perRing, &err);
        REQUIRE_MESSAGE(level.has_value(), err);
        auto gen = levelParking(kAssets, *level, n.layout, colors->keys.size(), nullptr, &err);
        REQUIRE_MESSAGE(gen.has_value(), err);
        for (const auto& car : gen->lot.cars()) {
            CAPTURE(id);
            CAPTURE(car.id);
            CHECK(clearOf(n.net.lotExit(car), car.size));
            ++routes;
        }
    }
    MESSAGE("speed button: road clearance " << road << ", " << routes << " routes clear");
    CHECK(road >= 8.f);
}
