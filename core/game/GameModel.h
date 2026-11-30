#pragma once
// The complete mutable state of one game. Everything the rules need is in here, so a
// Snapshot of this struct is a full save game (vehicles mid-drive, refills in flight, RNG).
#include <string>
#include <vector>

#include "core/board/BoardModel.h"
#include "core/common/Rng.h"
#include "core/common/Vec2f.h"
#include "core/game/GameTypes.h"
#include "core/game/SlotManager.h"
#include "core/parking/ParkingLot.h"

namespace farm {

struct World;

struct Vehicle {
    VehicleId id = kInvalidId;
    VehicleSize size = VehicleSize::Medium;
    ColorId color = kInvalidColor;
    int capacity = 0;
    int load = 0;
    VehicleState state = VehicleState::InParking;
    RouteKind route = RouteKind::None;  // which route `s` refers to (None: the track)
    int stall = -1;                     // bound stall while holding a quota
    ParkingCar lotPose;                 // where it was parked (LotExit route start, view)
    float s = 0.f;                      // arc length on its route, or on the track
    int laps = 0;                       // completed loops
    bool waiting = false;               // at the end of a route, waiting for a gap to merge
    // D15 conflict-zone reservation (off-track routes)
    float holdUntil = 0.f;              // keep the zones of [s, holdUntil] (whole reversing manoeuvre)
    Tick requestTick = -1;              // since when it waits for zones (-1: not waiting)
    Vec2f liftFrom;                     // start of a Lift route (UFO: its lot spot; stash: the island)
    Tick bumpUntil = -1;                // a blocked tap's bounce runs until this tick (hearts rule)

    bool full() const { return load >= capacity; }
    bool moving() const {
        return state == VehicleState::ToEntrance || state == VehicleState::OnTrack || state == VehicleState::Leaving ||
               state == VehicleState::ToSlot;
    }
};

// Results panel statistics, kept by the rules (so every path counts: taps, ads, replays, saves).
struct GameStats {
    int propsUsed = 0;  // prop commands the rules applied (a rejected one does not count)
    int revives = 0;    // revives the rules applied
};

struct GameModel {
    std::string levelId;
    Tick tick = 0;
    Rng rng{1};
    BoardModel board;
    ParkingLot lot;
    std::vector<Vehicle> vehicles;  // index == id
    SlotManager slots;
    VehicleId stash = kInvalidId;
    Outcome outcome = Outcome::Playing;
    FailCause failCause = FailCause::None;  // set together with outcome == Fail
    int hearts = 3;                 // RULES.md hearts: a blocked tap costs one, 0 = fail at once
    bool reviveUsed = false;        // one revive per game, shared by both fail causes
    std::vector<Command> pending;   // submitted, not yet applied
    int peakQuota = 0;              // statistics: most quotas held at once
    GameStats stats;                // statistics: results panel
    std::vector<VehicleId> zoneHolder;  // D15: per conflict zone, the car holding it (or kInvalidId)

    // Props may be used while playing, and may rescue a deadlock fail (D23); a hearts fail is
    // only undone by the revive (the player has to pay for the mistaps).
    bool propsAllowed() const {
        return outcome == Outcome::Playing || (outcome == Outcome::Fail && failCause == FailCause::Deadlock);
    }
};

// Fresh game for the world's level: board from the level rings, lot from the generator.
bool newGame(const World& world, GameModel& out, std::string* error = nullptr);

} // namespace farm
