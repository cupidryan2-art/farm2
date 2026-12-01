#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "core/controller/GameController.h"

namespace farm {

const char* nameOf(PropType p) {
    switch (p) {
        case PropType::Ufo: return "ufo";
        case PropType::Claw: return "claw";
        case PropType::Shuffle: return "shuffle";
    }
    return "?";
}

bool UfoProp::canUse(const RuleEngine& r, VehicleId t) const {
    const auto& m = r.model();
    return m.propsAllowed() && t >= 0 && t < static_cast<VehicleId>(m.vehicles.size()) &&
           m.vehicles[static_cast<size_t>(t)].state == VehicleState::InParking && m.slots.hasFree();
}

bool ClawProp::canUse(const RuleEngine& r, VehicleId t) const {
    const auto& m = r.model();
    return m.propsAllowed() && m.stash == kInvalidId && t >= 0 &&
           t < static_cast<VehicleId>(m.vehicles.size()) && m.vehicles[static_cast<size_t>(t)].state == VehicleState::Parked;
}

bool ShuffleProp::canUse(const RuleEngine& r, VehicleId) const {
    const auto& m = r.model();
    int parked = 0;
    for (const auto& pc : m.lot.cars())
        if (m.vehicles[static_cast<size_t>(pc.id)].state == VehicleState::InParking) ++parked;
    return m.propsAllowed() && parked >= 2;
}

GameController::GameController(const World& world, GameModel& model, IGameHost& host)
    : model_(model), host_(host), rules_(world, model) {
    props_[static_cast<size_t>(PropType::Ufo)] = std::make_unique<UfoProp>();
    props_[static_cast<size_t>(PropType::Claw)] = std::make_unique<ClawProp>();
    props_[static_cast<size_t>(PropType::Shuffle)] = std::make_unique<ShuffleProp>();
    recording_.level = world.level.id;
}

void GameController::submit(Command c) {
    c.tick = model_.tick;  // applied at the start of the next tick
    recording_.commands.push_back(c);
    rules_.submit(c);
}

void GameController::tapVehicle(VehicleId v) {
    if (v < 0 || v >= static_cast<VehicleId>(model_.vehicles.size())) return;
    switch (model_.vehicles[static_cast<size_t>(v)].state) {
        case VehicleState::InParking: submit({0, CommandType::TapLotCar, v}); break;
        case VehicleState::Parked: submit({0, CommandType::TapStallCar, v}); break;
        case VehicleState::Stashed: submit({0, CommandType::TapStash, v}); break;
        default: break;  // moving cars ignore taps
    }
}

void GameController::tapPlus() {
    if (model_.slots.capacity() >= model_.slots.maxCapacity()) return;
    host_.requestExtraSlot([this](bool granted) {
        if (granted) submit({0, CommandType::ExpandSlots, kInvalidId});
    });
}

bool GameController::useProp(PropType p, VehicleId target) {
    const IPropHandler& h = *props_[static_cast<size_t>(p)];
    if (!h.canUse(rules_, target) || !host_.consumeProp(p)) return false;
    submit(h.command(0, target));
    host_.track("prop_used", {{"prop", nameOf(p)}});
    return true;
}

void GameController::requestRevive() {
    if (model_.outcome != Outcome::Fail || model_.stats.revives >= rules_.world().level.maxRevives) return;
    host_.requestRevive([this](bool granted) {
        if (granted) submit({0, CommandType::Revive, kInvalidId});
    });
}

void GameController::requestPropAd(PropType p, std::function<void(bool)> done) {
    host_.requestPropAd(p, [this, p, done = std::move(done)](bool granted) {
        if (granted) host_.track("prop_ad", {{"prop", nameOf(p)}});
        if (done) done(granted);
    });
}

void GameController::publishEvents() {
    for (const auto& e : rules_.drainEvents()) bus_.publish(e);
    if (model_.outcome != reported_) {
        reported_ = model_.outcome;
        if (reported_ != Outcome::Playing) host_.onOutcome(reported_);
    }
}

void GameController::stepOnce() {
    rules_.step();
    publishEvents();
}

void GameController::update(double dt) {
    if (paused_) return;  // logic ticks frozen; the view freezes its animations too
    accumulator_ += dt;
    const double tick = 1.0 / kTicksPerSecond;
    int guard = 0;
    while (accumulator_ >= tick && guard++ < 8) {  // at most 8 ticks per frame (no spiral of death)
        accumulator_ -= tick;
        stepOnce();
    }
    if (guard >= 8) accumulator_ = 0.0;
}

bool GameController::load(const nlohmann::json& snapshot, std::string* error) {
    GameModel m;
    if (!loadSnapshot(snapshot, m, error)) return false;
    model_ = std::move(m);
    rules_.rebuildRoutes();
    rules_.drainEvents();
    rules_.drainRefills();
    reported_ = model_.outcome;
    accumulator_ = 0.0;
    return true;
}

} // namespace farm
