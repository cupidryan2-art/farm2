#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/board/RefillPlanner.h"
#include "core/game/RuleEngine.h"

using namespace farm;

namespace {
const std::string kAssets = FARM2_ASSET_DIR;

struct Game {
    World world;
    GameModel model;
    explicit Game(const char* level = "L1") {
        std::string err;
        auto w = loadWorld(kAssets, level, &err);
        REQUIRE_MESSAGE(w.has_value(), err);
        world = *w;
        REQUIRE_MESSAGE(newGame(world, model, &err), err);
    }
};

VehicleId firstExitable(const GameModel& m, ColorId color = kInvalidColor) {
    for (const auto& pc : m.lot.cars())
        if (m.lot.canExit(pc.id) && (color == kInvalidColor || pc.color == color)) return pc.id;
    return kInvalidId;
}

// Puts vehicle v on the track at arc length s (test setup helper).
void putOnTrack(GameModel& m, VehicleId v, float s) {
    auto& car = m.vehicles[static_cast<size_t>(v)];
    if (m.lot.contains(v)) m.lot.remove(v);
    car.state = VehicleState::OnTrack;
    car.route = RouteKind::None;
    car.s = s;
}
} // namespace

TEST_CASE("Quota: taken at dispatch, kept while Leaving, released exactly once when Gone") {
    Game g("L1");
    RuleEngine e(g.world, g.model);
    const ColorId green = g.world.colors.find("green");
    const VehicleId v = firstExitable(g.model, green);  // L1 inner ring is all green: it fills up
    REQUIRE(v != kInvalidId);
    e.submit({0, CommandType::TapLotCar, v});
    e.step();
    CHECK(g.model.slots.used() == 1);
    CHECK(g.model.vehicles[static_cast<size_t>(v)].state == VehicleState::ToEntrance);
    bool sawLeaving = false;
    int releases = 0;
    // "fully off screen" as World.cpp defines it: the car's tail (centre minus half its length
    // along the track direction) is past the right screen edge (+4 px)
    const TrackPath& track = e.world().net.track();
    const float half = g.world.carLength(g.model.vehicles[static_cast<size_t>(v)].size) * 0.5f;
    auto tailX = [&](float s) { return track.positionAt(s).x - half * std::abs(track.tangentAt(s).x); };
    float lastLeavingS = -1.f;
    for (int i = 0; i < 60 * 30 && g.model.vehicles[static_cast<size_t>(v)].state != VehicleState::Gone; ++i) {
        e.step();
        const auto& car = g.model.vehicles[static_cast<size_t>(v)];
        if (car.state == VehicleState::Leaving) {
            sawLeaving = true;
            lastLeavingS = car.s;
            CHECK(g.model.slots.used() == 1);  // still held while driving off
        }
        for (const auto& ev : e.drainEvents()) releases += ev.type == EventType::Gone;
    }
    CHECK(sawLeaving);
    CHECK(g.model.vehicles[static_cast<size_t>(v)].state == VehicleState::Gone);
    CHECK(g.model.vehicles[static_cast<size_t>(v)].full());
    CHECK(g.model.slots.used() == 0);
    CHECK(releases == 1);
    CHECK_FALSE(g.model.slots.release(v));  // idempotent: a second release is a no-op
    // released on the tick its tail left the screen, not earlier: on the last Leaving tick the
    // tail was still on screen, on the Gone tick it is past the edge
    REQUIRE(lastLeavingS >= 0.f);
    CHECK(tailX(lastLeavingS) <= g.world.layout.screenW + 4.f);
    CHECK(tailX(g.model.vehicles[static_cast<size_t>(v)].s) > g.world.layout.screenW + 4.f);
}

TEST_CASE("SlotManager: reserve binds a stall, release is idempotent, capacity limits") {
    SlotManager s(2, 7);
    CHECK(s.reserve(10) == 0);
    CHECK(s.reserve(11) == 1);
    CHECK(s.reserve(12) == -1);  // full
    CHECK(s.release(10));
    CHECK_FALSE(s.release(10));
    CHECK(s.reserve(12) == 0);   // lowest free stall
    CHECK(s.expand());
    CHECK(s.capacity() == 3);
    CHECK_THROWS(s.reserve(11));  // already holds one
}

TEST_CASE("Contacts in the same tick: exact contact time first, vehicle id only on ties") {
    std::vector<Contact> c{{5.70, 1, 3}, {5.20, 9, 3}, {5.20, 4, 3}};
    orderContacts(c);
    CHECK(c[0].vehicle == 4);  // tie at 5.20 -> lower id
    CHECK(c[1].vehicle == 9);
    CHECK(c[2].vehicle == 1);

    // In the engine: two same-color cars drive one behind the other towards the only fruit; the
    // leading car (the HIGHER id) passes its column in this tick. The trailing car is held back by
    // the minimum gap (car lengths + minGap), so it does NOT reach that column in the same tick:
    // this checks that the car physically first takes the fruit and the other one gets nothing,
    // whatever their ids. Two contacts on one column in one tick cannot happen on the single lane
    // (the gap is larger than a tick's travel); the arbitration itself is tested directly below.
    Game g("L1");
    RuleEngine e(g.world, g.model);
    const ColorId green = g.world.colors.find("green");
    std::vector<VehicleId> greens;
    for (const auto& v : g.model.vehicles)
        if (v.color == green) greens.push_back(v.id);
    REQUIRE(greens.size() >= 2);
    const VehicleId low = greens[0], high = greens[1];
    g.model.board = BoardModel(g.world.level.ringCount, g.world.rings.perRing());
    const int col = 8;
    const BlockId fruit = g.model.board.spawn(0, col, green);
    g.model.board.spawn(2, 0, green);  // keep the game from being won
    const float cs = g.world.rings.contactS(col);
    const float speed = g.world.timing.trackSpeed;
    putOnTrack(g.model, high, cs - 0.2f * speed);  // crosses at fraction 0.2
    putOnTrack(g.model, low, cs - 0.2f * speed - (g.world.carLength(g.model.vehicles[static_cast<size_t>(low)].size) +
                                                   g.world.carLength(g.model.vehicles[static_cast<size_t>(high)].size)) * 0.5f -
                                 g.world.timing.minGap - 1.f);
    e.step();
    CHECK_FALSE(g.model.board.occupied(0, col));
    CHECK(g.model.vehicles[static_cast<size_t>(high)].load == 1);
    CHECK(g.model.vehicles[static_cast<size_t>(low)].load == 0);
    bool collected = false;
    for (const auto& ev : e.drainEvents())
        if (ev.type == EventType::FruitCollected) {
            collected = true;
            CHECK(ev.vehicle == high);
            CHECK(ev.a == fruit);
        }
    CHECK(collected);
}


TEST_CASE("resolveContacts: one column, two cars in one tick - the earlier exact contact wins, vehicle id breaks ties") {
    // Hand-made contact lists (the lane geometry never produces them, see the case above): the
    // arbitration is a defensive rule, tested here on its own.
    Game g("L1");
    RuleEngine e(g.world, g.model);
    const ColorId green = g.world.colors.find("green");
    std::vector<VehicleId> greens;
    for (const auto& v : g.model.vehicles)
        if (v.color == green) greens.push_back(v.id);
    REQUIRE(greens.size() >= 2);
    const VehicleId a = std::min(greens[0], greens[1]), b = std::max(greens[0], greens[1]);  // a < b
    const int col = 5;
    auto reset = [&] {
        g.model.board = BoardModel(g.world.level.ringCount, g.world.rings.perRing());
        g.model.board.spawn(0, col, green);
        g.model.vehicles[static_cast<size_t>(a)].load = 0;
        g.model.vehicles[static_cast<size_t>(b)].load = 0;
    };
    const double t = static_cast<double>(g.model.tick);

    // different fractions: b (higher id) touches the column first -> b takes it, a gets nothing
    reset();
    std::vector<Contact> c1{{t + 0.70, a, col}, {t + 0.25, b, col}};
    e.resolveContacts(c1);
    CHECK(g.model.vehicles[static_cast<size_t>(b)].load == 1);
    CHECK(g.model.vehicles[static_cast<size_t>(a)].load == 0);
    CHECK_FALSE(g.model.board.occupied(0, col));

    // the same exact time: the lower vehicle id wins
    reset();
    std::vector<Contact> c2{{t + 0.40, b, col}, {t + 0.40, a, col}};
    e.resolveContacts(c2);
    CHECK(g.model.vehicles[static_cast<size_t>(a)].load == 1);
    CHECK(g.model.vehicles[static_cast<size_t>(b)].load == 0);

    // the winner is full: the fruit goes to the next contact in order
    reset();
    g.model.vehicles[static_cast<size_t>(b)].load = g.model.vehicles[static_cast<size_t>(b)].capacity;
    std::vector<Contact> c3{{t + 0.10, b, col}, {t + 0.90, a, col}};
    e.resolveContacts(c3);
    CHECK(g.model.vehicles[static_cast<size_t>(a)].load == 1);
}

TEST_CASE("A full car never collects") {
    Game g("L1");
    RuleEngine e(g.world, g.model);
    const ColorId green = g.world.colors.find("green");
    VehicleId v = kInvalidId;
    for (const auto& car : g.model.vehicles)
        if (car.color == green) v = car.id;
    auto& car = g.model.vehicles[static_cast<size_t>(v)];
    car.load = car.capacity;
    const int before = g.model.board.remaining(green);
    putOnTrack(g.model, v, g.world.net.loopBeginS() - 5.f);
    for (int i = 0; i < 400 && car.state == VehicleState::OnTrack; ++i) e.step();
    CHECK(g.model.board.remaining(green) == before);
    CHECK(car.load == car.capacity);
}

TEST_CASE("Refill: plan is pure, cascades outward, commit is atomic, playback follows dependencies") {
    BoardModel b(3, 6);
    // ring 0: holes at 1 and 2. ring 1: hole at 2. ring 2 full.
    for (int r = 0; r < 3; ++r)
        for (int j = 0; j < 6; ++j)
            if (!((r == 0 && (j == 1 || j == 2)) || (r == 1 && j == 2))) b.spawn(r, j, static_cast<ColorId>(r));
    const uint64_t before = b.hash();
    const RefillTiming timing{18, 6};
    const RefillPlan plan = planRefill(b, 100, timing);
    CHECK(b.hash() == before);  // planning never touches the board
    REQUIRE(validateRefill(b, plan));
    // D14, same radial only: (0,1) <- (1,1); (0,2) <- ring 1 has no fruit at 2 -> ring 2 at 2
    // (skips the empty cell); then ring 1 hole at 1 is filled from (2,1): a cascade.
    auto find = [&](int r, int j) {
        for (const auto& m : plan.moves)
            if (m.to == CellRef{r, j}) return m;
        FAIL("no move into " << r << "," << j);
        return RefillMove{};
    };
    CHECK(find(0, 1).from == CellRef{1, 1});
    CHECK(find(0, 2).from == CellRef{2, 2});
    CHECK(find(1, 1).from == CellRef{2, 1});
    CHECK(plan.moves.size() == 3);  // (1,2) stays empty: its radial has nothing left
    // dependencies: the move into (1,1) waits for the move out of (1,1)
    for (const auto& m : plan.moves) {
        if (m.dependsOn < 0) {
            CHECK(m.startTick == 100);
            continue;
        }
        const RefillMove& d = plan.moves[static_cast<size_t>(m.dependsOn)];
        CHECK(d.from == m.to);
        CHECK(m.startTick >= d.startTick + timing.waveGapTicks);
        CHECK(m.readyTick == m.startTick + timing.moveTicks);
    }
    CHECK(find(0, 2).dependsOn == -1);  // (0,2) was already empty: no wait
    CHECK(find(1, 1).dependsOn >= 0);   // (1,1) waits until its fruit has left

    // atomic commit: a tampered plan is rejected and nothing changes
    RefillPlan bad = plan;
    bad.moves.back().to = CellRef{0, 0};  // occupied target (and another radial)
    std::string why;
    CHECK_FALSE(commitRefill(b, bad, &why));
    CHECK(b.hash() == before);
    RefillPlan early = plan;
    for (auto& m : early.moves)
        if (m.dependsOn >= 0) m.startTick = early.moves[static_cast<size_t>(m.dependsOn)].startTick - 1;
    CHECK_FALSE(validateRefill(b, early));  // would arrive before the target is vacated

    REQUIRE(commitRefill(b, plan));
    CHECK(b.emptyInner().empty());
    CHECK(b.at(0, 1).readyTick == find(0, 1).readyTick);
    CHECK_FALSE(b.settled(100));
    CHECK(b.settled(plan.finishTick()));
    CHECK(b.remaining() == 18 - 3);
}

TEST_CASE("readyTick: a refilled fruit is not collectable until its move has finished") {
    Game g("L1");
    RuleEngine e(g.world, g.model);
    const ColorId green = g.world.colors.find("green");
    VehicleId v = kInvalidId;
    for (const auto& car : g.model.vehicles)
        if (car.color == green && car.capacity >= 2) v = car.id;
    REQUIRE(v != kInvalidId);
    g.model.board = BoardModel(g.world.level.ringCount, g.world.rings.perRing());
    const int col = 5;
    g.model.board.spawn(0, col, green, /*readyTick*/ 1000);  // still moving in
    g.model.board.spawn(2, 0, green);
    putOnTrack(g.model, v, g.world.rings.contactS(col) - 20.f);
    e.run(5);
    CHECK(g.model.board.occupied(0, col));  // passed it while it was not ready
    CHECK(g.model.vehicles[static_cast<size_t>(v)].load == 0);
}

TEST_CASE("Outcome: win when the board is cleared; fail only at rest when nothing useful can move") {
    {
        Game g("L1");
        RuleEngine e(g.world, g.model);
        const ColorId green = g.world.colors.find("green");
        VehicleId v = kInvalidId;
        for (const auto& car : g.model.vehicles)
            if (car.color == green) v = car.id;
        g.model.board = BoardModel(g.world.level.ringCount, g.world.rings.perRing());
        g.model.board.spawn(0, 4, green);
        putOnTrack(g.model, v, g.world.rings.contactS(4) - 10.f);
        e.run(3);
        CHECK(g.model.outcome == Outcome::Win);
    }
    {
        Game g("L1");
        RuleEngine e(g.world, g.model);
        const ColorId green = g.world.colors.find("green"), yellow = g.world.colors.find("yellow");
        // quota 1, held by a parked yellow car; inner ring holds only green -> dead end
        g.model.slots = SlotManager(1, 7);
        VehicleId y = kInvalidId;
        for (const auto& car : g.model.vehicles)
            if (car.color == yellow) y = car.id;
        g.model.lot.remove(y);
        auto& car = g.model.vehicles[static_cast<size_t>(y)];
        car.stall = g.model.slots.reserve(y);
        car.state = VehicleState::Parked;
        g.model.board = BoardModel(g.world.level.ringCount, g.world.rings.perRing());
        g.model.board.spawn(0, 0, green);
        CHECK(e.deadlocked());
        e.step();
        CHECK(g.model.outcome == Outcome::Fail);
        // revive: +1 quota once -> playing again, and a lot car can now leave
        e.submit({g.model.tick, CommandType::Revive, kInvalidId});
        e.step();
        CHECK(g.model.outcome == Outcome::Playing);
        CHECK(g.model.slots.capacity() == 2);
        CHECK_FALSE(e.deadlocked());
        // not a dead end while something is still moving or a refill is in flight
        g.model.board.setReadyTick(0, 0, g.model.tick + 100);
        g.model.slots = SlotManager(1, 7);
        g.model.slots.reserve(y);
        CHECK_FALSE(e.quiescent());
    }
}

TEST_CASE("Blocked tap bumps without changing state; full quota is refused") {
    Game g("L2");
    RuleEngine e(g.world, g.model);
    VehicleId blocked = kInvalidId;
    for (const auto& pc : g.model.lot.cars())
        if (!g.model.lot.canExit(pc.id)) blocked = pc.id;
    REQUIRE(blocked != kInvalidId);
    e.submit({0, CommandType::TapLotCar, blocked});
    e.step();
    auto ev = e.drainEvents();
    CHECK(std::any_of(ev.begin(), ev.end(), [](const GameEvent& x) { return x.type == EventType::Bumped; }));
    CHECK(g.model.vehicles[static_cast<size_t>(blocked)].state == VehicleState::InParking);
    CHECK(g.model.slots.used() == 0);

    g.model.slots = SlotManager(1, 7);
    g.model.slots.reserve(999);
    const VehicleId free = firstExitable(g.model);
    e.submit({g.model.tick, CommandType::TapLotCar, free});
    e.step();
    ev = e.drainEvents();
    CHECK(std::any_of(ev.begin(), ev.end(), [](const GameEvent& x) { return x.type == EventType::SlotsFull; }));
    CHECK(g.model.vehicles[static_cast<size_t>(free)].state == VehicleState::InParking);
}

TEST_CASE("A car that is not full after its loop parks in its stall, and can be sent again") {
    Game g("L2");
    RuleEngine e(g.world, g.model);
    // L2 inner ring starts green/yellow/orange; a purple car finds nothing on its first loop
    const ColorId purple = g.world.colors.find("purple");
    VehicleId v = kInvalidId;
    for (const auto& pc : g.model.lot.cars())
        if (pc.color == purple) v = pc.id;
    REQUIRE(v != kInvalidId);
    putOnTrack(g.model, v, g.world.net.joinS());
    g.model.vehicles[static_cast<size_t>(v)].stall = g.model.slots.reserve(v);
    e.runUntilQuiet();
    auto& car = g.model.vehicles[static_cast<size_t>(v)];
    CHECK(car.state == VehicleState::Parked);
    CHECK(car.load == 0);
    CHECK(g.model.slots.used() == 1);  // still holds its quota while waiting
    CHECK(e.position(v).x == doctest::Approx(g.world.net.stallCenter(car.stall).x));
    e.submit({g.model.tick, CommandType::TapStallCar, v});
    e.step();
    CHECK(car.state == VehicleState::ToEntrance);
    e.runUntilQuiet();
    CHECK(car.laps == 1);  // put on track directly (0) + one more loop
    CHECK(car.state == VehicleState::Parked);
}
