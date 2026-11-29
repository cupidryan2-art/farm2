#pragma once
// Stand-in for the real app around the game (shop, ads, analytics). Phase 2a: every "+" /
// revive request is granted at once; Phase 2b shows a simulated ad dialog first.
#include <array>
#include <cstdio>

#include "core/controller/IGameHost.h"

namespace farm::app {

class FakeGameHost final : public IGameHost {
public:
    int propCount(PropType t) const override { return stock_[static_cast<size_t>(t)]; }
    bool consumeProp(PropType t) override {
        int& n = stock_[static_cast<size_t>(t)];
        if (n <= 0) return false;
        --n;
        return true;
    }
    void requestExtraSlot(std::function<void(bool)> done) override { done(true); }
    void requestRevive(std::function<void(bool)> done) override { done(true); }
    void onOutcome(Outcome o) override { std::printf("outcome: %s\n", o == Outcome::Win ? "win" : "fail"); }
    void track(const std::string&, const std::map<std::string, std::string>&) override {}

private:
    std::array<int, kPropTypeCount> stock_{3, 3, 3};  // per level (RULES.md: 3 of each)
};

} // namespace farm::app
