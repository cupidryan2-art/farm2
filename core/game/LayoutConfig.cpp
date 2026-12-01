#include "core/game/LayoutConfig.h"

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

namespace farm {
namespace {
Vec2f vec(const nlohmann::json& j) { return {j.at(0).get<float>(), j.at(1).get<float>()}; }
} // namespace

float carScale(const LayoutConfig& layout, int footprintLengthHalfCells, const CarSpriteDims& d) {
    const float foot = static_cast<float>(footprintLengthHalfCells) * layout.halfCell() * layout.carLengthFill;
    const float byWidth = layout.carWidth() / d.upW;
    const float byLength = foot / std::max(d.upH, d.sideW);
    return std::min(byWidth, byLength);
}

std::optional<LayoutConfig> loadLayoutConfig(const std::string& path, std::string* error) {
    std::ifstream in(path);
    const nlohmann::json j = in ? nlohmann::json::parse(in, nullptr, false) : nlohmann::json();
    if (j.is_discarded() || !j.is_object()) {
        if (error) *error = "cannot read layout " + path;
        return std::nullopt;
    }
    try {
        LayoutConfig c;
        c.screenW = j.at("screen").at("w").get<float>();
        c.screenH = j.at("screen").at("h").get<float>();
        c.topBarY = j.at("topBar").at("y").get<float>();
        c.topBarH = j.at("topBar").at("h").get<float>();
        c.safeBottom = j.at("topBar").at("safeBottom").get<float>();
        c.loopOuterDiameter = j.at("track").at("loopOuterDiameter").get<float>();
        c.loopCenter = vec(j.at("track").at("loopCenter"));
        const auto& r = j.at("fruitRings");
        c.rings.perRing = r.at("perRing").get<int>();
        c.rings.gapRatio = r.at("gapRatio").get<float>();
        c.rings.maxGapRatio = r.at("maxGapRatio").get<float>();
        c.rings.roadClearance = r.at("roadClearance").get<float>();
        c.rings.maxSpanDeg = r.at("maxSpanDeg").get<float>();
        c.rings.spanStepDeg = r.at("spanStepDeg").get<float>();
        c.signOffset = vec(j.at("sign").at("offset"));
        c.signSize = vec(j.at("sign").at("size"));
        c.trackCarWidthOfRoad = j.at("trackCar").at("widthOfRoad").get<float>();
        c.trackCarTolerance = j.at("trackCar").at("tolerance").get<float>();
        const auto& st = j.at("stalls");
        c.stallCount = st.at("count").get<int>();
        c.stallMax = st.at("max").get<int>();
        c.stallFirstX = st.at("firstX").get<float>();
        c.stallTurnRadius = st.at("turnRadius").get<float>();
        c.stallRowY = st.at("rowY").get<float>();
        c.stallPitch = st.at("pitch").get<float>();
        c.stallHeadingDeg = st.at("headingDeg").get<float>();
        c.stallLineLength = st.at("line").at("length").get<float>();
        c.stallLineWidth = st.at("line").at("width").get<float>();
        c.stallLineAlpha = st.at("line").at("alpha").get<float>();
        for (int i = 0; i < 3; ++i) c.stallLineColor[i] = st.at("line").at("color").at(static_cast<size_t>(i)).get<int>();
        const auto& p = j.at("parking");
        c.parkingCols = p.at("cols").get<int>();
        c.parkingRows = p.at("rows").get<int>();
        c.parkingCell = p.at("cell").get<float>();
        c.parkingOriginY = p.at("originY").get<float>();
        c.laneWidth = p.at("laneWidth").get<float>();
        c.maxHoleHalfCells = p.at("maxHoleHalfCells").get<int>();
        c.carLengthFill = p.at("carFill").at("lengthFill").get<float>();
        c.carMaxWidth = p.at("carFill").at("maxWidth").get<float>();
        const auto& rt = j.at("routes");
        c.mergeX = rt.at("mergeX").get<float>();
        c.divergeX = rt.at("divergeX").get<float>();
        c.laneY = rt.at("laneY").get<float>();
        c.leftCorridorX = rt.at("leftCorridorX").get<float>();
        c.rightCorridorX = rt.at("rightCorridorX").get<float>();
        c.lotEdgeLeftX = rt.at("lotEdgeLeftX").get<float>();
        c.lotEdgeRightX = rt.at("lotEdgeRightX").get<float>();
        c.turnRadius = rt.at("turnRadius").get<float>();
        c.trackExtension = rt.at("trackExtension").get<float>();
        c.mergeZone = rt.at("mergeZone").get<float>();
        c.lotTurnRadius = rt.at("lotTurnRadius").get<float>();
        c.runIn = rt.at("runIn").get<float>();
        if (j.contains("conflictZones")) {
            c.conflictStripWidth = j["conflictZones"].at("stripWidth").get<float>();
            c.conflictMargin = j["conflictZones"].at("margin").get<float>();
        }
        const char* sizeKeys[3] = {"small", "medium", "large"};
        for (int i = 0; i < 3; ++i) c.carSize[i] = vec(j.at("carSize").at(sizeKeys[i]));
        const auto& pr = j.at("props");
        c.propsCenterY = pr.at("centerY").get<float>();
        c.propSize = vec(pr.at("size"));
        c.propsPitch = pr.at("pitch").get<float>();
        c.propHitMargin = pr.value("hitMargin", 0.1f);
        const auto& sb = j.at("speedButton");
        c.speedButtonCenter = vec(sb.at("center"));
        c.speedButtonSize = sb.at("size").get<float>();
        return c;
    } catch (const nlohmann::json::exception& e) {
        if (error) *error = std::string("layout.json: ") + e.what();
        return std::nullopt;
    }
}

} // namespace farm
