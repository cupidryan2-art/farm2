#pragma once
// The collection area as plain data: ringCount x perRing cells, each empty or holding one
// fruit (id, color, readyTick). Ring 0 is the innermost ring (the only collectable one);
// index j follows the travel direction. No geometry here (see RingLayout).
// D39 supply pool: an ordered queue of fruits waiting off screen, beyond the outermost ring.
// Refills take from its head (RefillPlanner); the game is cleared only when the board AND the
// queue are empty.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/common/Types.h"

namespace farm {

struct Fruit {
    BlockId id = kInvalidId;
    ColorId color = kInvalidColor;
    Tick readyTick = 0;  // collectable only when tick >= readyTick (refill animation finished)
    bool valid() const { return id != kInvalidId; }
};

struct CellRef {
    int ring = 0, index = 0;
    bool operator==(const CellRef& o) const { return ring == o.ring && index == o.index; }
};

class BoardModel {
public:
    BoardModel() = default;
    BoardModel(int ringCount, int perRing);

    int ringCount() const { return rings_; }
    int perRing() const { return perRing_; }

    const Fruit& at(int ring, int index) const { return cells_[idx(ring, index)]; }
    const Fruit& at(CellRef c) const { return at(c.ring, c.index); }
    bool occupied(int ring, int index) const { return at(ring, index).valid(); }

    BlockId spawn(int ring, int index, ColorId color, Tick readyTick = 0);  // asserts empty
    Fruit take(int ring, int index);                                      // asserts occupied
    void put(int ring, int index, const Fruit& f);                         // asserts empty
    void setReadyTick(int ring, int index, Tick t);

    int remaining() const;                         // fruits on the board
    int remaining(ColorId color) const;
    int total() const { return remaining() + supplyLeft(); }  // board + supply pool (top bar)
    bool cleared() const { return remaining() == 0 && supplyLeft() == 0; }

    // D39 supply pool
    void setSupply(std::vector<ColorId> queue, int taken = 0);
    const std::vector<ColorId>& supply() const { return supply_; }
    int supplyTaken() const { return supplyTaken_; }
    int supplyLeft() const { return static_cast<int>(supply_.size()) - supplyTaken_; }
    void takeSupply(int n);                        // commitRefill: n fruits left the queue
    std::vector<int> emptyInner() const;           // empty indices of ring 0
    bool innerHasColor(ColorId color) const;       // any fruit of this color on ring 0 (ready or not)
    bool settled(Tick now) const;                  // no fruit is still moving (all ready)

    BlockId nextId() const { return nextId_; }
    void setNextId(BlockId id) { nextId_ = id; }
    uint64_t hash(bool includeIds = true) const;

private:
    size_t idx(int ring, int index) const;
    int rings_ = 0, perRing_ = 0;
    std::vector<Fruit> cells_;
    BlockId nextId_ = 0;
    std::vector<ColorId> supply_;
    int supplyTaken_ = 0;
};

} // namespace farm
