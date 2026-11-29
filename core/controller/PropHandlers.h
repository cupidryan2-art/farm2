#pragma once
// Props behind one interface (IPropHandler): adding a prop = one new handler class + one
// registration line in GameController + inventory in the host (docs/EXTENSION_EXAMPLE.md).
// A handler only validates the target and produces a Command; the rules apply it in a tick.
#include <memory>

#include "core/controller/IGameHost.h"
#include "core/game/RuleEngine.h"

namespace farm {

class IPropHandler {
public:
    virtual ~IPropHandler() = default;
    virtual PropType type() const = 0;
    virtual bool needsTarget() const = 0;
    virtual bool canUse(const RuleEngine& rules, VehicleId target) const = 0;
    virtual Command command(Tick tick, VehicleId target) const = 0;
};

// UFO: lift any lot car (blockers ignored) to the track entrance; it still takes a quota.
class UfoProp final : public IPropHandler {
public:
    PropType type() const override { return PropType::Ufo; }
    bool needsTarget() const override { return true; }
    bool canUse(const RuleEngine& r, VehicleId t) const override;
    Command command(Tick tick, VehicleId t) const override { return {tick, CommandType::PropUfo, t}; }
};

// Claw: move a waiting car into the single stash, which does not count against the quota.
class ClawProp final : public IPropHandler {
public:
    PropType type() const override { return PropType::Claw; }
    bool needsTarget() const override { return true; }
    bool canUse(const RuleEngine& r, VehicleId t) const override;
    Command command(Tick tick, VehicleId t) const override { return {tick, CommandType::PropClaw, t}; }
};

// Shuffle: recolor the lot by the level RNG; every color keeps its total capacity.
class ShuffleProp final : public IPropHandler {
public:
    PropType type() const override { return PropType::Shuffle; }
    bool needsTarget() const override { return false; }
    bool canUse(const RuleEngine& r, VehicleId) const override;
    Command command(Tick tick, VehicleId) const override { return {tick, CommandType::PropShuffle, kInvalidId}; }
};

} // namespace farm
