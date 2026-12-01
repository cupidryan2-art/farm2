#pragma once
// Plain types shared by the gameplay core: vehicle state machine, commands (player intents),
// events (notifications for the view; rules never wait for them), timing.
#include <cstdint>
#include <string>
#include <vector>

#include "core/board/BoardModel.h"
#include "core/common/Types.h"

namespace farm {

// FARM2_PLAN.md 2: InParking -> ToEntrance -> OnTrack -> { Leaving -> Gone | ToSlot -> Parked -> ToEntrance ... }
// plus Stashed (claw prop). "Bumping" is presentation only and never a state.
enum class VehicleState : uint8_t { InParking, ToEntrance, OnTrack, Leaving, Gone, ToSlot, Parked, Stashed };
const char* nameOf(VehicleState s);

enum class RouteKind : uint8_t { None, LotExit, StallToMerge, DivertToStall, Lift };

enum class Outcome : uint8_t { Playing, Win, Fail };
// Why a game failed (RULES.md): no move left at rest, or the time ran out (D40).
enum class FailCause : uint8_t { None, Deadlock, Timeout };
const char* nameOf(FailCause c);

enum class CommandType : uint8_t {
    TapLotCar,      // dispatch a parked-lot car
    TapStallCar,    // send a waiting car around again
    TapStash,       // bring the stashed car back (needs a free quota)
    ExpandSlots,    // "+" approved by the host
    Revive,         // after a fail (D40, shared limit per level): timeout -> +time, deadlock -> +1 slot
    PropUfo,        // lift a lot car to the entrance, ignoring blockers
    PropClaw,       // move a waiting car to the stash, freeing its quota
    PropShuffle,    // recolor the lot (capacity per color preserved)
};
const char* nameOf(CommandType t);

struct Command {
    Tick tick = 0;  // applied at the start of this tick
    CommandType type = CommandType::TapLotCar;
    VehicleId target = kInvalidId;
};

enum class EventType : uint8_t {
    Dispatched,        // a = stall bound
    Bumped,            // a = blocking vehicle (view: drive to the blocker, bounce back);
                       // c = 1 if the car was still bouncing from an earlier tap (the view keeps
                       // the running bounce). D40: a blocked tap costs nothing but time.
    SlotsFull,         // tap refused: no free quota
    NotWaiting,        // tap on something that cannot move now
    StateChanged,      // a = old state, b = new state
    Merged,            // entered the track
    FruitCollected,    // a = fruit id, b = column, c = color; t = exact contact time (tick fraction)
    RefillCommitted,   // a = moves, b = moves from the supply pool (D39), c = fallback moves along the ring (D52); plan via RuleEngine::drainRefills
    QuotaChanged,      // a = used, b = capacity
    Gone,              // drove off screen; quota released
    StashChanged,      // a = vehicle in the stash (or -1)
    LotShuffled,
    OutcomeChanged,    // a = Outcome, b = FailCause
    PropUsed,          // D44: a prop was applied (a = 0 UFO, 1 claw, 2 shuffle: PropType order); before the events it causes
    TimerTick,         // D44: the countdown passed a whole second in its last 10 s (a = seconds left)
};

struct RefillPlan;  // fwd (RefillPlanner.h)

struct GameEvent {
    EventType type = EventType::StateChanged;
    Tick tick = 0;
    VehicleId vehicle = kInvalidId;
    int a = 0, b = 0, c = 0;
    double t = 0.0;
};

struct LogicTiming {
    float trackSpeed = 9.f;      // px per tick on the track
    float offTrackSpeed = 9.f;   // px per tick on routes
    float reverseSpeed = 4.5f;   // px per tick while reversing out of a stall
    float minGap = 14.f;         // bumper-to-bumper gap kept between moving cars
    int refillMoveTicks = 18;
    int refillWaveGapTicks = 6;
    int supplyMoveTicks = 30;  // D39: a supply fruit's flight in from off screen
    // A blocked tap starts a bounce of this many ticks; tapping the same car again while it
    // still bounces does not restart it.
    int bumpTicks = 18;
};
bool loadLogicTiming(const std::string& animConfigPath, LogicTiming& out, std::string* error = nullptr);

} // namespace farm
