// D39 supply pool: fruits waiting off screen, taken by the refill transaction (plan / commit),
// inner rings first in travel order; the game is cleared only when the board AND the pool are
// empty; the queue order comes from the level seed and the urgentPos knob.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "core/board/RefillPlanner.h"
#include "core/game/RuleEngine.h"
#include "core/game/Snapshot.h"
#include "core/parking/ParkingGenerator.h"

using namespace farm;

namespace {
const std::string kAssets = FARM2_ASSET_DIR;
const RefillTiming kTiming{18, 6, 30};

BoardModel fullBoard(int R, int N, std::vector<ColorId> supply) {
    BoardModel b(R, N);
    for (int r = 0; r < R; ++r)
        for (int j = 0; j < N; ++j) b.spawn(r, j, static_cast<ColorId>((r + j) % 3));
    b.setSupply(std::move(supply));
    return b;
}
} // namespace

TEST_CASE("Supply (D39): plan is pure; commit fills the holes inner first in travel order from the head of the queue") {
    BoardModel b = fullBoard(3, 6, {4, 5, 6, 4, 5, 6, 4});
    // ring 0 loses cells 1 and 4 (collected), and radial 2 loses everything
    b.take(0, 1);
    b.take(0, 4);
    for (int r = 0; r < 3; ++r) b.take(r, 2);
    const BoardModel before = b;
    const RefillPlan plan = planRefill(b, 100, kTiming);
    CHECK(b.hash() == before.hash());  // pure: the board and its pool are untouched
    CHECK(b.supplyTaken() == 0);
    // inward moves first: radials 1 and 4 shift in by one (2 moves each); then 5 supply fruits:
    // ring 0 cell 2, ring 1 cell 2, ring 2 cells 1, 2, 4 (inner rings first, travel order)
    std::vector<CellRef> supplied;
    for (const auto& m : plan.moves)
        if (m.fromSupply) {
            supplied.push_back(m.to);
            CHECK(m.from.ring == 3);
            CHECK(m.from.index == m.to.index);
            CHECK(m.readyTick == m.startTick + kTiming.supplyMoveTicks);
            // it starts after every inward move on its radial
            for (const auto& o : plan.moves)
                if (!o.fromSupply && o.to.index == m.to.index) CHECK(m.startTick > o.startTick);
        }
    REQUIRE(supplied.size() == 5);
    CHECK(supplied[0] == CellRef{0, 2});
    CHECK(supplied[1] == CellRef{1, 2});
    CHECK(supplied[2] == CellRef{2, 1});
    CHECK(supplied[3] == CellRef{2, 2});
    CHECK(supplied[4] == CellRef{2, 4});
    const BlockId firstId = b.nextId();
    REQUIRE(commitRefill(b, plan));
    CHECK(b.remaining() == 18);  // every hole filled
    CHECK(b.supplyTaken() == 5);
    CHECK(b.supplyLeft() == 2);
    CHECK(b.at(0, 2).color == 4);  // queue order
    CHECK(b.at(1, 2).color == 5);
    CHECK(b.at(2, 1).color == 6);
    CHECK(b.at(2, 2).color == 4);
    CHECK(b.at(2, 4).color == 5);
    CHECK(b.at(0, 2).id == firstId);  // fresh ids in plan order
    CHECK(b.at(0, 2).readyTick > 100);  // not collectable before it has landed
}

TEST_CASE("Supply (D39): an invalid plan changes nothing, the pool included; the pool runs out") {
    BoardModel b = fullBoard(2, 4, {7, 8});
    b.take(0, 0);
    b.take(0, 1);
    b.take(0, 3);
    RefillPlan plan = planRefill(b, 0, kTiming);
    // 3 inward moves, then only 2 fruits left in the pool for the 3 outer holes
    REQUIRE(std::count_if(plan.moves.begin(), plan.moves.end(), [](const RefillMove& m) { return m.fromSupply; }) == 2);
    RefillPlan forged = plan;
    for (auto& m : forged.moves)
        if (m.fromSupply) { m.color = 9; break; }  // out of queue order
    const uint64_t h = b.hash();
    std::string why;
    CHECK_FALSE(commitRefill(b, forged, &why));
    CHECK(why.find("queue") != std::string::npos);
    CHECK(b.hash() == h);
    CHECK(b.supplyTaken() == 0);
    REQUIRE(commitRefill(b, plan));
    CHECK(b.supplyLeft() == 0);
    CHECK(b.remaining() == 7);  // one outer cell stays empty: the pool is exhausted
    CHECK_FALSE(b.occupied(1, 3));
    CHECK(planRefill(b, 0, kTiming).empty());
}

TEST_CASE("Supply (D39): the game is won only when the board AND the pool are empty") {
    std::string err;
    auto w = loadWorld(kAssets, "L1", &err);
    REQUIRE_MESSAGE(w.has_value(), err);
    REQUIRE_FALSE(w->supply.empty());
    GameModel m;
    REQUIRE(newGame(*w, m, &err));
    CHECK(m.board.supplyLeft() == static_cast<int>(w->supply.size()));
    CHECK(m.board.total() == m.board.remaining() + static_cast<int>(w->supply.size()));
    RuleEngine e(*w, m);
    m.board = BoardModel(w->level.ringCount, w->rings.perRing());  // everything on the board collected
    m.board.setSupply(w->supply, static_cast<int>(w->supply.size()) - 1);  // one fruit still off screen
    e.step();
    CHECK(m.outcome == Outcome::Playing);
    m.board.setSupply(w->supply, static_cast<int>(w->supply.size()));
    e.step();
    CHECK(m.outcome == Outcome::Win);
}

TEST_CASE("Supply (D39): every level's cars carry exactly the board plus the pool, per color (capacities 4/6/8)") {
    for (const char* id : {"L1", "L2", "L3"}) {
        CAPTURE(id);
        std::string err;
        auto w = loadWorld(kAssets, id, &err);
        REQUIRE_MESSAGE(w.has_value(), err);
        GameModel m;
        REQUIRE(newGame(*w, m, &err));
        std::map<ColorId, int> fruits, cap;
        for (int r = 0; r < m.board.ringCount(); ++r)
            for (int j = 0; j < m.board.perRing(); ++j) ++fruits[m.board.at(r, j).color];
        for (ColorId c : w->supply) ++fruits[c];
        for (const auto& v : m.vehicles) {
            cap[v.color] += v.capacity;
            CHECK((v.capacity == 4 || v.capacity == 6 || v.capacity == 8));
        }
        CHECK(fruits == cap);
        MESSAGE(std::string(id) << ": " << m.board.remaining() << " on the board + " << w->supply.size() << " in the pool, "
                   << m.vehicles.size() << " cars");
    }
}

TEST_CASE("Supply (D39): the queue keeps the color counts; urgentPos moves the deepest-buried color's block") {
    std::string err;
    auto w = loadWorld(kAssets, "L2", &err);
    REQUIRE_MESSAGE(w.has_value(), err);
    const size_t nColors = w->colors.keys.size();
    std::map<ColorId, int> want;
    for (const auto& [c, k] : w->level.supply) want[c] += k;
    REQUIRE(w->supplyUrgent != kInvalidColor);
    // the urgent color: its most accessible lot car is the deepest of all supplied colors
    std::map<ColorId, int> minDepth;
    for (const auto& [id, d] : blockerDepths(w->lot.lot)) {
        const ColorId c = w->lot.lot.find(id)->color;
        minDepth[c] = minDepth.count(c) ? std::min(minDepth[c], d) : d;
    }
    for (const auto& [c, k] : want) CHECK(minDepth[c] <= minDepth[w->supplyUrgent]);

    auto blockStart = [&](float pos) {
        LevelConfig L = w->level;
        L.urgentPos = pos;
        ColorId urgent = kInvalidColor;
        const auto q = buildSupply(L, w->lot.lot, nColors, &urgent);
        CHECK(urgent == w->supplyUrgent);
        std::map<ColorId, int> got;
        for (ColorId c : q) ++got[c];
        CHECK(got == want);
        CHECK(q == buildSupply(L, w->lot.lot, nColors));  // deterministic
        // the urgent color is one contiguous block
        const auto first = std::find(q.begin(), q.end(), urgent);
        const auto last = std::find(q.rbegin(), q.rend(), urgent).base();
        CHECK(std::all_of(first, last, [&](ColorId c) { return c == urgent; }));
        return static_cast<int>(first - q.begin());
    };
    const int n = static_cast<int>(w->supply.size()), u = want[w->supplyUrgent];
    CHECK(blockStart(0.f) == 0);              // at the head of the queue
    CHECK(blockStart(1.f) == n - u);          // at its tail
    const int mid = blockStart(0.5f);
    CHECK(mid > 0);
    CHECK(mid < n - u);
}

TEST_CASE("Supply (D39): snapshot and state hash include the pool") {
    std::string err;
    auto w = loadWorld(kAssets, "L1", &err);
    REQUIRE_MESSAGE(w.has_value(), err);
    GameModel m;
    REQUIRE(newGame(*w, m, &err));
    m.board.setSupply(w->supply, 5);
    GameModel loaded;
    REQUIRE_MESSAGE(loadSnapshot(saveSnapshot(m), loaded, &err), err);
    CHECK(loaded.board.supplyTaken() == 5);
    CHECK(loaded.board.supply() == w->supply);
    CHECK(stateHash(loaded) == stateHash(m));
    GameModel other = m;
    other.board.setSupply(w->supply, 6);
    CHECK(stateHash(other) != stateHash(m));
}

TEST_CASE("Supply (D39): an empty pool is exactly the task's rule (outer rings only, no fruit from off screen)") {
    // Task text: holes are filled from the adjacent outer ring, then the next outer ring, "until the
    // inner ring is full or there are no fruits left". With no supply pool (level JSON without
    // "supply", or an empty one) only the rings on screen feed the refill: first along each radial,
    // and (D52) an exhausted radial's inner cell from the nearest other radial's outer ring.
    BoardModel b = fullBoard(3, 6, {});
    b.take(0, 1);                                  // collected from the inner ring
    for (int r = 0; r < 3; ++r) b.take(r, 2);      // radial 2 is exhausted
    const RefillPlan plan = planRefill(b, 0, kTiming);
    CHECK(std::none_of(plan.moves.begin(), plan.moves.end(), [](const RefillMove& m) { return m.fromSupply; }));  // nothing from off screen
    REQUIRE(commitRefill(b, plan));
    CHECK(b.at(0, 1).valid());                     // refilled from further out on its radial
    CHECK(b.at(0, 2).valid());                     // D52: the exhausted radial's inner cell, from a neighbour
    for (int j = 0; j < 6; ++j) CHECK(b.at(0, j).valid());  // "until the inner ring is full"
    // cleared = the board alone is empty
    for (int r = 0; r < 3; ++r)
        for (int j = 0; j < 6; ++j)
            if (b.at(r, j).valid()) b.take(r, j);
    CHECK(b.cleared());

    // a real level with its pool set to 0: no queue, and its cars carry exactly the board's fruits.
    // L1 (18 per color) works as is; L2 / L3 color counts were designed together with their pool
    // (L2 has 9 purple on the board: no set of 4 / 6 / 8 cars carries 9, so it needs its pool).
    std::string err;
    auto w = loadWorld(kAssets, "L1", &err);
    REQUIRE_MESSAGE(w.has_value(), err);
    w->level.supply.clear();
    rebuildSupply(*w);
    CHECK(w->supply.empty());
    const auto counts = w->level.fruitCountByColor(w->colors.keys.size());
    int fruits = 0, capacity = 0;
    for (int n : counts) fruits += n;
    CHECK(fruits == w->level.ringCount * w->layout.rings.perRing);  // 54 on the board, nothing off screen
    for (const auto& c : carsForLevel(w->level, w->colors.keys.size())) capacity += carSpec(c.size).capacity;
    CHECK(capacity == fruits);
    GameModel m;
    REQUIRE(newGame(*w, m, &err));
    CHECK(m.board.supplyLeft() == 0);
    CHECK(m.board.total() == fruits);
}
