#include "view/VehicleView.h"

#include <algorithm>

#include "view/DrawUtil.h"
#include "view/SpriteDir.h"
#include "view/TextUtil.h"

namespace farm::view {

VehicleView::VehicleView(SceneContext& ctx) : c_(ctx) { capturePrevious(); }

Pose VehicleView::current(VehicleId id) const {
    const Vehicle& v = c_.model.vehicles[static_cast<size_t>(id)];
    const bool visible = v.state != VehicleState::Gone && v.state != VehicleState::Stashed;
    return {c_.rules.position(id), c_.rules.heading(id), visible};
}

void VehicleView::capturePrevious() {
    prev_.resize(c_.model.vehicles.size());
    for (size_t i = 0; i < prev_.size(); ++i) prev_[i] = current(static_cast<VehicleId>(i));
}

Pose VehicleView::pose(VehicleId id) const {
    const auto i = static_cast<size_t>(id);
    const Pose cur = current(id);
    return i < prev_.size() ? interpolate(prev_[i], cur, c_.alpha, c_.timing.snapDistance) : cur;
}

float VehicleView::scaleFor(VehicleSize size, const std::string& key) {
    const auto k = std::make_pair(static_cast<int>(size), key);
    if (auto it = scale_.find(k); it != scale_.end()) return it->second;
    const Texture2D& up = c_.res.texture(std::string("cars/car_") + sizeKey(size) + "_up_" + key + ".png");
    const Texture2D& side = c_.res.texture(std::string("cars/car_") + sizeKey(size) + "_right_" + key + ".png");
    const CarSpriteDims d{static_cast<float>(up.width), static_cast<float>(up.height), static_cast<float>(side.width),
                          static_cast<float>(side.height)};
    const float s = carScale(c_.layout(), carSpec(size).lengthHalf, d);
    scale_[k] = s;
    return s;
}

void VehicleView::draw() {
    struct Item { const Vehicle* v; Pose p; };
    std::vector<Item> items;
    for (const auto& v : c_.model.vehicles) {
        const Pose p = pose(v.id);
        if (p.visible) items.push_back({&v, p});
    }
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.p.pos.y < b.p.pos.y; });
    for (const Item& it : items) {
        const Vehicle& v = *it.v;
        const std::string key = c_.world.colors.cars[static_cast<size_t>(v.color)];
        const auto pick = pickSpriteDir(it.p.heading.x, it.p.heading.y);
        const Texture2D& tex = c_.res.texture(std::string("cars/car_") + sizeKey(v.size) + "_" + kDir8Keys[pick.index] + "_" +
                                              key + ".png");
        drawSpriteScaled(tex, rv(it.p.pos), scaleFor(v.size, key), pick.residualDeg);
        if (v.state != VehicleState::InParking) drawBadge(it.p.pos, it.p.heading, v.size, v.capacity - v.load);
    }
}

// Small round badge beside the tail, on the car's left side, so it never covers the arrow.
void VehicleView::drawBadge(Vec2f center, Vec2f heading, VehicleSize size, int remaining) {
    const float length = c_.world.carLength(size), width = c_.world.carWidth(size);
    const Vec2f side{-heading.y, heading.x};
    const Vec2f p = center - heading * (length * 0.5f - 12.f) + side * (width * 0.5f + 2.f);
    DrawCircleV(rv(p), 23, {40, 52, 110, 255});
    DrawCircleV(rv(p), 19, {72, 92, 170, 255});
    drawTextCentered(c_.digits(), std::to_string(remaining).c_str(), rv(p), 38, 0, WHITE);
}

VehicleId VehicleView::hit(Vec2f p) const {
    VehicleId best = kInvalidId;
    float bestY = -1e9f;
    for (const auto& v : c_.model.vehicles) {
        if (v.state != VehicleState::InParking && v.state != VehicleState::Parked) continue;
        const Pose ps = pose(v.id);
        // a few px of slack: cars in the dense lot are tapped by fingers, not pixels
        if (insideOriented(p, ps.pos, ps.heading, c_.world.carLength(v.size) * 0.5f + 4.f,
                           c_.world.carWidth(v.size) * 0.5f + 4.f) &&
            ps.pos.y > bestY) {
            best = v.id;
            bestY = ps.pos.y;
        }
    }
    return best;
}

} // namespace farm::view
