#pragma once
// Quota ("2/5") + waiting-stall binding (RULES.md). A quota is reserved when a dispatch is
// accepted and bound to one stall; it is released only when the car is Gone (or moved to the
// stash by the claw). release() is idempotent: releasing a car that holds nothing is a no-op
// that returns false.
#include <cstddef>
#include <vector>

#include "core/common/Types.h"

namespace farm {

class SlotManager {
public:
    SlotManager() = default;
    SlotManager(int capacity, int maxCapacity);

    int capacity() const { return capacity_; }
    int maxCapacity() const { return static_cast<int>(stalls_.size()); }
    int used() const;
    bool hasFree() const { return used() < capacity_; }
    int stallOf(VehicleId v) const;              // -1 if v holds no quota
    VehicleId occupant(int stall) const { return stalls_.at(static_cast<size_t>(stall)); }

    int reserve(VehicleId v);                    // lowest free stall < capacity, or -1
    bool release(VehicleId v);                   // idempotent
    bool expand();                               // capacity + 1 (up to the max)

    const std::vector<VehicleId>& stalls() const { return stalls_; }
    void restore(int capacity, std::vector<VehicleId> stalls);  // snapshot load

private:
    int capacity_ = 0;
    std::vector<VehicleId> stalls_;  // size = max capacity; kInvalidId = free
};

} // namespace farm
