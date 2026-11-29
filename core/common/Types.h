#pragma once
// Basic identifiers shared by every core module. STL only.
#include <cstdint>

namespace farm {

using BlockId   = int32_t;
using VehicleId = int32_t;
using ColorId   = int16_t;   // index into assets/color_table.json "colors"
using Tick      = int64_t;   // logic tick, 60 per second

inline constexpr int32_t kInvalidId    = -1;
inline constexpr ColorId kInvalidColor = -1;
inline constexpr int     kTicksPerSecond = 60;

enum class VehicleSize : uint8_t { Small, Medium, Large };

// Four grid directions used by the parking lot (cars only face up / right / down / left).
enum class Dir4 : uint8_t { Up, Right, Down, Left };

} // namespace farm
