// farm_sim: headless simulation, level validation and solving.
//
//   farm_sim --level L1 [--solve] [--budget N] [--max-resends R] [--assets DIR] [--json out.json]
//   farm_sim --all --solve
//   farm_sim --bake-lot L1 [--bake-lot L2]   regenerate assets/levels/<id>.lot.json
//   farm_sim --level L1 --random 1000         policy failure rates: uniform, greedy, heuristic (D18)
//
// Validation: color capacities == fruit counts, parking generated (dense, solvable lot order).
// Solve: shortest solution in player actions (see Solver.h), difficulty metrics:
//   shortest solution steps, average number of available actions along it, peak quota used.
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdint>
#include <optional>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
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
// Returns the outcome (Playing = gave up after 400 actions).
//   heuristic+1: the heuristic that may also tap "+" (one extra quota, an ad in the real game)
//              once, when it is stuck (every tap would end in Fail), as in the user's L2 playtest.
enum class Policy { Uniform, Greedy, Heuristic, HeuristicPlus };
const char* policyName(Policy p) {
    switch (p) {
    case Policy::Uniform: return "uniform    ";
    case Policy::Greedy: return "greedy     ";
    case Policy::Heuristic: return "heuristic  ";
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

Outcome randomGame(const World& w, const GameModel& start, uint64_t seed, Policy policy, int* actionsOut,
                   Replay* record = nullptr) {
    GameModel m = start;
    Rng rng(seed);
    int actions = 0, plusLeft = 1;
    RuleEngine(w, m).runUntilQuiet(60 * 60);
    while (m.outcome == Outcome::Playing && actions < 400) {
        std::vector<Command> legal;
        if (m.slots.hasFree())
            for (const auto& pc : m.lot.cars())
                if (m.lot.canExit(pc.id)) legal.push_back({m.tick, CommandType::TapLotCar, pc.id});
        for (const auto& v : m.vehicles)
            if (v.state == VehicleState::Parked) legal.push_back({m.tick, CommandType::TapStallCar, v.id});
        if (legal.empty()) break;  // cannot happen while Playing at rest (the fail rule fires first)
        const bool heur = policy == Policy::Heuristic || policy == Policy::HeuristicPlus;
        auto urgent = [&](VehicleId id) { return m.board.innerHasColor(m.vehicles[static_cast<size_t>(id)].color); };
        std::vector<std::vector<Command>> tiers;  // tried in order
        if (policy == Policy::Uniform) {
            tiers.push_back(legal);
        } else {
            std::vector<Command> useful, dig;
            for (const Command& c : legal)
                if (urgent(c.target)) useful.push_back(c);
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
                tiers.push_back(dig);
            }
            tiers.push_back(legal);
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
            if (!next && policy == Policy::HeuristicPlus && plusLeft > 0 && m.slots.capacity() < m.slots.maxCapacity()) {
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
        if (next) m = std::move(*next);
        else play(w, m, pick);
        ++actions;
    }
    if (actionsOut) *actionsOut = actions;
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
        GameModel m;
        if (!newGame(*world, m, &err)) { std::fprintf(stderr, "%s: %s\n", id.c_str(), err.c_str()); return 2; }

        // ---- validation ----
        const size_t nColors = world->colors.keys.size();
        const auto fruits = world->level.fruitCountByColor(nColors);
        std::vector<int> cap(nColors, 0);
        for (const auto& v : m.vehicles) cap[static_cast<size_t>(v.color)] += v.capacity;
        const bool capOk = cap == fruits;
        std::printf("== %s (%s) ==\n", id.c_str(), world->level.name.c_str());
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
            const SolveResult r = s.solve(m);
            const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::printf("solve: %s; %s; %lld nodes, %lld simulated ticks, %.1f s\n",
                        r.solved ? "SOLVED" : "no solution found",
                        r.solved ? (r.exhaustive ? "shortest PROVEN (the next tighter bound was searched completely)"
                                                 : "best found, NOT proven shortest (node budget hit while tightening)")
                                 : (r.exhaustive ? "search complete: unsolvable" : "stopped at the node budget"),
                        r.nodes, r.simulatedTicks, secs);
            if (r.solved) {
                std::printf("shortest solution: %zu actions (%zu dispatches + %d re-sends)\n", r.path.size(),
                            r.path.size() - static_cast<size_t>(r.resends), r.resends);
                std::printf("average available actions: %.2f\n", r.avgLegalActions);
                std::printf("peak quota used: %d / %d\n", r.peakQuota, m.slots.capacity());
                std::printf("actions:");
                for (const auto& st : r.path)
                    std::printf(" %s%d", st.action.type == CommandType::TapStallCar ? "R" : "D", st.action.target);
                std::printf("\n");
                if (!a.replayOut.empty()) {  // a replay of the solution (acting at rest)
                    GameModel rm = m;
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
        for (Policy pol : {Policy::Uniform, Policy::Greedy, Policy::Heuristic, Policy::HeuristicPlus}) {
            if (a.randomGames <= 0) break;
            int wins = 0, fails = 0, stuck = 0;
            long long actionSum = 0;
            for (int g = 0; g < a.randomGames; ++g) {
                int n = 0;
                Replay rep{id, {}};
                const Outcome o = randomGame(*world, m, 0xD18ull * 1000003ull + static_cast<uint64_t>(g), pol, &n, &rep);
                if (o == Outcome::Fail && fails == 0 && pol == Policy::Heuristic && !a.replayOut.empty())  // a sample
                    std::ofstream(a.replayOut + "/" + id + "_heuristic_fail.json") << replayToJson(rep).dump(1);
                (o == Outcome::Win ? wins : o == Outcome::Fail ? fails : stuck)++;
                actionSum += n;
            }
            const double rate = static_cast<double>(fails) / a.randomGames;
            std::printf("%s policy (%d games): fail %.1f%% (%d), win %d, gave up %d, avg %.1f actions\n",
                        policyName(pol), a.randomGames, rate * 100.0, fails, wins, stuck,
                        static_cast<double>(actionSum) / a.randomGames);
            lj[pol == Policy::Uniform ? "randomUniform" : pol == Policy::Greedy ? "randomGreedy" : pol == Policy::Heuristic ? "heuristic" : "heuristicPlus1"] = {
                {"games", a.randomGames}, {"failRate", rate}, {"wins", wins}, {"fails", fails}, {"gaveUp", stuck}};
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
        else { std::fprintf(stderr, "unknown argument %s\n", k.c_str()); return 2; }
    }
    if (!a.bake.empty()) return bake(a);
    if (a.levels.empty()) {
        std::fprintf(stderr, "usage: farm_sim --level L1 [--solve] [--budget N] | --all --solve\n");
        return 2;
    }
    return run(a);
}
