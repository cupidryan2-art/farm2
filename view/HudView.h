#pragma once
// HUD: level pill + pause button (Phase 3), the prop bar (normal / disabled / active), the
// prop-selection banner, and the win / fail panels (pop-in, confetti, stats, 3D buttons).
#include <array>
#include <string>
#include <vector>

#include "core/controller/IGameHost.h"
#include "view/DrawUtil.h"
#include "view/SceneContext.h"
#include "view/Skin.h"

namespace farm::view {

enum class SceneRequest : uint8_t { None, Retry, NextLevel, Revive, UseProps, Resume, Levels, Back, GoLevel, Save, Load,
                                    PropAd, PropUse, Home };
// Menus drawn over a paused game (Phase 3); PropInfo = the prop explanation panel (D31).
enum class Overlay : uint8_t { None, Pause, Levels, PropInfo };
struct LevelEntry {
    std::string id, name;
};
enum class PropUi : uint8_t { Normal, Disabled, Active };

// PanelButton::style
inline constexpr int kStyleGreen = 0, kStyleGray = 1, kStyleBlue = 2, kStyleOrange = 3, kStyleClose = 4;

struct PanelButton {
    Rectangle rect;
    std::string label;
    SceneRequest action;
    int style;          // kStyle*
    std::string level;  // GoLevel: the level id
    std::string icon;   // optional sprite (assets/ui) left of the label
    bool ad = false;    // the action is an ad: the ad mark sits on the button's corner
};

class HudView {
public:
    HudView(SceneContext& ctx, const IGameHost& host, int levelNumber, bool hasNextLevel)
        : c_(ctx), host_(host), levelNumber_(levelNumber), hasNext_(hasNextLevel), skin_(ctx.res) {}

    // Wall-clock seconds (menus and button springs animate while the game is paused).
    void setUiTime(double t) { uiTime_ = t; }
    // A button was released: it springs back (keys: kKeyResult + i, kKeyOverlay + i, kKeyProp + i, kKeyPause).
    void noteRelease(int key);
    static constexpr int kKeyResult = 100, kKeyOverlay = 200, kKeyProp = 300, kKeyPause = 400, kKeySpeed = 500;
    static constexpr double kCloseSeconds = 0.18;  // popups shrink and fade out
    // The result panel goes away (revive, "use props"): it shrinks and fades out.
    void beginResultClose();

    void drawTopBar(bool pausePressed = false);
    // Hearts (RULES.md hearts rule), animations only: a lost heart shatters in the top bar and a
    // "-1" heart rises from the car that was tapped; a revive refills them with a pop.
    void onHeartLost(double tick, int index, Vec2f carPos);
    void onHeartsRestored(double tick);
    void clearFx() { lost_.clear(); restoredAt_ = -1e9; }
    void drawHeartPops();     // above the cars
    Vec2f shake() const;      // screen shake offset after a lost heart (view only)
    Rectangle pauseRect() const;
    // D42: the x1 / x2 button left of the waiting stalls (layout speedButton); the tap area is
    // grown like the prop buttons' (props.hitMargin). live = false while a result panel is up.
    Rectangle speedRect() const;
    Rectangle speedHitRect() const;
    void drawSpeedButton(int speed, bool pressed, bool live);
    void setLevels(std::vector<LevelEntry> levels) { levels_ = std::move(levels); }
    void setPropInfo(int which) { propInfo_ = which; }
    int propInfo() const { return propInfo_; }
    // Pause / level-select menu; `seconds` = wall time since it opened (the game clock is frozen).
    // closeK in (0, 1): the menu is closing (shrinks and fades out); 0 = open.
    void drawOverlay(Overlay o, float seconds, int pressedButton, float closeK = 0.f);
    std::vector<PanelButton> overlayButtons(Overlay o) const;
    Rectangle propRect(int i) const;
    Rectangle propHitRect(int i) const;  // the tap area: propRect grown by layout props.hitMargin (D35)
    // pressed: index of the prop button under a held pointer (-1 none); press in [0, 1]
    void drawProps(const std::array<PropUi, 3>& states, int pressed);
    // A hint for this frame (tutorial, prop target, rescue mode): shown in the top bar in place
    // of the level title (D37 #4: the space below the bar belongs to the fruits), with an
    // optional icon (assets/ui) on its left. Call before drawTopBar, every frame it shows.
    void drawBanner(const std::string& text, float pulse, const char* icon = nullptr);
    // L1 tutorial: a pointing hand whose fingertip taps `tip` (t = ticks, drives the tap loop).
    void drawHand(Vec2f tip, float t);

    // Result panel once the outcome is decided (after a short delay so the last fruit lands).
    void drawResult(int pressedButton);
    std::vector<PanelButton> resultButtons() const;  // empty while playing / hidden
    void setHidden(bool hidden) { hidden_ = hidden; }
    bool hidden() const { return hidden_; }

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
    void drawButtons(const std::vector<PanelButton>& buttons, int pressedButton, int keyBase);
    void drawPanelFrame(float top, float bottom, const std::string& title);
    void drawStars(float cy, float t);
    std::vector<PanelButton> resultButtonsFor(Outcome o, FailCause cause) const;
    float resultTop(Outcome o) const;
    float overlayTop(Overlay o) const;
    float pressOf(int key, bool pressed) const;
    void drawStatCard(Rectangle r, const std::string& label, const std::string& value, Color accent, const char* icon = nullptr);

    SceneContext& c_;
    const IGameHost& host_;
    int levelNumber_;
    bool hasNext_;
    bool hidden_ = false;
    std::vector<LevelEntry> levels_;
    int propInfo_ = 0;
    std::string hint_, shownHint_;  // hint asked for this frame / the one being shown (fades)
    const char* hintIcon_ = nullptr;
    const char* shownIcon_ = nullptr;
    float hintPulse_ = 0.f, hintK_ = 0.f;  // hintK_: 0 = title, 1 = hint
    double hintTime_ = -1e9;
    Skin skin_;
    double uiTime_ = 0.0, releasedAt_ = -1e9, resultClosingAt_ = -1e9;
    int releasedKey_ = -1;
    Outcome shownOutcome_ = Outcome::Playing;  // what the result panel showed last (for its close)
    FailCause shownCause_ = FailCause::None;
    struct LostHeart {
        double start;  // tick
        int index;
        Vec2f car;
    };
    std::vector<LostHeart> lost_;
    double restoredAt_ = -1e9;
};

} // namespace farm::view
