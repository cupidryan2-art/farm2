#pragma once
// Everything about a level that does not change while playing: layout, routes, ring geometry,
// level data, timing. Built once per level; GameModel holds the mutable state.
#include <array>
#include <optional>
#include <string>

#include "core/board/RingLayout.h"
#include "core/game/GameTypes.h"
#include "core/game/LayoutConfig.h"
#include "core/game/LevelConfig.h"
#include "core/game/LevelLot.h"
#include "core/game/RouteNetwork.h"

namespace farm {

struct World {
    std::string assetDir;
    LayoutConfig layout;
    ColorTable colors;
    LevelConfig level;
    LogicTiming timing;
    RouteNetwork net;
    RingLayout rings;
    ParkingGenResult lot;               // the level's initial parking lot (baked or generated)
    LotSource lotSource = LotSource::Generated;
    std::array<float, 3> goneS{};  // per VehicleSize: track s where the car is fully off screen

    float carLength(VehicleSize s) const { return net.carLength(s); }
    float carWidth(VehicleSize s) const { return net.carWidth(s); }
};

std::optional<World> loadWorld(const std::string& assetDir, const std::string& levelId, std::string* error = nullptr);

} // namespace farm
