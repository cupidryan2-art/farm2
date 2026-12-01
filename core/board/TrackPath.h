#pragma once
// Arc-length parameterised polyline: the centerline of the Ω track.
// Built from assets/route_centerline.json (source-image pixels) and placed into logical
// coordinates with a uniform scale + offset. Vehicles move along it by arc length s.
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "core/common/Vec2f.h"

namespace farm {

struct TrackLoopInfo {          // circle fitted to the loop section (logical coordinates)
    Vec2f center;
    float radius = 0.f;         // centerline radius
    float outerEdgeRadius = 0.f;// median radius of the road's outer edge
    float sBegin = 0.f;         // arc length where the loop section starts / ends
    float sEnd = 0.f;
};

class TrackPath {
public:
    TrackPath() = default;
    explicit TrackPath(std::vector<Vec2f> points);

    // Loads the centerline json and maps source pixel p to (p * scale + offset).
    static std::optional<TrackPath> loadCenterline(const std::string& jsonPath, float scale,
                                                   Vec2f offset, std::string* error = nullptr);

    // Placement used by the game (assets/layout.json "track"): the loop's outer road edge gets
    // the given diameter and the fitted loop center lands on loopCenter.
    struct Placement {
        float scale = 1.f;
        Vec2f offset;  // logical = source * scale + offset
    };
    static std::optional<Placement> fitPlacement(const std::string& jsonPath, float loopOuterDiameter,
                                                 Vec2f loopCenter, std::string* error = nullptr);

    // Same path with a straight extension of `extra` px past its end (loop info kept).
    TrackPath extended(float extra, float step = 4.f) const;

    float length() const { return cumulative_.empty() ? 0.f : cumulative_.back(); }
    Vec2f positionAt(float s) const;   // s clamped to [0, length]
    Vec2f tangentAt(float s) const;    // unit direction of travel
    float halfWidth() const { return halfWidth_; }
    const TrackLoopInfo& loop() const { return loop_; }
    const std::vector<Vec2f>& points() const { return points_; }

private:
    size_t segmentAt(float s) const;   // index i such that cumulative_[i] <= s < cumulative_[i+1]

    std::vector<Vec2f> points_;
    std::vector<float> cumulative_;
    float halfWidth_ = 0.f;
    TrackLoopInfo loop_;
};

} // namespace farm
