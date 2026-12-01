#pragma once
// Geometry of the fruit rings around the Ω loop (FARM2_PLAN.md 3.0).
//
// - ringCount rings, perRing fruits each; every ring uses the same angles, so cell (k, j)
//   for all k lies on one radial line ("same index" refill mapping).
// - Ring 0 hugs the real outer road edge fruit by fruit (the loop is not a perfect circle) and
//   its fruits are spaced by equal ARC LENGTH along that edge, so the gaps stay uniform even
//   where the loop bulges. Ring k+1 sits right outside ring k on the same radial lines.
//   Sizes are uniform within a ring and grow outward; neighbours nearly touch (gap ~ gapRatio).
// - The angular span is the widest symmetric span (about the loop's vertical axis) for which
//   no fruit of any ring overlaps the road, legs included.
// Pure geometry: no rules, no engine types.
#include <cstddef>
#include <string>
#include <vector>

#include "core/board/TrackPath.h"
#include "core/common/Vec2f.h"

namespace farm {

struct RingLayoutParams {
    int ringCount = 3;
    int perRing = 18;
    float gapRatio = 0.04f;      // target gap between neighbours / fruit size
    float maxGapRatio = 0.048f;  // hard cap (FARM2_PLAN.md 3.0: gap <= 5% of the fruit width)
    float roadClearance = 3.f;   // min distance between a fruit's footprint and the road edge
    float maxSpanDeg = 270.f;
    float spanStepDeg = 1.f;
};

struct RingCell {
    int ring = 0;       // 0 = innermost
    int index = 0;      // 0 .. perRing-1, in travel order (left end -> clockwise -> right end)
    Vec2f center;       // logical coordinates
    float angleDeg = 0; // math angle around the loop center (CCW, y up)
    float radius = 0;   // distance from the loop center
};

class RingLayout {
public:
    // Returns false (and fills error) if no span >= 180° fits.
    bool build(const TrackPath& track, const RingLayoutParams& params, std::string* error = nullptr);

    int ringCount() const { return params_.ringCount; }
    int perRing() const { return params_.perRing; }
    float spanDeg() const { return spanDeg_; }
    float fruitSize(int ring) const { return sizes_.at(static_cast<size_t>(ring)); }
    const RingCell& cell(int ring, int index) const;
    const std::vector<RingCell>& cells() const { return cells_; }  // ring-major order
    // Arc length on the track where a vehicle passes column `index` (closest point of the
    // inner cell's center on the loop section). Strictly increasing in index.
    float contactS(int index) const { return contactS_.at(static_cast<size_t>(index)); }

    // Diagnostics for tests / debug panel.
    float minRoadClearance() const { return minClearance_; }   // over all fruits
    float maxTangentialGapRatio() const { return maxGapRatio_; }   // (centre distance - size) / size
    float minTangentialGapRatio() const { return minGapRatio_; }   // < 0 would mean overlap

private:
    bool tryBuild(const TrackPath& track, float spanDeg);
    float edgeRadiusAt(float deg) const;   // outer road edge radius, interpolated from the profile

    // Outer road edge profile of the loop, sampled every kProfileStepDeg from kProfileStartDeg.
    static constexpr float kProfileStartDeg = -90.f;
    static constexpr float kProfileStepDeg = 0.5f;
    std::vector<float> edgeProfile_;

    RingLayoutParams params_;
    float spanDeg_ = 0.f;
    std::vector<float> sizes_;
    std::vector<RingCell> cells_;
    std::vector<float> contactS_;
    float minClearance_ = 0.f;
    float maxGapRatio_ = 0.f;
    float minGapRatio_ = 0.f;
};

// Distance from p to the track centerline polyline, and the arc length of the closest point.
struct TrackProjection {
    float distance = 0.f;
    float s = 0.f;
};
TrackProjection projectOntoTrack(const TrackPath& track, Vec2f p, float sMin = 0.f,
                                 float sMax = 1e30f);

} // namespace farm
