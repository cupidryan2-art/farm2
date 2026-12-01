#pragma once
// The parking lot of a level, baked into assets/levels/<id>.lot.json.
//
// Generating a lot is a randomised search (hundreds of attempts for L1), so the result is
// generated once by `farm_sim --bake-lot <id>` and stored with a fingerprint of everything
// that went into it (generator parameters, grid size, car requests). Loading a level uses the
// baked lot when the fingerprint matches; otherwise it falls back to generating (and says so),
// so a stale bake can never silently change a level. Tests validate the baked lot itself
// (density, gaps, acyclic, depth) and only the slow suite regenerates it for comparison.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "core/game/LayoutConfig.h"
#include "core/game/LevelConfig.h"
#include "core/parking/ParkingGenerator.h"

namespace farm {

enum class LotSource : uint8_t { Baked, Generated };

// Generator parameters for a level on this layout's grid.
ParkingGenParams parkingParams(const LevelConfig& level, const LayoutConfig& layout);

// Hash of the generator input; a baked lot is valid only for the same fingerprint.
uint64_t lotFingerprint(const ParkingGenParams& params, const std::vector<CarRequest>& requests);

nlohmann::json bakedLotToJson(const std::string& levelId, uint64_t fingerprint, const ParkingGenResult& r);
// Fails (nullopt + error) on a malformed file, a fingerprint mismatch, or cars that overlap.
std::optional<ParkingGenResult> bakedLotFromJson(const nlohmann::json& j, uint64_t expectedFingerprint,
                                                 std::string* error = nullptr);

std::string bakedLotPath(const std::string& assetDir, const std::string& levelId);

// The level's lot: the baked one if present and current, else freshly generated.
std::optional<ParkingGenResult> levelParking(const std::string& assetDir, const LevelConfig& level,
                                             const LayoutConfig& layout, size_t colorCount, LotSource* source = nullptr,
                                             std::string* error = nullptr);

} // namespace farm
