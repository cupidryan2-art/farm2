#pragma once
// Everything the gameplay core needs from the app it is embedded in (FARM2_PLAN.md 0.3 #8):
// prop inventory (the player's, kept across levels: D31), "+" / revive / prop approval (ads,
// shop, ...), result screens, analytics, small player preferences.
// Approvals are asynchronous: the controller turns an approval into a Command for the next
// logic tick, so the rules never block on the host.
#include <cstdint>
#include <functional>
#include <map>
#include <string>

#include "core/game/GameTypes.h"

namespace farm {

enum class PropType : uint8_t { Ufo, Claw, Shuffle };
inline constexpr int kPropTypeCount = 3;
const char* nameOf(PropType p);

class IGameHost {
public:
    virtual ~IGameHost() = default;
    virtual int propCount(PropType type) const = 0;
    virtual bool consumeProp(PropType type) = 0;                        // false: none left
    virtual void requestExtraSlot(std::function<void(bool granted)> done) = 0;
    virtual void requestRevive(std::function<void(bool granted)> done) = 0;
    // D31: props are earned by watching an ad; on `granted` the host has already added one.
    virtual void requestPropAd(PropType type, std::function<void(bool granted)> done) = 0;
    virtual void onOutcome(Outcome outcome) = 0;
    virtual void track(const std::string& event, const std::map<std::string, std::string>& params) = 0;
    // Player preferences kept by the app (e.g. "prop_info_seen_ufo"); never part of a game state.
    virtual bool flag(const std::string& /*key*/) const { return false; }
    virtual void setFlag(const std::string& /*key*/) {}
    virtual void clearFlag(const std::string& /*key*/) {}
};

} // namespace farm
