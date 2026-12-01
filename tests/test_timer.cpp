// Time limit (RULES.md "限时", DECISIONS.md D40; replaces the hearts rule of D27): the time left
// is counted in logic ticks while Playing, running out fails the game at once, a revive adds
// reviveSeconds (timeout) or a slot (deadlock), at most maxRevives per game shared by both
// causes; a blocked tap only bounces.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/controller/GameController.h"
#include "core/game/Snapshot.h"

using namespace farm;

namespace {
const std::string kAssets = FARM2_ASSET_DIR;

struct Host final : IGameHost {
    bool grant = true;
    int reviveAsks = 0;
    int propCount(PropType) const override { return 3; }
    bool consumeProp(PropType) override { return true; }
    void requestExtraSlot(std::function<void(bool)> done) override { done(grant); }
    void requestRevive(std::function<void(bool)> done) override {
        ++reviveAsks;
        done(grant);
    }
    void requestPropAd(PropType, std::function<void(bool)> done) override { done(false); }
    void onOutcome(Outcome) override {}
    void track(const std::string&, const std::map<std::string, std::string>&) override {}
};

struct Fixture {
    World world;
    GameModel model;
    Host host;
    std::unique_ptr<GameController> ctl;
    explicit Fixture(const char* level, int timeLimitSeconds = -1) {
        std::string err;
        auto w = loadWorld(kAssets, level, &err);
        REQUIRE_MESSAGE(w.has_value(), err);
        world = *w;
        if (timeLimitSeconds >= 0) world.level.timeLimitSeconds = timeLimitSeconds;
        REQUIRE(newGame(world, model, &err));
        ctl = std::make_unique<GameController>(world, model, host);
    }
    RuleEngine& rules() { return ctl->rules(); }
    VehicleId freeCar() const {
        for (const auto& pc : model.lot.cars())
            if (model.lot.canExit(pc.id) && model.vehicles[static_cast<size_t>(pc.id)].state == VehicleState::InParking) return pc.id;
        return kInvalidId;
    }
    std::vector<VehicleId> blocked() const {
        std::vector<VehicleId> out;
        for (const auto& pc : model.lot.cars())
            if (model.vehicles[static_cast<size_t>(pc.id)].state == VehicleState::InParking && !model.lot.canExit(pc.id))
                out.push_back(pc.id);
        return out;
    }
    void runToTimeout() {
        while (model.outcome == Outcome::Playing) rules().step();
        REQUIRE(model.failCause == FailCause::Timeout);
    }
    // the deadlock rule's result, set directly (its own tests are in test_engine.cpp)
    void forceDeadlock() {
        model.outcome = Outcome::Fail;
        model.failCause = FailCause::Deadlock;
    }
};

const GameEvent* find(const std::vector<GameEvent>& ev, EventType t) {
    auto it = std::find_if(ev.begin(), ev.end(), [&](const GameEvent& e) { return e.type == t; });
    return it == ev.end() ? nullptr : &*it;
}
} // namespace

TEST_CASE("Timer: the level limit in ticks, one tick less per logic tick while playing; L1 has none") {
    Fixture tutorial("L1");  // D46: the tutorial has no clock (no "timeLimit" in L1.json)
    CHECK(tutorial.world.level.timeLimitSeconds == 0);
    CHECK(tutorial.model.timeLeft == -1);
    for (const char* id : {"L2", "L3"}) {
        Fixture f(id);
        CAPTURE(id);
        REQUIRE(f.world.level.timeLimitSeconds > 0);  // the timed levels (assets/levels)
        CHECK(f.model.timeLeft == static_cast<Tick>(f.world.level.timeLimitSeconds) * kTicksPerSecond);
        f.rules().run(100);
        CHECK(f.model.timeLeft == static_cast<Tick>(f.world.level.timeLimitSeconds) * kTicksPerSecond - 100);
    }
    Fixture none("L1", 0);  // no limit: no timer, never a timeout
    CHECK(none.model.timeLeft == -1);
    none.rules().run(600);
    CHECK(none.model.timeLeft == -1);
    CHECK(none.model.outcome == Outcome::Playing);
}

TEST_CASE("Timer: running out fails at once (cars keep driving); the clock stops while failed") {
    Fixture f("L2", 2);
    auto& m = f.model;
    const VehicleId driver = f.freeCar();
    f.ctl->tapVehicle(driver);
    f.rules().run(2 * kTicksPerSecond - 1);
    CHECK(m.outcome == Outcome::Playing);
    CHECK(m.timeLeft == 1);
    f.rules().step();
    auto ev = f.rules().drainEvents();
    CHECK(m.outcome == Outcome::Fail);
    CHECK(m.failCause == FailCause::Timeout);
    CHECK(m.timeLeft == 0);
    CHECK(m.tick == 2 * kTicksPerSecond);
    CHECK_FALSE(f.rules().quiescent());  // failed while a car is still driving
    const GameEvent* oc = find(ev, EventType::OutcomeChanged);
    REQUIRE(oc);
    CHECK(oc->b == static_cast<int>(FailCause::Timeout));
    const float s0 = m.vehicles[static_cast<size_t>(driver)].s;
    f.rules().run(30);
    CHECK(m.vehicles[static_cast<size_t>(driver)].s != s0);  // cars already driving keep driving
    CHECK(m.timeLeft == 0);
    CHECK(m.outcome == Outcome::Fail);
    // no taps while failed, and props add no time: they cannot rescue a timeout
    CHECK_FALSE(m.propsAllowed());
    CHECK_FALSE(f.ctl->useProp(PropType::Shuffle));
    f.rules().submit({m.tick, CommandType::PropShuffle, kInvalidId});  // even a forged command
    f.rules().step();
    CHECK(m.outcome == Outcome::Fail);
    CHECK(m.stats.propsUsed == 0);
}

TEST_CASE("Timer: frozen during a deadlock fail and after a win; a win in the timeout tick wins") {
    Fixture f("L1", 60);
    auto& m = f.model;
    f.rules().run(10);
    f.forceDeadlock();
    const Tick left = m.timeLeft;
    f.rules().run(50);
    CHECK(m.timeLeft == left);

    Fixture g("L1", 60);
    g.model.timeLeft = 1;
    g.model.board = BoardModel(g.world.level.ringCount, g.world.rings.perRing());  // every fruit collected
    g.rules().step();
    CHECK(g.model.outcome == Outcome::Win);  // the board is checked before the clock
    CHECK(g.model.timeLeft == 0);
    g.rules().run(30);
    CHECK(g.model.outcome == Outcome::Win);
}

TEST_CASE("Timeout revive: +30 s and back to playing; revives are shared with the deadlock, at most 2") {
    Fixture f("L2", 1);
    auto& m = f.model;
    REQUIRE(f.world.level.maxRevives == 2);
    REQUIRE(f.world.level.reviveSeconds == 30);
    f.runToTimeout();
    // a declined ad changes nothing
    f.host.grant = false;
    f.ctl->requestRevive();
    f.rules().step();
    CHECK(m.outcome == Outcome::Fail);
    CHECK(m.stats.revives == 0);
    f.host.grant = true;
    f.ctl->requestRevive();
    f.rules().step();
    CHECK(m.outcome == Outcome::Playing);
    CHECK(m.failCause == FailCause::None);
    CHECK(m.timeLeft == 30 * kTicksPerSecond - 1);  // +30 s, then this tick ran
    CHECK(m.slots.capacity() == 5);                // a timeout revive gives time, not a slot
    CHECK(m.stats.revives == 1);

    // second fail: a deadlock, revived with +1 slot (the time keeps running from where it was)
    f.forceDeadlock();
    const Tick left = m.timeLeft;
    f.ctl->requestRevive();
    f.rules().step();
    CHECK(m.outcome == Outcome::Playing);
    CHECK(m.slots.capacity() == 6);
    CHECK(m.timeLeft == left - 1);
    CHECK(m.stats.revives == 2);

    // third fail: no revive left; the controller does not even ask, a forged command does nothing
    f.runToTimeout();
    const int asks = f.host.reviveAsks;
    f.ctl->requestRevive();
    CHECK(f.host.reviveAsks == asks);
    f.rules().submit({m.tick, CommandType::Revive, kInvalidId});
    f.rules().step();
    CHECK(m.outcome == Outcome::Fail);
    CHECK(m.timeLeft == 0);
    CHECK(m.stats.revives == 2);
}

TEST_CASE("Deadlock revive is refused when every stall is already open (it would not help)") {
    Fixture f("L2");
    auto& m = f.model;
    while (m.slots.expand()) {}
    REQUIRE(m.slots.capacity() == m.slots.maxCapacity());
    f.forceDeadlock();
    f.rules().submit({m.tick, CommandType::Revive, kInvalidId});
    f.rules().step();
    CHECK(m.outcome == Outcome::Fail);
    CHECK(m.stats.revives == 0);
}

TEST_CASE("A blocked tap only bounces: no penalty, no outcome change; a repeat keeps the bounce") {
    Fixture f("L2");
    auto& m = f.model;
    const auto bl = f.blocked();
    REQUIRE(bl.size() >= 4);
    const Tick left0 = m.timeLeft;
    for (VehicleId v : bl) f.ctl->tapVehicle(v);
    f.rules().step();
    auto ev = f.rules().drainEvents();
    CHECK(std::count_if(ev.begin(), ev.end(), [](const GameEvent& e) { return e.type == EventType::Bumped; }) ==
          static_cast<long>(bl.size()));
    CHECK(m.outcome == Outcome::Playing);
    CHECK(m.timeLeft == left0 - 1);  // only time passes
    for (VehicleId v : bl) CHECK(m.vehicles[static_cast<size_t>(v)].state == VehicleState::InParking);
    const Tick until = m.vehicles[static_cast<size_t>(bl[0])].bumpUntil;
    f.ctl->tapVehicle(bl[0]);  // still bouncing: the running bounce is kept
    f.rules().step();
    ev = f.rules().drainEvents();
    const GameEvent* b = find(ev, EventType::Bumped);
    REQUIRE(b);
    CHECK(b->c == 1);
    CHECK(m.vehicles[static_cast<size_t>(bl[0])].bumpUntil == until);
}

TEST_CASE("Timer: snapshot and state hash include the time left; saves from the hearts rule still load") {
    Fixture f("L2");
    auto& m = f.model;
    f.rules().run(77);
    const auto snap = saveSnapshot(m);
    CHECK(snap.at("version") == 4);
    CHECK(snap.at("timeLeft") == m.timeLeft);
    GameModel loaded;
    std::string err;
    REQUIRE_MESSAGE(loadSnapshot(snap, loaded, &err), err);
    CHECK(loaded.timeLeft == m.timeLeft);
    CHECK(stateHash(loaded) == stateHash(m));
    GameModel other = m;
    other.timeLeft -= 1;
    CHECK(stateHash(other) != stateHash(m));
    other = m;
    other.outcome = Outcome::Fail;
    other.failCause = FailCause::Timeout;
    GameModel other2 = other;
    other2.failCause = FailCause::Deadlock;
    CHECK(stateHash(other) != stateHash(other2));

    // version 3 (hearts rule): no timer; a hearts fail loads as a deadlock; stats kept
    auto v3 = snap;
    v3.erase("timeLeft");
    v3["version"] = 3;
    v3["hearts"] = 0;
    v3["reviveUsed"] = true;
    v3["outcome"] = static_cast<int>(Outcome::Fail);
    v3["failCause"] = "Hearts";
    v3["stats"] = {{"propsUsed", 2}, {"revives", 1}};
    GameModel old;
    REQUIRE_MESSAGE(loadSnapshot(v3, old, &err), err);
    CHECK(old.timeLeft == -1);
    CHECK(old.failCause == FailCause::Deadlock);
    CHECK(old.stats.revives == 1);
    // version 2 (no stats): the one revive it used counts against the limit
    auto v2 = v3;
    v2.erase("stats");
    v2["version"] = 2;
    GameModel older;
    REQUIRE_MESSAGE(loadSnapshot(v2, older, &err), err);
    CHECK(older.stats.revives == 1);
}

TEST_CASE("Timer: a replay of a timed-out, revived game reproduces the timeout and the revive") {
    Fixture f("L1", 2);
    auto& m = f.model;
    f.ctl->tapVehicle(f.freeCar());
    f.ctl->stepOnce();
    while (m.outcome == Outcome::Playing) f.ctl->stepOnce();
    REQUIRE(m.failCause == FailCause::Timeout);
    f.ctl->requestRevive();
    for (int i = 0; i < 90; ++i) f.ctl->stepOnce();
    REQUIRE(m.outcome == Outcome::Playing);

    GameModel again;
    REQUIRE(newGame(f.world, again));
    RuleEngine e(f.world, again);
    const auto& cmds = f.ctl->recording().commands;
    size_t next = 0;
    while (again.tick < m.tick) {
        while (next < cmds.size() && cmds[next].tick == again.tick) e.submit(cmds[next++]);
        e.step();
    }
    CHECK(stateHash(again) == stateHash(m));
    CHECK(again.stats.revives == 1);
}
