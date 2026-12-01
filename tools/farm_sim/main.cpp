// farm_sim: headless simulation, level validation and solving.
//
//   farm_sim --level L1 [--solve] [--budget N] [--max-resends R] [--assets DIR] [--json out.json]
//   farm_sim --all --solve
//   farm_sim --bake-lot L1 [--bake-lot L2]   regenerate assets/levels/<id>.lot.json
//   farm_sim --level L1 --random 1000         policy failure rates: uniform, greedy, heuristic (D18)
//            [--policy heuristic+1|fast]      only one policy
//            [--no-time-limit]                ignore the level time limits (D40: deriving them)
//            [--react SECONDS]                fast policy: time between looks at the board (default 1, D46)
//            [--urgent-pos X]                 D39: override the level's supply urgentPos (0 head .. 1 tail)
//            [--supply-seed S]                D39: override the seed that shuffles the supply segments
//            [--require-win]                  exit 1 if a level has no win in the random games
//
// Validation: color capacities == fruit counts, parking generated (dense, solvable lot order).
// Solve: a solution in player actions, shortest when the search proves it (see Solver.h), difficulty
//   metrics: solution steps, average number of available actions along it, peak quota used.
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "Solver.h"
#include "core/common/Rng.h"
#include "core/game/Snapshot.h"
#include "core/parking/ParkingGenerator.h"

using namespace farm;

namespace {

struct Args {
    std::vector<std::string> levels;
    bool solve = false;
    long long budget = 200000;
    int maxResends = 12;
    std::string assets = FARM2_ASSET_DIR;
    std::string json;
    std::string replayOut;
    std::vector<std::string> bake;
    int randomGames = 0;
    std::string policy;                // "" = all five
    bool noTimeLimit = false;          // D40: play without the level time limit
    bool requireWin = false;
    float urgentPos = -1.f;            // D39 sweep (< 0: the level's own)
    long long supplySeed = -1;
};

// D18 policies, acting at every rest point, no props, no revive. Ties are broken at random,
// so each policy has a failure rate over many seeds.
//   uniform  : uniformly among ALL legal taps (a lot car that can leave while a quota is free,
//              or any waiting car). Lower bound.
//   greedy   : a casual player who looks at the inner ring: if some legal tap sends a car whose
//              color is on the inner ring, pick among those; otherwise among all. Lower bound.
//   heuristic: approximates a thinking player (the difficulty targets are set on this one):
//              1. send a car whose color is on the inner ring (lot car or waiting car);
//              2. otherwise dig: send a car that blocks a lot car of an inner-ring color, taking
//                 the blocked car that is closest to free (fewest cars in its blocker closure);
//              3. otherwise any legal tap;
//              with a one-step lookahead in every tier: a tap whose simulation ends in a stall
//              deadlock (Fail) is skipped while another tap is left.
// Returns the outcome (Playing = gave up after 400 actions). No revive, no props.
//   heuristic+1: the heuristic that may also tap "+" (one extra quota, an ad in the real game)
//              once, when it is stuck (every tap would end in Fail), as in the user's L2 playtest.
//   fast       : (D40, "acts at once") heuristic+1 that does not wait for the rest point: every
//              kFastReactTicks (D46 standard: 1 s) it looks for a useful tap (tier 1: a car whose color is on the
//              inner ring that the cars already on their way cannot carry away, with the same
//              lookahead) and makes it while cars are still driving;
//              digging and every other tap wait for the rest point, where it plays like heuristic+1.
//              The time limits are derived from its winning times.
enum class Policy { Uniform, Greedy, Heuristic, HeuristicPlus, Fast };
int kFastReactTicks = 60;  // D46 standard: one look at the board per second (--react SECONDS)
const char* policyName(Policy p) {
    switch (p) {
    case Policy::Uniform: return "uniform    ";
    case Policy::Greedy: return "greedy     ";
    case Policy::Heuristic: return "heuristic  ";
    case Policy::Fast: return "fast       ";
    default: return "heuristic+1";
    }
}

// Lot cars that must leave before `id` can (transitively).
std::vector<VehicleId> blockerClosure(const ParkingLot& lot, VehicleId id) {
    std::vector<VehicleId> out, todo = lot.blockers(id);
    while (!todo.empty()) {
        const VehicleId b = todo.back();
        todo.pop_back();
        if (std::find(out.begin(), out.end(), b) != out.end()) continue;
        out.push_back(b);
        for (VehicleId c : lot.blockers(b)) todo.push_back(c);
    }
    return out;
}

// Advances m to the next rest point after c.
void play(const World& w, GameModel& m, const Command& c) {
    RuleEngine e(w, m);
    e.submit(c);
    e.runUntilQuiet(60 * 60);
    if (m.outcome == Outcome::Playing && !e.quiescent()) e.runUntilQuiet(60 * 60);
}

// Runs up to n ticks, stopping when the outcome changes.
void advance(const World& w, GameModel& m, int n) {
    RuleEngine e(w, m);
    for (int i = 0; i < n && m.outcome == Outcome::Playing; ++i) e.step();
}

Outcome randomGame(const World& w, const GameModel& start, uint64_t seed, Policy policy, int* actionsOut,
                   Replay* record = nullptr, FailCause* causeOut = nullptr, Tick* endTickOut = nullptr,
                   double* collectedOut = nullptr) {
    GameModel m = start;
    Rng rng(seed);
    int actions = 0, plusLeft = 1;
    const bool fast = policy == Policy::Fast;
    if (!fast) RuleEngine(w, m).runUntilQuiet(60 * 60);
    while (m.outcome == Outcome::Playing && actions < 400) {
        const bool rest = RuleEngine(w, m).quiescent();
        std::vector<Command> legal;
        if (m.slots.hasFree())
            for (const auto& pc : m.lot.cars())  // (a dispatched car stays in the grid until it has pulled out, D15)
                if (m.lot.canExit(pc.id) && m.vehicles[static_cast<size_t>(pc.id)].state == VehicleState::InParking)
                    legal.push_back({m.tick, CommandType::TapLotCar, pc.id});
        for (const auto& v : m.vehicles)
            if (v.state == VehicleState::Parked) legal.push_back({m.tick, CommandType::TapStallCar, v.id});
        if (legal.empty()) {
            if (rest) break;  // cannot happen while Playing at rest (the fail rule fires first)
            advance(w, m, kFastReactTicks);
            continue;
        }
        const bool heur = policy == Policy::Heuristic || policy == Policy::HeuristicPlus || fast;
        auto urgent = [&](VehicleId id) { return m.board.innerHasColor(m.vehicles[static_cast<size_t>(id)].color); };
        std::vector<std::vector<Command>> tiers;  // tried in order
        if (policy == Policy::Uniform) {
            tiers.push_back(legal);
        } else {
            std::vector<Command> useful, dig;
            // fast, while cars drive: a color is only worth another car if the inner ring holds
            // more of it than the cars already on their way can still carry
            std::vector<int> demand(w.colors.keys.size(), 0), supply(w.colors.keys.size(), 0);
            if (fast && !rest) {
                for (int i = 0; i < m.board.perRing(); ++i)
                    if (m.board.at(0, i).valid()) ++demand[static_cast<size_t>(m.board.at(0, i).color)];
                for (const auto& v : m.vehicles)
                    if (v.state == VehicleState::ToEntrance || v.state == VehicleState::OnTrack)
                        supply[static_cast<size_t>(v.color)] += v.capacity - v.load;
            }
            auto worth = [&](VehicleId id) {
                const auto c = static_cast<size_t>(m.vehicles[static_cast<size_t>(id)].color);
                return !(fast && !rest) || demand[c] > supply[c];
            };
            for (const Command& c : legal)
                if (urgent(c.target) && worth(c.target)) useful.push_back(c);
            tiers.push_back(useful);
            if (heur) {
                // a waiting car whose color is not on the inner ring would only drive a lap and
                // come back (nothing moves at rest): a no-op, never chosen
                legal.erase(std::remove_if(legal.begin(), legal.end(),
                                           [&](const Command& c) { return c.type == CommandType::TapStallCar && !urgent(c.target); }),
                            legal.end());
                size_t best = SIZE_MAX;
                std::vector<VehicleId> targets;  // exitable blockers of the closest-to-free urgent cars
                for (const auto& pc : m.lot.cars()) {
                    if (!urgent(pc.id) || m.lot.canExit(pc.id)) continue;
                    const auto cl = blockerClosure(m.lot, pc.id);
                    if (cl.size() < best) { best = cl.size(); targets.clear(); }
                    if (cl.size() == best)
                        for (VehicleId b : cl)
                            if (m.lot.canExit(b)) targets.push_back(b);
                }
                for (const Command& c : legal)
                    if (c.type == CommandType::TapLotCar && std::find(targets.begin(), targets.end(), c.target) != targets.end())
                        dig.push_back(c);
                if (!(fast && !rest)) tiers.push_back(dig);  // digging waits for the rest point
            }
            if (!(fast && !rest)) tiers.push_back(legal);  // while cars drive: only useful taps
        }
        std::optional<GameModel> next;
        Command pick{};
        if (!heur) {  // no lookahead: the first non-empty tier
            for (const auto& t : tiers)
                if (!t.empty()) { pick = t[rng.below(static_cast<uint32_t>(t.size()))]; break; }
        } else {  // lookahead: tiers in order, random order inside a tier, skip taps that end in Fail
            std::optional<std::pair<Command, GameModel>> fallback;
            for (auto t : tiers) {
                while (!t.empty() && !next) {
                    const size_t k = rng.below(static_cast<uint32_t>(t.size()));
                    const Command c = t[k];
                    t.erase(t.begin() + static_cast<std::ptrdiff_t>(k));
                    GameModel sim = m;
                    play(w, sim, c);
                    if (sim.outcome != Outcome::Fail) { pick = c; next = std::move(sim); }
                    else if (!fallback) fallback.emplace(c, std::move(sim));
                }
                if (next) break;
            }
            if (!next && fast && !rest) {  // nothing useful (or it would fail): look again a moment later
                advance(w, m, kFastReactTicks);
                continue;
            }
            if (!next && (policy == Policy::HeuristicPlus || fast) && plusLeft > 0 && m.slots.capacity() < m.slots.maxCapacity()) {
                --plusLeft;  // stuck: watch the ad for one more quota, then choose again
                const Command plus{m.tick, CommandType::ExpandSlots, kInvalidId};
                if (record) record->commands.push_back(plus);
                RuleEngine(w, m).submit(plus);
                RuleEngine(w, m).step();
                continue;
            }
            if (!next) { pick = fallback->first; next = std::move(fallback->second); }  // every tap fails
        }
        if (std::getenv("FARM2_SIM_TRACE")) {
            std::string inner;
            for (int i = 0; i < m.board.perRing(); ++i) inner += m.board.at(0, i).valid() ? char('a' + m.board.at(0, i).color) : '.';
            std::string stalls;
            for (const auto& v : m.vehicles)
                if (v.state == VehicleState::Parked)
                    stalls += std::string(1, char('a' + v.color)) + std::to_string(v.load) + "/" + std::to_string(v.capacity) + " ";
            std::string exits;
            for (const auto& pc : m.lot.cars())
                if (m.lot.canExit(pc.id)) {
                    const auto& v = m.vehicles[static_cast<size_t>(pc.id)];
                    exits += std::string(1, char('a' + v.color)) + std::to_string(v.capacity) + " ";
                }
            const auto& pv = m.vehicles[static_cast<size_t>(pick.target)];
            std::printf("  #%d quota %d/%d inner[%s] stalls[%s] exitable[%s] -> %s %c%d\n", actions, m.slots.used(),
                        m.slots.capacity(), inner.c_str(), stalls.c_str(), exits.c_str(),
                        pick.type == CommandType::TapLotCar ? "D" : "R", char('a' + pv.color), pv.capacity);
        }
        if (record) record->commands.push_back(pick);
        if (fast) {  // the tap now, then the next look a moment later (cars keep driving)
            RuleEngine e(w, m);
            e.submit(pick);
            e.step();
            advance(w, m, kFastReactTicks - 1);
        } else if (next) {
            m = std::move(*next);
        } else {
            play(w, m, pick);
        }
        ++actions;
    }
    if (actionsOut) *actionsOut = actions;
    if (causeOut) *causeOut = m.failCause;
    if (endTickOut) *endTickOut = m.tick;
    if (collectedOut) *collectedOut = 1.0 - static_cast<double>(m.board.total()) / std::max(1, start.board.total());
    return m.outcome;
}

// Regenerates the level's parking lot and writes it as the baked lot (core/game/LevelLot.h).
int bake(const Args& a) {
    for (const auto& id : a.bake) {
        std::string err;
        auto layout = loadLayoutConfig(a.assets + "/layout.json", &err);
        auto colors = layout ? loadColorTable(a.assets + "/color_table.json", &err) : std::nullopt;
        auto level = colors ? loadLevelConfig(a.assets + "/levels/" + id + ".json", *colors, layout->rings.perRing, &err)
                            : std::nullopt;
        if (!level) { std::fprintf(stderr, "%s: %s\n", id.c_str(), err.c_str()); return 2; }
        const ParkingGenParams p = parkingParams(*level, *layout);
        const auto requests = carsForLevel(*level, colors->keys.size());
        const auto t0 = std::chrono::steady_clock::now();
        auto gen = generateParking(p, requests);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (!gen) { std::fprintf(stderr, "%s: parking generation failed\n", id.c_str()); return 1; }
        const std::string path = bakedLotPath(a.assets, id);
        std::ofstream(path) << bakedLotToJson(id, lotFingerprint(p, requests), *gen).dump(1) << "\n";
        std::printf("%s: baked %zu cars (depth %d, %d attempts, %.1f s) -> %s\n", id.c_str(), gen->lot.cars().size(),
                    gen->maxDepth, gen->attempts, secs, path.c_str());
    }
    return 0;
}

int run(const Args& a) {
    nlohmann::json report = nlohmann::json::array();
    bool allOk = true;
    for (const auto& id : a.levels) {
        std::string err;
        auto world = loadWorld(a.assets, id, &err);
        if (!world) { std::fprintf(stderr, "%s: %s\n", id.c_str(), err.c_str()); return 2; }
        if (a.noTimeLimit) world->level.timeLimitSeconds = 0;
        if (a.urgentPos >= 0.f || a.supplySeed >= 0) {
            if (a.urgentPos >= 0.f) world->level.urgentPos = a.urgentPos;
            if (a.supplySeed >= 0) world->level.supplySeed = static_cast<uint64_t>(a.supplySeed);
            rebuildSupply(*world);
        }
        std::printf("time limit: %s\n", world->level.timeLimitSeconds > 0 ? (std::to_string(world->level.timeLimitSeconds) + " s").c_str() : "none");
        GameModel m;
        if (!newGame(*world, m, &err)) { std::fprintf(stderr, "%s: %s\n", id.c_str(), err.c_str()); return 2; }

        // ---- validation ----
        const size_t nColors = world->colors.keys.size();
        const auto fruits = world->level.fruitCountByColor(nColors);
        std::vector<int> cap(nColors, 0);
        for (const auto& v : m.vehicles) cap[static_cast<size_t>(v.color)] += v.capacity;
        const bool capOk = cap == fruits;
        std::printf("== %s (%s) ==\n", id.c_str(), world->level.name.c_str());
        std::printf("supply pool %d (urgent color %s, urgentPos %.2f)\n", m.board.supplyLeft(),
                    world->supplyUrgent >= 0 ? world->colors.keys[static_cast<size_t>(world->supplyUrgent)].c_str() : "-",
                    world->level.urgentPos);
        std::printf("fruits %d in %d rings x %d; cars %zu; quota %d (max %d)\n", m.board.remaining(),
                    world->level.ringCount, world->rings.perRing(), m.vehicles.size(), m.slots.capacity(),
                    m.slots.maxCapacity());
        std::printf("capacity per color == fruits per color: %s\n", capOk ? "yes" : "NO");
        std::printf("parking: occupancy %.0f%%, blocker depth %d, largest gap %d half cells, lot exit order %s\n",
                    m.lot.occupancy() * 100.0, maxBlockerDepth(m.lot), largestHole(m.lot),
                    exitOrder(m.lot).size() == m.lot.cars().size() ? "exists" : "MISSING");
        std::printf("parking source: %s\n", world->lotSource == LotSource::Baked ? "baked (levels/<id>.lot.json)"
                                                                                  : "generated (no current bake)");
        allOk = allOk && capOk;
        nlohmann::json lj{{"level", id}, {"fruits", m.board.remaining()}, {"cars", m.vehicles.size()},
                          {"capacityMatches", capOk}, {"blockerDepth", maxBlockerDepth(m.lot)},
                          {"occupancy", m.lot.occupancy()}};

        if (a.solve) {
            Solver s(*world, SolveOptions{a.budget, a.maxResends});
            const auto t0 = std::chrono::steady_clock::now();
            GameModel untimed = m;
            untimed.timeLeft = -1;  // D40: the solver proves the lot can be cleared; time is checked by the fast policy
            const SolveResult r = s.solve(untimed);
            const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::printf("solve: %s; %s; %lld nodes, %lld simulated ticks, %.1f s\n",
                        r.solved ? "SOLVED" : "no solution found",
                        r.solved ? (r.exhaustive ? "shortest PROVEN (the next tighter bound was searched completely)"
                                                 : "best found, NOT proven shortest (node budget hit while tightening)")
                                 : (r.exhaustive ? "search complete: unsolvable" : "stopped at the node budget"),
                        r.nodes, r.simulatedTicks, secs);
            if (r.solved) {
                std::printf("%s: %zu actions (%zu dispatches + %d re-sends)%s\n",
                            r.exhaustive ? "shortest solution (proven)" : "solution found", r.path.size(),
                            r.path.size() - static_cast<size_t>(r.resends), r.resends,
                            r.exhaustive ? "" : " - not proven shortest within the search budget");
                std::printf("average available actions: %.2f\n", r.avgLegalActions);
                std::printf("peak quota used: %d / %d\n", r.peakQuota, m.slots.capacity());
                std::printf("actions:");
                for (const auto& st : r.path)
                    std::printf(" %s%d", st.action.type == CommandType::TapStallCar ? "R" : "D", st.action.target);
                std::printf("\n");
                if (!a.replayOut.empty()) {  // a replay of the solution (acting at rest)
                    GameModel rm = untimed;
                    RuleEngine e(*world, rm);
                    Replay rep{id, {}};
                    for (const auto& st : r.path) {
                        Command c = st.action;
                        c.tick = rm.tick;
                        rep.commands.push_back(c);
                        e.submit(c);
                        e.runUntilQuiet(60 * 60);
                        if (rm.outcome == Outcome::Playing && !e.quiescent()) e.runUntilQuiet(60 * 60);
                    }
                    std::ofstream(a.replayOut + "/" + id + "_solution.json") << replayToJson(rep).dump(1);
                }
            }
            lj["solve"] = {{"solved", r.solved},       {"exhaustive", r.exhaustive},  {"actions", r.path.size()},
                           {"resends", r.resends},     {"avgLegalActions", r.avgLegalActions},
                           {"peakQuota", r.peakQuota}, {"nodes", r.nodes},            {"seconds", secs}};
            allOk = allOk && r.solved;
        }
        for (Policy pol : {Policy::Uniform, Policy::Greedy, Policy::Heuristic, Policy::HeuristicPlus, Policy::Fast}) {
            if (a.randomGames <= 0) break;
            std::string pname = policyName(pol);
            pname.erase(pname.find_last_not_of(' ') + 1);
            if (!a.policy.empty() && a.policy != pname) continue;
            int wins = 0, fails = 0, timeouts = 0, stuck = 0;
            long long actionSum = 0;
            std::vector<double> winSeconds;
            double collectedSum = 0.0;
            for (int g = 0; g < a.randomGames; ++g) {
                int n = 0;
                Replay rep{id, {}};
                FailCause cause = FailCause::None;
                Tick end = 0;
                double collected = 0.0;
                const Outcome o = randomGame(*world, m, 0xD18ull * 1000003ull + static_cast<uint64_t>(g), pol, &n, &rep, &cause, &end,
                                             &collected);
                collectedSum += collected;
                if (!a.replayOut.empty()) {
                    if (o == Outcome::Fail && cause == FailCause::Deadlock && fails - timeouts == 0 && pol == Policy::Heuristic)
                        std::ofstream(a.replayOut + "/" + id + "_heuristic_fail.json") << replayToJson(rep).dump(1);
                    if (o == Outcome::Fail && cause == FailCause::Timeout && timeouts == 0)
                        std::ofstream(a.replayOut + "/" + id + "_" + pname + "_timeout.json") << replayToJson(rep).dump(1);
                    if (o == Outcome::Win && wins == 0 && pol == Policy::Fast)
                        std::ofstream(a.replayOut + "/" + id + "_fast_win.json") << replayToJson(rep).dump(1);
                }
                (o == Outcome::Win ? wins : o == Outcome::Fail ? fails : stuck)++;
                if (o == Outcome::Fail && cause == FailCause::Timeout) ++timeouts;
                if (o == Outcome::Win) winSeconds.push_back(static_cast<double>(end) / kTicksPerSecond);
                actionSum += n;
            }
            std::sort(winSeconds.begin(), winSeconds.end());
            auto pct = [&](double q) { return winSeconds.empty() ? 0.0 : winSeconds[static_cast<size_t>(q * static_cast<double>(winSeconds.size() - 1) + 0.5)]; };
            const double rate = static_cast<double>(fails) / a.randomGames;
            std::printf("%s policy (%d games%s): fail %.1f%% (%d: %d deadlock, %d timeout), win %d, gave up %d, avg %.1f actions; "
                        "win time p25 %.1f s, median %.1f s, p75 %.1f s; fruits collected %.1f%%\n",
                        policyName(pol), a.randomGames, a.noTimeLimit ? ", no time limit" : "", rate * 100.0, fails,
                        fails - timeouts, timeouts, wins, stuck, static_cast<double>(actionSum) / a.randomGames, pct(0.25),
                        pct(0.5), pct(0.75), 100.0 * collectedSum / a.randomGames);
            nlohmann::json r{{"games", a.randomGames}, {"failRate", rate}, {"wins", wins}, {"fails", fails},
                             {"timeouts", timeouts}, {"gaveUp", stuck}, {"medianWinSeconds", pct(0.5)},
                             {"collected", collectedSum / a.randomGames},
                             {"timeLimit", a.noTimeLimit ? 0 : world->level.timeLimitSeconds}};
            const char* key = pol == Policy::Uniform ? "randomUniform" : pol == Policy::Greedy ? "randomGreedy"
                            : pol == Policy::Heuristic ? "heuristic" : pol == Policy::Fast ? "fast" : "heuristicPlus1";
            lj[key] = r;
            if (a.requireWin && wins == 0) {
                std::printf("%s: NO WIN with the %s policy\n", id.c_str(), pname.c_str());
                allOk = false;
            }
        }
        report.push_back(lj);
    }
    if (!a.json.empty()) std::ofstream(a.json) << report.dump(2);
    return allOk ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        const std::string k = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (k == "--level") a.levels.push_back(next());
        else if (k == "--all") a.levels = {"L1", "L2", "L3"};
        else if (k == "--solve") a.solve = true;
        else if (k == "--budget") a.budget = std::atoll(next().c_str());
        else if (k == "--max-resends") a.maxResends = std::atoi(next().c_str());
        else if (k == "--assets") a.assets = next();
        else if (k == "--json") a.json = next();
        else if (k == "--replay-out") a.replayOut = next();
        else if (k == "--bake-lot") a.bake.push_back(next());
        else if (k == "--random") a.randomGames = std::atoi(next().c_str());
        else if (k == "--policy") a.policy = next();
        else if (k == "--no-time-limit") a.noTimeLimit = true;
        else if (k == "--react") kFastReactTicks = std::max(1, static_cast<int>(std::atof(next().c_str()) * kTicksPerSecond + 0.5));
        else if (k == "--require-win") a.requireWin = true;
        else if (k == "--urgent-pos") a.urgentPos = static_cast<float>(std::atof(next().c_str()));
        else if (k == "--supply-seed") a.supplySeed = std::atoll(next().c_str());
        else { std::fprintf(stderr, "unknown argument %s\n", k.c_str()); return 2; }
    }
    if (!a.bake.empty()) return bake(a);
    if (a.levels.empty()) {
        std::fprintf(stderr, "usage: farm_sim --level L1 [--solve] [--budget N] | --all --solve\n");
        return 2;
    }
    return run(a);
}
