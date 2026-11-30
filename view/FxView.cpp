#include "view/FxView.h"

#include <cmath>

#include <algorithm>

#include "view/DrawUtil.h"
#include "view/Interp.h"
#include "view/TextUtil.h"
#include "view/VehicleView.h"

namespace farm::view {

void FxView::onEvent(const GameEvent& e) {
    switch (e.type) {
        case EventType::FruitCollected: {
            // starts at the exact contact time, from the cell the fruit was taken from
            const RingCell& cell = c_.world.rings.cell(0, e.b);
            const double dur = c_.timing.ticks(c_.timing.fruitFlightSeconds);
            const int slot = c_.model.vehicles[static_cast<size_t>(e.vehicle)].load - 1;  // load already counts it
            flights_.push_back({e.vehicle, static_cast<ColorId>(e.c), cell.center, c_.world.rings.fruitSize(0), e.t, e.t + dur, slot});
            bursts_.push_back({e.vehicle, slot, static_cast<ColorId>(e.c), e.t + dur});  // sparkles where it lands
            if (slot + 1 >= c_.model.vehicles[static_cast<size_t>(e.vehicle)].capacity)
                bursts_.push_back({e.vehicle, -1, static_cast<ColorId>(e.c), e.t + dur});  // the last fruit: full
            break;
        }
        case EventType::SlotsFull: toast(c_.str("slots_full"), static_cast<double>(e.tick)); break;
        case EventType::Bumped:
            if (e.c == 0) toast(c_.str(e.b ? "blocked_heart" : "blocked"), static_cast<double>(e.tick), e.b ? "ui/icon_heart.png" : nullptr);
            break;
        default: break;
    }
}

void FxView::toast(const std::string& text, double atTick, const char* icon) {
    if (!toasts_.empty() && toasts_.back().text == text && atTick - toasts_.back().start < 20.0) {
        toasts_.back().start = atTick;  // repeated tap: keep one toast, restart its timer
        return;
    }
    toasts_.push_back({text, atTick, icon});
    if (toasts_.size() > 2) toasts_.erase(toasts_.begin());
}

void FxView::drawFlights() {
    const double now = c_.renderTick;
    flights_.erase(std::remove_if(flights_.begin(), flights_.end(), [&](const Flight& f) { return now >= f.end; }),
                   flights_.end());
    for (const Flight& f : flights_) {
        const float t = clamp01(static_cast<float>((now - f.start) / (f.end - f.start)));
        // parabola into the car's cargo bed; the landing point follows the moving car
        const Vec2f to = vehicles_.cargoPoint(f.vehicle);
        const Vec2f p = lerp(f.from, to, t) + Vec2f{0.f, -4.f * c_.timing.fruitFlightArc * t * (1.f - t)};
        const Texture2D& tex = c_.res.texture("fruits/fruit_" + c_.world.colors.fruits[static_cast<size_t>(f.color)] + ".png");
        const float land = c_.timing.landFruitSize / f.size;
        // shrinks on the way and sinks into the cargo bed over the last fifth of the flight
        const float sink = t > 0.8f ? 1.f - 0.7f * (t - 0.8f) / 0.2f : 1.f;
        const float size = f.size * (1.f + (land - 1.f) * t) * sink;
        DrawEllipse(static_cast<int>(lerp(f.from, to, t).x), static_cast<int>(lerp(f.from, to, t).y + 10), size * 0.35f,
                    size * 0.12f, {40, 30, 20, static_cast<unsigned char>(50 * (1.f - t))});
        drawSpriteScaled(tex, rv(p), size / static_cast<float>(std::max(tex.width, tex.height)));
    }
}

namespace {
Color fruitColor(const std::string& key) {  // view palette (sparkle tint per fruit color)
    if (key == "purple") return {180, 110, 240, 255};
    if (key == "pink") return {255, 120, 200, 255};
    if (key == "yellow") return {255, 220, 60, 255};
    if (key == "blue") return {90, 170, 255, 255};
    if (key == "orange") return {255, 160, 60, 255};
    if (key == "green") return {110, 220, 90, 255};
    if (key == "red") return {255, 90, 80, 255};
    return {255, 240, 200, 255};
}
void star(Vector2 c, float r, float rot, Color col) {  // 4-point sparkle
    for (int k = 0; k < 4; ++k) {
        const float a = rot + static_cast<float>(k) * 1.5707964f;
        const Vector2 tip{c.x + std::cos(a) * r, c.y + std::sin(a) * r};
        const Vector2 l{c.x + std::cos(a + 0.6f) * r * 0.28f, c.y + std::sin(a + 0.6f) * r * 0.28f};
        const Vector2 rr{c.x + std::cos(a - 0.6f) * r * 0.28f, c.y + std::sin(a - 0.6f) * r * 0.28f};
        DrawTriangle(tip, l, rr, col);
        DrawTriangle(tip, rr, l, col);
    }
}
} // namespace

void FxView::drawBursts() {
    const double now = c_.renderTick;
    const double landLife = 22.0, fullLife = 40.0;
    bursts_.erase(std::remove_if(bursts_.begin(), bursts_.end(),
                                 [&](const Burst& b) { return now - b.start > (b.slot < 0 ? fullLife : landLife); }),
                  bursts_.end());
    for (const Burst& b : bursts_) {
        if (now < b.start) continue;
        const Vehicle& v = c_.model.vehicles[static_cast<size_t>(b.vehicle)];
        const Pose p = vehicles_.pose(v.id);
        if (!p.visible) continue;
        const Color tint = fruitColor(c_.world.colors.keys[static_cast<size_t>(b.color)]);
        uint32_t seed = static_cast<uint32_t>(b.vehicle * 7919 + (b.slot + 2) * 104729);
        auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return static_cast<float>(seed >> 8) / 16777216.f; };
        if (b.slot >= 0) {  // a small pop of sparkles where the fruit dropped in
            const float t = static_cast<float>((now - b.start) / landLife);
            const Vec2f c = vehicles_.cargoPoint(v.id);
            for (int i = 0; i < 7; ++i) {
                const float a = rnd() * 6.2831853f, d = (18.f + rnd() * 22.f) * easeOutCubic(t);
                const Vector2 q{c.x + std::cos(a) * d, c.y + std::sin(a) * d - 10.f * t};
                star(q, (7.f + rnd() * 5.f) * (1.f - t), a, withAlpha(i % 2 ? WHITE : tint, 1.f - t));
            }
        } else {  // full: a ring wave and a crown of stars around the car
            const float t = static_cast<float>((now - b.start) / fullLife);
            const float r = 40.f + 90.f * easeOutCubic(t);
            DrawRing(rv(p.pos), r - 6.f * (1.f - t) - 2.f, r, 0.f, 360.f, 48, withAlpha(WHITE, 0.8f * (1.f - t)));
            for (int i = 0; i < 12; ++i) {
                const float a = static_cast<float>(i) / 12.f * 6.2831853f + rnd() * 0.3f;
                const float d = 30.f + (60.f + rnd() * 50.f) * easeOutCubic(t);
                const Vector2 q{p.pos.x + std::cos(a) * d, p.pos.y + std::sin(a) * d};
                star(q, (12.f + rnd() * 8.f) * (1.f - t * 0.8f), t * 3.f + a, withAlpha(i % 3 == 0 ? Color{255, 230, 90, 255} : tint, 1.f - t));
            }
        }
    }
}

int FxView::inFlight(VehicleId v) const {
    int n = 0;
    for (const Flight& f : flights_)
        if (f.vehicle == v && c_.renderTick < f.end) ++n;
    return n;
}

void FxView::drawToasts() {
    const double now = c_.renderTick, life = c_.timing.toastSeconds * kTicksPerSecond;
    toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(), [&](const Toast& t) { return now - t.start > life; }),
                  toasts_.end());
    // over the plaza band between the stalls and the lane, far from the HUD. A skinned pill
    // (D37 #5): pops in (rises and grows), fades out at the end.
    float y = (c_.layout().stallRowY + c_.layout().laneY) * 0.5f + 30.f;
    for (auto it = toasts_.rbegin(); it != toasts_.rend(); ++it, y -= 92.f) {
        const float age = static_cast<float>((now - it->start) / life);
        const float in = clamp01(age / 0.12f), a = age > 0.8f ? (1.f - age) / 0.2f : clamp01(age / 0.06f);
        const float sc = 0.7f + 0.3f * easeOutBack(in), rise = 18.f * (1.f - easeOutCubic(in));
        const float size = 38.f * sc;
        const float iconW = it->icon ? 46.f * sc : 0.f;
        const TextBox box = measureVisible(c_.zh(), it->text.c_str(), size, 2);
        const float w = box.width + iconW + 72.f * sc, h = 76.f * sc, cy = y + rise;
        uiAlpha() = a;
        skin_.pill({540.f - w / 2 + 3, cy - h / 2 + 7, w - 6, h}, {40, 24, 10, 70});
        skin_.pill({540.f - w / 2, cy - h / 2, w, h});
        const float left = 540.f - (box.width + iconW) / 2;
        if (it->icon) {
            const Texture2D& t = c_.res.texture(it->icon);
            drawSpriteScaled(t, {left + 18.f * sc, cy}, 40.f * sc / static_cast<float>(std::max(t.width, t.height)));
        }
        drawTextCentered(c_.zh(), it->text.c_str(), {left + iconW + box.width / 2, cy}, size, 2, {110, 72, 40, 255});
        uiAlpha() = 1.f;
    }
}

} // namespace farm::view
