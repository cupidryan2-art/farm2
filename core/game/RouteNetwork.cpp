#include "core/game/RouteNetwork.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/common/Assert.h"

namespace farm {
namespace {
constexpr float kPi = 3.14159265358979f;

void appendLine(std::vector<Vec2f>& out, Vec2f a, Vec2f b, float step) {
    const float len = distance(a, b);
    const int n = std::max(1, static_cast<int>(std::ceil(len / step)));
    for (int i = (out.empty() ? 0 : 1); i <= n; ++i) out.push_back(lerp(a, b, static_cast<float>(i) / static_cast<float>(n)));
}
} // namespace

std::vector<Vec2f> filletPolyline(const std::vector<Vec2f>& w, float radius, float step) {
    FARM_ASSERT(w.size() >= 2, "filletPolyline needs two waypoints");
    std::vector<Vec2f> out;
    Vec2f cursor = w.front();
    out.push_back(cursor);
    for (size_t i = 1; i + 1 < w.size(); ++i) {
        const Vec2f a = w[i - 1], b = w[i], c = w[i + 1];
        const Vec2f d1 = (b - a).normalized(), d2 = (c - b).normalized();
        const float cosT = std::clamp(d1.dot(d2), -1.f, 1.f);
        const float turn = std::acos(cosT);  // deflection angle
        if (turn < 1e-3f) continue;          // collinear: no fillet, keep going
        // tangent length for radius r: r * tan(turn/2); clamp so fillets fit their segments
        const float maxT = std::min(distance(a, b) * (i == 1 ? 1.f : 0.5f), distance(b, c) * (i + 2 == w.size() ? 1.f : 0.5f));
        float r = radius;
        float t = r * std::tan(turn * 0.5f);
        if (t > maxT) { t = maxT; r = t / std::tan(turn * 0.5f); }
        const Vec2f p1 = b - d1 * t, p2 = b + d2 * t;
        appendLine(out, cursor, p1, step);
        // arc from p1 to p2 around the center on the inner side
        const float side = d1.cross(d2) > 0.f ? 1.f : -1.f;  // +1: turning clockwise on screen (y down)
        const Vec2f n1{-d1.y * side, d1.x * side};
        const Vec2f center = p1 + n1 * r;
        const float a0 = std::atan2(p1.y - center.y, p1.x - center.x);
        const int segs = std::max(2, static_cast<int>(std::ceil(r * turn / step)));
        for (int k = 1; k <= segs; ++k) {
            const float ang = a0 + side * turn * static_cast<float>(k) / static_cast<float>(segs);
            out.push_back({center.x + r * std::cos(ang), center.y + r * std::sin(ang)});
        }
        cursor = p2;
    }
    appendLine(out, cursor, w.back(), step);
    // drop accidental duplicates (zero-length segments break tangents)
    std::vector<Vec2f> clean;
    for (const Vec2f& p : out)
        if (clean.empty() || distance(clean.back(), p) > 1e-3f) clean.push_back(p);
    return clean;
}

std::optional<RouteNetwork> RouteNetwork::build(const std::string& centerlineJson, const LayoutConfig& layout,
                                                std::string* error) {
    auto placement = TrackPath::fitPlacement(centerlineJson, layout.loopOuterDiameter, layout.loopCenter, error);
    if (!placement) return std::nullopt;
    auto track = TrackPath::loadCenterline(centerlineJson, placement->scale, placement->offset, error);
    if (!track) return std::nullopt;
    RouteNetwork n;
    n.layout_ = layout;
    n.track_ = track->extended(layout.trackExtension);
    // merge: first point of the left leg (before the loop) at x >= mergeX
    bool foundMerge = false, foundDiverge = false;
    for (float s = 0.f; s < n.track_.loop().sBegin; s += 1.f)
        if (n.track_.positionAt(s).x >= layout.mergeX) { n.mergeS_ = s; foundMerge = true; break; }
    for (float s = n.track_.loop().sEnd; s < n.track_.length(); s += 1.f)
        if (n.track_.positionAt(s).x >= layout.divergeX) { n.divergeS_ = s; foundDiverge = true; break; }
    if (!foundMerge || !foundDiverge) {
        if (error) *error = "RouteNetwork: merge/diverge x not on the legs";
        return std::nullopt;
    }
    // D15 conflict zones: the band from the top of a parked stall car down to the lane's lower
    // edge, split into a left corner (left corridor + left lot edge), strips, and a right corner
    // (right corridor + right lot edge). Every crossing / joining of off-track routes lies in it.
    const float longest = layout.carSize[static_cast<int>(VehicleSize::Large)].x;
    const float top = layout.stallRowY - longest * 0.5f - layout.conflictMargin;
    // Strips reach down to just above the lot (a car turning off the lane swings its tail below
    // the lane; a lot car waiting for a strip waits in its own spot, clear of that swing), but
    // not into it (cars parked in the top row touch no strip). The corners reach down to the
    // bottom of the screen and include the off-screen edge lanes beside the lot, where cars
    // leaving the lot sideways turn up.
    const float bottom = layout.parkingOriginY - layout.conflictMargin - 2.f;
    const float cornerBottom = layout.screenH + 400.f;
    const float leftEnd = layout.leftCorridorX + 100.f, rightStart = layout.rightCorridorX - 82.f;
    n.zones_.push_back({-400.f, top, leftEnd, cornerBottom});
    // Strips start below the corridor ends: a car turning from the left corridor onto the leg
    // (or from the right leg into the right corridor) must touch only its corner zone there,
    // otherwise it would hold a corner while waiting for a strip (circular wait with the lane).
    float stripTop = top;
    {
        const float half = longest * 0.5f + layout.conflictMargin, hw = layout.carSize[2].y * 0.5f + layout.conflictMargin;
        // only the corridor ends: up the left corridor onto the leg, and from the right leg down
        // the right corridor (not the stalls, not the lane)
        auto scan = [&](const Route& r) {
            for (float s = 0.f; s <= r.path.length(); s += 3.f) {
                const Vec2f p = r.path.positionAt(s), u = r.headingAt(s), v{-u.y, u.x};
                if (p.y > layout.laneY - 100.f) continue;
                if (p.x > leftEnd && p.x < rightStart) continue;
                for (float a : {-half, half})
                    for (float b : {-hw, hw}) {
                        const Vec2f c = p + u * a + v * b;
                        if (c.x > leftEnd && c.x < rightStart) stripTop = std::max(stripTop, c.y + 1.f);
                    }
            }
        };
        scan(n.stallToMerge(0));                       // left corridor part (x < leftEnd)
        scan(n.divertToStall(layout.stallMax - 1));    // right leg / corridor part (x > rightStart)
    }
    const int strips = std::max(1, static_cast<int>(std::lround((rightStart - leftEnd) / layout.conflictStripWidth)));
    const float w = (rightStart - leftEnd) / static_cast<float>(strips);
    for (int i = 0; i < strips; ++i)
        n.zones_.push_back({leftEnd + w * static_cast<float>(i), stripTop, leftEnd + w * static_cast<float>(i + 1), bottom});
    n.zones_.push_back({rightStart, top, layout.screenW + 400.f, cornerBottom});
    return n;
}

Vec2f RouteNetwork::stallHeading() const {
    const float a = layout_.stallHeadingDeg * kPi / 180.f;
    return {std::cos(a), std::sin(a)};
}

// Where a vertical corridor at x meets the leg's straight line through point (s): cars turn
// onto the leg there, so they already drive along the leg when they pass the junction.
static Vec2f legLineAtX(const TrackPath& track, float s, float x) {
    const Vec2f p = track.positionAt(s), t = track.tangentAt(s);
    return p + t * ((x - p.x) / t.x);
}

std::vector<Vec2f> RouteNetwork::toMerge() const {
    return {{layout_.leftCorridorX, layout_.laneY},
            legLineAtX(track_, mergeS_, layout_.leftCorridorX),
            track_.positionAt(joinS())};
}

Route RouteNetwork::lift(Vec2f from) const {
    const Vec2f down = legLineAtX(track_, mergeS_, layout_.leftCorridorX);
    std::vector<Vec2f> pts;
    const float air = distance(from, down);
    const int n = std::max(2, static_cast<int>(air / 4.f));
    for (int i = 0; i < n; ++i) pts.push_back(lerp(from, down, static_cast<float>(i) / static_cast<float>(n)));
    std::vector<Vec2f> ground = filletPolyline({down, track_.positionAt(joinS())}, layout_.turnRadius);
    pts.insert(pts.end(), ground.begin(), ground.end());
    Route r{TrackPath(std::move(pts)), 0.f};
    r.airEnd = air;
    return r;
}

Vec2f RouteNetwork::stashPoint() const { return layout_.loopCenter + Vec2f{0.f, -72.f}; }

Vec2f RouteNetwork::lotCellToScreen(float hx, float hy) const {
    return {layout_.parkingOriginX() + hx * layout_.halfCell(), layout_.parkingOriginY + hy * layout_.halfCell()};
}

Vec2f RouteNetwork::lotCarCenter(const ParkingCar& c) const {
    return lotCellToScreen(static_cast<float>(c.x) + static_cast<float>(c.width()) * 0.5f,
                           static_cast<float>(c.y) + static_cast<float>(c.height()) * 0.5f);
}

Route RouteNetwork::lotExit(const ParkingCar& car) const {
    const Vec2f c = lotCarCenter(car);
    const float lane = layout_.laneY;
    // 1) out of the lot onto the lane / edge lane with a tight turn (long cars stay clear of the
    //    stalls above and of the neighbours in the lot), 2) then the corridor to the track.
    std::vector<Vec2f> first{c};
    Vec2f joinAt;
    switch (car.dir) {
        case Dir4::Up:
            first.push_back({c.x, lane});
            joinAt = {std::max(layout_.leftCorridorX, c.x - layout_.lotTurnRadius * 2.f), lane};
            break;
        case Dir4::Left:
            first.push_back({layout_.lotEdgeLeftX, c.y});
            joinAt = {layout_.lotEdgeLeftX, c.y - layout_.lotTurnRadius * 2.f};
            break;
        case Dir4::Right:
            first.push_back({layout_.lotEdgeRightX, c.y});
            joinAt = {layout_.lotEdgeRightX, c.y - layout_.lotTurnRadius * 2.f};
            break;
        case Dir4::Down: FARM_ASSERT(false, "parking cars never face down"); break;
    }
    first.push_back(joinAt);
    std::vector<Vec2f> pts = filletPolyline(first, layout_.lotTurnRadius);
    std::vector<Vec2f> w{joinAt};
    if (car.dir != Dir4::Up) w.push_back({car.dir == Dir4::Left ? layout_.lotEdgeLeftX : layout_.lotEdgeRightX, lane});
    // back onto the lane, then the left corridor up to the leg (never under the leg's end)
    const auto tail = toMerge();
    w.insert(w.end(), tail.begin(), tail.end());
    std::vector<Vec2f> rest = filletPolyline(w, layout_.turnRadius);
    pts.insert(pts.end(), rest.begin() + 1, rest.end());
    return Route{TrackPath(std::move(pts)), 0.f};
}

Route RouteNetwork::divertToStall(int stall) const {
    const Vec2f s = stallCenter(stall), u = stallHeading();
    const Vec2f p = s - u * ((s.y - layout_.laneY) / u.y);  // stall axis meets the lane
    std::vector<Vec2f> a = filletPolyline({track_.positionAt(leaveS()),
                                           legLineAtX(track_, divergeS_, layout_.rightCorridorX),
                                           {layout_.rightCorridorX, layout_.laneY},
                                           {p.x + layout_.stallTurnRadius * 3.f, layout_.laneY}},
                                          layout_.turnRadius);
    // the turn into the stall is tight so the car is straight before it passes its neighbours
    std::vector<Vec2f> b = filletPolyline({a.back(), p, s}, layout_.stallTurnRadius);
    a.insert(a.end(), b.begin() + 1, b.end());
    return Route{TrackPath(std::move(a)), 0.f};
}

Route RouteNetwork::stallToMerge(int stall) const {
    const Vec2f s = stallCenter(stall), u = stallHeading();
    const Vec2f p = s - u * ((s.y - layout_.laneY) / u.y);
    const Vec2f back{p.x + layout_.stallTurnRadius * 2.f, layout_.laneY};  // reversing ends here, nose pointing left
    std::vector<Vec2f> rev = filletPolyline({s, p, back}, layout_.stallTurnRadius);
    std::vector<Vec2f> fw{back};
    const auto tail = toMerge();
    fw.insert(fw.end(), tail.begin(), tail.end());
    std::vector<Vec2f> fwd = filletPolyline(fw, layout_.turnRadius);
    float reverseLen = 0.f;
    for (size_t i = 1; i < rev.size(); ++i) reverseLen += distance(rev[i - 1], rev[i]);
    std::vector<Vec2f> all = rev;
    all.insert(all.end(), fwd.begin() + 1, fwd.end());
    return Route{TrackPath(std::move(all)), reverseLen};
}

} // namespace farm
