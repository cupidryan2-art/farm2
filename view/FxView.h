#pragma once
// Transient effects driven by EventBus notifications: collected fruits flying into their car's cargo bed,
// toasts ("车位已满", "前方有车挡住了"). Phase 2a: straight-line flight, plain toast.
#include <string>
#include <vector>

#include "core/game/GameTypes.h"
#include "view/SceneContext.h"
#include "view/Skin.h"

namespace farm::view {

class VehicleView;

class FxView {
public:
    FxView(SceneContext& ctx, const VehicleView& vehicles) : c_(ctx), vehicles_(vehicles), skin_(ctx.res) {}

    void onEvent(const GameEvent& e);
    void toast(const std::string& text, double atTick, const char* icon = nullptr);

    void drawFlights();  // above the cars
    void drawBursts();   // particles: a fruit lands on a roof, a car becomes full
    void drawToasts();   // above everything but panels
    bool busy() const { return !flights_.empty(); }
    int inFlight(VehicleId v) const;

private:
    struct Flight {
        VehicleId vehicle;
        ColorId color;
        Vec2f from;
        float size;
        double start, end;  // ticks
        int slot;           // n-th fruit of this car (0 = first)
    };
    struct Burst {      // deterministic particles, a function of renderTick since `start`
        VehicleId vehicle;
        int slot;       // n-th fruit (landing burst) or -1 (the car became full: around the car)
        ColorId color;
        double start;   // ticks
    };
    std::vector<Burst> bursts_;
    struct Toast {
        std::string text;
        double start;
        const char* icon;  // assets/ui sprite on the left, or null
    };
    SceneContext& c_;
    const VehicleView& vehicles_;
    std::vector<Flight> flights_;
    std::vector<Toast> toasts_;
    Skin skin_;
};

} // namespace farm::view
