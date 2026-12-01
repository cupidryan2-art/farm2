#include "core/game/World.h"

#include <cmath>
#include <cstddef>
#include <fstream>
#include <optional>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

namespace farm {

const char* nameOf(VehicleState s) {
    switch (s) {
        case VehicleState::InParking: return "InParking";
        case VehicleState::ToEntrance: return "ToEntrance";
        case VehicleState::OnTrack: return "OnTrack";
        case VehicleState::Leaving: return "Leaving";
        case VehicleState::Gone: return "Gone";
        case VehicleState::ToSlot: return "ToSlot";
        case VehicleState::Parked: return "Parked";
        case VehicleState::Stashed: return "Stashed";
    }
    return "?";
}

const char* nameOf(CommandType t) {
    switch (t) {
        case CommandType::TapLotCar: return "TapLotCar";
        case CommandType::TapStallCar: return "TapStallCar";
        case CommandType::TapStash: return "TapStash";
        case CommandType::ExpandSlots: return "ExpandSlots";
        case CommandType::Revive: return "Revive";
        case CommandType::PropUfo: return "PropUfo";
        case CommandType::PropClaw: return "PropClaw";
        case CommandType::PropShuffle: return "PropShuffle";
    }
    return "?";
}

const char* nameOf(FailCause c) {
    switch (c) {
        case FailCause::None: return "None";
        case FailCause::Deadlock: return "Deadlock";
        case FailCause::Timeout: return "Timeout";
    }
    return "?";
}

bool loadLogicTiming(const std::string& path, LogicTiming& out, std::string* error) {
    std::ifstream in(path);
    const auto j = in ? nlohmann::json::parse(in, nullptr, false) : nlohmann::json(nlohmann::json::value_t::discarded);
    if (j.is_discarded() || !j.contains("logic")) {
        if (error) *error = "cannot read " + path;
        return false;
    }
    const auto& l = j["logic"];
    out.trackSpeed = l.value("trackSpeed", out.trackSpeed);
    out.offTrackSpeed = l.value("offTrackSpeed", out.offTrackSpeed);
    out.reverseSpeed = l.value("reverseSpeed", out.reverseSpeed);
    out.minGap = l.value("minGap", out.minGap);
    out.refillMoveTicks = l.value("refillMoveTicks", out.refillMoveTicks);
    out.refillWaveGapTicks = l.value("refillWaveGapTicks", out.refillWaveGapTicks);
    out.supplyMoveTicks = l.value("supplyMoveTicks", out.supplyMoveTicks);
    out.bumpTicks = l.value("bumpTicks", out.bumpTicks);
    return true;
}

void rebuildSupply(World& w) { w.supply = buildSupply(w.level, w.lot.lot, w.colors.keys.size(), &w.supplyUrgent); }

std::optional<World> loadWorld(const std::string& dir, const std::string& levelId, std::string* error) {
    World w;
    w.assetDir = dir;
    auto layout = loadLayoutConfig(dir + "/layout.json", error);
    if (!layout) return std::nullopt;
    w.layout = *layout;
    auto colors = loadColorTable(dir + "/color_table.json", error);
    if (!colors) return std::nullopt;
    w.colors = *colors;
    auto level = loadLevelConfig(dir + "/levels/" + levelId + ".json", w.colors, w.layout.rings.perRing, error);
    if (!level) return std::nullopt;
    w.level = *level;
    if (!loadLogicTiming(dir + "/anim_config.json", w.timing, error)) return std::nullopt;
    auto net = RouteNetwork::build(dir + "/route_centerline.json", w.layout, error);
    if (!net) return std::nullopt;
    w.net = *net;
    RingLayoutParams rp = w.layout.rings;
    rp.ringCount = w.level.ringCount;
    if (!w.rings.build(w.net.track(), rp, error)) return std::nullopt;
    auto lot = levelParking(dir, w.level, w.layout, w.colors.keys.size(), &w.lotSource, error);
    if (!lot) return std::nullopt;
    w.lot = std::move(*lot);
    rebuildSupply(w);
    const TrackPath& t = w.net.track();
    for (int k = 0; k < 3; ++k) {
        const float half = w.net.carLength(static_cast<VehicleSize>(k)) * 0.5f;
        w.goneS[static_cast<size_t>(k)] = t.length();
        for (float s = w.net.leaveS(); s < t.length(); s += 1.f) {
            const Vec2f p = t.positionAt(s), d = t.tangentAt(s);
            if (p.x - half * std::abs(d.x) > w.layout.screenW + 4.f) {
                w.goneS[static_cast<size_t>(k)] = s;
                break;
            }
        }
    }
    return w;
}

} // namespace farm
