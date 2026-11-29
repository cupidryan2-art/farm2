// Hearts rule (RULES.md "爱心", DECISIONS.md D27): a tap on a blocked lot car costs a heart,
// losing the last one fails the game at once, one revive per game (shared with the deadlock).
#include <doctest/doctest.h>

#include <algorithm>
#include <string>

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
    explicit Fixture(const char* level) {
        std::string err;
        auto w = loadWorld(kAssets, level, &err);
        REQUIRE_MESSAGE(w.has_value(), err);
        world = *w;
        REQUIRE(newGame(world, model, &err));
        ctl = std::make_unique<GameController>(world, model, host);
    }
    std::vector<GameEvent> tap(VehicleId v) {
        ctl->tapVehicle(v);
        auto& e = ctl->rules();
        e.step();
        return e.drainEvents();
    }
    // lot cars blocked by at least one other car that is still parked (not pulling out)
    std::vector<VehicleId> blocked() const {
        std::vector<VehicleId> out;
        for (const auto& pc : model.lot.cars()) {
            if (model.vehicles[static_cast<size_t>(pc.id)].state != VehicleState::InParking) continue;
            const auto b = model.lot.blockers(pc.id);
            if (std::any_of(b.begin(), b.end(), [&](VehicleId x) {
                    return model.vehicles[static_cast<size_t>(x)].state == VehicleState::InParking;
                }))
                out.push_back(pc.id);
        }
        return out;
    }
};

const GameEvent* find(const std::vector<GameEvent>& ev, EventType t) {
    auto it = std::find_if(ev.begin(), ev.end(), [&](const GameEvent& e) { return e.type == t; });
    return it == ev.end() ? nullptr : &*it;
}
} // namespace

TEST_CASE("Hearts: a blocked tap costs exactly one heart; repeat taps during the bounce cost nothing") {
    Fixture f("L2");
    auto& m = f.model;
    REQUIRE(m.hearts == 3);
    const auto blocked = f.blocked();
    REQUIRE(blocked.size() >= 1);
    const VehicleId v = blocked.front();

    auto ev = f.tap(v);
    const GameEvent* bump = find(ev, EventType::Bumped);
    REQUIRE(bump);
    CHECK(bump->b == 1);  // cost a heart
    CHECK(bump->c == 0);  // a new bounce
    const GameEvent* lost = find(ev, EventType::HeartLost);
    REQUIRE(lost);
    CHECK(lost->a == 2);
    CHECK(m.hearts == 2);
    CHECK(m.vehicles[static_cast<size_t>(v)].state == VehicleState::InParking);
    CHECK(m.slots.used() == 0);

    // tapped again and again while it still bounces: no further heart, the bounce is not restarted
    for (int i = 0; i < f.world.timing.bumpTicks - 2; ++i) {
        ev = f.tap(v);
        bump = find(ev, EventType::Bumped);
        REQUIRE(bump);
        CHECK(bump->b == 0);
        CHECK(bump->c == 1);
        CHECK_FALSE(find(ev, EventType::HeartLost));
    }
    CHECK(m.hearts == 2);

    // after the bounce: the next tap costs again
    f.ctl->rules().run(f.world.timing.bumpTicks);
    f.ctl->rules().drainEvents();
    ev = f.tap(v);
    CHECK(find(ev, EventType::HeartLost));
    CHECK(m.hearts == 1);
}

TEST_CASE("Hearts: different blocked cars each cost a heart; a car that can leave costs nothing") {
    Fixture f("L2");
    const auto blocked = f.blocked();
    REQUIRE(blocked.size() >= 2);
    f.ctl->tapVehicle(blocked[0]);
    f.ctl->tapVehicle(blocked[1]);
    f.ctl->rules().step();
    CHECK(f.model.hearts == 1);

    Fixture g("L2");
    VehicleId free = kInvalidId;
    for (const auto& pc : g.model.lot.cars())
        if (g.model.lot.canExit(pc.id)) free = pc.id;
    REQUIRE(free != kInvalidId);
    auto ev = g.tap(free);
    CHECK(find(ev, EventType::Dispatched));
    CHECK(g.model.hearts == 3);
}

TEST_CASE("Hearts: blocked only by a car that is pulling out -> bounce, no heart (D22)") {
    int checked = 0;
    for (const char* level : {"L1", "L2", "L3"}) {
        Fixture f(level);
        auto& m = f.model;
        // a car whose only blockers can all leave right now
        VehicleId victim = kInvalidId;
        std::vector<VehicleId> its;
        for (const auto& pc : m.lot.cars()) {
            const auto b = m.lot.blockers(pc.id);
            if (b.empty()) continue;
            if (std::all_of(b.begin(), b.end(), [&](VehicleId x) { return m.lot.canExit(x); }) &&
                static_cast<int>(b.size()) <= m.slots.capacity()) {
                victim = pc.id;
                its = b;
                break;
            }
        }
        if (victim == kInvalidId) continue;
        for (VehicleId b : its) f.ctl->tapVehicle(b);  // dispatched: still on their spots this tick
        f.ctl->rules().step();
        for (VehicleId b : its) REQUIRE(m.vehicles[static_cast<size_t>(b)].state == VehicleState::ToEntrance);
        REQUIRE_FALSE(m.lot.canExit(victim));  // still in the grid until their bodies have left
        auto ev = f.tap(victim);
        const GameEvent* bump = find(ev, EventType::Bumped);
        REQUIRE(bump);
        CHECK(bump->b == 0);
        CHECK_FALSE(find(ev, EventType::HeartLost));
        CHECK(m.hearts == 3);
        ++checked;
    }
    CHECK(checked >= 1);
}

TEST_CASE("Hearts: blocked AND quota full -> the blocker is checked first and costs a heart") {
    Fixture f("L2");
    auto& m = f.model;
    m.slots = SlotManager(1, 7);
    m.slots.reserve(999);
    REQUIRE_FALSE(m.slots.hasFree());
    auto ev = f.tap(f.blocked().front());
    CHECK(find(ev, EventType::Bumped));
    CHECK(find(ev, EventType::HeartLost));
    CHECK_FALSE(find(ev, EventType::SlotsFull));
    CHECK(m.hearts == 2);
}

TEST_CASE("Hearts: the last heart fails at once; one revive restores all hearts; props cannot rescue it") {
    Fixture f("L2");
    auto& m = f.model;
    auto& rules = f.ctl->rules();
    // a car on the road: the game is not at rest, the hearts fail must not wait for it
    VehicleId driver = kInvalidId;
    for (const auto& pc : m.lot.cars())
        if (m.lot.canExit(pc.id)) driver = pc.id;
    f.ctl->tapVehicle(driver);
    rules.step();
    const auto blocked = f.blocked();
    REQUIRE(blocked.size() >= 3);
    f.ctl->tapVehicle(blocked[0]);
    f.ctl->tapVehicle(blocked[1]);
    rules.step();
    CHECK(m.outcome == Outcome::Playing);
    auto ev = f.tap(blocked[2]);
    CHECK(m.hearts == 0);
    CHECK(m.outcome == Outcome::Fail);
    CHECK(m.failCause == FailCause::Hearts);
    CHECK_FALSE(rules.quiescent());  // failed while a car is still driving
    const GameEvent* oc = find(ev, EventType::OutcomeChanged);
    REQUIRE(oc);
    CHECK(oc->b == static_cast<int>(FailCause::Hearts));
    const float s0 = m.vehicles[static_cast<size_t>(driver)].s;
    rules.step();
    CHECK(m.vehicles[static_cast<size_t>(driver)].s != s0);  // cars already driving keep driving

    // no prop gets the game back (only the revive does), no taps either
    CHECK_FALSE(m.propsAllowed());
    VehicleId lotCar = blocked[3 % blocked.size()];
    CHECK_FALSE(f.ctl->useProp(PropType::Ufo, lotCar));
    CHECK_FALSE(f.ctl->useProp(PropType::Shuffle));
    rules.submit({m.tick, CommandType::PropShuffle, kInvalidId});  // even a forged command
    rules.step();
    CHECK(m.outcome == Outcome::Fail);

    // the revive (through the host's ad) restores all hearts, once
    f.ctl->requestRevive();
    CHECK(f.host.reviveAsks == 1);
    rules.step();
    CHECK(m.outcome == Outcome::Playing);
    CHECK(m.failCause == FailCause::None);
    CHECK(m.hearts == f.world.level.hearts);
    CHECK(m.reviveUsed);
    CHECK(m.slots.capacity() == 5);  // a hearts revive gives hearts, not a slot

    rules.run(f.world.timing.bumpTicks);
    for (int i = 0; i < 3; ++i) f.ctl->tapVehicle(f.blocked()[static_cast<size_t>(i)]);
    rules.step();
    CHECK(m.outcome == Outcome::Fail);
    f.ctl->requestRevive();  // used: the controller does not even ask the host
    CHECK(f.host.reviveAsks == 1);
    rules.submit({m.tick, CommandType::Revive, kInvalidId});  // and a forged command does nothing
    rules.step();
    CHECK(m.outcome == Outcome::Fail);
    CHECK(m.hearts == 0);
}

TEST_CASE("Hearts: the revive is shared with the deadlock fail; a declined ad changes nothing") {
    Fixture f("L2");
    auto& m = f.model;
    auto& rules = f.ctl->rules();
    // a hearts fail, revived
    for (int i = 0; i < 3; ++i) f.ctl->tapVehicle(f.blocked()[static_cast<size_t>(i)]);
    rules.step();
    REQUIRE(m.failCause == FailCause::Hearts);
    f.host.grant = false;  // the player closes the ad
    f.ctl->requestRevive();
    rules.step();
    CHECK(m.outcome == Outcome::Fail);
    CHECK_FALSE(m.reviveUsed);
    f.host.grant = true;
    f.ctl->requestRevive();
    rules.step();
    REQUIRE(m.outcome == Outcome::Playing);
    // later a deadlock: the one revive of this game is gone
    m.outcome = Outcome::Fail;
    m.failCause = FailCause::Deadlock;
    const int cap = m.slots.capacity();
    rules.submit({m.tick, CommandType::Revive, kInvalidId});
    rules.step();
    CHECK(m.outcome == Outcome::Fail);
    CHECK(m.slots.capacity() == cap);
}

TEST_CASE("Hearts: deadlock revive still gives +1 slot and keeps the hearts") {
    Fixture f("L2");
    auto& m = f.model;
    f.tap(f.blocked().front());
    REQUIRE(m.hearts == 2);
    m.outcome = Outcome::Fail;  // as set by the deadlock rule
    m.failCause = FailCause::Deadlock;
    CHECK(m.propsAllowed());    // props may still rescue a deadlock (D23)
    f.ctl->requestRevive();
    f.ctl->rules().step();
    CHECK(m.outcome == Outcome::Playing);
    CHECK(m.slots.capacity() == 6);
    CHECK(m.hearts == 2);
}

TEST_CASE("Hearts: snapshot and state hash include hearts, fail cause and the bounce window") {
    Fixture f("L2");
    auto& m = f.model;
    const VehicleId v = f.blocked().front();
    f.tap(v);  // 2 hearts, bouncing
    const auto snap = saveSnapshot(m);
    CHECK(snap.at("hearts") == 2);
    CHECK(snap.at("failCause") == "None");
    GameModel loaded;
    std::string err;
    REQUIRE_MESSAGE(loadSnapshot(snap, loaded, &err), err);
    CHECK(loaded.hearts == 2);
    CHECK(loaded.vehicles[static_cast<size_t>(v)].bumpUntil == m.vehicles[static_cast<size_t>(v)].bumpUntil);
    CHECK(stateHash(loaded) == stateHash(m));

    GameModel other = m;
    other.hearts = 3;
    CHECK(stateHash(other) != stateHash(m));
    other = m;
    other.vehicles[static_cast<size_t>(v)].bumpUntil += 1;
    CHECK(stateHash(other) != stateHash(m));
    other = m;
    other.outcome = Outcome::Fail;
    other.failCause = FailCause::Hearts;
    GameModel other2 = other;
    other2.failCause = FailCause::Deadlock;
    CHECK(stateHash(other) != stateHash(other2));

    // a loaded game is still inside the bounce window: tapping again is free
    GameController ctl2(f.world, loaded, f.host);
    ctl2.tapVehicle(v);
    ctl2.rules().step();
    CHECK(loaded.hearts == 2);

    // version-1 saves (before the hearts rule) still load: full hearts
    auto old = snap;
    old.erase("hearts");
    old.erase("failCause");
    old["version"] = 1;
    GameModel v1;
    REQUIRE(loadSnapshot(old, v1, &err));
    CHECK(v1.hearts == 3);
    CHECK(v1.failCause == FailCause::None);
}

TEST_CASE("Hearts: a replay with mistaps reproduces the lost hearts and the hearts fail") {
    Fixture f("L1");
    auto& m = f.model;
    auto& rules = f.ctl->rules();
    // a few useful dispatches mixed with mistaps on blocked cars, then three mistaps in a row
    for (int round = 0; round < 3; ++round) {
        VehicleId free = kInvalidId;
        for (const auto& pc : m.lot.cars())
            if (m.lot.canExit(pc.id) && m.vehicles[static_cast<size_t>(pc.id)].state == VehicleState::InParking) free = pc.id;
        if (free != kInvalidId) f.ctl->tapVehicle(free);
        rules.run(30);
        if (round == 1) f.ctl->tapVehicle(f.blocked().front());
        rules.run(40);
    }
    REQUIRE(m.hearts == 2);
    const auto bl = f.blocked();
    REQUIRE(bl.size() >= 2);
    f.ctl->tapVehicle(bl[0]);
    rules.run(5);
    f.ctl->tapVehicle(bl[0]);  // repeat during the bounce: free
    rules.run(40);
    f.ctl->tapVehicle(bl[1]);
    rules.run(10);
    REQUIRE(m.outcome == Outcome::Fail);
    REQUIRE(m.failCause == FailCause::Hearts);
    const Replay rec = f.ctl->recording();
    const uint64_t want = stateHash(m);
    const Tick end = m.tick;

    for (int pass = 0; pass < 2; ++pass) {  // twice: same hash both times
        GameModel r;
        std::string err;
        REQUIRE(newGame(f.world, r, &err));
        RuleEngine e(f.world, r);
        const auto j = replayToJson(rec);
        auto back = replayFromJson(j, &err);
        REQUIRE(back);
        for (const auto& c : back->commands) e.submit(c);
        while (r.tick < end) e.step();
        CHECK(r.hearts == 0);
        CHECK(r.failCause == FailCause::Hearts);
        CHECK(stateHash(r) == want);
    }
}
