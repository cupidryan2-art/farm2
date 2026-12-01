#include "core/board/RefillPlanner.h"

#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "core/common/Assert.h"

namespace farm {

Tick RefillPlan::finishTick() const {
    Tick t = planTick;
    for (const auto& m : moves) t = std::max(t, m.readyTick);
    return t;
}

RefillPlan planRefill(const BoardModel& board, Tick now, const RefillTiming& timing) {
    const int R = board.ringCount(), N = board.perRing();
    // virtual occupancy: fruit id per cell, and which plan move vacated a cell
    std::vector<BlockId> occ(static_cast<size_t>(R * N), kInvalidId);
    std::vector<int> vacatedBy(static_cast<size_t>(R * N), -1);
    auto at = [&](int r, int j) -> BlockId& { return occ[static_cast<size_t>(r * N + j)]; };
    for (int r = 0; r < R; ++r)
        for (int j = 0; j < N; ++j) at(r, j) = board.at(r, j).id;

    RefillPlan plan;
    plan.planTick = now;
    for (int k = 0; k + 1 < R; ++k) {
        for (int j = 0; j < N; ++j) {
            if (at(k, j) != kInvalidId) continue;
            // D14: the source is the nearest fruit further out on the SAME radial (index j);
            // fruits never change radial, so a move is a straight line away from the road.
            int srcRing = -1;
            for (int m = k + 1; m < R && srcRing < 0; ++m)
                if (at(m, j) != kInvalidId) srcRing = m;
            if (srcRing < 0) continue;  // this radial is exhausted: the cell stays empty
            const int srcIdx = j;
            RefillMove mv;
            mv.fruit = at(srcRing, srcIdx);
            mv.from = {srcRing, srcIdx};
            mv.to = {k, j};
            mv.dependsOn = vacatedBy[static_cast<size_t>(k * N + j)];
            mv.order = mv.dependsOn >= 0 ? plan.moves[static_cast<size_t>(mv.dependsOn)].order + 1 : 0;
            mv.startTick = now + static_cast<Tick>(mv.order) * timing.waveGapTicks;
            mv.readyTick = mv.startTick + timing.moveTicks;
            at(k, j) = mv.fruit;
            at(srcRing, srcIdx) = kInvalidId;
            vacatedBy[static_cast<size_t>(srcRing * N + srcIdx)] = static_cast<int>(plan.moves.size());
            plan.moves.push_back(mv);
        }
    }
    // D39: what is still empty is filled from the supply pool, inner rings first, travel order
    std::vector<int> radialOrder(static_cast<size_t>(N), -1);  // latest playback order on each radial
    for (const auto& m : plan.moves) {
        int& o = radialOrder[static_cast<size_t>(m.to.index)];
        o = std::max(o, m.order);
    }
    int next = board.supplyTaken();
    BlockId id = board.nextId();
    const auto& queue = board.supply();
    for (int k = 0; k < R && next < static_cast<int>(queue.size()); ++k) {
        for (int j = 0; j < N && next < static_cast<int>(queue.size()); ++j) {
            if (at(k, j) != kInvalidId) continue;
            RefillMove mv;
            mv.fromSupply = true;
            mv.color = queue[static_cast<size_t>(next++)];
            mv.fruit = id++;
            mv.from = {R, j};
            mv.to = {k, j};
            mv.dependsOn = vacatedBy[static_cast<size_t>(k * N + j)];
            int& o = radialOrder[static_cast<size_t>(j)];
            mv.order = o + 1;  // after everything already moving on this radial
            o = mv.order;
            mv.startTick = now + static_cast<Tick>(mv.order) * timing.waveGapTicks;
            mv.readyTick = mv.startTick + timing.supplyMoveTicks;
            at(k, j) = mv.fruit;
            plan.moves.push_back(mv);
        }
    }
    // D52 fallback: radial exhausted and supply pool empty -> nearest fruit on another radial
    if (next >= static_cast<int>(queue.size())) {
        std::vector<char> planned(static_cast<size_t>(R * N), 0);  // cells whose fruit this plan already moves
        for (const auto& m : plan.moves) planned[static_cast<size_t>(m.to.ring * N + m.to.index)] = 1;
        int base = -1;
        for (const auto& m : plan.moves) base = std::max(base, m.order);
        for (int j = 0; j < N; ++j) {
            if (at(0, j) != kInvalidId) continue;
            bool exhausted = true;
            for (int r = 1; r < R && exhausted; ++r) exhausted = at(r, j) == kInvalidId;
            if (!exhausted) continue;
            int bestR = -1, bestJ = -1;
            for (int dist = 1; dist < N && bestR < 0; ++dist)
                for (const int jj : {j - dist, j + dist}) {
                    if (jj < 0 || jj >= N || bestR >= 0) continue;
                    int outer = -1;  // only that radial's outermost fruit: no gap opens in front of another
                    for (int r = R - 1; r >= 1 && outer < 0; --r)
                        if (at(r, jj) != kInvalidId) outer = r;
                    if (outer >= 1 && !planned[static_cast<size_t>(outer * N + jj)]) {  // already moving: not this radial
                        bestR = outer;
                        bestJ = jj;
                    }
                }
            if (bestR < 0) break;  // no fruit left in the outer rings: the inner cell stays empty
            RefillMove mv;
            mv.alongRing = true;
            mv.fruit = at(bestR, bestJ);
            mv.from = {bestR, bestJ};
            mv.to = {0, j};
            mv.order = base + 1;
            mv.startTick = now + static_cast<Tick>(mv.order) * timing.waveGapTicks;
            mv.readyTick = mv.startTick + timing.moveTicks + timing.ringStepTicks * std::abs(bestJ - j);
            at(0, j) = mv.fruit;
            at(bestR, bestJ) = kInvalidId;
            planned[static_cast<size_t>(j)] = 1;
            plan.moves.push_back(mv);
        }
    }
    return plan;
}

bool validateRefill(const BoardModel& board, const RefillPlan& plan, std::string* why) {
    auto fail = [&](const std::string& m) {
        if (why) *why = m;
        return false;
    };
    const int R = board.ringCount(), N = board.perRing();
    std::vector<BlockId> occ(static_cast<size_t>(R * N), kInvalidId);
    for (int r = 0; r < R; ++r)
        for (int j = 0; j < N; ++j) occ[static_cast<size_t>(r * N + j)] = board.at(r, j).id;
    std::vector<BlockId> movedFruits;
    int supplyUsed = 0;
    for (size_t i = 0; i < plan.moves.size(); ++i) {
        const RefillMove& m = plan.moves[i];
        if (m.fromSupply) {  // D39: the next fruit of the pool, a fresh id, into an empty cell
            if (m.from.ring != R || m.from.index != m.to.index || m.to.ring < 0 || m.to.ring >= R || m.to.index < 0 ||
                m.to.index >= N)
                return fail("supply move out of range");
            const int q = board.supplyTaken() + supplyUsed;
            if (q >= static_cast<int>(board.supply().size())) return fail("supply pool exhausted");
            if (board.supply()[static_cast<size_t>(q)] != m.color) return fail("supply fruit out of queue order");
            if (m.fruit != board.nextId() + supplyUsed) return fail("supply fruit id out of order");
            auto& dst = occ[static_cast<size_t>(m.to.ring * N + m.to.index)];
            if (dst != kInvalidId) return fail("supply target cell not empty");
            if (m.dependsOn >= 0) {
                if (m.dependsOn >= static_cast<int>(i)) return fail("dependency on a later move");
                const RefillMove& d = plan.moves[static_cast<size_t>(m.dependsOn)];
                if (!(d.from == m.to) || m.startTick < d.startTick) return fail("supply move starts before its target is vacated");
            }
            if (m.readyTick < m.startTick) return fail("readyTick before startTick");
            dst = m.fruit;
            ++supplyUsed;
            continue;
        }
        if (m.from.ring < 0 || m.from.ring >= R || m.to.ring < 0 || m.to.ring >= R || m.from.index < 0 ||
            m.from.index >= N || m.to.index < 0 || m.to.index >= N)
            return fail("move out of range");
        if (m.to.ring >= m.from.ring) return fail("refill must move inward");
        if (m.alongRing) {  // D52: only into the inner ring of an exhausted radial, with the pool empty
            if (m.to.ring != 0 || m.to.index == m.from.index) return fail("fallback move must change radial into the inner ring");
            if (board.supplyTaken() + supplyUsed < static_cast<int>(board.supply().size()))
                return fail("fallback move while the supply pool still has fruits");
            for (int r = 1; r < R; ++r)
                if (occ[static_cast<size_t>(r * N + m.to.index)] != kInvalidId) return fail("fallback move into a radial that is not exhausted");
        } else if (m.to.index != m.from.index) {
            return fail("refill must stay on its radial (D14)");
        }
        if (std::find(movedFruits.begin(), movedFruits.end(), m.fruit) != movedFruits.end())
            return fail("fruit moved twice");
        auto& src = occ[static_cast<size_t>(m.from.ring * N + m.from.index)];
        auto& dst = occ[static_cast<size_t>(m.to.ring * N + m.to.index)];
        if (src != m.fruit) return fail("source cell does not hold the planned fruit");
        if (dst != kInvalidId) return fail("target cell not empty");
        if (m.dependsOn >= 0) {  // dependency must be an earlier move that vacated this target
            if (m.dependsOn >= static_cast<int>(i)) return fail("dependency on a later move");
            const RefillMove& d = plan.moves[static_cast<size_t>(m.dependsOn)];
            if (!(d.from == m.to)) return fail("dependency does not vacate the target");
            if (m.startTick < d.startTick) return fail("move starts before its target is vacated");
        }
        if (m.readyTick < m.startTick) return fail("readyTick before startTick");
        dst = src;
        src = kInvalidId;
        movedFruits.push_back(m.fruit);
    }
    return true;
}

bool commitRefill(BoardModel& board, const RefillPlan& plan, std::string* why) {
    if (!validateRefill(board, plan, why)) return false;
    BoardModel next = board;  // apply to a copy: no partial state is ever visible
    std::vector<Fruit> lifted;
    int supplied = 0;
    for (const auto& m : plan.moves) {
        if (m.fromSupply) {
            const BlockId id = next.spawn(m.to.ring, m.to.index, m.color, m.readyTick);
            FARM_ASSERT(id == m.fruit, "commitRefill: supply id diverged");
            ++supplied;
            continue;
        }
        Fruit f = next.take(m.from.ring, m.from.index);
        FARM_ASSERT(f.id == m.fruit, "commitRefill: validated plan diverged");
        f.readyTick = m.readyTick;
        next.put(m.to.ring, m.to.index, f);
    }
    next.takeSupply(supplied);
    board = std::move(next);
    return true;
}

} // namespace farm
