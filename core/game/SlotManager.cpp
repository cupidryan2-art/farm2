#include "core/game/SlotManager.h"

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

#include "core/common/Assert.h"

namespace farm {

SlotManager::SlotManager(int capacity, int maxCapacity)
    : capacity_(capacity), stalls_(static_cast<size_t>(maxCapacity), kInvalidId) {
    FARM_ASSERT(capacity > 0 && capacity <= maxCapacity, "SlotManager: bad capacity");
}

int SlotManager::used() const {
    return static_cast<int>(std::count_if(stalls_.begin(), stalls_.end(), [](VehicleId v) { return v != kInvalidId; }));
}

int SlotManager::stallOf(VehicleId v) const {
    for (size_t i = 0; i < stalls_.size(); ++i)
        if (stalls_[i] == v) return static_cast<int>(i);
    return -1;
}

int SlotManager::reserve(VehicleId v) {
    FARM_ASSERT(v != kInvalidId, "SlotManager::reserve: invalid vehicle");
    FARM_ASSERT(stallOf(v) < 0, "SlotManager::reserve: vehicle already holds a quota");
    if (!hasFree()) return -1;
    for (int i = 0; i < capacity_; ++i)
        if (stalls_[static_cast<size_t>(i)] == kInvalidId) {
            stalls_[static_cast<size_t>(i)] = v;
            return i;
        }
    return -1;  // unreachable while used() < capacity_ and occupied stalls stay below capacity_
}

bool SlotManager::release(VehicleId v) {
    const int s = stallOf(v);
    if (s < 0) return false;
    stalls_[static_cast<size_t>(s)] = kInvalidId;
    return true;
}

bool SlotManager::expand() {
    if (capacity_ >= maxCapacity()) return false;
    ++capacity_;
    return true;
}

void SlotManager::restore(int capacity, std::vector<VehicleId> stalls) {
    capacity_ = capacity;
    stalls_ = std::move(stalls);
}

} // namespace farm
