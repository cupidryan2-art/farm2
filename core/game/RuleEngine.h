#pragma once
// The rules, advanced one fixed logic tick at a time (60 per second). Every timing that
// matters to the rules lives here (movement, contacts, readyTick, leaving): the view only
// interpolates and plays events, and nothing here waits for an animation callback.
//
// Per tick:
//   1. apply the commands submitted for this tick (in submission order)
//   2. move track cars (front to back, keeping the gap), then route cars (geometric spacing)
//   3. resolve contacts in exact contact-time order (ties: vehicle id)
//   4. a car leaving the loop section ends a "round": plan + commit a refill if ring 0 has holes
//   5. time limit (D40: one tick less while Playing), then the outcome: win as soon as the
//      board is clear (before the timeout in the same tick); a timeout fails at once; the
//      deadlock fail only when everything is at rest
#include <vector>

#include "core/board/RefillPlanner.h"
#include "core/common/Obb.h"
#include "core/game/GameModel.h"
#include "core/game/World.h"

namespace farm {

struct Contact {
    double time;   // tick + fraction of the tick when the car passes the column
    VehicleId vehicle;
    int column;
};

// Arbitration order for contacts in one tick: exact contact time, then vehicle id.
void orderContacts(std::vector<Contact>& contacts);

class RuleEngine {
public:
    RuleEngine(const World& world, GameModel& model);

    // Queue a player intent; applied at the start of tick max(cmd.tick, now).
    void submit(Command cmd);
    void step();
    void run(int ticks);

    // At rest: nothing moving, every fruit settled, no pending command.
    bool quiescent() const;
    // Runs until quiescent or the outcome changes or maxTicks elapse; returns ticks run.
    int runUntilQuiet(int maxTicks = 60 * 120);

    std::vector<GameEvent> drainEvents();
    std::vector<RefillPlan> drainRefills();
    const std::vector<Contact>& lastContacts() const { return lastContacts_; }

    // Queries (view, controller, tests)
    bool canDispatch(VehicleId v) const;
    Vec2f position(VehicleId v) const;
    Vec2f heading(VehicleId v) const;
    const Route* route(VehicleId v) const;
    std::vector<VehicleId> parkedUseful() const;  // waiting cars whose color is on ring 0
    bool deadlocked() const;                      // the fail rule, evaluated on the current state
    bool airborne(VehicleId v) const;             // carried by the UFO / claw right now

    const World& world() const { return world_; }
    GameModel& model() { return m_; }
    const GameModel& model() const { return m_; }

    // Rebuilds cached routes after the model was replaced (snapshot load).
    void rebuildRoutes();

    // Car body on screen at a pose (layout carSize), optionally grown by `grow` px on every side.
    Obb body(const Vehicle& v, Vec2f pos, Vec2f heading, float grow = 0.f) const;
    Obb body(VehicleId id) const;

    // Collection for this tick's contacts in arbitration order (orderContacts): a car takes the
    // fruit under it if it is not full, the fruit is ready and has its color. step() calls it with
    // the contacts moveTrack found; it is public so tests can feed hand-made contact lists.
    void resolveContacts(std::vector<Contact>& contacts);

private:
    void apply(const Command& c);
    void setState(Vehicle& v, VehicleState s);
    void startRoute(Vehicle& v, RouteKind kind);
    void moveTrack(std::vector<Contact>& contacts, bool& loopExited);
    void moveRoutes();
    // D15: true if `v` at the given pose would touch (minGap included) the body of another
    // moving car that lies ahead in the direction of motion.
    bool bodyBlocked(const Vehicle& v, Vec2f from, Vec2f pos, Vec2f heading, Vec2f moveDir) const;
    bool mergeGapFree(const Vehicle& v) const;
    // Conflict zones the car's route touches on [a, b] (precomputed spans per route).
    std::vector<int> zonesOn(VehicleId id, float a, float b) const;
    // Lowest route s at which a zone not in `held` is entered after `from` (or +inf).
    float nextUnheldZoneS(VehicleId id, float from, float to) const;
    void releaseZones(Vehicle& v, bool all);
    void computeZoneSpans(VehicleId id);
    void refillIfNeeded();
    void release(Vehicle& v);
    void evaluateOutcome();
    void bumpBlocked(Vehicle& v, const std::vector<VehicleId>& blockers);
    void emit(EventType t, VehicleId v = kInvalidId, int a = 0, int b = 0, int c = 0, double time = 0.0);
    float len(const Vehicle& v) const { return world_.carLength(v.size); }

    const World& world_;
    GameModel& m_;
    std::vector<Route> routes_;  // per vehicle id, valid while v.route != None
    struct ZoneSpan { int zone; float sIn, sOut; };
    std::vector<std::vector<ZoneSpan>> zoneSpans_;  // per vehicle id: route s-intervals inside each zone
    std::vector<GameEvent> events_;
    std::vector<RefillPlan> refills_;
    std::vector<Contact> lastContacts_;
};

} // namespace farm
