#pragma once
// HUD: level pill + pause button (Phase 3), the prop bar (normal / disabled / active), the
// prop-selection banner, and the win / fail panels (pop-in, confetti, stats, 3D buttons).
#include <array>
#include <string>
#include <vector>

#include "core/controller/IGameHost.h"
#include "view/SceneContext.h"

namespace farm::view {

enum class SceneRequest : uint8_t { None, Retry, NextLevel, Revive, UseProps };
enum class PropUi : uint8_t { Normal, Disabled, Active };

struct PanelButton {
    Rectangle rect;
    std::string label;
    SceneRequest action;
    int style;  // 0 green, 1 cream, 2 blue
};

class HudView {
public:
    HudView(SceneContext& ctx, const IGameHost& host, int levelNumber, bool hasNextLevel)
        : c_(ctx), host_(host), levelNumber_(levelNumber), hasNext_(hasNextLevel) {}

    void drawTopBar();
    Rectangle propRect(int i) const;
    // pressed: index of the prop button under a held pointer (-1 none); press in [0, 1]
    void drawProps(const std::array<PropUi, 3>& states, int pressed);
    void drawBanner(const std::string& text, float pulse);

    // Result panel once the outcome is decided (after a short delay so the last fruit lands).
    void drawResult(int pressedButton);
    std::vector<PanelButton> resultButtons() const;  // empty while playing / hidden
    void setHidden(bool hidden) { hidden_ = hidden; }
    bool hidden() const { return hidden_; }
    void setPropsUsed(int n) { propsUsed_ = n; }

private:
    bool resultVisible() const;
    float popScale() const;
    void drawPropIcon(int which, Vector2 c, float alpha);
    void drawConfetti(float t);
    void drawStatCard(Rectangle r, const std::string& label, const std::string& value, Color accent);

    SceneContext& c_;
    const IGameHost& host_;
    int levelNumber_;
    bool hasNext_;
    bool hidden_ = false;
    int propsUsed_ = 0;
};

} // namespace farm::view
