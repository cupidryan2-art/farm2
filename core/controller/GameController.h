#pragma once
// Turns player intents into Commands, advances the rules with a fixed 60 Hz step (decoupled
// from the frame rate), records every command (replay) and publishes events on the EventBus.
#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "core/controller/EventBus.h"
#include "core/controller/PropHandlers.h"
#include "core/game/RuleEngine.h"
#include "core/game/Snapshot.h"

namespace farm {

class GameController {
public:
    GameController(const World& world, GameModel& model, IGameHost& host);

    // intents
    void tapVehicle(VehicleId v);         // lot car -> dispatch, waiting car -> go again, stash -> back
    void tapPlus();                       // "+": ask the host for an extra slot
    bool useProp(PropType p, VehicleId target = kInvalidId);
    void requestRevive();
    // D31: watch an ad for one prop of type p (the host adds it); `done(granted)` afterwards.
    void requestPropAd(PropType p, std::function<void(bool granted)> done);
    // Playback of a recorded command: recorded again and queued for the next tick, so a replayed
    // (or loaded and continued) game's recording is still the full input.
    void replay(const Command& c) { submit(c); }

    // time
    void update(double dtSeconds);        // runs as many 1/60 s ticks as have elapsed
    void stepOnce();                      // exactly one tick (tests, recording)
    double interpolation() const { return accumulator_ * kTicksPerSecond; }  // 0..1 within the tick
    void setPaused(bool p) { paused_ = p; }
    bool paused() const { return paused_; }

    // save / load (complete state)
    nlohmann::json save() const { return saveSnapshot(model_); }
    bool load(const nlohmann::json& snapshot, std::string* error = nullptr);

    EventBus& bus() { return bus_; }
    const RuleEngine& rules() const { return rules_; }
    RuleEngine& rules() { return rules_; }
    const Replay& recording() const { return recording_; }
    // After a load: the input that led to the saved state, so the recording stays a full replay.
    void setRecording(Replay r) { recording_ = std::move(r); }
    const IPropHandler& prop(PropType p) const { return *props_[static_cast<size_t>(p)]; }

private:
    void submit(Command c);
    void publishEvents();

    GameModel& model_;
    IGameHost& host_;
    RuleEngine rules_;
    EventBus bus_;
    std::array<std::unique_ptr<IPropHandler>, kPropTypeCount> props_;
    Replay recording_;
    double accumulator_ = 0.0;
    bool paused_ = false;
    Outcome reported_ = Outcome::Playing;
};

} // namespace farm
