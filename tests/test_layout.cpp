#include <doctest/doctest.h>

#include <algorithm>
#include <fstream>

#include <nlohmann/json.hpp>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "core/board/RingLayout.h"
#include "core/game/LayoutConfig.h"
#include "core/game/LevelConfig.h"
#include "core/game/LevelLot.h"
#include "core/parking/ParkingGenerator.h"

using namespace farm;

namespace {
const std::string kAssets = FARM2_ASSET_DIR;

struct Fixture {
    LayoutConfig layout;
    TrackPath track;
    Fixture() {
        std::string err;
        auto l = loadLayoutConfig(kAssets + "/layout.json", &err);
        REQUIRE_MESSAGE(l.has_value(), err);
        layout = *l;
        auto pl = TrackPath::fitPlacement(kAssets + "/route_centerline.json", layout.loopOuterDiameter,
                                          layout.loopCenter, &err);
        REQUIRE_MESSAGE(pl.has_value(), err);
        auto t = TrackPath::loadCenterline(kAssets + "/route_centerline.json", pl->scale, pl->offset, &err);
        REQUIRE_MESSAGE(t.has_value(), err);
        track = *t;
    }
};
} // namespace

TEST_CASE("Track placement: loop outer diameter and center follow layout.json") {
    Fixture f;
    CHECK(f.track.loop().outerEdgeRadius * 2.f == doctest::Approx(f.layout.loopOuterDiameter).epsilon(0.001));
    CHECK(f.track.loop().center.x == doctest::Approx(f.layout.loopCenter.x));
    CHECK(f.track.loop().center.y == doctest::Approx(f.layout.loopCenter.y));
}

namespace {
CarSpriteDims spriteDims(const nlohmann::json& m, const char* sizeKey) {
    const auto& up = m.at(std::string("cars/car_") + sizeKey + "_up_green.png");
    const auto& side = m.at(std::string("cars/car_") + sizeKey + "_right_green.png");
    return {up.at("w").get<float>(), up.at("h").get<float>(), side.at("w").get<float>(), side.at("h").get<float>()};
}
nlohmann::json manifest() {
    std::ifstream in(kAssets + "/sprites_manifest.json");
    return nlohmann::json::parse(in);
}

// Car footprint seen from above: rounded rectangle (length x width, corner radius 30% of the
// width) centred at c, length axis along unit vector u. Points on its outline:
std::vector<Vec2f> carOutline(Vec2f c, Vec2f u, float length, float width) {
    const Vec2f v{-u.y, u.x};
    const float r = width * 0.3f, hl = length * 0.5f - r, hw = width * 0.5f - r;
    std::vector<Vec2f> pts;
    const Vec2f corners[4] = {{hl, hw}, {-hl, hw}, {-hl, -hw}, {hl, -hw}};
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i <= 6; ++i) {
            const float a = (static_cast<float>(k) * 90.f + static_cast<float>(i) * 15.f) * 3.14159265f / 180.f;
            const Vec2f local = corners[k] + Vec2f{std::cos(a), std::sin(a)} * r;
            pts.push_back(c + u * local.x + v * local.y);
        }
    for (int i = 1; i < 10; ++i) {  // long sides
        const float x = -hl + 2.f * hl * static_cast<float>(i) / 10.f;
        pts.push_back(c + u * x + v * (hw + r));
        pts.push_back(c + u * x - v * (hw + r));
    }
    return pts;
}
} // namespace

TEST_CASE("Layout: one scale per car size; medium/large cars are ~71% of the road width on the track") {
    Fixture f;
    const auto m = manifest();
    const float road = f.track.halfWidth() * 2.f;
    for (auto [key, size] : {std::pair{"s", VehicleSize::Small}, {"m", VehicleSize::Medium}, {"l", VehicleSize::Large}}) {
        const CarSpriteDims d = spriteDims(m, key);
        const float k = carScale(f.layout, carSpec(size).lengthHalf, d);
        const float foot = static_cast<float>(carSpec(size).lengthHalf) * f.layout.halfCell();
        MESSAGE(std::string(key) << ": scale " << k << ", width " << d.upW * k << " (" << d.upW * k / road << " of road), length "
                    << d.upH * k << " / side " << d.sideW * k << " in footprint " << foot);
        CHECK(d.upW * k <= f.layout.carWidth() + 0.01f);           // never wider than one cell
        CHECK(std::max(d.upH, d.sideW) * k <= foot + 0.01f);        // fits its footprint
        CHECK(std::max(d.upH, d.sideW) * k >= foot * 0.8f);         // and fills most of it
        if (size != VehicleSize::Small)
            CHECK(d.upW * k / road == doctest::Approx(f.layout.trackCarWidthOfRoad).epsilon(f.layout.trackCarTolerance));
        // layout.json "carSize" (used by core for spacing / collisions) matches the drawn sprite
        CHECK(std::abs(f.layout.carSize[static_cast<int>(size)].x - d.upH * k) <= 2.f);
        CHECK(std::abs(f.layout.carSize[static_cast<int>(size)].y - d.upW * k) <= 2.f);
    }
    // parking spans the screen width with ~4% margins
    const float margin = f.layout.parkingOriginX() / f.layout.screenW;
    CHECK(margin >= 0.03f);
    CHECK(margin <= 0.06f);
    // vertical order: HUD safe area < board ... < stalls < parking < prop bar
    const float parkingBottom = f.layout.parkingOriginY + static_cast<float>(f.layout.parkingRows) * f.layout.halfCell();
    CHECK(parkingBottom < f.layout.propsCenterY - f.layout.propSize.y / 2);
    CHECK(f.layout.propsCenterY + f.layout.propSize.y / 2 <= f.layout.screenH);
    CHECK(f.layout.screenH - (f.layout.propsCenterY + f.layout.propSize.y / 2) <= 40.f);  // prop bar hugs the bottom
    // D35: the enlarged tap areas (button + hitMargin on every side) neither overlap each other
    // nor reach the parked cars, and the buttons stay on screen with their plinth and shadow
    {
        const float mx = f.layout.propSize.x * f.layout.propHitMargin, my = f.layout.propSize.y * f.layout.propHitMargin;
        const float hitW = f.layout.propSize.x + 2.f * mx;
        CHECK(f.layout.propsPitch - hitW > 20.f);
        CHECK(1080.f / 2.f - f.layout.propsPitch - hitW / 2.f >= 0.f);  // outer tap areas stay on screen
        const float hitTop = f.layout.propsCenterY - f.layout.propSize.y / 2.f - 8.f - my;  // drawn 8 px higher (HudView)
        CHECK(hitTop > parkingBottom);
        CHECK(f.layout.propsCenterY + f.layout.propSize.y / 2.f - 8.f + 12.f + 8.f <= f.layout.screenH);  // plinth + shadow
        CHECK(f.layout.propSize.x >= 220.f);  // +15-20% over the 190 x 100 of the first version
    }
}

TEST_CASE("Track cars never touch the inner fruit ring (visible gap), all sizes, whole loop") {
    Fixture f;
    const auto m = manifest();
    RingLayoutParams p = f.layout.rings;
    p.ringCount = 3;
    RingLayout rings;
    REQUIRE(rings.build(f.track, p));
    for (auto [key, size] : {std::pair{"s", VehicleSize::Small}, {"m", VehicleSize::Medium}, {"l", VehicleSize::Large}}) {
        const CarSpriteDims d = spriteDims(m, key);
        const float k = carScale(f.layout, carSpec(size).lengthHalf, d);
        float minGap = 1e9f;
        for (float s = 0.f; s <= f.track.length(); s += 4.f) {
            for (const Vec2f& q : carOutline(f.track.positionAt(s), f.track.tangentAt(s), d.upH * k, d.upW * k))
                for (const auto& cell : rings.cells())
                    minGap = std::min(minGap, distance(q, cell.center) - rings.fruitSize(cell.ring) * 0.5f);
        }
        MESSAGE(std::string(key) << ": smallest car-to-fruit gap along the track " << minGap << " px");
        CHECK(minGap >= 4.f);
    }
}

TEST_CASE("Waiting stalls: all 7 fit on the plaza, clear of road, fruits, screen edges and the lot lane") {
    Fixture f;
    const auto m = manifest();
    const CarSpriteDims d = spriteDims(m, "l");  // the longest car must fit every stall
    const float k = carScale(f.layout, carSpec(VehicleSize::Large).lengthHalf, d);
    const float a = f.layout.stallHeadingDeg * 3.14159265f / 180.f;
    const Vec2f u{std::cos(a), std::sin(a)};
    RingLayoutParams p = f.layout.rings;
    p.ringCount = 3;
    RingLayout rings;
    REQUIRE(rings.build(f.track, p));
    float minRoad = 1e9f, minFruit = 1e9f, minEdge = 1e9f, maxY = 0.f, minNeighbour = 1e9f;
    for (int i = 0; i < f.layout.stallMax; ++i) {
        const Vec2f c = f.layout.stallCenter(i);
        const auto outline = carOutline(c, u, d.upH * k, d.upW * k);
        for (const Vec2f& q : outline) {
            minRoad = std::min(minRoad, projectOntoTrack(f.track, q).distance - f.track.halfWidth());
            for (const auto& cell : rings.cells())
                minFruit = std::min(minFruit, distance(q, cell.center) - rings.fruitSize(cell.ring) * 0.5f);
            minEdge = std::min({minEdge, q.x, f.layout.screenW - q.x});
            maxY = std::max(maxY, q.y);
        }
        if (i > 0) {  // neighbouring stalls: outlines do not intersect (perpendicular spacing)
            const Vec2f v{-u.y, u.x};
            minNeighbour = std::min(minNeighbour, std::abs((c - f.layout.stallCenter(i - 1)).dot(v)) - d.upW * k);
        }
    }
    MESSAGE("stalls: road clearance " << minRoad << ", fruit clearance " << minFruit << ", screen edge " << minEdge
                                      << ", bottom " << maxY << ", gap between parked cars " << minNeighbour);
    CHECK(minRoad >= 8.f);
    CHECK(minFruit >= 8.f);
    CHECK(minEdge >= 8.f);
    CHECK(minNeighbour >= 8.f);
    // a car-wide lane stays free between the stalls and the parking lot
    CHECK(maxY + f.layout.laneWidth <= f.layout.parkingOriginY);
}

TEST_CASE("RingLayout: 2..4 rings fit, hug the road, never overlap it, grow outward") {
    Fixture f;
    // 2-3 rings use layout.json perRing (18). Four rings of 18 grow too large for the screen
    // height, so the 4-ring level (L3) uses more, smaller fruits per ring (level "perRing").
    for (int rings = 2; rings <= 4; ++rings) {
        RingLayoutParams p = f.layout.rings;
        p.ringCount = rings;
        if (rings == 4) p.perRing = 24;
        RingLayout L;
        std::string err;
        REQUIRE_MESSAGE(L.build(f.track, p, &err), err);
        MESSAGE(rings << " rings: span " << L.spanDeg() << " deg, sizes "
                      << L.fruitSize(0) << " .. " << L.fruitSize(rings - 1)
                      << ", min road clearance " << L.minRoadClearance()
                      << ", gap ratio " << L.minTangentialGapRatio() << " .. " << L.maxTangentialGapRatio());
        CHECK(L.spanDeg() >= 180.f);
        // HUD safe area: no fruit above safeBottom
        for (const auto& c : L.cells()) CHECK(c.center.y - L.fruitSize(c.ring) * 0.5f >= f.layout.safeBottom);
        CHECK(L.minRoadClearance() >= p.roadClearance - 0.5f);   // no fruit on the road
        CHECK(L.maxTangentialGapRatio() <= 0.05f + 1e-3f);       // neighbours nearly touch
        CHECK(L.minTangentialGapRatio() >= 0.f);                  // and never overlap
        for (int k = 1; k < rings; ++k) CHECK(L.fruitSize(k) > L.fruitSize(k - 1));
        // ring 0 hugs the road: its footprint is within a few px of the road edge
        for (int j = 0; j < p.perRing; ++j) {
            const auto& c = L.cell(0, j);
            const float clear = projectOntoTrack(f.track, c.center).distance - f.track.halfWidth() - L.fruitSize(0) * 0.5f;
            CHECK(clear < p.roadClearance + 2.f);
        }
        // radial neighbours do not overlap and nearly touch
        for (int k = 1; k < rings; ++k)
            for (int j = 0; j < p.perRing; ++j) {
                const float d = distance(L.cell(k, j).center, L.cell(k - 1, j).center);
                const float need = (L.fruitSize(k) + L.fruitSize(k - 1)) * 0.5f;
                CHECK(d >= need * 0.999f);
                CHECK(d <= need * 1.06f);
            }
        // contact points follow travel order
        for (int j = 1; j < p.perRing; ++j) CHECK(L.contactS(j) > L.contactS(j - 1));
    }
}

TEST_CASE("ParkingLot: footprint, exit ray and blockers") {
    ParkingLot lot(14, 12);
    // A medium car facing up at x=4,y=6 (2 wide, 4 long); a small car facing right right in its ray.
    lot.place({1, VehicleSize::Medium, 0, Dir4::Up, 4, 6});
    CHECK(lot.canExit(1));
    lot.place({2, VehicleSize::Small, 0, Dir4::Right, 3, 2});    // covers x 3..5, y 2..3
    CHECK_FALSE(lot.canExit(1));
    CHECK(lot.blockers(1) == std::vector<VehicleId>{2});
    CHECK(lot.canExit(2));
    lot.place({3, VehicleSize::Large, 0, Dir4::Left, 6, 0});     // x 6..10, y 0..1: not in car 1's ray
    CHECK(lot.blockers(1) == std::vector<VehicleId>{2});
    CHECK(maxBlockerDepth(lot) == 2);
    lot.remove(2);
    CHECK(lot.canExit(1));
    CHECK_THROWS(lot.place({4, VehicleSize::Small, 0, Dir4::Up, 4, 6}));  // overlaps car 1
    CHECK_THROWS(lot.place({5, VehicleSize::Small, 0, Dir4::Down, 0, 8}));  // never faces down
}

TEST_CASE("Levels L1, L2: fruit counts -> cars -> dense, hole-free, solvable parking (baked lot)") {
    Fixture f;
    std::string err;
    auto colors = loadColorTable(kAssets + "/color_table.json", &err);
    REQUIRE_MESSAGE(colors.has_value(), err);
    for (const char* id : {"L1", "L2", "L3"}) {
        auto level = loadLevelConfig(kAssets + "/levels/" + id + ".json", *colors, f.layout.rings.perRing, &err);
        REQUIRE_MESSAGE(level.has_value(), err);
        const auto counts = level->fruitCountByColor(colors->keys.size());
        const auto cars = carsForLevel(*level, colors->keys.size());
        std::vector<int> capacity(colors->keys.size(), 0);
        for (const auto& c : cars) capacity[static_cast<size_t>(c.color)] += carSpec(c.size).capacity;
        CHECK(capacity == counts);  // every color: car capacity sum == fruit count

        const ParkingGenParams p = parkingParams(*level, f.layout);
        LotSource source = LotSource::Generated;
        auto gen = levelParking(kAssets, *level, f.layout, colors->keys.size(), &source, &err);
        REQUIRE_MESSAGE(gen.has_value(), err);
        // The shipped lot must be the current bake (else every load regenerates it).
        CHECK_MESSAGE(source == LotSource::Baked, id << ": levels/" << id << ".lot.json missing or stale; run farm_sim --bake-lot " << id);
        // ids are request indices with the requested size; colors are re-dealt by depth within a
        // size, so the per-color capacity of the lot must still equal the fruit count.
        std::vector<int> lotCapacity(colors->keys.size(), 0);
        for (const auto& c : gen->lot.cars()) {
            REQUIRE(c.id >= 0);
            REQUIRE(c.id < static_cast<VehicleId>(cars.size()));
            CHECK(c.size == cars[static_cast<size_t>(c.id)].size);
            lotCapacity[static_cast<size_t>(c.color)] += carSpec(c.size).capacity;
        }
        CHECK(lotCapacity == counts);
        CHECK(gen->maxDepth == maxBlockerDepth(gen->lot));
        MESSAGE(std::string(id) << " parking: " << cars.size() << " cars, occupancy " << gen->lot.occupancy() << ", depth "
                   << gen->maxDepth << ", urgent color depth " << urgentColorDepth(*level, gen->lot, colors->keys.size())
                   << ", largest hole " << largestHole(gen->lot) << ", attempts " << gen->attempts);
        CHECK(gen->lot.cars().size() == cars.size());
        CHECK(gen->lot.occupancy() >= 0.75f);
        CHECK(largestHole(gen->lot) <= f.layout.maxHoleHalfCells);
        CHECK_FALSE(hasSquareHole(gen->lot));
        CHECK(gen->maxDepth >= p.minDepth);
        CHECK(gen->maxDepth <= p.maxDepth);
        const int ud = urgentColorDepth(*level, gen->lot, colors->keys.size());
        CHECK(ud >= p.minUrgentDepth);
        CHECK(ud <= p.maxUrgentDepth);
        for (const auto& c : gen->lot.cars()) CHECK(c.dir != Dir4::Down);

        // Reverse placement order empties the lot, each car free at its turn.
        ParkingLot lot = gen->lot;
        for (auto it = gen->placementOrder.rbegin(); it != gen->placementOrder.rend(); ++it) {
            REQUIRE(lot.canExit(*it));
            lot.remove(*it);
        }
        CHECK(lot.cars().empty());
    }
}

// Slow suite (ctest -L slow, needs -DFARM2_SLOW_TESTS=ON): the generator still produces exactly
// the baked lot, i.e. the bake is reproducible from the level file.
TEST_CASE("Baked lots == regenerated lots (determinism)" * doctest::test_suite("slow")) {
    Fixture f;
    std::string err;
    auto colors = loadColorTable(kAssets + "/color_table.json", &err);
    REQUIRE_MESSAGE(colors.has_value(), err);
    for (const char* id : {"L1", "L2", "L3"}) {
        auto level = loadLevelConfig(kAssets + "/levels/" + id + ".json", *colors, f.layout.rings.perRing, &err);
        REQUIRE_MESSAGE(level.has_value(), err);
        LotSource source = LotSource::Generated;
        auto gen = levelParking(kAssets, *level, f.layout, colors->keys.size(), &source, &err);
        REQUIRE(gen.has_value());
        REQUIRE(source == LotSource::Baked);
        auto again = generateParking(parkingParams(*level, f.layout), carsForLevel(*level, colors->keys.size()));
        REQUIRE(again.has_value());
        CHECK(again->placementOrder == gen->placementOrder);
        REQUIRE(again->lot.cars().size() == gen->lot.cars().size());
        for (size_t i = 0; i < gen->lot.cars().size(); ++i) {
            CHECK(again->lot.cars()[i].x == gen->lot.cars()[i].x);
            CHECK(again->lot.cars()[i].y == gen->lot.cars()[i].y);
            CHECK(again->lot.cars()[i].dir == gen->lot.cars()[i].dir);
        }
    }
}

TEST_CASE("Supply fly-in (D39): every radial, extended from the outer ring to off screen, stays clear of the road") {
    Fixture f;
    RingLayoutParams p = f.layout.rings;
    p.ringCount = 3;
    RingLayout rings;
    REQUIRE(rings.build(f.track, p));
    const float m = rings.fruitSize(2);
    float worst = 1e9f;
    int worstJ = -1;
    for (int j = 0; j < rings.perRing(); ++j) {
        const Vec2f outer = rings.cell(2, j).center, inner = rings.cell(0, j).center;
        Vec2f d = outer - inner;
        d = d * (1.f / std::sqrt(d.lengthSq()));
        for (Vec2f q = outer; q.x > -m && q.x < f.layout.screenW + m && q.y > -m && q.y < f.layout.screenH + m; q = q + d * 4.f) {
            const float g = projectOntoTrack(f.track, q).distance - f.track.halfWidth() - m * 0.5f;
            if (g < worst) { worst = g; worstJ = j; }
        }
    }
    MESSAGE("supply fly-in: worst road clearance " << worst << " px (radial " << worstJ << ")");
    CHECK(worst >= 0.f);
}
