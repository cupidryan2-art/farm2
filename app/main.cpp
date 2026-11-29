// farm2: the playable game (Phase 2).
//
// Interactive:
//   farm2 [--level L1] [--assets DIR] [--debug]
//     mouse click: tap a car (parking lot / waiting stall), "+" on the sign, panel buttons
//     F1 debug panel, R restart the level, Esc quit
//
// Offline (hidden window, deterministic: one frame per logic tick, no wall clock):
//   farm2 --level L1 [--replay FILE] --shot TICK:out.png [--shot TICK:out2.png ...]
//   farm2 --level L1 [--replay FILE] --screenshot out.png [--at-tick TICK]    (one shot)
//     FILE  replay JSON (farm_sim --replay-out, or a hand-written command list)
//     TICK  N (after N logic ticks) | end (when the outcome is decided) | end+K (K ticks later)
//   --via-taps      play TapLotCar / TapStallCar commands as clicks on the car's current
//                   on-screen position (exercises hit testing + GameController like a player)
//   --expect win|fail   exit code 1 unless the run reaches this outcome (ctest)
//   --tap TICK:x,y  a click at logical (x, y) after TICK ticks (UI states for screenshots)
//
// Every game's input is saved as a replay (D19): interactive runs write replays/last.json next to
// the assets directory after every accepted input (the previous game moves to replays/prev.json
// when a new one starts); --save-replay PATH overrides the path, also for offline runs.
//   The offline driver is a tick loop that hands every tick to a list of frame outputs;
//   Phase 3 adds `--record DIR` (every tick -> DIR/frame_NNNNN.png, then ffmpeg) as one more
//   output of the same loop.
#include <raylib.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "app/FakeGameHost.h"
#include "core/game/Snapshot.h"
#include "view/DrawUtil.h"
#include "view/GameScene.h"
#include "view/ResourceManager.h"
#include "view/Viewport.h"

using namespace farm;
using namespace farm::view;

namespace {

struct TickSpec {
    bool fromEnd = false;  // relative to the tick the outcome was decided
    long long ticks = 0;
};

struct Shot {
    TickSpec at;
    std::string path;
    bool done = false;
};

struct Args {
    std::string assets;
    std::string level = "L1";
    bool debug = false;
    std::string replay;
    std::vector<Shot> shots;
    std::string screenshot, atTick = "0";
    long long maxTicks = 60LL * 60 * 10;
    bool viaTaps = false;
    std::vector<std::pair<long long, Vec2f>> taps;  // --tap TICK:x,y (logical px)
    std::string saveReplay;
    std::string expect;
};

bool parseTick(const std::string& s, TickSpec& out) {
    if (s.rfind("end", 0) == 0) {
        out.fromEnd = true;
        out.ticks = s.size() > 3 ? std::atoll(s.c_str() + 4) : 0;
        return s.size() == 3 || s[3] == '+';
    }
    char* endp = nullptr;
    out.ticks = std::strtoll(s.c_str(), &endp, 10);
    return endp && *endp == '\0' && !s.empty();
}

bool parseArgs(int argc, char** argv, Args& a) {
#ifdef FARM2_ASSET_DIR
    a.assets = FARM2_ASSET_DIR;
#endif
    if (FileExists("assets/color_table.json")) a.assets = "assets";
    for (int i = 1; i < argc; ++i) {
        const std::string k = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (k == "--assets") a.assets = next();
        else if (k == "--level") a.level = next();
        else if (k == "--debug") a.debug = true;
        else if (k == "--replay") a.replay = next();
        else if (k == "--screenshot") a.screenshot = next();
        else if (k == "--at-tick") a.atTick = next();
        else if (k == "--max-ticks") a.maxTicks = std::atoll(next().c_str());
        else if (k == "--via-taps") a.viaTaps = true;
        else if (k == "--tap") {
            const std::string v = next();
            long long t = 0;
            float x = 0, y = 0;
            if (std::sscanf(v.c_str(), "%lld:%f,%f", &t, &x, &y) != 3) {
                std::fprintf(stderr, "bad --tap %s (expected TICK:x,y)\n", v.c_str());
                return false;
            }
            a.taps.push_back({t, {x, y}});
        }
        else if (k == "--expect") a.expect = next();
        else if (k == "--save-replay") a.saveReplay = next();
        else if (k == "--shot") {
            const std::string v = next();
            const auto colon = v.find(':');
            Shot s;
            if (colon == std::string::npos || !parseTick(v.substr(0, colon), s.at)) {
                std::fprintf(stderr, "bad --shot %s (expected TICK:path.png)\n", v.c_str());
                return false;
            }
            s.path = v.substr(colon + 1);
            a.shots.push_back(s);
        } else {
            std::fprintf(stderr, "unknown argument %s\n", k.c_str());
            return false;
        }
    }
    if (!a.screenshot.empty()) {
        Shot s;
        if (!parseTick(a.atTick, s.at)) {
            std::fprintf(stderr, "bad --at-tick %s\n", a.atTick.c_str());
            return false;
        }
        s.path = a.screenshot;
        a.shots.push_back(s);
    }
    return true;
}

// Writes the scene's input recording (only when it changed since the last call).
struct ReplaySaver {
    std::string path;
    size_t written = 0;
    void save(const GameScene& scene, bool force = false) {
        if (path.empty() || (!force && scene.recording().commands.size() == written)) return;
        written = scene.recording().commands.size();
        std::ofstream(path) << replayToJson(scene.recording()).dump(1) << "\n";
    }
};

void renderFrame(Viewport& vp, GameScene& scene) {
    vp.beginLogical();
    scene.draw();
    vp.endLogical();
    BeginDrawing();
    vp.present({40, 32, 24, 255});
    EndDrawing();
}

// Deterministic offline run: replay commands at their recorded ticks, one frame per tick.
int runOffline(const Args& a, Viewport& vp, GameScene& scene, ReplaySaver& saver) {
    std::vector<Command> commands;
    if (!a.replay.empty()) {
        std::ifstream in(a.replay);
        const auto j = nlohmann::json::parse(in, nullptr, false);
        std::string err = "invalid json";
        auto rep = j.is_discarded() ? std::nullopt : replayFromJson(j, &err);
        if (!rep) {
            std::fprintf(stderr, "%s: %s\n", a.replay.c_str(), err.c_str());
            return 1;
        }
        if (rep->level != scene.levelId())
            std::fprintf(stderr, "warning: replay is for %s, playing it on %s\n", rep->level.c_str(), scene.levelId().c_str());
        commands = rep->commands;
    }
    size_t nextCmd = 0;
    int missedTaps = 0;
    long long outcomeTick = -1;
    std::vector<Shot> shots = a.shots;
    scene.setAlpha(1.f);
    for (long long t = 0;; ++t) {
        // frame outputs for the state after t ticks
        for (Shot& s : shots) {
            if (s.done) continue;
            const long long target = s.at.fromEnd ? (outcomeTick < 0 ? -1 : outcomeTick + s.at.ticks) : s.at.ticks;
            if (target != t) continue;
            renderFrame(vp, scene);
            renderFrame(vp, scene);  // the first frame of a hidden window may not be complete
            const bool ok = vp.exportPng(s.path.c_str());
            std::printf("%s %s (tick %lld, quota %d/%d, fruits left %d)\n", ok ? "saved" : "FAILED to save", s.path.c_str(), t,
                        scene.model().slots.used(), scene.model().slots.capacity(), scene.model().board.remaining());
            s.done = true;
        }
        bool left = false;
        for (const Shot& s : shots) left = left || !s.done;
        if (!left) break;
        if (t >= a.maxTicks) {
            std::fprintf(stderr, "stopped at --max-ticks %lld with shots pending (outcome %s)\n", a.maxTicks,
                         outcomeTick < 0 ? "undecided" : "decided");
            return 1;
        }
        for (const auto& [tt, at] : a.taps)
            if (tt == t) scene.tap(at);
        while (nextCmd < commands.size() && commands[nextCmd].tick <= scene.model().tick) {
            const Command& c = commands[nextCmd++];
            const bool tap = c.type == CommandType::TapLotCar || c.type == CommandType::TapStallCar;
            if (a.viaTaps && tap) missedTaps += scene.tapVehicleOnScreen(c.target) ? 0 : 1;
            else scene.submit(c);
        }
        scene.tick();
        scene.setAlpha(1.f);
        if (outcomeTick < 0 && scene.model().outcome != Outcome::Playing) {
            outcomeTick = t + 1;
            std::printf("outcome %s at tick %lld\n", scene.model().outcome == Outcome::Win ? "WIN" : "FAIL", outcomeTick);
        }
    }
    saver.save(scene, true);
    if (missedTaps > 0) {
        std::fprintf(stderr, "%d replayed clicks did not land on their car\n", missedTaps);
        if (!a.expect.empty()) return 1;
    }
    if (!a.expect.empty()) {
        const Outcome want = a.expect == "win" ? Outcome::Win : Outcome::Fail;
        if (scene.model().outcome != want) {
            std::fprintf(stderr, "expected outcome %s, got %s\n", a.expect.c_str(),
                         scene.model().outcome == Outcome::Playing ? "none" : (scene.model().outcome == Outcome::Win ? "win" : "fail"));
            return 1;
        }
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    Args args;
    if (!parseArgs(argc, argv, args)) return 2;
    const bool offline = !args.shots.empty();

    SetConfigFlags(FLAG_WINDOW_HIGHDPI | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE |
                   (offline ? FLAG_WINDOW_HIDDEN : 0));
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(540, 960, "Farm 2");
    SetTargetFPS(60);
    SetExitKey(KEY_ESCAPE);

    ResourceManager res(args.assets);
    Viewport viewport;
    viewport.init();

    ReplaySaver saver;
    saver.path = args.saveReplay;
    if (saver.path.empty() && !offline) {
        const std::string dir = args.assets + "/../replays";
        if (!DirectoryExists(dir.c_str())) MakeDirectory(dir.c_str());
        saver.path = dir + "/last.json";
    }

    std::unique_ptr<app::FakeGameHost> host;
    std::unique_ptr<GameScene> scene;
    auto load = [&](const std::string& level) {
        auto h = std::make_unique<app::FakeGameHost>();
        std::string err;
        auto s = GameScene::create(res, level, *h, &err);
        if (!s) {
            std::fprintf(stderr, "cannot start %s: %s\n", level.c_str(), err.c_str());
            return false;
        }
        if (scene && !scene->recording().commands.empty() && !offline && args.saveReplay.empty()) {
            saver.save(*scene, true);  // keep the finished game as replays/prev.json
            std::rename(saver.path.c_str(), (saver.path.substr(0, saver.path.size() - 9) + "prev.json").c_str());
        }
        const bool debug = scene ? scene->debug : args.debug;
        scene = std::move(s);  // the old scene goes before its host
        host = std::move(h);
        scene->debug = debug;
        saver.written = 0;
        return true;
    };
    if (!load(args.level)) {
        CloseWindow();
        return 1;
    }

    int rc = 0;
    if (offline) {
        rc = runOffline(args, viewport, *scene, saver);
    } else {
        while (!WindowShouldClose()) {
            if (IsKeyPressed(KEY_F1)) scene->debug = !scene->debug;
            if (IsKeyPressed(KEY_R)) load(scene->levelId());
            scene->pointer(fv(viewport.screenToLogical(GetMousePosition())), IsMouseButtonDown(MOUSE_BUTTON_LEFT));
            switch (scene->takeRequest()) {
                case SceneRequest::Retry: load(scene->levelId()); break;
                case SceneRequest::NextLevel: load(scene->nextLevelId()); break;
                default: break;
            }
            scene->update(GetFrameTime());
            saver.save(*scene);
            renderFrame(viewport, *scene);
        }
        saver.save(*scene, !scene->recording().commands.empty());
    }
    CloseWindow();
    return rc;
}
