#pragma once
// Cars: interpolated poses, 8-direction sprites + residual rotation, y-sorted drawing,
// remaining-capacity badge, tap hit testing, and the prop animations that belong to a car:
// carried by the UFO (rules: an airborne route segment), lifted to the stash by the claw,
// flipped to a new color by the shuffle.
#include <map>
#include <string>
#include <vector>

#include "core/game/GameTypes.h"
#include "view/Interp.h"
#include "view/SceneContext.h"

namespace farm::view {

class VehicleView {
public:
    explicit VehicleView(SceneContext& ctx);

    // Call right before every logic step: the pose now becomes the "previous" pose.
    void capturePrevious();
    void onEvent(const GameEvent& e);
    Pose current(VehicleId id) const;
    Pose pose(VehicleId id) const;  // interpolated at ctx.alpha, prop animations applied

    void draw();
    // Draws one car again on top (prop target selection), with a pulsing outline.
    void drawHighlighted(VehicleId id, float pulse);
    // Tappable car under p (lot cars, waiting cars, the stashed car), topmost first.
    VehicleId hit(Vec2f p) const;
    VehicleId hitAny(Vec2f p, bool (*accept)(const Vehicle&)) const;
    // Where the n-th collected fruit sits on the car's roof (single file along the car).
    Vec2f roofSlot(VehicleId id, int n) const;
    void press(VehicleId id);  // tap feedback: a quick squash

private:
    float scaleFor(VehicleSize size, const std::string& colorKey);
    void drawCar(const Vehicle& v, const Pose& p, ColorId color, float squashX, bool badge);
    void drawBadge(Vec2f center, Vec2f heading, VehicleSize size, int remaining, float scale);
    void drawUfo(Vec2f carPos, float t);
    void drawClaw(Vec2f carPos, float open);

    SceneContext& c_;
    std::vector<Pose> prev_;
    std::vector<ColorId> prevColor_;
    std::map<std::pair<int, std::string>, float> scale_;
    struct Transfer {  // claw: from the stall to the stash
        VehicleId id;
        Pose from;
        double start;
    };
    std::vector<Transfer> transfers_;
    double flipStart_ = -1e9;  // shuffle
    std::vector<ColorId> flipFrom_;
    struct Kick {  // bump (towards the blocker and back) or press (squash)
        VehicleId id;
        double start;
        Vec2f dir;  // bump direction (zero for a press)
    };
    std::vector<Kick> kicks_;
    int landed(const Vehicle& v) const;
    void drawRoof(const Vehicle& v, const Pose& p);
};

} // namespace farm::view
