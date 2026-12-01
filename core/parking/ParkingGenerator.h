#pragma once
// Builds a dense, interlocking, solvable parking lot (FARM2_PLAN.md 3.0).
//
// 1. Dense packing (randomised backtracking): at the first undecided half cell either anchor a
//    remaining car (vertical or horizontal) or leave a gap. Gaps form 8-connected regions of
//    at most maxHoleHalfCells and never an empty 2x2 block, so they read as spaces between
//    cars instead of missing cars.
// 2. Headings: vertical cars face up, horizontal cars face left or right. A lot is solvable
//    iff its "blocked-by" graph is acyclic (a car only ever waits for cars in its exit ray,
//    and removing cars never adds blockers). Cycles are broken by flipping a car on the
//    cycle; then cars are flipped one at a time until the longest blocker chain is in
//    [minDepth, maxDepth].
// 3. Colors: per size, the deepest positions get the most urgent colors (urgentBurial > 0,
//    harder) or the shallowest ones (urgentBurial < 0, easier).
// The exit order is a topological order of the graph; its reverse is exactly a "reverse
// construction" order: placing cars in that order, each car's exit ray is clear when placed.
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "core/parking/ParkingLot.h"

namespace farm {

struct CarRequest {
    VehicleSize size = VehicleSize::Medium;
    ColorId color = kInvalidColor;
    float urgency = 0.f;  // 1 = its color is needed first (innermost ring, early), 0 = needed last
};

struct ParkingGenParams {
    int cols = 20, rows = 10;          // half cells
    int minDepth = 1, maxDepth = 99;   // longest blocker chain (1 = everything free to leave)
    float verticalChance = 0.35f;      // chance a car is packed vertically (faces up)
    float inwardBias = 0.5f;           // chance a horizontal car faces AWAY from its nearest side
    float urgentBurial = 0.f;          // > 0 bury urgent colors deep, < 0 keep them on top
    // Accepted range for the blocker depth of the shallowest car of the most urgent color
    // (how many cars must leave before the first useful car can): 1 = one is free at once.
    int minUrgentDepth = 1, maxUrgentDepth = 99;
    int maxHoleHalfCells = 3;          // largest 8-connected empty region allowed (<= 0: off)
    int maxAttempts = 4000;
    uint64_t seed = 1;
};

struct ParkingGenResult {
    ParkingLot lot;
    std::vector<VehicleId> placementOrder;  // reverse construction order; exit order is its reverse
    int maxDepth = 0;
    int attempts = 0;
};

// Vehicle ids are the request indices. Returns nullopt if no attempt met the constraints.
std::optional<ParkingGenResult> generateParking(const ParkingGenParams& params,
                                                const std::vector<CarRequest>& requests);

// Size of the largest 8-connected region of empty half cells (diagonal neighbours count).
int largestHole(const ParkingLot& lot);
// Blocker depth of the shallowest car whose request has the highest urgency (0 if none).
// Vehicle ids must be request indices (as produced by generateParking).
int urgentDepth(const ParkingLot& lot, const std::vector<CarRequest>& requests);
// True if some 2x2 block of half cells (one car-width square) is entirely empty.
bool hasSquareHole(const ParkingLot& lot);
// Longest blocker chain per car in the current lot (1 = can leave now). Requires an acyclic lot.
std::vector<std::pair<VehicleId, int>> blockerDepths(const ParkingLot& lot);
int maxBlockerDepth(const ParkingLot& lot);
// A legal exit order (repeatedly the lowest id that can leave), or empty if the lot is stuck.
std::vector<VehicleId> exitOrder(ParkingLot lot);

} // namespace farm
