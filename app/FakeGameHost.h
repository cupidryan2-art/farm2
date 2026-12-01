#pragma once
// Stand-in for the real app around the game (shop, ads, analytics). "+", the revive and props
// open a simulated "watch an ad" dialog (drawn by the app, see main.cpp); the answer reaches the
// controller as a command for the next logic tick, so the rules never wait for the dialog.
// One host lives for the whole run: the prop stock (0 at the start, +1 per watched ad, D31) and
// the preference flags are kept across levels, like a player account.
// Desktop preferences (D42): flags named "pref_*" (the x1 / x2 speed) are also kept in a small
// file between runs when a path is set (interactive desktop only: offline runs stay
// deterministic, and the web build is no longer maintained, D45).
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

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
    enum class Ad : uint8_t { ExtraSlot, Revive, Prop };
    void requestExtraSlot(std::function<void(bool)> done) override { ask(Ad::ExtraSlot, std::move(done)); }
    void requestRevive(std::function<void(bool)> done) override { ask(Ad::Revive, std::move(done)); }
    void requestPropAd(PropType t, std::function<void(bool)> done) override {
        propAsked_ = t;
        ask(Ad::Prop, [this, t, done = std::move(done)](bool yes) {
            if (yes) ++stock_[static_cast<size_t>(t)];
            done(yes);
        });
    }
    bool dialogOpen() const { return static_cast<bool>(pending_); }
    Ad dialogKind() const { return kind_; }
    PropType dialogProp() const { return propAsked_; }
    // A new level: an unanswered dialog belongs to the old game and is dropped.
    void cancelDialog() { pending_ = nullptr; }
    void answerDialog(bool yes) {
        auto f = std::move(pending_);
        pending_ = nullptr;
        if (f) f(yes);
    }
    void setAutoGrant(bool on) { autoGrant_ = on; }  // offline runs: no dialog
    void onOutcome(Outcome o) override { std::printf("outcome: %s\n", o == Outcome::Win ? "win" : "fail"); }
    void track(const std::string&, const std::map<std::string, std::string>&) override {}
    bool flag(const std::string& key) const override { return flags_.count(key) > 0; }
    void setFlag(const std::string& key) override {
        if (flags_.insert(key).second) savePrefs();
    }
    void clearFlag(const std::string& key) override {
        if (flags_.erase(key) > 0) savePrefs();
    }
    std::vector<std::string> prefs() const {  // the "pref_*" flags (step 5: an input recording's header)
        std::vector<std::string> out;
        for (const auto& f : flags_)
            if (f.rfind("pref_", 0) == 0) out.push_back(f);
        return out;
    }
    // One "pref_*" flag per line.
    void usePrefsFile(const std::string& path) {
        prefsPath_ = path;
        std::ifstream in(path);
        for (std::string line; std::getline(in, line);)
            if (line.rfind("pref_", 0) == 0) flags_.insert(line);
    }

private:
    void savePrefs() const {
        if (prefsPath_.empty()) return;
        std::ofstream out(prefsPath_);
        for (const auto& f : flags_)
            if (f.rfind("pref_", 0) == 0) out << f << "\n";
    }
    void ask(Ad kind, std::function<void(bool)> done) {
        if (autoGrant_) return done(true);
        kind_ = kind;
        pending_ = std::move(done);
    }
    std::array<int, kPropTypeCount> stock_{0, 0, 0};  // D31: earned by ads, kept across levels
    std::set<std::string> flags_;
    std::string prefsPath_;
    PropType propAsked_ = PropType::Ufo;
    std::function<void(bool)> pending_;
    bool autoGrant_ = false;
    Ad kind_ = Ad::ExtraSlot;
};

} // namespace farm::app
