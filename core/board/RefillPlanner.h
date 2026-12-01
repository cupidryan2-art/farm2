#pragma once
// Refill as a TRANSACTION (FARM2_PLAN.md 1.2, RULES.md):
//   planRefill()  pure function: simulates the cascade on a virtual occupancy table and returns
//                 a RefillPlan. It does not touch the board.
//   commitRefill() validates the whole plan first, then applies it to a copy and swaps it in:
//                 either every move lands or nothing changes.
//
// Mapping (RULES.md, DECISIONS.md D14): inner rings first. For each empty cell (k, j), take the
// nearest fruit further out on the SAME radial index j (ring k+1, else k+2, ...). Fruits never
// change radial: a cell stays empty only when its whole radial is empty. A cell vacated by a
// move becomes an empty cell of its own ring and is filled when that ring is processed.
//
// Playback order follows dependencies: a move into a cell that another move vacates may only
// start after that move started (the target is emptied first). order = dependency depth;
// startTick = planTick + order * waveGapTicks; readyTick = startTick + moveTicks.
//
// D39 supply pool (the "further ring" beyond the outermost one, task: "外圈取尽则继续由更外
// 一圈补"): after the inward moves, the cells that are still empty are filled from the head of
// the board's supply queue, inner rings first, in travel order, until the queue is empty. A
// supply fruit flies in along its radial from off screen (from.ring = ringCount); it starts
// after every move on that radial has started (and after the supply fruits bound further in),
// and becomes collectable after supplyMoveTicks. Same plan / commit transaction.
//
// D52 fallback ("until the inner ring is full or there are no fruits left"): when a radial is
// exhausted (no fruit left further out on it) AND the supply pool is empty, its empty inner cell is
// filled from the nearest fruit on another radial (smallest radial distance; on that radial the
// outermost fruit, so no gap opens in front of another fruit; a fruit this plan already moves is
// never taken). The fruit travels along the ring arc, then
// inward (alongRing); it starts after every other move of the plan and becomes collectable after
// moveTicks + ringStepTicks * radial distance. In every other case refills stay on their radial.
#include <string>
#include <vector>

#include "core/board/BoardModel.h"

namespace farm {

struct RefillTiming {
    int moveTicks = 18;     // one fruit's move (+ shrink) animation
    int waveGapTicks = 6;   // delay between a move and the moves that depend on it
    int supplyMoveTicks = 30;  // D39: a supply fruit's flight from off screen to its cell
    int ringStepTicks = 4;     // D52: per radial step of a fallback move along the ring
};

struct RefillMove {
    BlockId fruit = kInvalidId;
    CellRef from, to;
    int dependsOn = -1;   // index of the move that vacates `to` (-1: target was already empty)
    int order = 0;        // dependency depth
    Tick startTick = 0, readyTick = 0;
    bool fromSupply = false;            // D39: a new fruit from the supply pool (from.ring = ringCount)
    ColorId color = kInvalidColor;      // its color (fromSupply only)
    bool alongRing = false;             // D52: fallback move to another radial (exhausted radial, empty pool)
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
