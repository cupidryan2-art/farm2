#include "view/VehicleView.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "view/DrawUtil.h"
#include "view/SpriteDir.h"
#include "view/TextUtil.h"

namespace farm::view {
namespace {
constexpr float kStashScale = 0.55f;
constexpr float kPi = 3.14159265f;
} // namespace

VehicleView::VehicleView(SceneContext& ctx) : c_(ctx) { capturePrevious(); }

Pose VehicleView::current(VehicleId id) const {
    const Vehicle& v = c_.model.vehicles[static_cast<size_t>(id)];
    Pose p{c_.rules.position(id), c_.rules.heading(id), v.state != VehicleState::Gone, 1.f};
    if (v.state == VehicleState::Stashed) p.scale = kStashScale;
    if (c_.rules.airborne(id)) p.scale = 1.12f;  // lifted towards the UFO
    return p;
}

void VehicleView::capturePrevious() {
    prev_.resize(c_.model.vehicles.size());
    prevColor_.resize(c_.model.vehicles.size());
    for (size_t i = 0; i < prev_.size(); ++i) {
        prev_[i] = current(static_cast<VehicleId>(i));
        prevColor_[i] = c_.model.vehicles[i].color;
    }
}

void VehicleView::onEvent(const GameEvent& e) {
    if (e.type == EventType::StashChanged && e.a >= 0) {
        // the claw takes the car from where it was parked (its previous pose)
        transfers_.push_back({e.a, prev_[static_cast<size_t>(e.a)], static_cast<double>(e.tick)});
    } else if (e.type == EventType::Bumped && e.c == 0) {  // c = 1: still bouncing, keep that bounce
        // drive towards the blocker, hit it, spring back (state unchanged)
        const Vec2f a = current(e.vehicle).pos, b = current(e.a).pos;
        kicks_.push_back({e.vehicle, static_cast<double>(e.tick), (b - a).normalized()});
    } else if (e.type == EventType::LotShuffled) {
        flipStart_ = static_cast<double>(e.tick);
        flipFrom_ = prevColor_;
    }
}

Pose VehicleView::pose(VehicleId id) const {
    const auto i = static_cast<size_t>(id);
    Pose p = i < prev_.size() ? interpolate(prev_[i], current(id), c_.alpha, c_.timing.snapDistance) : current(id);
    for (const Transfer& t : transfers_) {
        if (t.id != id) continue;
        const float k = clamp01(static_cast<float>((c_.renderTick - t.start) / c_.timing.ticks(c_.timing.clawSeconds)));
        if (k >= 1.f) break;
        const Pose to = current(id);
        // rise, carry along an arc, set down; the car turns to face right
        const float e = k * k * (3.f - 2.f * k);
        p.pos = lerp(t.from.pos, to.pos, e) + Vec2f{0.f, -std::sin(k * kPi) * 110.f};
        p.heading = lerpHeading(t.from.heading, to.heading, e);
        p.scale = t.from.scale + (to.scale - t.from.scale) * e + std::sin(k * kPi) * 0.12f;
        p.visible = true;
    }
    for (const Kick& k : kicks_) {
        if (k.id != id) continue;
        const bool bump = k.dir.lengthSq() > 0.f;
        const float dur = static_cast<float>(c_.timing.ticks(bump ? c_.timing.bumpSeconds : c_.timing.pressSeconds));
        const float t = static_cast<float>(c_.renderTick - k.start) / dur;
        if (t < 0.f || t >= 1.f) continue;
        if (bump) {  // fast out, hit, damped spring back
            const float out = t < 0.35f ? easeOutCubic(t / 0.35f) : std::exp(-6.f * (t - 0.35f)) * std::cos(14.f * (t - 0.35f));
            p.pos = p.pos + k.dir * (c_.timing.bumpDistance * out);
        } else {
            p.scale *= 1.f - (1.f - c_.timing.pressScale) * std::sin(t * kPi);
        }
    }
    return p;
}

void VehicleView::press(VehicleId id) { kicks_.push_back({id, c_.renderTick, {0.f, 0.f}}); }

int VehicleView::landed(const Vehicle& v) const {
    const int flying = c_.fruitsInFlight ? c_.fruitsInFlight(v.id) : 0;
    return std::max(0, v.load - flying);
}

Vec2f VehicleView::cargoPoint(VehicleId id) const { return pose(id).pos; }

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

void VehicleView::drawCar(const Vehicle& v, const Pose& p, ColorId color, float squashX, bool badge) {
    const std::string key = c_.world.colors.cars[static_cast<size_t>(color)];
    const auto pick = pickSpriteDir(p.heading.x, p.heading.y);
    const Texture2D& tex =
        c_.res.texture(std::string("cars/car_") + sizeKey(v.size) + "_" + kDir8Keys[pick.index] + "_" + key + ".png");
    const float s = scaleFor(v.size, key) * p.scale;
    const float w = static_cast<float>(tex.width) * s * squashX, h = static_cast<float>(tex.height) * s;
    DrawTexturePro(tex, {0, 0, static_cast<float>(tex.width), static_cast<float>(tex.height)}, {p.pos.x, p.pos.y, w, h},
                   {w * 0.5f, h * 0.5f}, pick.residualDeg, WHITE);
    if (badge) {
        drawBadge(p.pos, p.heading, v.size, v.capacity - landed(v), p.scale);
    }
}

void VehicleView::drawUfo(Vec2f car, float t) {
    const Vec2f u = car + Vec2f{0.f, -150.f + std::sin(t * 0.25f) * 6.f};
    // tractor beam (code: its transparency pulses), then the UFO sprite (ui/ufo_side.png)
    const auto beam = static_cast<unsigned char>(55.f + 15.f * std::sin(t * 0.3f));
    DrawTriangle({u.x - 34, u.y + 20}, {car.x - 78, car.y + 40}, {car.x + 78, car.y + 40}, {150, 230, 255, beam});
    DrawTriangle({u.x - 34, u.y + 20}, {car.x + 78, car.y + 40}, {u.x + 34, u.y + 20}, {150, 230, 255, beam});
    const Texture2D& ufo = c_.res.texture("ui/ufo_side.png");
    drawSpriteScaled(ufo, rv(u), 200.f / static_cast<float>(ufo.width));
}

void VehicleView::drawClaw(Vec2f car, float open) {
    // ui/claw_open.png / claw_closed.png hang from the rope at their top centre
    const Texture2D& claw = c_.res.texture(open > 0.5f ? "ui/claw_open.png" : "ui/claw_closed.png");
    const float h = 190.f, sc = h / static_cast<float>(claw.height), w = static_cast<float>(claw.width) * sc;
    const Vec2f top{car.x, car.y - 210.f};
    // the rope comes from under the HUD: it starts below the top bar row, so it never shows
    // through the top bar's pills (e.g. the fruit count while it fades back in)
    const float ropeTop = c_.layout().topBarY + c_.layout().topBarH + 14.f;
    if (top.y + 4.f > ropeTop) DrawLineEx({top.x, ropeTop}, {top.x, top.y + 4.f}, 7.f, {170, 140, 100, 255});
    DrawTexturePro(claw, {0, 0, static_cast<float>(claw.width), static_cast<float>(claw.height)}, {top.x, top.y, w, h},
                   {w / 2, 0}, 0.f, WHITE);
}

void VehicleView::draw() {
    struct Item { const Vehicle* v; Pose p; bool air; };
    std::vector<Item> items;
    for (const auto& v : c_.model.vehicles) {
        const Pose p = pose(v.id);
        if (!p.visible) continue;
        bool air = c_.rules.airborne(v.id);
        for (const Transfer& t : transfers_)
            if (t.id == v.id && c_.renderTick - t.start < c_.timing.ticks(c_.timing.clawSeconds)) air = true;
        items.push_back({&v, p, air});
    }
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        return a.air != b.air ? !a.air : a.p.pos.y < b.p.pos.y;  // carried cars on top
    });
    // the stash pad on the island
    if (c_.model.stash != kInvalidId || !transfers_.empty()) {
        const Vec2f s = c_.world.net.stashPoint();
        DrawRectangleRounded({s.x - 70, s.y - 34, 140, 68}, 0.5f, 8, {255, 255, 255, 90});
    }
    const float flipT = static_cast<float>((c_.renderTick - flipStart_) / c_.timing.ticks(c_.timing.flipSeconds));
    for (const Item& it : items) {
        const Vehicle& v = *it.v;
        ColorId color = v.color;
        float squash = 1.f;
        if (v.state == VehicleState::InParking && flipT >= 0.f && flipT < 1.f) {
            squash = std::max(0.06f, std::abs(std::cos(flipT * kPi)));
            if (flipT < 0.5f && static_cast<size_t>(v.id) < flipFrom_.size()) color = flipFrom_[static_cast<size_t>(v.id)];
        }
        if (it.air) {  // shadow on the ground
            DrawEllipse(static_cast<int>(it.p.pos.x + 18), static_cast<int>(it.p.pos.y + 46), 70, 22, {40, 30, 20, 60});
        } else {  // contact shadow, along the car, offset down-right
            const float len = c_.world.carLength(v.size) * it.p.scale * squash, wid = c_.world.carWidth(v.size) * it.p.scale;
            const float ang = std::atan2(it.p.heading.y, it.p.heading.x) * 57.2958f;
            DrawRectanglePro({it.p.pos.x + 6.f, it.p.pos.y + 10.f, len * 0.92f, wid * 0.8f}, {len * 0.46f, wid * 0.4f}, ang,
                             {70, 45, 20, 55});
        }
        drawCar(v, it.p, color, squash, v.state != VehicleState::InParking);
        if (c_.rules.airborne(v.id)) drawUfo(it.p.pos, static_cast<float>(c_.renderTick));
        for (const Transfer& t : transfers_) {
            const float k = static_cast<float>((c_.renderTick - t.start) / c_.timing.ticks(c_.timing.clawSeconds));
            if (t.id == v.id && k < 1.f) drawClaw(it.p.pos, k < 0.15f || k > 0.85f ? 1.f : 0.f);
        }
    }
    kicks_.erase(std::remove_if(kicks_.begin(), kicks_.end(),
                                [&](const Kick& k) { return c_.renderTick - k.start > c_.timing.ticks(1.f); }),
                 kicks_.end());
    transfers_.erase(std::remove_if(transfers_.begin(), transfers_.end(),
                                    [&](const Transfer& t) { return c_.renderTick - t.start >= c_.timing.ticks(c_.timing.clawSeconds); }),
                     transfers_.end());
}

void VehicleView::drawHighlighted(VehicleId id, float pulse) {
    const Vehicle& v = c_.model.vehicles[static_cast<size_t>(id)];
    const Pose p = pose(id);
    const float len = c_.world.carLength(v.size) * p.scale, wid = c_.world.carWidth(v.size) * p.scale;
    const Vec2f n{-p.heading.y, p.heading.x};
    const float grow = 8.f + 5.f * pulse;
    const Vec2f a = p.heading * (len * 0.5f + grow), b = n * (wid * 0.5f + grow);
    const Vector2 q[4] = {rv(p.pos + a + b), rv(p.pos + a - b), rv(p.pos - a - b), rv(p.pos - a + b)};
    for (int i = 0; i < 4; ++i) DrawLineEx(q[i], q[(i + 1) % 4], 7.f, withAlpha({255, 230, 90, 255}, 0.65f + 0.35f * pulse));
    drawCar(v, p, v.color, 1.f, v.state != VehicleState::InParking);
}

// Small round badge on the tail's left corner, so it never covers the arrow. It sticks out of
// the body by at most 7 px: parked cars stand 9 px apart (D42 stalls), so it never overlaps the
// neighbour (C' acceptance item; it used to stick out 25 px).
void VehicleView::drawBadge(Vec2f center, Vec2f heading, VehicleSize size, int remaining, float scale) {
    const float length = c_.world.carLength(size) * scale, width = c_.world.carWidth(size) * scale;
    const Vec2f side{-heading.y, heading.x};
    const float r = 21.f * scale;
    const Vec2f p = center - heading * (length * 0.5f - 16.f * scale) + side * (width * 0.5f - 14.f * scale);
    DrawCircleV(rv(p), r, {40, 52, 110, 255});
    DrawCircleV(rv(p), r - 4.f * scale, {72, 92, 170, 255});
    drawTextCentered(c_.zh(), std::to_string(remaining).c_str(), rv(p), 36 * scale, 0, WHITE);
}

VehicleId VehicleView::hitAny(Vec2f p, bool (*accept)(const Vehicle&)) const {
    VehicleId best = kInvalidId;
    float bestY = -1e9f;
    for (const auto& v : c_.model.vehicles) {
        if (!accept(v)) continue;
        const Pose ps = pose(v.id);
        // a few px of slack: cars in the dense lot are tapped by fingers, not pixels
        if (insideOriented(p, ps.pos, ps.heading, c_.world.carLength(v.size) * 0.5f * ps.scale + 4.f,
                           c_.world.carWidth(v.size) * 0.5f * ps.scale + 4.f) &&
            ps.pos.y > bestY) {
            best = v.id;
            bestY = ps.pos.y;
        }
    }
    return best;
}

VehicleId VehicleView::hit(Vec2f p) const {
    return hitAny(p, [](const Vehicle& v) {
        return v.state == VehicleState::InParking || v.state == VehicleState::Parked || v.state == VehicleState::Stashed;
    });
}

} // namespace farm::view
