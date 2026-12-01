// Results statistics (Phase 4.5 step 0): props used and revives are counted by the rules
// (GameModel::stats), so every path counts them — taps, ads, replays and saves alike.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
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
    int propCount(PropType) const override { return 99; }
    bool consumeProp(PropType) override { return true; }
    void requestExtraSlot(std::function<void(bool)> done) override { done(true); }
    void requestRevive(std::function<void(bool)> done) override { done(true); }
    void requestPropAd(PropType, std::function<void(bool)> done) override { done(true); }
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
    // lot cars blocked by another car that is still parked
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
} // namespace

TEST_CASE("Stats: N props and one revive are counted; a rejected prop is not; save/load and replay keep them") {
    Fixture f("L2", 3);  // a 3 s limit: the game times out at tick 180 (D40)
    auto& m = f.model;
    auto& rules = f.ctl->rules();
    CHECK(m.stats.propsUsed == 0);
    CHECK(m.stats.revives == 0);

    // shuffle twice, UFO once: 3 props
    REQUIRE(f.ctl->useProp(PropType::Shuffle));
    f.ctl->stepOnce();
    REQUIRE(f.ctl->useProp(PropType::Shuffle));
    f.ctl->stepOnce();
    const VehicleId lifted = f.blocked().front();
    REQUIRE(f.ctl->useProp(PropType::Ufo, lifted));
    f.ctl->stepOnce();
    CHECK(m.stats.propsUsed == 3);

    // a forged UFO on a car that is no longer in the lot is rejected by the rules: not counted
    rules.submit({m.tick, CommandType::PropUfo, lifted});
    f.ctl->stepOnce();
    CHECK(m.stats.propsUsed == 3);

    // a timeout (D40), revived through the host's ad
    while (m.outcome == Outcome::Playing) f.ctl->stepOnce();
    REQUIRE(m.failCause == FailCause::Timeout);
    CHECK(m.stats.revives == 0);
    f.ctl->requestRevive();
    f.ctl->stepOnce();
    REQUIRE(m.outcome == Outcome::Playing);
    CHECK(m.stats.revives == 1);
    CHECK(m.stats.propsUsed == 3);  // a revive does not reset the prop count

    // one more prop after the revive
    REQUIRE(f.ctl->useProp(PropType::Shuffle));
    f.ctl->stepOnce();
    CHECK(m.stats.propsUsed == 4);
    CHECK(m.stats.revives == 1);

    // save / load: the stats come back and are part of the state hash
    GameModel loaded;
    std::string err;
    REQUIRE_MESSAGE(loadSnapshot(saveSnapshot(m), loaded, &err), err);
    CHECK(loaded.stats.propsUsed == 4);
    CHECK(loaded.stats.revives == 1);
    CHECK(stateHash(loaded) == stateHash(m));
    GameModel changed = m;
    ++changed.stats.propsUsed;
    CHECK(stateHash(changed) != stateHash(m));

    // replaying the recorded commands on a fresh game gives the same stats
    GameModel again;
    REQUIRE(newGame(f.world, again));
    RuleEngine e(f.world, again);
    const auto& cmds = f.ctl->recording().commands;
    size_t next = 0;
    while (again.tick < m.tick) {
        while (next < cmds.size() && cmds[next].tick == again.tick) e.submit(cmds[next++]);
        e.step();
    }
    CHECK(again.stats.propsUsed == 4);  // the forged command was never recorded
    CHECK(again.stats.revives == 1);
}

TEST_CASE("Stats: a snapshot from before the stats (version 2) loads with zero counts") {
    Fixture f("L1");
    auto j = saveSnapshot(f.model);
    j.erase("stats");
    j["version"] = 2;
    GameModel loaded;
    std::string err;
    REQUIRE_MESSAGE(loadSnapshot(j, loaded, &err), err);
    CHECK(loaded.stats.propsUsed == 0);
    CHECK(loaded.stats.revives == 0);
}
