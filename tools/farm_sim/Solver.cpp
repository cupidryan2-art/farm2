#include "Solver.h"

#include <algorithm>
#include <cstdint>
#include <vector>

#include "core/common/Hash.h"

namespace farm {

uint64_t Solver::key(const GameModel& m) {
    // At rest every fruit is settled, so only colors per cell matter (not ids / readyTick).
    Hasher h;
    h.add(m.board.hash(false));
    for (const auto& v : m.vehicles) h.add(static_cast<int>(v.state)).add(v.load).add(v.color);
    h.add(m.slots.capacity());
    return h.value();
}

std::vector<Command> Solver::actions(const RuleEngine& e) {
    const GameModel& m = e.model();
    std::vector<Command> first, second, resend;
    if (m.slots.hasFree()) {
        for (const auto& pc : m.lot.cars()) {
            if (!m.lot.canExit(pc.id)) continue;
            // dispatching a car whose color is on the inner ring first: better move ordering
            (m.board.innerHasColor(pc.color) ? first : second).push_back({m.tick, CommandType::TapLotCar, pc.id});
        }
    }
    for (VehicleId v : e.parkedUseful()) resend.push_back({m.tick, CommandType::TapStallCar, v});
    auto byId = [](const Command& a, const Command& b) { return a.target < b.target; };
    std::sort(first.begin(), first.end(), byId);
    std::sort(second.begin(), second.end(), byId);
    std::sort(resend.begin(), resend.end(), byId);
    first.insert(first.end(), resend.begin(), resend.end());
    first.insert(first.end(), second.begin(), second.end());
    return first;
}

bool Solver::dfs(const GameModel& m, int resendsLeft, int resendsUsed) {
    if (m.outcome == Outcome::Win) return true;
    if (m.outcome == Outcome::Fail) return false;
    if (++res_.nodes > opt_.nodeBudget) { budgetHit_ = true; return false; }
    const uint64_t k = key(m);
    if (auto it = seen_.find(k); it != seen_.end() && it->second <= resendsUsed) return false;
    seen_[k] = resendsUsed;

    GameModel probe = m;
    RuleEngine pe(world_, probe);
    const auto acts = actions(pe);
    for (const Command& a : acts) {
        const bool isResend = a.type == CommandType::TapStallCar;
        if (isResend && resendsLeft == 0) continue;
        GameModel next = m;
        RuleEngine e(world_, next);
        e.submit(a);
        res_.simulatedTicks += e.runUntilQuiet(60 * 60);
        if (next.outcome == Outcome::Playing && !e.quiescent()) {  // run until fully at rest
            res_.simulatedTicks += e.runUntilQuiet(60 * 60);
        }
        path_.push_back({a, static_cast<int>(acts.size()), m.board.remaining()});
        if (dfs(next, resendsLeft - (isResend ? 1 : 0), resendsUsed + (isResend ? 1 : 0))) {
            if (next.outcome == Outcome::Win) res_.peakQuota = std::max(res_.peakQuota, next.peakQuota);
            return true;
        }
        path_.pop_back();
        if (budgetHit_) return false;
    }
    return false;
}

SolveResult Solver::solve(const GameModel& start) {
    // 1) find any solution with the most permissive bound, 2) tighten the re-send bound one at
    // a time. A bound searched to the end without a solution proves the previous one optimal.
    SolveResult best;
    long long nodes = 0, ticks = 0;
    auto attempt = [&](int bound) -> int {  // 1 found, 0 refuted (complete), -1 budget hit
        res_ = SolveResult{};
        seen_.clear();
        path_.clear();
        budgetHit_ = false;
        const bool found = dfs(start, bound, 0);
        nodes += res_.nodes;
        ticks += res_.simulatedTicks;
        if (found) {
            best = SolveResult{};
            best.solved = true;
            best.path = path_;
            best.resends = 0;
            for (const auto& st : path_) best.resends += st.action.type == CommandType::TapStallCar;
            return 1;
        }
        return budgetHit_ ? -1 : 0;
    };
    const int first = attempt(opt_.maxResends);
    bool proven = false;
    if (first == 1) {
        proven = best.resends == 0;  // nothing can beat zero re-sends
        while (!proven) {
            const int r = attempt(best.resends - 1);
            if (r == 1) { proven = best.resends == 0; continue; }
            proven = r == 0;  // refuted completely -> current best is the shortest
            break;
        }
    }
    best.nodes = nodes;
    best.simulatedTicks = ticks;
    best.exhaustive = best.solved ? proven : first == 0;
    best.maxResendBoundSearched = best.solved ? best.resends : opt_.maxResends;
    if (best.solved) {  // metrics along the solution
        GameModel m = start;
        RuleEngine e(world_, m);
        double legal = 0;
        for (const auto& st : best.path) {
            legal += st.legalActions;
            e.submit(st.action);
            e.runUntilQuiet(60 * 60);
            if (m.outcome == Outcome::Playing && !e.quiescent()) e.runUntilQuiet(60 * 60);
        }
        best.peakQuota = m.peakQuota;
        best.avgLegalActions = best.path.empty() ? 0.0 : legal / static_cast<double>(best.path.size());
    }
    return best;
}

} // namespace farm
