#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <initializer_list>
#include <string>

#include "core/game/RuleEngine.h"
#include "core/game/Snapshot.h"

using namespace farm;

namespace {
const std::string kAssets = FARM2_ASSET_DIR;

// A simple deterministic "player": every 25 ticks it sends a useful waiting car, or dispatches
// the first leavable lot car (preferring colors on the inner ring). Produces a replay.
Replay play(const World& w, int ticks) {
    GameModel m;
    REQUIRE(newGame(w, m));
    RuleEngine e(w, m);
    Replay r{w.level.id, {}};
    for (int t = 0; t < ticks; ++t) {
        if (t % 25 == 0 && m.outcome == Outcome::Playing) {
            Command c{m.tick, CommandType::TapLotCar, kInvalidId};
            const auto useful = e.parkedUseful();
            if (!useful.empty()) {
                c.type = CommandType::TapStallCar;
                c.target = useful.front();
            } else if (m.slots.hasFree()) {
                for (int pass = 0; pass < 2 && c.target == kInvalidId; ++pass)
                    for (const auto& pc : m.lot.cars())
                        if (m.lot.canExit(pc.id) && (pass == 1 || m.board.innerHasColor(pc.color))) {
                            c.target = pc.id;
                            break;
                        }
            }
            if (c.target != kInvalidId) {
                r.commands.push_back(c);
                e.submit(c);
            }
        }
        e.step();
    }
    return r;
}

// C' (D47/D48): on the 2-segments-of-9 L2 the naive player above deadlocks within its first
// few taps, so L2 inputs come from the shipped fast-policy win instead
Replay inputFor(const World& w, int ticks) {
    if (w.level.id != "L2") return play(w, ticks);
    std::ifstream in(std::string(FARM2_TEST_DATA_DIR) + "/L2_fast_win.json");
    REQUIRE(in);
    std::string err;
    auto r = replayFromJson(nlohmann::json::parse(in), &err);
    REQUIRE_MESSAGE(r.has_value(), err);
    return *r;
}

uint64_t runReplay(const World& w, const Replay& r, int ticks, GameModel* out = nullptr) {
    GameModel m;
    REQUIRE(newGame(w, m));
    RuleEngine e(w, m);
    size_t next = 0;
    for (int t = 0; t < ticks; ++t) {
        while (next < r.commands.size() && r.commands[next].tick == m.tick) e.submit(r.commands[next++]);
        e.step();
    }
    if (out) *out = m;
    return stateHash(m);
}
} // namespace

TEST_CASE("Replay: the same input twice gives the same state hash (L1, L2)") {
    // a naive player (useful car first, else the first car that can leave) makes progress on
    // L1 (L2 uses its shipped fast win, see inputFor); on L3 it parks five useless cars and deadlocks before collecting anything (the
    // inner colors are buried 3-4 deep, D28), so L3 is covered by the full-game case below
    for (const char* id : {"L1", "L2"}) {
        std::string err;
        auto w = loadWorld(kAssets, id, &err);
        REQUIRE_MESSAGE(w.has_value(), err);
        const int ticks = 60 * 40;
        const Replay r = inputFor(*w, ticks);
        CHECK(r.commands.size() > 5);
        // through JSON, to check the file format round-trips too
        auto parsed = replayFromJson(replayToJson(r));
        REQUIRE(parsed.has_value());
        GameModel a;
        const uint64_t h1 = runReplay(*w, r, ticks, &a);
        const uint64_t h2 = runReplay(*w, *parsed, ticks);
        CHECK(h1 == h2);
        MESSAGE(std::string(id) << ": " << r.commands.size() << " commands, " << a.board.remaining()
                                << " fruits left after 40 s, hash " << h1);
        CHECK(a.board.total() < w->level.ringCount * w->layout.rings.perRing + static_cast<int>(w->supply.size()));  // the game progressed
    }
}

TEST_CASE("Replay: every shipped solution / fast win played twice wins with the same state hash (L1, L2, L3)") {
    // <id>_solution.json: the solver's solution (found within its node budget, not proven shortest), acting only at rest (D40: it proves the
    // lot can be cleared, so it runs without the clock); <id>_fast_win.json: a fast-policy win
    // within the level's time limit (the GameScene ctests play these)
    // (no L3 solution: the solver does not solve L3 with the pool in the ctest budget; L3's
    // constructive proof is its fast win, RULES.md 4.3 / D48)
    for (const char* file : {"solution", "fast_win"})
    for (const char* id : {"L1", "L2", "L3"}) {
        if (std::string(file) == "solution" && std::string(id) == "L3") continue;
        CAPTURE(file);
        std::string err;
        auto w = loadWorld(kAssets, id, &err);
        REQUIRE_MESSAGE(w.has_value(), err);
        if (std::string(file) == "solution") w->level.timeLimitSeconds = 0;
        std::ifstream in(std::string(FARM2_TEST_DATA_DIR) + "/" + id + "_" + file + ".json");
        REQUIRE(in);
        auto r = replayFromJson(nlohmann::json::parse(in), &err);
        REQUIRE_MESSAGE(r.has_value(), err);
        REQUIRE_FALSE(r->commands.empty());
        const int ticks = static_cast<int>(r->commands.back().tick) + 60 * 90;  // the last car finishes its lap
        GameModel a, b;
        const uint64_t h1 = runReplay(*w, *r, ticks, &a);
        const uint64_t h2 = runReplay(*w, *r, ticks, &b);
        CHECK(h1 == h2);
        CHECK(a.outcome == Outcome::Win);
        CHECK(b.outcome == Outcome::Win);
        MESSAGE(std::string(id) << ": " << r->commands.size() << " commands, win, hash " << h1);
    }
}

TEST_CASE("Snapshot: save mid-game (cars driving, refill in flight), load, continue == never saved") {
    std::string err;
    auto w = loadWorld(kAssets, "L2", &err);
    REQUIRE_MESSAGE(w.has_value(), err);
    const int total = 60 * 45;
    const Replay r = inputFor(*w, total);

    // find a tick where cars are moving AND a refill is still animating
    GameModel m;
    REQUIRE(newGame(*w, m));
    RuleEngine e(*w, m);
    size_t next = 0;
    int saveAt = -1;
    for (int t = 0; t < total; ++t) {
        while (next < r.commands.size() && r.commands[next].tick == m.tick) e.submit(r.commands[next++]);
        e.step();
        int moving = 0;
        for (const auto& v : m.vehicles) moving += v.moving();
        if (moving >= 2 && !m.board.settled(m.tick)) { saveAt = t; break; }
    }
    REQUIRE_MESSAGE(saveAt > 0, "no tick with two moving cars and a refill in flight");
    const nlohmann::json snap = saveSnapshot(m);
    const uint64_t hashAtSave = stateHash(m);

    GameModel loaded;
    REQUIRE_MESSAGE(loadSnapshot(nlohmann::json::parse(snap.dump()), loaded, &err), err);  // through text
    CHECK(stateHash(loaded) == hashAtSave);

    // continue both: the original and the loaded copy, same remaining inputs
    RuleEngine e2(*w, loaded);
    size_t next2 = next;
    for (int t = saveAt + 1; t < total; ++t) {
        while (next < r.commands.size() && r.commands[next].tick == m.tick) e.submit(r.commands[next++]);
        while (next2 < r.commands.size() && r.commands[next2].tick == loaded.tick) e2.submit(r.commands[next2++]);
        e.step();
        e2.step();
    }
    CHECK(stateHash(m) == stateHash(loaded));
    CHECK(stateHash(m) == runReplay(*w, r, total));  // and equal to a run that never saved
    MESSAGE("saved at tick " << saveAt << ", final hash " << stateHash(m));
}
