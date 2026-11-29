#pragma once
// HUD: title pill, pause button (Phase 3), prop bar (display only until Phase 3), and the
// win / fail panel with its buttons.
#include <string>
#include <vector>

#include "core/controller/IGameHost.h"
#include "view/SceneContext.h"

namespace farm::view {

enum class SceneRequest : uint8_t { None, Retry, NextLevel };

struct PanelButton {
    Rectangle rect;
    std::string label;
    SceneRequest action;
    bool primary;
};

class HudView {
public:
    HudView(SceneContext& ctx, const IGameHost& host, int levelNumber, bool hasNextLevel)
        : c_(ctx), host_(host), levelNumber_(levelNumber), hasNext_(hasNextLevel) {}

    void drawTopBar();
    void drawProps();
    // Result panel once the outcome is decided (after a short delay so the last fruit lands).
    void drawResult();
    std::vector<PanelButton> resultButtons() const;  // empty while playing / before it shows

private:
    bool resultVisible() const;
    void drawPropIcon(int which, Vector2 c);

    SceneContext& c_;
    const IGameHost& host_;
    int levelNumber_;
    bool hasNext_;
};

} // namespace farm::view
