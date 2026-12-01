// D14: a refill only moves fruits inward along their own radial (same index on every ring).
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <initializer_list>
#include <string>

#include "core/board/RefillPlanner.h"
#include "core/common/Rng.h"
#include "core/game/RuleEngine.h"
#include "core/game/Snapshot.h"

using namespace farm;

namespace {
const std::string kAssets = FARM2_ASSET_DIR;
const std::string kData = FARM2_TEST_DATA_DIR;

// Every move stays on its radial (D14), except the D52 fallback: into the inner cell of a radial
// that had no fruit further out, with the supply pool empty, from another radial's outer ring.
void checkRadial(const RefillPlan& plan, const BoardModel* before = nullptr) {
    for (const auto& m : plan.moves) {
        CAPTURE(m.from.ring);
        CAPTURE(m.from.index);
        CAPTURE(m.to.ring);
        CAPTURE(m.to.index);
        CHECK(m.from.ring > m.to.ring);
        if (!m.alongRing) {
            CHECK(m.from.index == m.to.index);
            continue;
        }
        CHECK(m.to.ring == 0);
        CHECK(m.from.index != m.to.index);
        // nothing else in the plan feeds that radial: it had no fruit further out, and no supply fruit
        for (const auto& o : plan.moves)
            if (!o.alongRing) CHECK(o.to.index != m.to.index);
        if (before) {  // the board the plan was made on: the radial is empty and the pool is used up
            CHECK(before->supplyTaken() >= static_cast<int>(before->supply().size()));
            for (int r = 0; r < before->ringCount(); ++r) CHECK_FALSE(before->occupied(r, m.to.index));
        }
    }
}
} // namespace

TEST_CASE("Refill (D14): every move keeps its radial index, on random boards") {
    Rng rng(20261129);
    const RefillTiming timing{18, 6};
    for (int trial = 0; trial < 2000; ++trial) {
        const int R = 2 + static_cast<int>(rng.below(3)), N = 18;
        BoardModel b(R, N);
        for (int r = 0; r < R; ++r)
            for (int j = 0; j < N; ++j)
                if (rng.below(100) < 55) b.spawn(r, j, static_cast<ColorId>(rng.below(5)));
        const RefillPlan plan = planRefill(b, 0, timing);
        checkRadial(plan, &b);
        REQUIRE(commitRefill(b, plan));
        // T4/T5 per radial: an inner cell stays empty only if its whole radial is empty
        for (int j = 0; j < N; ++j)
            for (int r = 0; r < R; ++r) {
                if (b.occupied(r, j)) continue;
                for (int m = r + 1; m < R; ++m) CHECK_FALSE(b.occupied(m, j));
            }
    }
}

TEST_CASE("Refill (D14): played-out L1-L3 fast wins (with the supply pool) only refill along radials, never across the road") {
    for (const char* id : {"L1", "L2", "L3"}) {
        std::string err;
        auto w = loadWorld(kAssets, id, &err);
        REQUIRE_MESSAGE(w.has_value(), err);
        GameModel m;
        REQUIRE(newGame(*w, m, &err));
        std::ifstream in(kData + "/" + id + "_fast_win.json");  // D39: also exercises the supply pool
        auto rep = replayFromJson(nlohmann::json::parse(in));
        REQUIRE(rep.has_value());
        RuleEngine e(*w, m);
        size_t next = 0;
        int moves = 0;
        float longest = 0.f;
        for (int t = 0; t < 60 * 60 * 5 && m.outcome == Outcome::Playing; ++t) {
            while (next < rep->commands.size() && rep->commands[next].tick <= m.tick) e.submit(rep->commands[next++]);
            e.step();
            for (const RefillPlan& p : e.drainRefills()) {
                checkRadial(p);
                for (const auto& mv : p.moves) {
                    ++moves;
                    if (mv.fromSupply || mv.alongRing) continue;  // D39 / D52: checked by checkRadial (off screen / along the ring)
                    const RingCell& a = w->rings.cell(mv.from.ring, mv.from.index);
                    const RingCell& b = w->rings.cell(mv.to.ring, mv.to.index);
                    longest = std::max(longest, distance(a.center, b.center));
                    // a radial move is a straight line away from the loop: same angle, so the
                    // path never crosses the road or the island
                    CHECK(std::abs(a.angleDeg - b.angleDeg) < 0.01f);
                }
            }
        }
        MESSAGE(std::string(id) << ": " << moves << " refill moves, longest " << longest << " px");
        CHECK(moves > 0);
    }
}
