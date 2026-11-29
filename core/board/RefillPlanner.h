#pragma once
// Refill as a TRANSACTION (FARM2_PLAN.md 1.2, RULES.md):
//   planRefill()  pure function: simulates the cascade on a virtual occupancy table and returns
//                 a RefillPlan. It does not touch the board.
//   commitRefill() validates the whole plan first, then applies it to a copy and swaps it in:
//                 either every move lands or nothing changes.
//
// Mapping (RULES.md): inner rings first. For each empty cell of ring k, take the fruit on the
// same radial index of the next outer ring; if that cell is empty, the nearest index (by angle)
// on that ring; if the ring is exhausted, continue on the next ring further out. A cell vacated
// by a move becomes an empty cell of its own ring and is filled when that ring is processed.
//
// Playback order follows dependencies: a move into a cell that another move vacates may only
// start after that move started (the target is emptied first). order = dependency depth;
// startTick = planTick + order * waveGapTicks; readyTick = startTick + moveTicks.
#include <string>
#include <vector>

#include "core/board/BoardModel.h"

namespace farm {

struct RefillTiming {
    int moveTicks = 18;     // one fruit's move (+ shrink) animation
    int waveGapTicks = 6;   // delay between a move and the moves that depend on it
};

struct RefillMove {
    BlockId fruit = kInvalidId;
    CellRef from, to;
    int dependsOn = -1;   // index of the move that vacates `to` (-1: target was already empty)
    int order = 0;        // dependency depth
    Tick startTick = 0, readyTick = 0;
};

struct RefillPlan {
    Tick planTick = 0;
    std::vector<RefillMove> moves;
    bool empty() const { return moves.empty(); }
    Tick finishTick() const;  // when the last moved fruit becomes collectable
};

RefillPlan planRefill(const BoardModel& board, Tick now, const RefillTiming& timing);
// Checks that the plan is applicable to `board` as a whole (sources hold the named fruits,
// every target is empty when its move lands, no fruit or cell used twice, playback order
// respects dependencies).
bool validateRefill(const BoardModel& board, const RefillPlan& plan, std::string* why = nullptr);
// Atomic: validates, applies to a copy, swaps. Returns false (board untouched) if invalid.
bool commitRefill(BoardModel& board, const RefillPlan& plan, std::string* why = nullptr);

} // namespace farm
