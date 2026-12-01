#pragma once
// Step 5 (video pipeline): the player's INPUT, frame by frame, so a session can be rendered
// offline later (farm2 --render IN.json OUT.mp4) at a fixed 1/60 s step with every menu, popup
// and ad dialog exactly as it was played.
//
// While recording (farm2 --record-input PATH) the interactive game itself runs on the frame clock
// (each frame = exactly 1/60 s of game and UI time, whatever the wall clock says), so the live
// session and its render are the same computation. The file holds:
//   header : level / start screen, the host preferences at the start (x2, mutes), the quick save
//            on disk at the start (so a load during the session reloads the same game)
//   events : one entry per frame where the input changed: frame number, pointer position in
//            LOGICAL coordinates (1080x1920, so the window size does not matter), button down,
//            and the keys pressed that frame (F1 / F2 / R / P / S / L)
//   frames : the session length in frames
//   end    : level, logic tick and state hash when the recording ended; a render checks it
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace farm::app {

enum InputKey : uint8_t { kKeyF1 = 1, kKeyR = 2, kKeyP = 4, kKeyS = 8, kKeyL = 16, kKeyF2 = 32 };

struct InputFrame {
    float x = 0.f, y = 0.f;  // logical pointer position
    bool down = false;
    uint8_t keys = 0;
    bool operator==(const InputFrame& o) const { return x == o.x && y == o.y && down == o.down && keys == o.keys; }
};

struct InputLog {
    static constexpr int kVersion = 1;
    std::string level = "L1";
    bool startScreen = true;
    std::vector<std::string> prefs;  // host "pref_*" flags at the start
    nlohmann::json quickSave;        // saves/quick.json at the start (null: none)
    long long frames = 0;
    // the game when the recording ended (frame `frames`): a render must reach the same state
    std::string endLevel;
    long long endTick = -1;
    std::string endHash;  // 16 hex digits (stateHash), "" = unknown
    std::vector<std::pair<long long, InputFrame>> events;  // frame -> input from that frame on

    void push(long long frame, const InputFrame& in) {
        if (events.empty() || !(events.back().second == in)) events.push_back({frame, in});
        frames = frame + 1;
    }
    // the input of `frame` (the latest change at or before it); `cursor` speeds up a forward scan
    InputFrame at(long long frame, size_t& cursor) const {
        while (cursor + 1 < events.size() && events[cursor + 1].first <= frame) ++cursor;
        if (events.empty() || events[cursor].first > frame) return {};
        InputFrame f = events[cursor].second;
        if (events[cursor].first != frame) f.keys = 0;  // keys are presses: only on their own frame
        return f;
    }

    nlohmann::json toJson() const {
        nlohmann::json j;
        j["version"] = kVersion;
        j["level"] = level;
        j["startScreen"] = startScreen;
        j["prefs"] = prefs;
        j["quickSave"] = quickSave;
        j["frames"] = frames;
        j["end"] = {{"level", endLevel}, {"tick", endTick}, {"stateHash", endHash}};
        auto& ev = j["events"] = nlohmann::json::array();
        for (const auto& [f, in] : events) ev.push_back({f, in.x, in.y, in.down ? 1 : 0, in.keys});
        return j;
    }
    static bool fromJson(const nlohmann::json& j, InputLog& out, std::string* error) {
        if (!j.is_object() || j.value("version", 0) != kVersion) {
            if (error) *error = "not an input recording (version " + std::to_string(kVersion) + ")";
            return false;
        }
        out.level = j.value("level", std::string("L1"));
        out.startScreen = j.value("startScreen", true);
        out.prefs = j.value("prefs", std::vector<std::string>{});
        out.quickSave = j.contains("quickSave") ? j["quickSave"] : nlohmann::json();
        out.frames = j.value("frames", 0LL);
        if (const auto e = j.find("end"); e != j.end() && e->is_object()) {
            out.endLevel = e->value("level", std::string());
            out.endTick = e->value("tick", -1LL);
            out.endHash = e->value("stateHash", std::string());
        }
        out.events.clear();
        for (const auto& e : j.at("events"))
            out.events.push_back({e.at(0).get<long long>(),
                                  {e.at(1).get<float>(), e.at(2).get<float>(), e.at(3).get<int>() != 0, e.at(4).get<uint8_t>()}});
        return true;
    }
};

} // namespace farm::app
