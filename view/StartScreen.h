#pragma once
// Start screen (Phase 4 step 3) and the level transition (iris close -> title card -> open).
// View only: the app owns the flow (which scene is live, when a level is loaded).
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "core/common/Vec2f.h"
#include "view/HudView.h"
#include "view/ResourceManager.h"
#include "view/Skin.h"
#include "view/UiEvents.h"

namespace farm::view {

class StartScreen {
public:
    StartScreen(ResourceManager& res, nlohmann::json strings, std::vector<LevelEntry> levels);

    // seconds = wall time since the screen opened (the background keeps moving)
    void draw(double seconds);
    // Live pointer (logical coordinates): buttons sink on press and fire on release over the
    // same button. Returns the level to start ("" = nothing chosen yet).
    std::string pointer(Vec2f p, bool down, double now);
    std::string tap(Vec2f p);  // offline: an instant click
    void onUi(UiBus::Handler f) { ui_.subscribe(std::move(f)); }  // D44: a button fired (sound)

private:
    UiBus ui_;
    std::vector<PanelButton> buttons() const;
    std::string onButton(const PanelButton& b);
    const Font& zh() const;
    std::string str(const char* key) const;

    ResourceManager& res_;
    nlohmann::json strings_;
    std::vector<LevelEntry> levels_;
    Skin skin_;
    bool levelsPage_ = false;
    int pressed_ = -1;
    bool wasDown_ = false;
    double releasedAt_ = -1e9;
    int releasedIdx_ = -1;
    double now_ = 0.0;
};

// Iris transition between scenes: close (the screen goes dark through a shrinking circle), a
// title card while covered, open. The app swaps the scene when covered() first turns true.
class LevelTransition {
public:
    void start(double now, std::string title);
    bool active() const { return start_ >= 0.0; }
    // true once (the frame the screen is fully covered): load the next scene now
    bool takeSwap(double now);
    void draw(ResourceManager& res, double now);

    static constexpr double kClose = 0.32, kHold = 0.38, kOpen = 0.42;

private:
    double start_ = -1.0;
    bool swapped_ = false;
    std::string title_;
};

} // namespace farm::view
