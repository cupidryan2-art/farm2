#pragma once
// Ground, track, fruit rings (with refill moves) and the "x/5 +" sign.
#include <functional>
#include <unordered_map>

#include "core/board/RefillPlanner.h"
#include "view/SceneContext.h"

namespace farm::view {

class BoardView {
public:
    explicit BoardView(SceneContext& ctx);
    ~BoardView();
    BoardView(const BoardView&) = delete;
    BoardView& operator=(const BoardView&) = delete;
    bool ok() const { return ok_; }

    // A committed refill: each moved fruit is shown travelling from its old cell to its new
    // one during [startTick, readyTick] (the core already placed it in the new cell).
    void onRefill(const RefillPlan& plan);
    void clearMoves() { moving_.clear(); }  // after a load: fruits are shown in their cells

    void drawGround();   // background, parking floor, lane, stall lines
    void drawTrack();    // route.png + faint direction chevrons
    void drawFruits();
    void drawSign();
    Rectangle plusRect() const;  // tap area of "+" (empty when the quota cannot grow)
    Vec2f fruitPosition(int ring, int index) const;

private:
    SceneContext& c_;
    void bakeGround();
    void bakeDecorations(const std::function<float()>& rnd);  // static ground (texture, lane, corridors, lot floor) rendered once
    TrackPath::Placement placement_;
    bool ok_ = false;
    RenderTexture2D ground_{};
    std::unordered_map<BlockId, RefillMove> moving_;  // fruit id -> its move
};

} // namespace farm::view
