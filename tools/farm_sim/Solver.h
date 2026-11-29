#pragma once
// Headless solver for a level (tools/farm_sim). Searches over states AT REST: an action is
// either dispatching a lot car that can leave, or sending a waiting car again whose color is on
// the inner ring; after each action the real rule engine runs until everything is at rest.
// (Acting only at rest is a subset of what a player can do, so a solution found here is a
// solution of the real game.)
//
// Shortest solution: every lot car must be dispatched exactly once, so minimizing actions means
// minimizing re-sends. Iterative deepening on the number of re-sends R = 0, 1, 2, ...; a
// depth-first search with a transposition table (state key -> fewest re-sends seen) per bound.
// The report says whether each bound was searched completely or hit the node budget.
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/game/RuleEngine.h"

namespace farm {

struct SolveStep {
    Command action;
    int legalActions = 0;     // choices available at that state
    int fruitsLeft = 0;
};

struct SolveResult {
    bool solved = false;
    bool exhaustive = true;      // false: the node budget was hit before the search finished
    int resends = 0;
    std::vector<SolveStep> path;
    long long nodes = 0;
    long long simulatedTicks = 0;
    int peakQuota = 0;           // most quotas held at once along the solution
    double avgLegalActions = 0;  // mean branching along the solution
    int maxResendBoundSearched = -1;
};

struct SolveOptions {
    long long nodeBudget = 200000;
    int maxResends = 12;
};

class Solver {
public:
    Solver(const World& world, SolveOptions opt) : world_(world), opt_(opt) {}
    SolveResult solve(const GameModel& start);

    // Legal actions at a state at rest (exposed for metrics / tests).
    static std::vector<Command> actions(const RuleEngine& e);
    static uint64_t key(const GameModel& m);

private:
    bool dfs(const GameModel& m, int resendsLeft, int resendsUsed);

    const World& world_;
    SolveOptions opt_;
    std::unordered_map<uint64_t, int> seen_;  // state key -> fewest re-sends used to reach it
    std::vector<SolveStep> path_;
    SolveResult res_;
    bool budgetHit_ = false;
};

} // namespace farm
