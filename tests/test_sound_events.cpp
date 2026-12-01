// D44: the notifications the audio view listens to. The rules only publish them (sound is a
// view matter): a prop announces itself before the events it causes, the countdown announces
// each of its last 10 whole seconds once, and a refill says how many fruits came from the pool.
#include <doctest/doctest.h>

#include <cstddef>
#include <fstream>
#include <functional>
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
    int propCount(PropType) const override { return 3; }
    bool consumeProp(PropType) override { return true; }
    void requestExtraSlot(std::function<void(bool)> done) override { done(true); }
    void requestRevive(std::function<void(bool)> done) override { done(true); }
    void requestPropAd(PropType, std::function<void(bool)> done) override { done(false); }
    void onOutcome(Outcome) override {}
    void track(const std::string&, const std::map<std::string, std::string>&) override {}
};

struct Game {
    World world;
    GameModel model;
    Host host;
    std::unique_ptr<GameController> ctl;
    std::vector<GameEvent> events;
    explicit Game(const char* level, int timeLimitSeconds = -1) {
        std::string err;
        auto w = loadWorld(kAssets, level, &err);
        REQUIRE_MESSAGE(w.has_value(), err);
        world = *w;
        if (timeLimitSeconds >= 0) world.level.timeLimitSeconds = timeLimitSeconds;
        REQUIRE(newGame(world, model, &err));
        ctl = std::make_unique<GameController>(world, model, host);
        ctl->bus().subscribe([this](const GameEvent& e) { events.push_back(e); });
    }
    int count(EventType t) const {
        int n = 0;
        for (const auto& e : events) n += e.type == t;
        return n;
    }
};
} // namespace

TEST_CASE("Sound events (D44): the countdown announces 10, 9, ... 1 once each; untimed L1 never") {
    Game g("L2", 12);
    while (g.model.outcome == Outcome::Playing) g.ctl->stepOnce();
    REQUIRE(g.model.failCause == FailCause::Timeout);
    std::vector<int> secs;
    for (const auto& e : g.events)
        if (e.type == EventType::TimerTick) secs.push_back(e.a);
    CHECK(secs == std::vector<int>{10, 9, 8, 7, 6, 5, 4, 3, 2, 1});

    Game t("L1");
    for (int i = 0; i < 60 * 20; ++i) t.ctl->stepOnce();
    CHECK(t.count(EventType::TimerTick) == 0);
}

TEST_CASE("Sound events (D44): each prop is announced once, before the events it causes") {
    Game g("L2");
    REQUIRE(g.ctl->useProp(PropType::Shuffle));
    g.ctl->stepOnce();
    REQUIRE(g.count(EventType::PropUsed) == 1);
    CHECK(g.events.front().type == EventType::PropUsed);
    CHECK(g.events.front().a == 2);

    VehicleId blocked = kInvalidId;
    for (const auto& pc : g.model.lot.cars())
        if (!g.model.lot.canExit(pc.id)) { blocked = pc.id; break; }
    REQUIRE(blocked != kInvalidId);
    g.events.clear();
    REQUIRE(g.ctl->useProp(PropType::Ufo, blocked));
    g.ctl->stepOnce();
    REQUIRE(g.count(EventType::PropUsed) == 1);
    CHECK(g.events.front().type == EventType::PropUsed);
    CHECK(g.events.front().a == 0);
    CHECK(g.count(EventType::Dispatched) == 1);  // the lifted car's dispatch follows the announcement

    // a rejected prop (forged UFO on a car that already left the lot) announces nothing
    g.events.clear();
    g.ctl->rules().submit({g.model.tick, CommandType::PropUfo, blocked});
    g.ctl->stepOnce();
    CHECK(g.count(EventType::PropUsed) == 0);
}

TEST_CASE("Sound events (D44): a refill reports its supply-pool moves; the fast win plays all of them") {
    Game g("L2");
    std::ifstream in(std::string(FARM2_TEST_DATA_DIR) + "/L2_fast_win.json");
    REQUIRE(in);
    std::string err;
    auto r = replayFromJson(nlohmann::json::parse(in), &err);
    REQUIRE_MESSAGE(r.has_value(), err);
    size_t next = 0;
    while (g.model.outcome == Outcome::Playing && g.model.tick < 60 * 600) {
        while (next < r->commands.size() && r->commands[next].tick == g.model.tick) g.ctl->rules().submit(r->commands[next++]);
        g.ctl->stepOnce();
    }
    REQUIRE(g.model.outcome == Outcome::Win);
    int supplied = 0;
    for (const auto& e : g.events)
        if (e.type == EventType::RefillCommitted) {
            CHECK(e.b <= e.a);
            supplied += e.b;
        }
    CHECK(supplied == static_cast<int>(g.world.supply.size()));  // every pool fruit flew in exactly once
    CHECK(g.count(EventType::OutcomeChanged) >= 1);
}
