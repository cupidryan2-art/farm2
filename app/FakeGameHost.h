#pragma once
// Stand-in for the real app around the game (shop, ads, analytics). "+" opens a simulated
// "watch an ad" dialog (drawn by the app, see main.cpp); the answer reaches the controller as a
// command for the next logic tick, so the rules never wait for the dialog. Revive is granted
// at once (the fail panel already asked).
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
    void requestExtraSlot(std::function<void(bool)> done) override {
        if (autoGrant_) done(true);
        else pending_ = std::move(done);
    }
    bool dialogOpen() const { return static_cast<bool>(pending_); }
    void answerDialog(bool yes) {
        auto f = std::move(pending_);
        pending_ = nullptr;
        if (f) f(yes);
    }
    void setAutoGrant(bool on) { autoGrant_ = on; }  // offline runs: no dialog
    void requestRevive(std::function<void(bool)> done) override { done(true); }
    void onOutcome(Outcome o) override { std::printf("outcome: %s\n", o == Outcome::Win ? "win" : "fail"); }
    void track(const std::string&, const std::map<std::string, std::string>&) override {}

private:
    std::array<int, kPropTypeCount> stock_{3, 3, 3};  // per level (RULES.md: 3 of each)
    std::function<void(bool)> pending_;
    bool autoGrant_ = false;
};

} // namespace farm::app
