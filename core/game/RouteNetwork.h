#pragma once
// Off-track geometry (FARM2_PLAN.md 3.0 / RULES.md section 3), all in logical pixels:
//
//   main track   : the Ω centerline, extended straight beyond the right leg's end so a leaving
//                  car can drive completely off screen. Vehicles join it at the MERGE point on
//                  the left leg (~15% of the screen width) and leave it at the DIVERGE point
//                  on the right leg (~85%) when they are not full.
//   lane         : one-way (leftward) lane between the waiting stalls and the parking lot.
//   corridors    : left corridor (up to the merge point), right corridor (down from the
//                  diverge point to the lane); the lot's outer edges for cars leaving the lot
//                  sideways (half off screen, like the legs).
//   stalls       : angled waiting stalls on the plaza; cars drive in nose first from the lane
//                  and reverse out.
// Routes are polylines with circular fillets at corners; a route may start with a reversing
// part (the car moves backwards, its nose keeps pointing along -tangent).
#include <optional>
#include <string>
#include <vector>

#include "core/board/TrackPath.h"
#include "core/game/LayoutConfig.h"
#include "core/parking/ParkingLot.h"

namespace farm {

// D15: a reservable area where off-track routes cross or join (axis-aligned, logical px).
struct ConflictZone {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};

struct Route {
    TrackPath path;
    float reverseEnd = 0.f;   // for s < reverseEnd the car moves backwards
    float airEnd = 0.f;       // for s < airEnd the car is carried through the air (UFO, stash)
    Vec2f headingAt(float s) const {
        const Vec2f t = path.tangentAt(s);
        return s < reverseEnd ? Vec2f{-t.x, -t.y} : t;
    }
};

// Builds a polyline through `waypoints` with circular fillets of radius `radius` at interior
// corners (radius shrinks where segments are too short), sampled every `step` px.
std::vector<Vec2f> filletPolyline(const std::vector<Vec2f>& waypoints, float radius, float step = 4.f);

class RouteNetwork {
public:
    // centerlineJson: assets/route_centerline.json; the layout supplies placement + junctions.
    static std::optional<RouteNetwork> build(const std::string& centerlineJson, const LayoutConfig& layout,
                                             std::string* error = nullptr);

    const TrackPath& track() const { return track_; }           // extended main track
    const LayoutConfig& layout() const { return layout_; }
    float mergeS() const { return mergeS_; }
    float divergeS() const { return divergeS_; }
    // A car coming from a route is on the track centerline at joinS(); a car leaving for the
    // stalls starts its route at leaveS() (the routes overlap the track there, tangent).
    float joinS() const { return mergeS_ + layout_.runIn; }
    float leaveS() const { return divergeS_ - layout_.runIn; }
    float loopBeginS() const { return track_.loop().sBegin; }
    float loopEndS() const { return track_.loop().sEnd; }
    Vec2f mergePoint() const { return track_.positionAt(mergeS_); }
    Vec2f divergePoint() const { return track_.positionAt(divergeS_); }

    // Stall i (0 .. stallMax-1): parked pose.
    Vec2f stallCenter(int i) const { return layout_.stallCenter(i); }
    Vec2f stallHeading() const;

    Route lotExit(const ParkingCar& car) const;     // parking spot -> track (ends at joinS)
    Route divertToStall(int stall) const;           // track (from leaveS) -> into stall i
    Route stallToMerge(int stall) const;            // reverse out of stall i -> track (ends at joinS)
    // UFO / stash: carried through the air from `from` to the top of the left corridor (airEnd),
    // set down there, then on to joinS.
    Route lift(Vec2f from) const;
    Vec2f stashPoint() const;                       // where the stashed car waits (on the island)

    // D15 conflict zones, left to right: left corner, strips over the stalls / lane, right corner.
    const std::vector<ConflictZone>& conflictZones() const { return zones_; }

    // Parking grid <-> screen.
    Vec2f lotCellToScreen(float hx, float hy) const;  // half-cell coordinates
    Vec2f lotCarCenter(const ParkingCar& car) const;
    // On-screen car size (layout.json "carSize"), used for spacing and leaving the screen.
    float carLength(VehicleSize size) const { return layout_.carSize[static_cast<int>(size)].x; }
    float carWidth(VehicleSize size = VehicleSize::Large) const { return layout_.carSize[static_cast<int>(size)].y; }

private:
    std::vector<Vec2f> toMerge() const;  // waypoints from the lane's left end onto the track

    LayoutConfig layout_;
    TrackPath track_;
    float mergeS_ = 0.f, divergeS_ = 0.f;
    std::vector<ConflictZone> zones_;
};

} // namespace farm
