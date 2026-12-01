#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/controller/GameController.h"

using namespace farm;

namespace {
const std::string kAssets = FARM2_ASSET_DIR;

struct TestHost final : IGameHost {
    std::map<PropType, int> stock{{PropType::Ufo, 3}, {PropType::Claw, 3}, {PropType::Shuffle, 3}};
    bool grant = true;
    std::vector<Outcome> outcomes;
    int propCount(PropType t) const override { return stock.at(t); }
    bool consumeProp(PropType t) override {
        if (stock[t] <= 0) return false;
        --stock[t];
        return true;
    }
    void requestExtraSlot(std::function<void(bool)> done) override { done(grant); }
    void requestRevive(std::function<void(bool)> done) override { done(grant); }
    int propAds = 0;
    void requestPropAd(PropType t, std::function<void(bool)> done) override {
        ++propAds;
        if (grant) ++stock[t];
        done(grant);
    }
    void onOutcome(Outcome o) override { outcomes.push_back(o); }
    void track(const std::string&, const std::map<std::string, std::string>&) override {}
};

struct Fixture {
    World world;
    GameModel model;
    TestHost host;
    std::unique_ptr<GameController> ctl;
    explicit Fixture(const char* level) {
        std::string err;
        auto w = loadWorld(kAssets, level, &err);
        REQUIRE_MESSAGE(w.has_value(), err);
        world = *w;
        REQUIRE(newGame(world, model, &err));
        ctl = std::make_unique<GameController>(world, model, host);
    }
};
} // namespace

TEST_CASE("Props: UFO lifts a blocked car (takes a quota); claw frees a quota; shuffle keeps capacity per color") {
    Fixture f("L2");
    auto& m = f.model;
    // UFO on a blocked lot car
    VehicleId blocked = kInvalidId;
    for (const auto& pc : m.lot.cars())
        if (!m.lot.canExit(pc.id)) blocked = pc.id;
    REQUIRE(blocked != kInvalidId);
    REQUIRE(f.ctl->useProp(PropType::Ufo, blocked));
    f.ctl->stepOnce();
    CHECK(m.vehicles[static_cast<size_t>(blocked)].state == VehicleState::ToEntrance);
    CHECK(m.slots.used() == 1);
    CHECK(f.host.stock[PropType::Ufo] == 2);

    // shuffle: capacity per color in the lot unchanged, some color actually moved
    std::map<ColorId, int> before;
    std::vector<ColorId> colorsBefore;
    for (const auto& pc : m.lot.cars()) {
        before[pc.color] += carSpec(pc.size).capacity;
        colorsBefore.push_back(pc.color);
    }
    REQUIRE(f.ctl->useProp(PropType::Shuffle));
    f.ctl->stepOnce();
    std::map<ColorId, int> after;
    std::vector<ColorId> colorsAfter;
    for (const auto& pc : m.lot.cars()) {
        after[pc.color] += carSpec(pc.size).capacity;
        colorsAfter.push_back(pc.color);
        CHECK(m.vehicles[static_cast<size_t>(pc.id)].color == pc.color);
    }
    CHECK(before == after);
    CHECK(colorsBefore != colorsAfter);

    // claw: run until the lifted car waits in its stall (if not full), then stash it
    for (int i = 0; i < 60 * 20 && m.vehicles[static_cast<size_t>(blocked)].moving(); ++i) f.ctl->stepOnce();
    if (m.vehicles[static_cast<size_t>(blocked)].state == VehicleState::Parked) {
        const int used = m.slots.used();
        REQUIRE(f.ctl->useProp(PropType::Claw, blocked));
        f.ctl->stepOnce();
        CHECK(m.vehicles[static_cast<size_t>(blocked)].state == VehicleState::Stashed);
        CHECK(m.stash == blocked);
        CHECK(m.slots.used() == used - 1);
        CHECK_FALSE(f.ctl->useProp(PropType::Claw, blocked));  // stash holds one car only
        f.ctl->tapVehicle(blocked);  // back from the stash: needs a quota again
        f.ctl->stepOnce();
        CHECK(m.vehicles[static_cast<size_t>(blocked)].state == VehicleState::ToEntrance);
        CHECK(m.slots.used() == used);
    }
    // inventory runs out
    f.host.stock[PropType::Shuffle] = 0;
    CHECK_FALSE(f.ctl->useProp(PropType::Shuffle));
}

// Tests GameController's own accumulator (GameController::update / setPaused). The game app does
// not use it: GameScene::update keeps its own accumulator and calls GameController::stepOnce (that
// path is covered by ctest pause_freezes_game and speed_x1_x2_identical_*).
TEST_CASE("Controller: fixed 60 Hz steps independent of frame time; pause freezes logic; '+' via host") {
    Fixture f("L1");
    for (int i = 0; i < 15; ++i) f.ctl->update(1.0 / 30.0);  // 0.5 s at 30 fps -> 30 ticks
    CHECK(std::abs(f.model.tick - 30) <= 1);
    for (int i = 0; i < 40; ++i) f.ctl->update(1.0 / 80.0);  // 0.5 s at 80 fps -> 30 more ticks
    CHECK(std::abs(f.model.tick - 60) <= 1);
    const Tick t0 = f.model.tick;
    f.ctl->update(0.5);  // a 0.5 s hitch is clamped to 8 ticks instead of a catch-up burst
    CHECK(f.model.tick == t0 + 8);
    f.ctl->setPaused(true);
    f.ctl->update(1.0);
    CHECK(f.model.tick == t0 + 8);
    f.ctl->setPaused(false);
    const int cap = f.model.slots.capacity();
    f.ctl->tapPlus();
    f.ctl->stepOnce();
    CHECK(f.model.slots.capacity() == cap + 1);
    f.host.grant = false;
    f.ctl->tapPlus();
    f.ctl->stepOnce();
    CHECK(f.model.slots.capacity() == cap + 1);
    CHECK(f.ctl->recording().commands.size() == 1);  // only granted requests become commands
}

TEST_CASE("Controller: events are published on the bus; save/load through the controller") {
    Fixture f("L1");
    int dispatched = 0;
    f.ctl->bus().subscribe([&](const GameEvent& e) { dispatched += e.type == EventType::Dispatched; });
    VehicleId v = kInvalidId;
    for (const auto& pc : f.model.lot.cars())
        if (f.model.lot.canExit(pc.id)) v = pc.id;
    f.ctl->tapVehicle(v);
    for (int i = 0; i < 90; ++i) f.ctl->stepOnce();
    CHECK(dispatched == 1);
    const auto snap = f.ctl->save();
    const uint64_t h = stateHash(f.model);
    for (int i = 0; i < 120; ++i) f.ctl->stepOnce();
    const uint64_t later = stateHash(f.model);
    REQUIRE(f.ctl->load(snap));
    CHECK(stateHash(f.model) == h);
    for (int i = 0; i < 120; ++i) f.ctl->stepOnce();
    CHECK(stateHash(f.model) == later);  // the loaded game continues exactly the same way
}

TEST_CASE("Props: the UFO carries the car through the air (no zones, nobody blocked) and sets it down on the corridor") {
    Fixture f("L2");
    auto& m = f.model;
    VehicleId far = kInvalidId;  // the lot car farthest from the corridor
    float best = -1.f;
    for (const auto& pc : m.lot.cars()) {
        const float d = f.world.net.lotCarCenter(pc).x;
        if (d > best) { best = d; far = pc.id; }
    }
    REQUIRE(f.ctl->useProp(PropType::Ufo, far));
    f.ctl->stepOnce();
    const auto& r = *f.ctl->rules().route(far);
    CHECK(r.airEnd > 0.f);
    CHECK(f.ctl->rules().airborne(far));
    for (VehicleId z : m.zoneHolder) CHECK(z != far);  // in the air it holds no conflict zone
    int air = 0;
    while (f.ctl->rules().airborne(far) && air < 600) { f.ctl->stepOnce(); ++air; }
    CHECK(air < 600);
    for (int i = 0; i < 60 * 10 && m.vehicles[static_cast<size_t>(far)].state == VehicleState::ToEntrance; ++i) f.ctl->stepOnce();
    CHECK(m.vehicles[static_cast<size_t>(far)].state == VehicleState::OnTrack);
}

TEST_CASE("Props rescue a failed game: after a fail a prop puts the game back into play") {
    Fixture f("L2");
    auto& m = f.model;
    auto& e = f.ctl->rules();
    // fill every quota with cars whose color is not on the inner ring, then let them park
    for (int round = 0; round < 40 && m.outcome == Outcome::Playing; ++round) {
        VehicleId pick = kInvalidId;
        for (const auto& pc : m.lot.cars())
            if (m.lot.canExit(pc.id) && !m.board.innerHasColor(pc.color) && m.vehicles[static_cast<size_t>(pc.id)].state == VehicleState::InParking)
                pick = pc.id;
        if (pick == kInvalidId) break;
        f.ctl->tapVehicle(pick);
        e.runUntilQuiet();
    }
    if (m.outcome != Outcome::Fail) {  // the generated lot may not allow this; nothing to rescue
        MESSAGE("could not provoke a fail on L2 with useless cars only");
        return;
    }
    VehicleId parked = kInvalidId;
    for (const auto& v : m.vehicles)
        if (v.state == VehicleState::Parked) parked = v.id;
    REQUIRE(parked != kInvalidId);
    REQUIRE(f.ctl->useProp(PropType::Claw, parked));  // frees a quota
    f.ctl->stepOnce();
    CHECK(m.outcome == Outcome::Playing);
    CHECK(m.stash == parked);
}

TEST_CASE("Props via ads (D31): a watched ad adds one to the host's stock, a declined one nothing") {
    Fixture f("L2");
    f.host.stock = {{PropType::Ufo, 0}, {PropType::Claw, 0}, {PropType::Shuffle, 0}};
    VehicleId car = kInvalidId;
    for (const auto& pc : f.model.lot.cars())
        if (!f.model.lot.canExit(pc.id)) car = pc.id;  // a blocked car: only the UFO gets it out
    REQUIRE(car != kInvalidId);
    CHECK_FALSE(f.ctl->useProp(PropType::Ufo, car));  // none owned

    f.host.grant = false;
    bool answered = false, granted = true;
    f.ctl->requestPropAd(PropType::Ufo, [&](bool g) { answered = true; granted = g; });
    CHECK(answered);
    CHECK_FALSE(granted);
    CHECK(f.host.stock[PropType::Ufo] == 0);

    f.host.grant = true;
    f.ctl->requestPropAd(PropType::Ufo, [&](bool g) { granted = g; });
    CHECK(granted);
    CHECK(f.host.stock[PropType::Ufo] == 1);
    CHECK(f.host.propAds == 2);
    REQUIRE(f.ctl->useProp(PropType::Ufo, car));  // the watched ad pays for exactly one use
    CHECK(f.host.stock[PropType::Ufo] == 0);
    f.ctl->stepOnce();
    CHECK(f.model.vehicles[static_cast<size_t>(car)].state == VehicleState::ToEntrance);
    CHECK_FALSE(f.ctl->useProp(PropType::Ufo, car));
}
