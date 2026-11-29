#pragma once
// HUD: level pill + pause button (Phase 3), the prop bar (normal / disabled / active), the
// prop-selection banner, and the win / fail panels (pop-in, confetti, stats, 3D buttons).
#include <array>
#include <string>
#include <vector>

#include "core/controller/IGameHost.h"
#include "view/DrawUtil.h"
#include "view/SceneContext.h"

namespace farm::view {

enum class SceneRequest : uint8_t { None, Retry, NextLevel, Revive, UseProps, Resume, Levels, Back, GoLevel, Save, Load,
                                    PropAd, PropUse };
// Menus drawn over a paused game (Phase 3); PropInfo = the prop explanation panel (D31).
enum class Overlay : uint8_t { None, Pause, Levels, PropInfo };
struct LevelEntry {
    std::string id, name;
};
enum class PropUi : uint8_t { Normal, Disabled, Active };

struct PanelButton {
    Rectangle rect;
    std::string label;
    SceneRequest action;
    int style;          // 0 green, 1 cream, 2 blue
    std::string level;  // GoLevel: the level id
    std::string icon;   // optional sprite (assets/ui) left of the label
    bool ad = false;    // the action is an ad: the ad mark sits on the button's corner
};

class HudView {
public:
    HudView(SceneContext& ctx, const IGameHost& host, int levelNumber, bool hasNextLevel)
        : c_(ctx), host_(host), levelNumber_(levelNumber), hasNext_(hasNextLevel) {}

    void drawTopBar(bool pausePressed = false);
    // Hearts (RULES.md hearts rule), animations only: a lost heart shatters in the top bar and a
    // "-1" heart rises from the car that was tapped; a revive refills them with a pop.
    void onHeartLost(double tick, int index, Vec2f carPos);
    void onHeartsRestored(double tick);
    void clearFx() { lost_.clear(); restoredAt_ = -1e9; }
    void drawHeartPops();     // above the cars
    Vec2f shake() const;      // screen shake offset after a lost heart (view only)
    Rectangle pauseRect() const;
    void setLevels(std::vector<LevelEntry> levels) { levels_ = std::move(levels); }
    void setPropInfo(int which) { propInfo_ = which; }
    int propInfo() const { return propInfo_; }
    // Pause / level-select menu; `seconds` = wall time since it opened (the game clock is frozen).
    void drawOverlay(Overlay o, float seconds, int pressedButton);
    std::vector<PanelButton> overlayButtons(Overlay o) const;
    Rectangle propRect(int i) const;
    // pressed: index of the prop button under a held pointer (-1 none); press in [0, 1]
    void drawProps(const std::array<PropUi, 3>& states, int pressed);
    void drawBanner(const std::string& text, float pulse);
    // L1 tutorial: a pointing hand whose fingertip taps `tip` (t = ticks, drives the tap loop).
    void drawHand(Vec2f tip, float t);

    // Result panel once the outcome is decided (after a short delay so the last fruit lands).
    void drawResult(int pressedButton);
    std::vector<PanelButton> resultButtons() const;  // empty while playing / hidden
    void setHidden(bool hidden) { hidden_ = hidden; }
    bool hidden() const { return hidden_; }
    void setPropsUsed(int n) { propsUsed_ = n; }

private:
    bool resultVisible() const;
    float popScale() const;
    void drawPropIcon(int which, Vector2 c, float alpha, float size = 84.f);
    void drawPropDemo(int which, Rectangle box, float seconds);  // looping usage sketch (D31)
    void drawMiniCar(const char* colorKey, Vector2 c, float height, float rotationDeg = 0.f, float squashX = 1.f,
                     Color tint = WHITE);
    void drawHearts();
    Vector2 heartCenter(int i) const;
    void drawConfetti(float t);
    void drawButtons(const std::vector<PanelButton>& buttons, int pressedButton);
    void drawPanelFrame(float top, float bottom, const std::string& title, const ButtonStyle& ribbon, Color titleEdge);
    void drawStatCard(Rectangle r, const std::string& label, const std::string& value, Color accent, const char* icon = nullptr);

    SceneContext& c_;
    const IGameHost& host_;
    int levelNumber_;
    bool hasNext_;
    bool hidden_ = false;
    int propsUsed_ = 0;
    std::vector<LevelEntry> levels_;
    int propInfo_ = 0;
    struct LostHeart {
        double start;  // tick
        int index;
        Vec2f car;
    };
    std::vector<LostHeart> lost_;
    double restoredAt_ = -1e9;
};

} // namespace farm::view
