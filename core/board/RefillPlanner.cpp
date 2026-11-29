#include "core/board/RefillPlanner.h"

#include <algorithm>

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
    for (size_t i = 0; i < plan.moves.size(); ++i) {
        const RefillMove& m = plan.moves[i];
        if (m.from.ring < 0 || m.from.ring >= R || m.to.ring < 0 || m.to.ring >= R || m.from.index < 0 ||
            m.from.index >= N || m.to.index < 0 || m.to.index >= N)
            return fail("move out of range");
        if (m.to.ring >= m.from.ring) return fail("refill must move inward");
        if (m.to.index != m.from.index) return fail("refill must stay on its radial (D14)");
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
    for (const auto& m : plan.moves) {
        Fruit f = next.take(m.from.ring, m.from.index);
        FARM_ASSERT(f.id == m.fruit, "commitRefill: validated plan diverged");
        f.readyTick = m.readyTick;
        next.put(m.to.ring, m.to.index, f);
    }
    board = std::move(next);
    return true;
}

} // namespace farm
