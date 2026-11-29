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
            const double dur = c_.timing.ticks(c_.timing.fruitFlightSeconds);
            const int slot = c_.model.vehicles[static_cast<size_t>(e.vehicle)].load - 1;  // load already counts it
            flights_.push_back({e.vehicle, static_cast<ColorId>(e.c), cell.center, c_.world.rings.fruitSize(0), e.t, e.t + dur, slot});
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
        // parabola to the roof slot it lands on; the landing point follows the moving car
        const Vec2f to = vehicles_.roofSlot(f.vehicle, f.slot);
        const Vec2f p = lerp(f.from, to, t) + Vec2f{0.f, -4.f * c_.timing.fruitFlightArc * t * (1.f - t)};
        const Texture2D& tex = c_.res.texture("fruits/fruit_" + c_.world.colors.fruits[static_cast<size_t>(f.color)] + ".png");
        const float land = c_.timing.roofFruitSize / f.size;
        const float size = f.size * (1.f + (land - 1.f) * t);
        DrawEllipse(static_cast<int>(lerp(f.from, to, t).x), static_cast<int>(lerp(f.from, to, t).y + 10), size * 0.35f,
                    size * 0.12f, {40, 30, 20, static_cast<unsigned char>(50 * (1.f - t))});
        drawSpriteScaled(tex, rv(p), size / static_cast<float>(std::max(tex.width, tex.height)));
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
