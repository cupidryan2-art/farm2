#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "core/board/BoardModel.h"

#include "core/common/Assert.h"
#include "core/common/Hash.h"

namespace farm {

BoardModel::BoardModel(int ringCount, int perRing)
    : rings_(ringCount), perRing_(perRing), cells_(static_cast<size_t>(ringCount * perRing)) {
    FARM_ASSERT(ringCount > 0 && perRing > 0, "BoardModel: empty board");
}

size_t BoardModel::idx(int ring, int index) const {
    FARM_ASSERT(ring >= 0 && ring < rings_ && index >= 0 && index < perRing_, "BoardModel: cell out of range");
    return static_cast<size_t>(ring * perRing_ + index);
}

BlockId BoardModel::spawn(int ring, int index, ColorId color, Tick readyTick) {
    put(ring, index, Fruit{nextId_, color, readyTick});
    return nextId_++;
}

Fruit BoardModel::take(int ring, int index) {
    Fruit& f = cells_[idx(ring, index)];
    FARM_ASSERT(f.valid(), "BoardModel::take: empty cell");
    const Fruit out = f;
    f = Fruit{};
    return out;
}

void BoardModel::put(int ring, int index, const Fruit& f) {
    Fruit& c = cells_[idx(ring, index)];
    FARM_ASSERT(!c.valid(), "BoardModel::put: cell occupied");
    FARM_ASSERT(f.valid(), "BoardModel::put: invalid fruit");
    c = f;
}

void BoardModel::setReadyTick(int ring, int index, Tick t) {
    Fruit& c = cells_[idx(ring, index)];
    FARM_ASSERT(c.valid(), "BoardModel::setReadyTick: empty cell");
    c.readyTick = t;
}

void BoardModel::setSupply(std::vector<ColorId> queue, int taken) {
    FARM_ASSERT(taken >= 0 && taken <= static_cast<int>(queue.size()), "BoardModel::setSupply: bad taken count");
    supply_ = std::move(queue);
    supplyTaken_ = taken;
}

void BoardModel::takeSupply(int n) {
    FARM_ASSERT(n >= 0 && n <= supplyLeft(), "BoardModel::takeSupply: more than the pool holds");
    supplyTaken_ += n;
}

int BoardModel::remaining() const {
    int n = 0;
    for (const auto& f : cells_) n += f.valid();
    return n;
}

int BoardModel::remaining(ColorId color) const {
    int n = 0;
    for (const auto& f : cells_) n += f.valid() && f.color == color;
    return n;
}

std::vector<int> BoardModel::emptyInner() const {
    std::vector<int> out;
    for (int j = 0; j < perRing_; ++j)
        if (!occupied(0, j)) out.push_back(j);
    return out;
}

bool BoardModel::innerHasColor(ColorId color) const {
    for (int j = 0; j < perRing_; ++j)
        if (occupied(0, j) && at(0, j).color == color) return true;
    return false;
}

bool BoardModel::settled(Tick now) const {
    for (const auto& f : cells_)
        if (f.valid() && f.readyTick > now) return false;
    return true;
}

uint64_t BoardModel::hash(bool includeIds) const {
    Hasher h;
    h.add(rings_).add(perRing_);
    h.add(static_cast<uint64_t>(supply_.size())).add(supplyTaken_);
    for (size_t i = static_cast<size_t>(supplyTaken_); i < supply_.size(); ++i) h.add(supply_[i]);
    for (const auto& f : cells_) {
        h.add(f.valid() ? f.color : -1);
        if (includeIds) h.add(f.id).add(f.readyTick);
    }
    return h.value();
}

} // namespace farm
