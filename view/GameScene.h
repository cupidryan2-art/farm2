#pragma once
// One playable game: World + GameModel + GameController + the views.
//
// Time: the scene owns the fixed-step clock. For every logic tick it first records each
// car's current pose as the "previous" pose, then calls GameController::stepOnce() (rules +
// EventBus), so the frame can interpolate between the last two ticks. The rules never see
// the view: events only start animations, and every animation is a function of renderTick.
//
//   real time : update(frameSeconds)  -> as many 1/60 s ticks as have elapsed x speed (max 8 x speed)
//   offline   : tick()                -> exactly one tick (replays, screenshots, recording)
//
// Speed (D42): x1 / x2 is a view setting. At x2 update() runs two logic ticks per 1/60 s of
// wall time; the rules never see the speed (same ticks, same commands, same result), so every
// game animation, being a function of renderTick, also plays twice as fast. Menus, popups and
// button springs run on the wall clock (uiClock) at any speed. The choice is a host preference
// ("pref_speed_x2") and part of a save.
//
// Pause (Phase 3): while a menu is open (pause / level select) the logic clock stops; update()
// and tick() only advance the UI clock that animates the menu. Every game animation is a
// function of renderTick, so it freezes with the game.
#include <functional>
#include <memory>
#include <string>

#include "core/controller/GameController.h"
#include "view/HudView.h"
#include "view/ResourceManager.h"
#include "view/UiEvents.h"

namespace farm::view {

class GameScene {
public:
    static std::unique_ptr<GameScene> create(ResourceManager& res, const std::string& levelId, IGameHost& host,
                                             std::string* error = nullptr);
    ~GameScene();

    void update(double frameSeconds);
    void tick();
    // D42: 1 or 2 logic ticks per 1/60 s in update(); also stored as the host preference.
    void setSpeed(int speed);
    int speed() const;
    // D40: while the app's ad dialog is open the logic clock waits (the countdown too).
    void setHeld(bool held);
    int revivesLeft() const;  // D40: revives left this level (shared by both fail causes)
    // Tests (x1 / x2 consistency): called right before every logic tick, whatever drives it.
    void onBeforeTick(std::function<void()> f);
    // Every rule event after each tick (the audio view, debugging aids).
    void onEvent(std::function<void(const GameEvent&)> f);
    // D44: presentation events (a menu / prop / pause button fired, x1 / x2 switched).
    void onUi(UiBus::Handler f);
    // Step 5 (video): the F1 panel shows this fps instead of the measured one (-1 = measured), so
    // two renders of one input file draw the same pixels.
    void setFpsLabel(int fps);
    // Offline playback: queue a recorded command (applied at the start of tick max(c.tick, now)).
    void submit(const Command& c);
    // Interpolation factor within the current tick for the next draw (offline: 1 = latest tick).
    void setAlpha(float alpha);
    void draw();

    void tap(Vec2f logical);              // a click / touch in logical coordinates (immediate)
    // Live pointer, every frame: buttons react on press (sink) and fire on release over the same
    // button; cars, "+", and prop targets react on press.
    void pointer(Vec2f logical, bool down);
    // Offline playback through the input path: click the middle of car v where it is drawn now.
    // Returns false if the click would not land on v (another car on top, or not tappable).
    bool tapVehicleOnScreen(VehicleId v);
    SceneRequest takeRequest();           // Retry / NextLevel / GoLevel / Save / Load for the app
    std::string requestedLevel() const;   // GoLevel: the chosen level
    void setPaused(bool paused);          // opens / closes the pause menu
    bool paused() const;
    void toast(const std::string& key);   // a short message (strings_zh.json key)
    // D31 prop explanation panel: the centre of its action button ("use" / "watch an ad"), or
    // (-1, -1) while it is closed (offline playback, monkey); openPropInfo() opens it (screenshots).
    Vec2f propInfoAction() const;
    void openPropInfo(int prop);

    // Save / load the whole game (snapshot + input so far + prop count shown on the win panel).
    // loadState() resets the views (cars snap to the loaded poses) and closes the menu.
    nlohmann::json saveState() const;
    bool loadState(const nlohmann::json& j, std::string* error = nullptr);

    // Every command this game received (GameController recording): a replay of the game.
    const Replay& recording() const;

    bool debug = false;
    int debugPanel = 0;  // F2 (step 5): where the F1 text panel goes: 0 bottom, 1 top, 2 debug lines only
    const GameModel& model() const;
    const std::string& levelId() const;
    std::string nextLevelId() const;     // "" if there is none

private:
    GameScene();
    struct Impl;
    std::unique_ptr<Impl> d_;
};

} // namespace farm::view
