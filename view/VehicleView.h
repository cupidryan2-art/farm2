#pragma once
// Cars: interpolated poses, 8-direction sprites + residual rotation, y-sorted drawing,
// remaining-capacity badge, tap hit testing.
#include <map>
#include <string>
#include <vector>

#include "view/Interp.h"
#include "view/SceneContext.h"

namespace farm::view {

class VehicleView {
public:
    explicit VehicleView(SceneContext& ctx);

    // Call right before every logic step: the pose now becomes the "previous" pose.
    void capturePrevious();
    Pose current(VehicleId id) const;
    Pose pose(VehicleId id) const;  // interpolated at ctx.alpha

    void draw();
    // Tappable car under p (lot cars and waiting cars), topmost first; kInvalidId if none.
    VehicleId hit(Vec2f p) const;

private:
    float scaleFor(VehicleSize size, const std::string& colorKey);
    void drawBadge(Vec2f center, Vec2f heading, VehicleSize size, int remaining);

    SceneContext& c_;
    std::vector<Pose> prev_;
    std::map<std::pair<int, std::string>, float> scale_;
};

} // namespace farm::view
