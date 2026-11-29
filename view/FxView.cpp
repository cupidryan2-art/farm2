#include "view/FxView.h"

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
            const double dur = c_.timing.fruitFlightSeconds * kTicksPerSecond;
            flights_.push_back({e.vehicle, static_cast<ColorId>(e.c), cell.center, c_.world.rings.fruitSize(0), e.t, e.t + dur});
            break;
        }
        case EventType::SlotsFull: toast(c_.str("slots_full"), static_cast<double>(e.tick)); break;
        case EventType::Bumped: toast(c_.str("blocked"), static_cast<double>(e.tick)); break;
        default: break;
    }
}

void FxView::toast(const std::string& text, double atTick) {
    if (!toasts_.empty() && toasts_.back().text == text && atTick - toasts_.back().start < 20.0) {
        toasts_.back().start = atTick;  // repeated tap: keep one toast, restart its timer
        return;
    }
    toasts_.push_back({text, atTick});
    if (toasts_.size() > 2) toasts_.erase(toasts_.begin());
}

void FxView::drawFlights() {
    const double now = c_.renderTick;
    flights_.erase(std::remove_if(flights_.begin(), flights_.end(), [&](const Flight& f) { return now >= f.end; }),
                   flights_.end());
    for (const Flight& f : flights_) {
        const float t = clamp01(static_cast<float>((now - f.start) / (f.end - f.start)));
        const Pose car = vehicles_.pose(f.vehicle);
        const Vec2f to = car.visible ? car.pos : f.from;  // the landing point follows the car
        const Texture2D& tex = c_.res.texture("fruits/fruit_" + c_.world.colors.fruits[static_cast<size_t>(f.color)] + ".png");
        const float size = f.size * (1.f - 0.4f * t);
        drawSpriteScaled(tex, rv(lerp(f.from, to, t)), size / static_cast<float>(std::max(tex.width, tex.height)));
    }
}

void FxView::drawToasts() {
    const double now = c_.renderTick, life = c_.timing.toastSeconds * kTicksPerSecond;
    toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(), [&](const Toast& t) { return now - t.start > life; }),
                  toasts_.end());
    // over the plaza band between the stalls and the lane, far from the HUD
    float y = (c_.layout().stallRowY + c_.layout().laneY) * 0.5f + 30.f;
    for (auto it = toasts_.rbegin(); it != toasts_.rend(); ++it, y -= 86.f) {
        const float age = static_cast<float>((now - it->start) / life);
        const float a = age > 0.8f ? (1.f - age) / 0.2f : 1.f;
        const TextBox box = measureVisible(c_.zh(), it->text.c_str(), 40, 2);
        const float w = box.width + 64.f;
        DrawRectangleRounded({540.f - w / 2, y - 34.f, w, 68.f}, 0.6f, 10, withAlpha({50, 40, 32, 255}, 0.82f * a));
        drawTextCentered(c_.zh(), it->text.c_str(), {540, y}, 40, 2, withAlpha(WHITE, a));
    }
}

} // namespace farm::view
