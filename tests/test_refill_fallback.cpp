// D52 refill fallback (revises D14): when a radial is exhausted (no fruit further out) and the
// supply pool is empty, its empty inner cell is filled from the nearest fruit on another radial
// (the outermost one there), moving along the ring; otherwise refills stay on their radial. Same
// plan / commit transaction and readyTick rule as every refill.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "core/board/RefillPlanner.h"

using namespace farm;

namespace {
const RefillTiming kTiming{18, 6, 30, 4};

BoardModel fullBoard(int R, int N) {
    BoardModel b(R, N);
    for (int r = 0; r < R; ++r)
        for (int j = 0; j < N; ++j) b.spawn(r, j, static_cast<ColorId>((r + j) % 3));
    return b;
}

std::vector<RefillMove> fallbacks(const RefillPlan& p) {
    std::vector<RefillMove> out;
    for (const auto& m : p.moves)
        if (m.alongRing) out.push_back(m);
    return out;
}
} // namespace

TEST_CASE("Refill fallback (D52): an exhausted radial with an empty pool is filled from the nearest radial, along the ring") {
    BoardModel b = fullBoard(3, 6);
    for (int r = 0; r < 3; ++r) b.take(r, 2);  // radial 2 exhausted; the pool is empty
    const BlockId donor = b.at(2, 1).id;       // nearest radial (1, before 3), its outermost fruit
    const auto before = b.hash();
    const RefillPlan plan = planRefill(b, 100, kTiming);
    CHECK(b.hash() == before);  // planning is pure
    const auto fb = fallbacks(plan);
    REQUIRE(fb.size() == 1);
    CHECK(fb[0].fruit == donor);
    CHECK(fb[0].from == CellRef{2, 1});
    CHECK(fb[0].to == CellRef{0, 2});
    CHECK(fb[0].readyTick == fb[0].startTick + kTiming.moveTicks + kTiming.ringStepTicks * 1);
    REQUIRE(commitRefill(b, plan));
    CHECK(b.at(0, 2).id == donor);
    CHECK(b.at(0, 2).readyTick == fb[0].readyTick);  // not collectable before its move has finished
    CHECK_FALSE(b.occupied(2, 1));                  // the donor radial keeps its fruits contiguous from the inside
    CHECK(b.occupied(1, 1));
    for (int j = 0; j < 6; ++j) CHECK(b.occupied(0, j));  // "until the inner ring is full"
}

TEST_CASE("Refill fallback (D52): only when the radial is exhausted AND the pool is empty") {
    // pool not empty: the hole is filled from the pool, along its radial, as before
    BoardModel withPool = fullBoard(3, 6);
    for (int r = 0; r < 3; ++r) withPool.take(r, 2);
    withPool.setSupply({1});
    const RefillPlan p1 = planRefill(withPool, 0, kTiming);
    CHECK(fallbacks(p1).empty());
    CHECK(std::any_of(p1.moves.begin(), p1.moves.end(), [](const RefillMove& m) { return m.fromSupply && m.to == CellRef{0, 2}; }));

    // the radial still has a fruit further out: an ordinary radial move
    BoardModel notExhausted = fullBoard(3, 6);
    notExhausted.take(0, 2);
    notExhausted.take(1, 2);
    const RefillPlan p2 = planRefill(notExhausted, 0, kTiming);
    CHECK(fallbacks(p2).empty());
    REQUIRE(p2.moves.size() == 1);
    CHECK(p2.moves[0].from == CellRef{2, 2});

    // nothing left in any outer ring: the inner cell stays empty ("or there are no fruits left")
    BoardModel bare(3, 6);
    bare.spawn(0, 0, 1);
    CHECK(planRefill(bare, 0, kTiming).moves.empty());
}

TEST_CASE("Refill fallback (D52): an invalid fallback plan changes nothing (the transaction does not land half)") {
    BoardModel b = fullBoard(3, 6);
    b.take(0, 4);                                // radial 4 still has fruits further out
    for (int r = 0; r < 3; ++r) b.take(r, 2);    // radial 2 exhausted
    RefillPlan plan = planRefill(b, 0, kTiming); // valid: a radial move on 4, a fallback into (0, 2)
    REQUIRE(fallbacks(plan).size() == 1);
    const auto before = b.hash();

    RefillPlan intoNotExhausted = plan;          // aim the fallback at radial 4, which is not exhausted
    for (auto& m : intoNotExhausted.moves)
        if (m.alongRing) m.to = {0, 4};
    std::string why;
    CHECK_FALSE(commitRefill(b, intoNotExhausted, &why));
    CHECK(why.find("not exhausted") != std::string::npos);
    CHECK(b.hash() == before);                   // the valid radial move before it did not land either

    BoardModel withPool = b;
    withPool.setSupply({2});                      // same plan, but the pool still has a fruit
    const auto poolHash = withPool.hash();
    CHECK_FALSE(commitRefill(withPool, plan, &why));
    CHECK(why.find("supply") != std::string::npos);
    CHECK(withPool.hash() == poolHash);

    CHECK(commitRefill(b, plan));                 // the untouched plan is valid
}

TEST_CASE("Refill fallback (D52): playback follows dependencies - fallback moves start after every other move") {
    BoardModel b(3, 8);
    for (int r = 0; r < 3; ++r)
        for (int j = 0; j < 8; ++j) b.spawn(r, j, 0);
    b.take(0, 5);
    b.take(1, 5);                                 // radial 5: a two-step cascade (ring 2 -> 1 -> 0)
    for (int r = 0; r < 3; ++r) b.take(r, 1);     // radial 1 exhausted
    for (int r = 0; r < 3; ++r) b.take(r, 7);     // radial 7 exhausted too
    const RefillPlan plan = planRefill(b, 0, kTiming);
    const auto fb = fallbacks(plan);
    REQUIRE(fb.size() == 2);
    int maxOrder = -1;
    Tick lastStart = 0;
    for (const auto& m : plan.moves)
        if (!m.alongRing) {
            maxOrder = std::max(maxOrder, m.order);
            lastStart = std::max(lastStart, m.startTick);
        }
    for (const auto& m : fb) {
        CHECK(m.order == maxOrder + 1);
        CHECK(m.startTick > lastStart);
        // never a fruit this plan already moves: the cells radial 5 receives are not donors
        CHECK(m.from.index != 5);
    }
    CHECK(fb[0].from == CellRef{2, 0});  // radial 1's nearest neighbour (0 before 2), outermost fruit
    CHECK(fb[1].from == CellRef{2, 6});  // radial 7's nearest neighbour
    REQUIRE(commitRefill(b, plan));
    for (int j = 0; j < 8; ++j) CHECK(b.occupied(0, j));
}
