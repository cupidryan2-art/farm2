#pragma once
// A level as plain data, parsed from assets/levels/<id>.json (FARM2_PLAN.md 1.2 / 3.0).
// Phase 0.5 scope: fruit rings + parking generation inputs. Rules fields arrive in Phase 1.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/common/Types.h"
#include "core/parking/ParkingGenerator.h"

namespace farm {

struct ColorTable {
    std::vector<std::string> keys;    // ColorId -> "green"
    std::vector<std::string> fruits;  // ColorId -> "watermelon"
    std::vector<std::string> cars;    // ColorId -> car sprite color key
    ColorId find(const std::string& key) const;
};
std::optional<ColorTable> loadColorTable(const std::string& path, std::string* error = nullptr);

struct LevelConfig {
    std::string id, name;
    uint64_t seed = 1;
    int ringCount = 3;
    std::vector<std::vector<ColorId>> rings;   // rings[k][j], k = 0 innermost, j in travel order
    int slots = 5;
    // D40 time limit (seconds of logic time; optional, absent / 0 = none: the L1 tutorial, D46)
    // and the revives shared by both fail causes: a timeout revive adds reviveSeconds, a
    // deadlock revive one slot.
    int timeLimitSeconds = 0;
    std::string introHint;  // D46: strings key shown in the top bar for the first 3 s (view only)
    // D39 supply pool: fruits per color waiting off screen (order: buildSupply), the urgentPos
    // knob (0 = the most deeply buried color's fruits at the head of the queue, 1 = at its tail)
    // and the length of the single-color segments the queue is made of.
    std::vector<std::pair<ColorId, int>> supply;
    float urgentPos = 0.5f;
    int supplySegMin = 3, supplySegMax = 6;
    uint64_t supplySeed = 1;  // shuffles the other colors' segments ("supply.seed", default: the level seed)
    int maxRevives = 2;
    int reviveSeconds = 30;
    // parking generation
    ParkingGenParams parking;
    float mixSmall = 1, mixMedium = 2, mixLarge = 2;  // size preference when splitting colors into cars

    std::vector<int> fruitCountByColor(size_t colorCount) const;  // rings + supply pool
    // D47: per color, the shortest run of consecutive same-color fruits on any ring (0 = absent)
    std::vector<int> shortestRunByColor(size_t colorCount) const;
    // 1 for the color the first car can collect (first fruit of the inner ring in travel order),
    // decreasing by first appearance (inner ring first, then outward); colors absent -> 0.
    std::vector<float> colorUrgency(size_t colorCount) const;
};

std::optional<LevelConfig> loadLevelConfig(const std::string& path, const ColorTable& colors,
                                           int perRing, std::string* error = nullptr);

// Splits every color's fruit count into car capacities (4 / 6 / 8) so that the capacity sum
// per color equals the fruit count. Deterministic for a given seed.
// maxCapByColor (D47, a level GENERATION constraint, not a game rule): a color gets no car whose
// capacity exceeds its shortest run of consecutive same-color fruits on the rings (such a car
// could never fill up in one lap); empty = no limit.
std::vector<CarRequest> carsForFruits(const std::vector<int>& countByColor, uint64_t seed,
                                      float mixSmall, float mixMedium, float mixLarge,
                                      const std::vector<float>& urgencyByColor = {},
                                      const std::vector<int>& maxCapByColor = {});
std::vector<CarRequest> carsForLevel(const LevelConfig& level, size_t colorCount);

// D39: the supply queue of a level (deterministic: level seed + the baked lot). The "urgent"
// color is the one buried deepest in the lot (largest blocker depth of its most accessible car;
// ties: the more urgent color by ring order); its fruits form one block placed at urgentPos of
// the queue, the other colors' segments are shuffled with the level seed.
std::vector<ColorId> buildSupply(const LevelConfig& level, const ParkingLot& lot, size_t colorCount,
                                 ColorId* urgentOut = nullptr);

// How deep the most urgent color is buried: the smallest blocker depth among the cars of the
// most urgent color (1 = one of them can leave right away).
int urgentColorDepth(const LevelConfig& level, const ParkingLot& lot, size_t colorCount);

} // namespace farm
