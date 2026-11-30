#pragma once
// assets/layout.json as plain data (FARM2_PLAN.md 3.0). Shared by core (ring geometry,
// parking grid, track placement) and view (stall / prop / sign positions).
#include <optional>
#include <string>

#include "core/board/RingLayout.h"
#include "core/common/Vec2f.h"

namespace farm {

struct LayoutConfig {
    float screenW = 1080, screenH = 1920;
    float topBarY = 12, topBarH = 64;
    float safeBottom = 104;          // nothing of the board above this y (HUD safe area)
    float loopOuterDiameter = 540;
    Vec2f loopCenter{540, 596};
    RingLayoutParams rings;          // ringCount is per level, filled in by the level
    Vec2f signOffset{0, 30};
    Vec2f signSize{210, 92};
    float trackCarWidthOfRoad = 0.8f;
    float trackCarTolerance = 0.06f;
    // waiting stalls on the plaza (FARM2_PLAN.md 3.0)
    int stallCount = 5, stallMax = 7;
    float stallFirstX = 200, stallRowY = 1090, stallPitch = 116, stallHeadingDeg = -110, stallTurnRadius = 30;
    float stallLineLength = 200, stallLineWidth = 8, stallLineAlpha = 0.55f;
    int stallLineColor[3] = {196, 172, 132};
    int parkingCols = 14, parkingRows = 12;   // half cells
    float parkingCell = 96;                    // full cell (= car width) in px
    float parkingOriginY = 1294, laneWidth = 92;
    int maxHoleHalfCells = 3;
    float carLengthFill = 0.95f, carMaxWidth = 1.04f;
    // routes / junctions
    float mergeX = 162, divergeX = 918, laneY = 1270, leftCorridorX = 58, rightCorridorX = 1022;
    float lotEdgeLeftX = -2, lotEdgeRightX = 1082, turnRadius = 56, trackExtension = 420, mergeZone = 150;
    float lotTurnRadius = 27, runIn = 60;
    float conflictStripWidth = 112, conflictMargin = 16;  // D15 conflict zones
    Vec2f carSize[3] = {{123, 76}, {167, 98}, {213, 100}};  // per VehicleSize: on-screen length, width
    float propsCenterY = 1854, propsPitch = 270;
    Vec2f propSize{190, 116};
    float propHitMargin = 0.1f;  // tap area beyond each side, as a fraction of the button size (D35)
    Vec2f speedButtonCenter{166, 1104};  // D42: the x1/x2 button, left of the stalls (round)
    float speedButtonSize = 84;

    float halfCell() const { return parkingCell * 0.5f; }
    // The single on-screen car width (all sizes, all areas): see layout.json "trackCar".
    float carWidth() const { return parkingCell * carMaxWidth; }
    // Stall i (0 .. stallMax-1): fixed positions left to right; the ones unlocked by "+" are
    // appended on the right.
    Vec2f stallCenter(int i) const { return {stallFirstX + static_cast<float>(i) * stallPitch, stallRowY}; }
    float parkingOriginX() const { return (screenW - static_cast<float>(parkingCols) * halfCell()) * 0.5f; }
};

// Pixel size of a car sprite facing up and facing right (assets/sprites_manifest.json).
struct CarSpriteDims {
    float upW = 0, upH = 0;      // "up": width across the car, height = length
    float sideW = 0, sideH = 0;  // "right"/"left": width = length, height incl. 3/4 roof
};

// ONE scale per car size, used for every heading and every area (lot, plaza, bays, track),
// so a car never changes size while it drives or turns. It is the largest scale for which
//   - the up-facing sprite is no wider than the shared car width, and
//   - the sprite length (up or side view) fills at most carLengthFill of its footprint.
// Side views may stand a little taller than one cell (3/4 roof); draw order by y handles it.
float carScale(const LayoutConfig& layout, int footprintLengthHalfCells, const CarSpriteDims& dims);

std::optional<LayoutConfig> loadLayoutConfig(const std::string& path, std::string* error = nullptr);

} // namespace farm
