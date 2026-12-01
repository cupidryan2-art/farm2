#pragma once
// Save / load of the COMPLETE game state (vehicles mid-drive, refills in flight via readyTick,
// RNG state, pending commands) as JSON, plus a deterministic state hash.
// Floats round-trip exactly (JSON numbers are written with 17 significant digits).
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "core/game/GameModel.h"

namespace farm {

nlohmann::json saveSnapshot(const GameModel& m);
bool loadSnapshot(const nlohmann::json& j, GameModel& out, std::string* error = nullptr);
uint64_t stateHash(const GameModel& m);

// Input recording / playback: the same level + the same commands at the same ticks always
// produce the same game (the rules are deterministic, see CLAUDE.md rule 7).
struct Replay {
    std::string level;
    std::vector<Command> commands;  // sorted by tick
};
nlohmann::json replayToJson(const Replay& r);
std::optional<Replay> replayFromJson(const nlohmann::json& j, std::string* error = nullptr);

nlohmann::json commandToJson(const Command& c);
std::optional<Command> commandFromJson(const nlohmann::json& j);

} // namespace farm
