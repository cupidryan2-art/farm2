// farm2: the playable game.
//
// Interactive:
//   farm2 [--level L1] [--assets DIR] [--debug]
//     mouse click: tap a car (parking lot / waiting stall), "+" on the sign, panel buttons
//     P / pause button: pause menu (resume, retry, level select, save, load)
//     S save, L load (saves/quick.json next to the assets directory: the complete game state)
//     F1 debug panel, R restart the level, Esc quit
//
// Offline (hidden window, deterministic: one frame per logic tick, no wall clock):
//   farm2 --level L1 [--replay FILE] --shot TICK:out.png [--shot TICK:out2.png ...]
//   farm2 --level L1 [--replay FILE] --screenshot out.png [--at-tick TICK]    (one shot)
//     FILE  replay JSON (farm_sim --replay-out, or a hand-written command list)
//     TICK  N (after N logic ticks) | end (when the outcome is decided) | end+K (K ticks later)
//   --via-taps      play TapLotCar / TapStallCar commands as clicks on the car's current
//                   on-screen position (exercises hit testing + GameController like a player)
//   --expect win|fail|fail-timeout|fail-deadlock
//                       exit code 1 unless the run reaches this outcome (and fail cause) (ctest)
//   --tap TICK:x,y  a click at logical (x, y) after TICK ticks (UI states for screenshots)
//   --ad-preview slot|revive|prop  draw the simulated ad dialog over every offline frame (screenshots)
//   --prop-info TICK:N  open the explanation panel of prop N (0 ufo, 1 claw, 2 shuffle) (screenshots)
//   --bench N       render a frame for each of N ticks (no frame cap) and print frame times
//   --speed 1|2     D42 x1 / x2: the monkey drives the game through update() at this speed (two
//                   logic ticks per frame at x2); other offline runs only show the button state
//   --record-input PATH   step 5: play normally; every frame's pointer (logical position, down)
//                   and F1/R/P/S/L key presses go to PATH (app/InputLog.h). The game runs on the
//                   frame clock (1 frame = 1/60 s of game and UI time) so the render matches.
//   --record-seconds S    with --record-input: stop after S seconds (default: when the window closes)
//   --render IN OUT.mp4   step 5: replay the input file at a fixed 1/60 s step, render every frame
//                   (1080x1920) and encode H.264 CRF 18, 60 fps, with the sound effects and music
//                   mixed offline at their frame times (AAC). OUT "-": no video, hashes only.
//   --frame-hashes PATH   with --render: one "frame hash" line per frame (determinism ctest)
//   --no-hand       with --render: no pointer hand over the video
//   --start-screen-shot PATH   one frame of the start screen (1 s after it opened) as a PNG, then exit
//   --render-audio PATH [--no-music]  with --render: also write the mix as a WAV (effects only with
//                   --no-music, for an edit with one continuous music track)
//   --render-log PATH  with --render: one line per highlight with its video time (supply fly-in, x2,
//                   props, last 10 s, fails / revives, F1 / F2, save / load) for editing
//   --verbose       with --record-input: also print the window geometry (points, framebuffer, raylib sizes)
//   --render-tail N with --render: frames rendered after the recording ends (default 30 = 0.5 s)
//   --sound-check   with --replay (D44): every sound file decodes, and playing the replay through the
//                   scene's buses, every event the audio view would sound has a file (no device needed)
//   --speed-check   with --replay: play it through update() at x1 and at x2 and compare the state
//                   hash at every tick both reach (the rules never see the speed)
//   --monkey SECONDS    soak test: SECONDS of game time (60 ticks each, one rendered frame per
//                       tick) of random play through the click path: cars, "+", props with targets,
//                       revive / retry / next level, pause, save + load. Levels cycle L1 -> L2 -> L3.
//                       Fails on a lock-up (a moving car that has not moved for 20 s).
//   --save-state TICK:path   save the game after TICK ticks (same format as the S key)
//   --load-state path        start from a save (the level comes from the save); replay commands
//                            before the saved tick are skipped (they are in the save already)
//
// Every game's input is saved as a replay (D19): interactive runs write replays/last.json next to
// the assets directory after every accepted input (the previous game moves to replays/prev.json
// when a new one starts); --save-replay PATH overrides the path, also for offline runs.
//   The offline driver is a tick loop that hands every tick to a list of frame outputs:
//   --record DIR        every tick from 0 is one video frame: DIR/frame_00000.png ... (60 fps,
//                       no wall clock, so the video is perfectly smooth), then
//                       ffmpeg -framerate 60 -i DIR/frame_%05d.png -c:v libx264 -pix_fmt yuv420p -crf 18 out.mp4
//   --record-until T    last recorded tick (default end+120: two seconds after the outcome)
//   --record-scale S    frame scale (default 1 = 1080x1920; 0.5 for quick previews)
#include <raylib.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "app/FakeGameHost.h"
#include "app/InputLog.h"
#include "app/Platform.h"
#include "core/common/Rng.h"
#include "core/game/Snapshot.h"
#include <rlgl.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <map>
#include <utility>

#include "view/DrawUtil.h"
#include "view/TextUtil.h"
#include "view/GameScene.h"
#include "view/Skin.h"
#include "view/AudioView.h"
#include "view/StartScreen.h"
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
    bool levelGiven = false;  // --level: skip the start screen
    bool debug = false;
    std::string replay;
    std::vector<Shot> shots;
    std::string screenshot, atTick = "0";
    long long maxTicks = 60LL * 60 * 10;
    bool viaTaps = false;
    std::vector<std::pair<long long, Vec2f>> taps;  // --tap TICK:x,y (logical px)
    std::vector<std::pair<long long, int>> propInfos;  // --prop-info TICK:N
    std::string saveReplay;
    long long bench = 0;
    bool logEvents = false;  // --bench N: render every one of N ticks and report frame times
    std::string expect;
    std::string adPreview;  // --ad-preview slot|revive|prop: draw that ad dialog over offline frames (screenshots)
    std::string recordDir;
    std::vector<std::pair<long long, std::string>> saveStates;  // --save-state TICK:path
    std::string loadState;
    long long monkey = 0;  // --monkey SECONDS
    int speed = 1;         // --speed 1|2 (D42)
    bool speedCheck = false;
    bool soundCheck = false;  // D44
    std::string recordInput;            // step 5: --record-input PATH (live play, frame clock)
    double recordSeconds = 0.0;         // step 5: --record-seconds S stops the recording after S s (0: on close)
    std::string renderIn, renderOut;    // step 5: --render IN OUT.mp4 (OUT "-": frame hashes only)
    std::string frameHashes;            // step 5: --frame-hashes PATH (one line per rendered frame)
    bool hand = true;                   // step 5: --no-hand hides the pointer hand in the video
    int debugPanel = 0;                 // --debug-panel 0|1|2: the F1 text panel at the bottom / top / hidden (F2)
    std::string startScreenShot;        // --start-screen-shot PATH: one frame of the start screen (1 s in), then exit
    std::string renderAudio;            // --render-audio PATH: also write the render's mix as a WAV
    bool noMusic = false;               // --no-music: that WAV without the music (sound effects only)
    std::string renderLog;              // --render-log PATH: timestamped highlights of the render (editing)
    bool verbose = false;               // --verbose: extra diagnostics (window geometry at the end of a recording)
    long long renderTail = 30;          // frames rendered after the last recorded one
    TickSpec recordUntil{true, 120};
    float recordScale = 1.f;
};

bool parseTick(const std::string& s, TickSpec& out) {
    if (s.rfind("end", 0) == 0) {
        out.fromEnd = true;
        out.ticks = s.size() > 3 ? std::atoll(s.c_str() + 4) : 0;
        return s.size() == 3 || s[3] == '+';
    }
    char* endp = nullptr;
    out.fromEnd = false;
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
        else if (k == "--level") { a.level = next(); a.levelGiven = true; }
        else if (k == "--debug") a.debug = true;
        else if (k == "--verbose") a.verbose = true;
        else if (k == "--render-log") a.renderLog = next();
        else if (k == "--render-audio") a.renderAudio = next();
        else if (k == "--start-screen-shot") a.startScreenShot = next();
        else if (k == "--no-music") a.noMusic = true;
        else if (k == "--debug-panel") a.debugPanel = std::atoi(next().c_str());
        else if (k == "--replay") a.replay = next();
        else if (k == "--screenshot") a.screenshot = next();
        else if (k == "--at-tick") a.atTick = next();
        else if (k == "--max-ticks") a.maxTicks = std::atoll(next().c_str());
        else if (k == "--via-taps") a.viaTaps = true;
        else if (k == "--bench") a.bench = std::atoll(next().c_str());
        else if (k == "--log-events") a.logEvents = true;
        else if (k == "--ad-preview") a.adPreview = next();
        else if (k == "--prop-info") {
            const std::string v = next();
            long long t = 0;
            int n = 0;
            if (std::sscanf(v.c_str(), "%lld:%d", &t, &n) != 2 || n < 0 || n > 2) {
                std::fprintf(stderr, "bad --prop-info %s (expected TICK:0..2)\n", v.c_str());
                return false;
            }
            a.propInfos.push_back({t, n});
        }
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
        else if (k == "--record") a.recordDir = next();
        else if (k == "--load-state") a.loadState = next();
        else if (k == "--monkey") a.monkey = std::atoll(next().c_str());
        else if (k == "--speed") a.speed = std::atoi(next().c_str()) == 2 ? 2 : 1;
        else if (k == "--speed-check") a.speedCheck = true;
        else if (k == "--sound-check") a.soundCheck = true;
        else if (k == "--record-input") a.recordInput = next();
        else if (k == "--record-seconds") a.recordSeconds = std::atof(next().c_str());
        else if (k == "--render") {
            a.renderIn = next();
            a.renderOut = next();
        } else if (k == "--frame-hashes") a.frameHashes = next();
        else if (k == "--no-hand") a.hand = false;
        else if (k == "--render-tail") a.renderTail = std::atoll(next().c_str());
        else if (k == "--save-state") {
            const std::string v = next();
            const auto colon = v.find(':');
            if (colon == std::string::npos) {
                std::fprintf(stderr, "bad --save-state %s (expected TICK:path)\n", v.c_str());
                return false;
            }
            a.saveStates.push_back({std::atoll(v.substr(0, colon).c_str()), v.substr(colon + 1)});
        }
        else if (k == "--record-until") {
            const std::string v = next();
            if (!parseTick(v, a.recordUntil)) {
                std::fprintf(stderr, "bad --record-until %s\n", v.c_str());
                return false;
            }
        } else if (k == "--record-scale") a.recordScale = static_cast<float>(std::atof(next().c_str()));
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

nlohmann::json readJsonFile(const std::string& path) {
    std::ifstream in(path);
    if (!in) return nlohmann::json();
    return nlohmann::json::parse(in, nullptr, false);
}

bool writeJsonFile(const std::string& path, const nlohmann::json& j) {
    std::ofstream out(path);
    out << j.dump(1) << "\n";
    return static_cast<bool>(out);
}

// The simulated ad dialog of the FakeGameHost ("+", revive, props; app side: the game only sees
// the answer). Same skin and layout as the game's popups (D33): ribbon, content, a row of
// buttons, a close button; pops in, shrinks and fades out when answered.
struct AdDialog {
    static constexpr float kTop = 680.f, kRowY = kTop + 390.f;
    double openedAt = -1, closedAt = -1e9;
    int pressed = -1;  // 0 confirm, 1 cancel, 2 close (= cancel)
    app::FakeGameHost::Ad lastKind = app::FakeGameHost::Ad::ExtraSlot;
    static Rectangle button(int i) {
        if (i == 2) return {930.f - 34.f - 44.f, kTop - 6.f - 44.f, 88.f, 88.f};
        return {i == 0 ? 552.f : 200.f, kRowY, 328.f, 108.f};
    }
    void answered(double now) {
        closedAt = now;
        openedAt = -1;
    }
    // open: the dialog of `kind`; closing: the last one shrinking for 0.18 s after the answer
    void draw(ResourceManager& res, const nlohmann::json& strings, double now, bool open, app::FakeGameHost::Ad kind) {
        using Ad = app::FakeGameHost::Ad;
        const double closeK = open ? 0.0 : (now - closedAt) / 0.18;
        if (!open && (closeK < 0.0 || closeK >= 1.0)) return;
        if (open) {
            lastKind = kind;
            if (openedAt < 0) openedAt = now;
        }
        const Ad k = lastKind;
        const char* title = k == Ad::Revive ? "revive_ad_title" : k == Ad::Prop ? "prop_ad_title" : "extra_slot_title";
        const char* desc = k == Ad::Revive ? "revive_ad_desc" : k == Ad::Prop ? "prop_ad_desc" : "extra_slot_desc";
        const float t = open ? static_cast<float>(std::min(1.0, (now - openedAt) / 0.3)) : 1.f;
        const float ck = static_cast<float>(closeK);
        const Font& zh = res.uiFont();
        const Skin skin(res);
        DrawRectangle(0, 0, 1080, 1920, withAlpha({30, 22, 14, 255}, 0.6f * (open ? std::min(1.f, t * 2.f) : 1.f - ck)));
        const float s = open ? 0.6f + 0.4f * easeOutBack(t) : 1.f - 0.25f * easeOutCubic(ck);
        uiAlpha() = open ? 1.f : 1.f - ck;
        rlPushMatrix();
        rlTranslatef(540, 900, 0);
        rlScalef(s, s, 1);
        rlTranslatef(-540, -900, 0);
        skin.panel({150, kTop, 780, kRowY + 108.f + 52.f - kTop});
        skin.ribbon({540, kTop + 6}, 620);
        drawTextOutlined(zh, strings.value(title, "").c_str(), {540, kTop - 2}, 60, 6, WHITE, {140, 16, 24, 255}, 4.f);
        // a "video" placeholder
        DrawRectangleRounded({330, kTop + 100, 420, 180}, 0.15f, 10, ua({60, 60, 70, 255}));
        DrawTriangle({520, kTop + 150}, {520, kTop + 230}, {585, kTop + 190}, ua({255, 255, 255, 220}));
        drawTextCentered(zh, strings.value(desc, "").c_str(), {540, kTop + 330}, 36, 2, {110, 72, 40, 255});
        const bool live = open;
        skin.close({button(2).x + 44, button(2).y + 44}, 88, live && pressed == 2 ? 1.f : 0.f);
        for (int i = 0; i < 2; ++i) {
            const SkinButton kindB = i == 0 ? SkinButton::Green : SkinButton::Gray;
            const Rectangle f = skin.button(button(i), kindB, live && pressed == i ? 1.f : 0.f);
            const std::string label = strings.value(i == 0 ? "confirm" : "cancel", "");
            const Vector2 c{f.x + f.width / 2, f.y + f.height / 2 - 4};
            if (i == 0) drawTextOutlined(zh, label.c_str(), c, 46, 3, WHITE, Skin::plinthColor(kindB), 3.f, false);
            else drawTextCentered(zh, label.c_str(), c, 46, 3, {110, 72, 40, 255});
        }
        rlPopMatrix();
        uiAlpha() = 1.f;
    }
};

void renderFrame(Viewport& vp, GameScene& scene, const std::function<void()>& overlay = {}) {
    vp.beginLogical();
    scene.draw();
    if (overlay) overlay();
    vp.endLogical();
    BeginDrawing();
    vp.present({40, 32, 24, 255});
    EndDrawing();
}

// Deterministic offline run: replay commands at their recorded ticks, one frame per tick.
int runOffline(const Args& a, Viewport& vp, GameScene& scene, ReplaySaver& saver, ResourceManager& res,
               const nlohmann::json& strings) {
    AdDialog preview;
    preview.openedAt = 0.0;  // opened at frame 0 (only screenshot frames are rendered)
    long long frameNo = 0;
    const auto kind = a.adPreview == "revive" ? app::FakeGameHost::Ad::Revive
                    : a.adPreview == "prop"   ? app::FakeGameHost::Ad::Prop
                                              : app::FakeGameHost::Ad::ExtraSlot;
    auto renderFrame = [&](Viewport& v, GameScene& sc) {
        ::renderFrame(v, sc, [&] {
            if (!a.adPreview.empty()) preview.draw(res, strings, static_cast<double>(frameNo) / kTicksPerSecond, true, kind);
        });
    };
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
    if (a.logEvents)
        scene.onEvent([](const GameEvent& e) {
            static const char* names[] = {"Dispatched", "Bumped", "SlotsFull", "NotWaiting", "StateChanged", "Merged",
                                          "FruitCollected", "RefillCommitted", "QuotaChanged", "Gone", "StashChanged",
                                          "LotShuffled", "OutcomeChanged"};
            if (e.type != EventType::StateChanged && e.type != EventType::QuotaChanged)
                std::printf("event %lld %s car %d a %d\n", static_cast<long long>(e.tick), names[static_cast<int>(e.type)],
                            e.vehicle, e.a);
        });
    size_t nextCmd = 0;
    while (nextCmd < commands.size() && commands[nextCmd].tick < scene.model().tick) ++nextCmd;  // --load-state
    int missedTaps = 0;
    std::vector<double> frameMs;
    long long outcomeTick = -1;
    std::vector<Shot> shots = a.shots;
    const bool recording = !a.recordDir.empty();
    bool recordDone = !recording;
    long long frames = 0;
    if (recording && !DirectoryExists(a.recordDir.c_str()) && MakeDirectory(a.recordDir.c_str()) != 0) {
        std::fprintf(stderr, "cannot create %s\n", a.recordDir.c_str());
        return 1;
    }
    scene.setAlpha(1.f);
    for (long long t = 0;; ++t) {
        frameNo = t;
        if (!recordDone) {  // one video frame per logic tick
            renderFrame(vp, scene);
            if (t == 0) renderFrame(vp, scene);  // the first frame of a hidden window may not be complete
            char name[64];
            std::snprintf(name, sizeof name, "/frame_%05lld.png", t);
            if (!vp.exportPng((a.recordDir + name).c_str(), a.recordScale)) {
                std::fprintf(stderr, "cannot write %s%s\n", a.recordDir.c_str(), name);
                return 1;
            }
            ++frames;
            const long long until = a.recordUntil.fromEnd ? (outcomeTick < 0 ? -1 : outcomeTick + a.recordUntil.ticks)
                                                          : a.recordUntil.ticks;
            if (until >= 0 && t >= until) {
                recordDone = true;
                std::printf("recorded %lld frames (%.1f s at 60 fps) to %s\n"
                            "  ffmpeg -framerate 60 -i %s/frame_%%05d.png -c:v libx264 -pix_fmt yuv420p -crf 18 out.mp4\n",
                            frames, static_cast<double>(frames) / 60.0, a.recordDir.c_str(), a.recordDir.c_str());
            }
        }
        // frame outputs for the state after t ticks
        for (Shot& s : shots) {
            if (s.done) continue;
            const long long target = s.at.fromEnd ? (outcomeTick < 0 ? -1 : outcomeTick + s.at.ticks) : s.at.ticks;
            if (target != t) continue;
            renderFrame(vp, scene);
            renderFrame(vp, scene);  // the first frame of a hidden window may not be complete
            const bool ok = vp.exportPng(s.path.c_str());
            std::printf("%s %s (frame %lld, tick %lld, quota %d/%d, fruits left %d)\n", ok ? "saved" : "FAILED to save",
                        s.path.c_str(), t, static_cast<long long>(scene.model().tick),
                        scene.model().slots.used(), scene.model().slots.capacity(), scene.model().board.total());
            s.done = true;
        }
        if (a.bench > 0) {
            if (t >= a.bench) break;
            const double t0 = GetTime();
            renderFrame(vp, scene);
            frameMs.push_back((GetTime() - t0) * 1000.0);
        }
        bool left = a.bench > 0 || !recordDone || (!a.expect.empty() && outcomeTick < 0);
        for (const auto& st : a.saveStates) left = left || st.first >= t;  // saved after this check
        for (const Shot& s : shots) left = left || !s.done;
        if (!left) break;
        if (t >= a.maxTicks) {
            std::fprintf(stderr, "stopped at --max-ticks %lld with shots pending (outcome %s)\n", a.maxTicks,
                         outcomeTick < 0 ? "undecided" : "decided");
            return 1;
        }
        for (const auto& [tt, path] : a.saveStates)
            if (tt == t) {
                const bool ok = writeJsonFile(path, scene.saveState());
                std::printf("%s %s (tick %lld)\n", ok ? "saved state" : "FAILED to save state", path.c_str(),
                            static_cast<long long>(scene.model().tick));
            }
        for (const auto& [tt, at] : a.taps)
            if (tt == t) scene.tap(at);
        for (const auto& [tt, n] : a.propInfos)
            if (tt == t) scene.openPropInfo(n);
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
            std::printf("outcome %s at tick %lld\n", scene.model().outcome == Outcome::Win ? "WIN" : "FAIL",
                        static_cast<long long>(scene.model().tick));
        }
    }
    if (!frameMs.empty()) {
        std::sort(frameMs.begin(), frameMs.end());
        double sum = 0;
        for (double v : frameMs) sum += v;
        std::printf("bench: %zu frames, avg %.2f ms, p50 %.2f ms, p99 %.2f ms, max %.2f ms (60 fps budget 16.7 ms)\n",
                    frameMs.size(), sum / static_cast<double>(frameMs.size()), frameMs[frameMs.size() / 2],
                    frameMs[frameMs.size() * 99 / 100], frameMs.back());
    }
    saver.save(scene, true);
    if (missedTaps > 0) {
        std::fprintf(stderr, "%d replayed clicks did not land on their car\n", missedTaps);
        if (!a.expect.empty()) return 1;
    }
    if (!a.expect.empty()) {
        const Outcome want = a.expect == "win" ? Outcome::Win : Outcome::Fail;
        const GameModel& m = scene.model();
        const bool causeOk = a.expect == "fail-timeout"    ? m.failCause == FailCause::Timeout
                             : a.expect == "fail-deadlock" ? m.failCause == FailCause::Deadlock
                                                           : true;
        if (m.outcome != want || !causeOk) {
            std::fprintf(stderr, "expected outcome %s, got %s (fail cause %s)\n", a.expect.c_str(),
                         m.outcome == Outcome::Playing ? "none" : (m.outcome == Outcome::Win ? "win" : "fail"), nameOf(m.failCause));
            return 1;
        }
    }
    return 0;
}


// D42 x1 / x2 consistency: the same replay played through update() (the real-time path) at x1
// (one tick per 1/60 s frame) and at x2 (two ticks per frame). Commands are fed right before the
// tick they were recorded for, whatever drives the ticks. The state hash must be the same at
// every tick both runs reach (x2 frames end on even ticks), and the outcome at the same tick.
int runSpeedCheck(const Args& a, ResourceManager& res, IGameHost& host) {
    std::vector<Command> commands;
    {
        const nlohmann::json j = readJsonFile(a.replay);
        std::string err = "invalid json";
        auto rep = j.is_object() ? replayFromJson(j, &err) : std::nullopt;
        if (!rep) {
            std::fprintf(stderr, "--speed-check needs --replay: %s\n", err.c_str());
            return 1;
        }
        commands = rep->commands;
    }
    struct Run {
        std::vector<uint64_t> hash;  // hash[t] = state after t ticks
        long long outcomeTick = -1;
        Outcome outcome = Outcome::Playing;
    };
    auto play = [&](int speed, long long untilTick, Run& run) {
        std::string err;
        auto sc = GameScene::create(res, a.level, host, &err);
        if (!sc) {
            std::fprintf(stderr, "cannot start %s: %s\n", a.level.c_str(), err.c_str());
            return false;
        }
        sc->setSpeed(speed);
        size_t next = 0;
        GameScene& scene = *sc;
        scene.onBeforeTick([&] {  // every tick, at both speeds: the outcome tick is exact
            if (run.outcomeTick < 0 && scene.model().outcome != Outcome::Playing) {
                run.outcomeTick = scene.model().tick;
                run.outcome = scene.model().outcome;
            }
            while (next < commands.size() && commands[next].tick <= scene.model().tick) scene.submit(commands[next++]);
        });
        run.hash.assign(1, stateHash(scene.model()));
        for (long long frame = 0; frame < 200000; ++frame) {
            scene.update(1.0 / kTicksPerSecond);
            const long long t = scene.model().tick;
            if (static_cast<long long>(run.hash.size()) <= t) run.hash.resize(static_cast<size_t>(t) + 1, 0);
            run.hash[static_cast<size_t>(t)] = stateHash(scene.model());
            if (untilTick >= 0 ? t >= untilTick : (run.outcomeTick >= 0 && t >= run.outcomeTick + 120)) break;
        }
        return true;
    };
    Run x1, x2;
    if (!play(1, -1, x1) || x1.outcomeTick < 0 || !play(2, static_cast<long long>(x1.hash.size()) - 1, x2)) {
        std::fprintf(stderr, "speed check: the x1 run did not finish\n");
        return 1;
    }
    long long compared = 0, mismatch = -1;
    for (size_t t = 0; t < x2.hash.size() && t < x1.hash.size(); ++t) {
        if (x2.hash[t] == 0 && t > 0) continue;  // inside an x2 frame: not observed
        ++compared;
        if (x2.hash[t] != x1.hash[t] && mismatch < 0) mismatch = static_cast<long long>(t);
    }
    const char* name = x1.outcome == Outcome::Win ? "WIN" : "FAIL";
    if (mismatch >= 0 || x1.outcomeTick != x2.outcomeTick || x1.outcome != x2.outcome) {
        std::fprintf(stderr, "speed check %s: x1 and x2 DIFFER (first at tick %lld; outcome x1 tick %lld, x2 tick %lld)\n",
                     a.level.c_str(), mismatch, x1.outcomeTick, x2.outcomeTick);
        return 1;
    }
    std::printf("speed check %s: x1 and x2 identical at %lld ticks (x1 %zu frames, x2 %zu frames), outcome %s at tick %lld\n",
                a.level.c_str(), compared, x1.hash.size() - 1, (x2.hash.size() - 1) / 2, name, x1.outcomeTick);
    return 0;
}
} // namespace

// D44: the files decode, and every sound the replay's events (and the UI events) ask for exists.
int runSoundCheck(const Args& a, GameScene& scene, ResourceManager& res) {
    std::map<std::string, double> seconds;
    std::string err;
    if (!AudioView::verifyFiles(res, seconds, &err)) {
        std::fprintf(stderr, "sound check: %s\n", err.c_str());
        return 1;
    }
    std::map<std::string, int> asked;
    scene.onEvent([&](const GameEvent& e) {
        if (const std::string s = AudioView::soundFor(e); !s.empty()) ++asked[s];
    });
    for (UiEvent u : {UiEvent::Button, UiEvent::SpeedX1, UiEvent::SpeedX2}) ++asked[AudioView::soundFor(u)];
    for (int p = 0; p < 3; ++p) {  // the props (their events: tests/test_sound_events.cpp)
        GameEvent e;
        e.type = EventType::PropUsed;
        e.a = p;
        ++asked[AudioView::soundFor(e)];
    }
    Replay rep;
    if (!a.replay.empty()) {
        const auto r = replayFromJson(readJsonFile(a.replay), &err);
        if (!r) {
            std::fprintf(stderr, "sound check: %s\n", err.c_str());
            return 1;
        }
        rep = *r;
    }
    size_t next = 0;  // each command at its recorded tick, like the offline runner
    for (int t = 0; t < 60 * 600 && scene.model().outcome == Outcome::Playing; ++t) {
        while (next < rep.commands.size() && rep.commands[next].tick <= scene.model().tick) scene.submit(rep.commands[next++]);
        scene.tick();
    }
    int missing = 0;
    for (const auto& [name, n] : asked) {
        const bool ok = seconds.count(name) > 0;
        missing += ok ? 0 : 1;
        std::printf("  %-16s %4d events  %s\n", name.c_str(), n, ok ? TextFormat("%.2f s", seconds[name]) : "MISSING");
    }
    std::printf("sound check: %zu files decode, %zu sounds asked for, %d missing -> %s\n", seconds.size(), asked.size(), missing,
                missing == 0 ? "all sounds present" : "FAILED");
    return missing == 0 ? 0 : 1;
}

// Step 5: a recorded input played at a fixed 1/60 s step. Every frame of the logical canvas
// (1080x1920) is hashed (FNV-1a 64) and piped to ffmpeg (libx264, CRF 18, 60 fps, yuv420p); the
// sound cues captured on the frame clock are mixed into a WAV and muxed as AAC. OUT "-": no video.
std::string shellQuote(const std::string& s) {
    std::string q = "'";
    for (char c : s) q += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return q + "'";
}

int renderVideo(const Args& a, const app::InputLog& log, Viewport& vp, AudioView& sound, const std::function<void()>& step) {
    const long long total = log.frames + a.renderTail;
    const bool video = a.renderOut != "-";
    const std::string videoTmp = a.renderOut + ".video.mp4", wavTmp = a.renderOut + ".audio.wav";
    FILE* pipe = nullptr;
    if (video) {
        const std::string cmd = "ffmpeg -v error -y -f rawvideo -pix_fmt rgba -s " + std::to_string(kLogicalW) + "x" +
                                std::to_string(kLogicalH) + " -r 60 -i - -c:v libx264 -preset medium -crf 18 -pix_fmt yuv420p " +
                                shellQuote(videoTmp);
        pipe = popen(cmd.c_str(), "w");
        if (!pipe) {
            std::fprintf(stderr, "render: cannot start ffmpeg\n");
            return 1;
        }
    }
    std::ofstream hashes;
    if (!a.frameHashes.empty()) hashes.open(a.frameHashes);
    uint64_t all = 1469598103934665603ull;
    for (long long f = 0; f < total; ++f) {
        step();
        Image img = LoadImageFromTexture(vp.canvas().texture);
        ImageFlipVertical(&img);
        const size_t bytes = static_cast<size_t>(img.width) * static_cast<size_t>(img.height) * 4;
        uint64_t h = 1469598103934665603ull;
        const auto* p = static_cast<const unsigned char*>(img.data);
        for (size_t i = 0; i < bytes; ++i) h = (h ^ p[i]) * 1099511628211ull;
        all = (all ^ h) * 1099511628211ull;
        if (hashes) hashes << f << " " << std::hex << h << std::dec << "\n";
        if (pipe && std::fwrite(img.data, 1, bytes, pipe) != bytes) {
            std::fprintf(stderr, "render: ffmpeg stopped reading at frame %lld\n", f);
            UnloadImage(img);
            pclose(pipe);
            return 1;
        }
        UnloadImage(img);
        if (f % 600 == 599) std::printf("  %lld / %lld frames\n", f + 1, total);
    }
    const double seconds = static_cast<double>(total) / 60.0;
    if (!a.renderAudio.empty()) {
        std::string err;
        if (!sound.writeMix(a.renderAudio, seconds, &err, !a.noMusic)) {
            std::fprintf(stderr, "render: %s\n", err.c_str());
            return 1;
        }
    }
    if (video) {
        if (pclose(pipe) != 0) {
            std::fprintf(stderr, "render: ffmpeg (video) failed\n");
            return 1;
        }
        std::string err;
        if (!sound.writeMix(wavTmp, seconds, &err)) {
            std::fprintf(stderr, "render: %s\n", err.c_str());
            return 1;
        }
        const std::string mux = "ffmpeg -v error -y -i " + shellQuote(videoTmp) + " -i " + shellQuote(wavTmp) +
                                " -map 0:v -map 1:a -c:v copy -c:a aac -b:a 192k -shortest -movflags +faststart " +
                                shellQuote(a.renderOut);
        if (std::system(mux.c_str()) != 0) {
            std::fprintf(stderr, "render: ffmpeg (mux) failed\n");
            return 1;
        }
        std::remove(videoTmp.c_str());
        std::remove(wavTmp.c_str());
    }
    std::printf("rendered %lld frames (%.2f s at 60 fps), %zu sound cues, frames hash %016llx%s%s\n", total, seconds,
                sound.cues().size(), static_cast<unsigned long long>(all), video ? " -> " : "", video ? a.renderOut.c_str() : "");
    return 0;
}

int main(int argc, char** argv) {
    Args args;
    // line-buffered stdout: raylib logs there, and a log must not be lost in a pipe buffer (ctest, CI)
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    if (!parseArgs(argc, argv, args)) return 2;
    const bool offline = !args.shots.empty() || args.bench > 0 || !args.recordDir.empty() || !args.saveStates.empty() ||
                         !args.expect.empty() || args.monkey > 0 || args.speedCheck || args.soundCheck ||
                         !args.startScreenShot.empty();
    const bool rendering = !args.renderIn.empty(), recordingInput = !args.recordInput.empty();
    app::InputLog inputLog;
    if (rendering) {  // the level, the start screen and the preferences come from the recording
        std::string err;
        if (!app::InputLog::fromJson(readJsonFile(args.renderIn), inputLog, &err)) {
            std::fprintf(stderr, "--render %s: %s\n", args.renderIn.c_str(), err.c_str());
            return 2;
        }
        args.level = inputLog.level;
        args.levelGiven = !inputLog.startScreen;
    }
    if ((rendering || recordingInput) && (offline || !args.loadState.empty())) {
        std::fprintf(stderr, "--record-input / --render cannot be combined with offline modes or --load-state\n");
        return 2;
    }
    nlohmann::json startState;
    if (!args.loadState.empty()) {  // the level comes from the save
        startState = readJsonFile(args.loadState);
        if (!startState.is_object()) {
            std::fprintf(stderr, "cannot read %s\n", args.loadState.c_str());
            return 2;
        }
        args.level = startState.value("level", args.level);
    }

#ifdef __EMSCRIPTEN__
    // web: the canvas is the browser window (Platform.h fitWindow keeps it so)
    // No FLAG_WINDOW_RESIZABLE: raylib's own browser-resize handler would reset the canvas to
    // CSS pixels; the app sizes the canvas itself at the device's pixel density (Platform.h
    // fitWindow). A tab opened in the background may report 0 x 0: start at 540 x 960 then.
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    SetTraceLogLevel(LOG_WARNING);
    int m[10];
    farm2_viewport_metrics(m);
    InitWindow(m[0] > 0 ? m[0] : 540, m[1] > 0 ? m[1] : 960, "Farm 2");
#else
    // No MSAA hint: the game is drawn into the logical canvas (a render texture, never multisampled)
    // and only that texture is drawn to the window, so MSAA on the window gave nothing; and without a
    // GPU (CI virtual machines) macOS has no multisampled pixel format and window creation fails.
    SetConfigFlags(FLAG_WINDOW_HIGHDPI | FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE |
                   (offline || rendering ? FLAG_WINDOW_HIDDEN : 0));
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(540, 960, "Farm 2");
    if (!IsWindowReady()) {  // no display / no OpenGL context (e.g. a headless machine): stop cleanly
        std::fprintf(stderr, "farm2: cannot open a window with an OpenGL context (no display?)\n");
        return 3;
    }
    app::fitWindowToMonitor(540, 960);  // a display shorter than 960 points: see Platform.h
#endif
    SetTargetFPS(offline || rendering ? 0 : 60);  // offline / render: as fast as possible (no wall clock)
    SetExitKey(KEY_ESCAPE);

    ResourceManager res(args.assets);
    Viewport viewport;
    viewport.init();

    ReplaySaver saver;
    saver.path = args.saveReplay;
    if (saver.path.empty() && !offline && !rendering) {
        const std::string dir = args.assets + "/../replays";
        if (!DirectoryExists(dir.c_str())) MakeDirectory(dir.c_str());
        saver.path = dir + "/last.json";
    }

    // one host for the whole run: the player's prop stock and preferences survive level changes
    auto host = std::make_unique<app::FakeGameHost>();
    host->setAutoGrant(offline);
    if (rendering)  // step 5: the preferences the player had when the recording started
        for (const std::string& f : inputLog.prefs) host->setFlag(f);
    if (!offline && !rendering && !app::isWeb()) {  // D42: desktop preferences (x1 / x2) between runs
        const std::string dir = args.assets + "/../saves";
        if (!DirectoryExists(dir.c_str())) MakeDirectory(dir.c_str());
        host->usePrefsFile(dir + "/prefs.txt");
    }
    std::unique_ptr<GameScene> scene;
    // GPU resources must go before the GL context: the scene (BoardView's ground texture), the
    // logical canvas and every texture / font. Every CloseWindow() below comes right after this.
    auto releaseGraphics = [&] {
        scene.reset();
        viewport.release();
        res.unloadAll();
    };
    const nlohmann::json strings = [&] {
        std::ifstream in(res.path("i18n/strings_zh.json"));
        return nlohmann::json::parse(in, nullptr, false);
    }();
    AdDialog dialog;
    bool wasDown = false;
    std::function<void(GameScene&)> onSceneCreated;  // D44: the interactive run hooks the audio view here
    auto load = [&](const std::string& level) {
        std::string err;
        auto s = GameScene::create(res, level, *host, &err);
        if (!s) {
            std::fprintf(stderr, "cannot start %s: %s\n", level.c_str(), err.c_str());
            return false;
        }
        if (scene && !scene->recording().commands.empty() && !offline && args.saveReplay.empty()) {
            saver.save(*scene, true);  // keep the finished game as replays/prev.json
            std::rename(saver.path.c_str(), (saver.path.substr(0, saver.path.size() - 9) + "prev.json").c_str());
        }
        const bool debug = scene ? scene->debug : args.debug;
        const int debugPanel = scene ? scene->debugPanel : args.debugPanel;
        host->cancelDialog();  // an unanswered ad of the old game
        scene = std::move(s);
        scene->debug = debug;
        scene->debugPanel = debugPanel;
        if (onSceneCreated) onSceneCreated(*scene);
        saver.written = 0;
        return true;
    };
    if (!args.startScreenShot.empty()) {  // the start screen alone, offline (video title)
        std::vector<LevelEntry> levels;
        for (int i = 1; FileExists(res.path("levels/L" + std::to_string(i) + ".json").c_str()); ++i) {
            const nlohmann::json lj = readJsonFile(res.path("levels/L" + std::to_string(i) + ".json"));
            levels.push_back({"L" + std::to_string(i), lj.is_object() ? lj.value("name", std::string()) : std::string()});
        }
        StartScreen start(res, strings, levels);
        viewport.beginLogical();
        start.draw(1.0);
        viewport.endLogical();
        const bool ok = viewport.exportPng(args.startScreenShot.c_str());
        std::printf("%s %s\n", ok ? "wrote" : "cannot write", args.startScreenShot.c_str());
        releaseGraphics();
        CloseWindow();
        return ok ? 0 : 1;
    }
    if (!load(args.level)) {
        releaseGraphics();
        CloseWindow();
        return 1;
    }

    if (!startState.is_null()) {
        std::string err;
        if (!scene->loadState(startState, &err)) {
            std::fprintf(stderr, "%s: %s\n", args.loadState.c_str(), err.c_str());
            releaseGraphics();
            CloseWindow();
            return 1;
        }
        std::printf("loaded %s (%s, tick %lld)\n", args.loadState.c_str(), scene->levelId().c_str(),
                    static_cast<long long>(scene->model().tick));
    }
    // quick save: saves/quick.json on desktop, the browser's localStorage on the web (Platform.h)
    const std::string saveDir = args.assets + "/../saves";
    // step 5: a render works on its own copy of the quick save the recording started with
    const std::string savePath = app::isWeb() ? std::string("quick")
                                 : rendering  ? args.renderIn + ".render_quick.json"
                                              : saveDir + "/quick.json";
    if (rendering) {
        if (inputLog.quickSave.is_object()) std::ofstream(savePath) << inputLog.quickSave.dump(1);
        else std::remove(savePath.c_str());
    }
    if (recordingInput) {
        inputLog.level = args.level;
        inputLog.startScreen = !args.levelGiven;
        inputLog.prefs = host->prefs();
        const auto text = app::storageRead(savePath);
        inputLog.quickSave = text ? nlohmann::json::parse(*text, nullptr, false) : nlohmann::json();
        if (inputLog.quickSave.is_discarded()) inputLog.quickSave = nlohmann::json();
    }
    // --render-log: highlights with their video time (frame / 60 s); set by the interactive branch
    std::function<void(const std::string&)> highlight = [](const std::string&) {};
    auto saveGame = [&] {
        highlight("存档（S / 暂停菜单）");
        if (!app::isWeb() && !DirectoryExists(saveDir.c_str())) MakeDirectory(saveDir.c_str());
        scene->toast(app::storageWrite(savePath, scene->saveState().dump(1)) ? "saved" : "save_failed");
    };
    auto loadGame = [&] {
        highlight("读档（L / 暂停菜单）");
        const auto text = app::storageRead(savePath);
        const nlohmann::json j = text ? nlohmann::json::parse(*text, nullptr, false) : nlohmann::json();
        if (!j.is_object()) return scene->toast("no_save");
        const std::string level = j.value("level", std::string());
        if (level != scene->levelId() && !load(level)) return scene->toast("no_save");
        std::string err;
        if (!scene->loadState(j, &err)) {
            std::fprintf(stderr, "load: %s\n", err.c_str());
            return scene->toast("no_save");
        }
        saver.save(*scene, true);  // replays/last.json = the loaded game's input so far
        scene->toast("loaded");
    };

    int rc = 0;
    if (args.monkey > 0) {
        // soak test (Phase 3 acceptance "15 minutes without a crash or a lock-up")
        Rng rng(0x5EEDull);
        // one iteration = one rendered frame through update() (the real-time path): one logic
        // tick at x1, two at x2 (D42); the game time stays `monkey` seconds
        const int spd = args.speed;
        scene->setSpeed(spd);
        const long long total = args.monkey * kTicksPerSecond / spd;
        int speedTaps = 0;
        int games = 0, wins = 0, fails = 0, revives = 0, props = 0, saves = 0, pauses = 0;
        double worstMs = 0;
        std::vector<std::pair<VehicleState, float>> last;
        std::vector<long long> still;
        long long pauseLeft = 0, next = 20, endAt = -1;
        nlohmann::json quick;
        const Vec2f propAt[3] = {{210, 1828}, {540, 1828}, {870, 1828}};  // prop button centres (layout props, D35)
        for (long long t = 0; t < total; ++t) {
            const double t0 = GetTime();
            const GameModel& m = scene->model();
            if (m.outcome != Outcome::Playing) {  // a short look at the panel, then revive / next game
                if (endAt < 0) endAt = t;
                if (t - endAt > 90) {
                    ++games;
                    if (m.outcome == Outcome::Fail && scene->revivesLeft() > 0 && rng.below(2) == 0) {
                        scene->tap({540, 1096});  // revive button
                        ++revives;
                    } else {
                        (m.outcome == Outcome::Win ? wins : fails)++;
                        const std::string lv = scene->levelId() == "L1" ? "L2" : scene->levelId() == "L2" ? "L3" : "L1";
                        if (!load(lv)) { rc = 1; break; }
                        last.clear();
                    }
                    endAt = -1;
                }
            } else if (pauseLeft > 0) {
                if (--pauseLeft == 0) scene->setPaused(false);
            } else if (t >= next) {
                next = t + 20 + rng.below(40);
                const uint32_t r = rng.below(100);
                if (r < 70) {  // tap a car that can be tapped (lot, stall, stash)
                    // mostly cars that can leave; ~15% of the taps may hit a blocked lot car (it
                    // bounces), so games last long enough to soak the later game too
                    const bool anyCar = rng.below(100) < 15;
                    std::vector<VehicleId> cand;
                    for (const auto& v : m.vehicles)
                        if ((v.state == VehicleState::InParking && (anyCar || m.lot.canExit(v.id))) ||
                            v.state == VehicleState::Parked || v.state == VehicleState::Stashed)
                            cand.push_back(v.id);
                    if (!cand.empty()) scene->tapVehicleOnScreen(cand[rng.below(static_cast<uint32_t>(cand.size()))]);
                } else if (r < 82) {  // a prop, then (if it needs one) a target
                    scene->tap(propAt[rng.below(3)]);
                    if (const Vec2f a = scene->propInfoAction(); a.x >= 0) scene->tap(a);  // "use" / "watch an ad"
                    std::vector<VehicleId> cand;
                    for (const auto& v : m.vehicles)
                        if (v.state == VehicleState::InParking || v.state == VehicleState::Parked) cand.push_back(v.id);
                    if (!cand.empty()) scene->tapVehicleOnScreen(cand[rng.below(static_cast<uint32_t>(cand.size()))]);
                    ++props;
                } else if (r < 85) {
                    scene->tap({607, 667});  // "+" (auto-granted offline)
                } else if (r < 87) {  // D42: the x1 / x2 button, then back to the run's speed a moment later
                    scene->tap({166, 1104});  // layout speedButton
                    ++speedTaps;
                } else if (r < 92) {
                    scene->setPaused(true);
                    pauseLeft = 30 + rng.below(60);
                    ++pauses;
                } else if (r < 96) {
                    quick = scene->saveState();
                    ++saves;
                } else if (quick.is_object() && quick.value("level", "") == scene->levelId()) {
                    std::string err;
                    if (!scene->loadState(quick, &err)) { std::fprintf(stderr, "monkey load: %s\n", err.c_str()); rc = 1; break; }
                    last.clear();
                }
            }
            if (t % 600 == 599 && scene->speed() != spd) scene->setSpeed(spd);  // back to the run's speed
            scene->update(1.0 / kTicksPerSecond);
            renderFrame(viewport, *scene);
            worstMs = std::max(worstMs, (GetTime() - t0) * 1000.0);
            // lock-up: a car in a moving state whose route position has not changed for 20 s
            const GameModel& mm = scene->model();
            if (!scene->paused()) {
                last.resize(mm.vehicles.size(), {VehicleState::Gone, -1.f});
                still.resize(mm.vehicles.size(), 0);
                for (size_t i = 0; i < mm.vehicles.size(); ++i) {
                    const Vehicle& v = mm.vehicles[i];
                    const bool same = last[i].first == v.state && last[i].second == v.s;
                    still[i] = v.moving() && same ? still[i] + 1 : 0;
                    last[i] = {v.state, v.s};
                    if (still[i] * scene->speed() > 20 * kTicksPerSecond) {
                        std::fprintf(stderr, "LOCK-UP: %s tick %lld car %zu (%s) has not moved for 20 s\n", scene->levelId().c_str(),
                                     static_cast<long long>(mm.tick), i, nameOf(v.state));
                        rc = 1;
                    }
                }
            }
            if (rc != 0) break;
            if (t % (60 * kTicksPerSecond / spd) == 0)
                std::printf("monkey %lld s: %s tick %lld, games %d\n", t * spd / kTicksPerSecond, scene->levelId().c_str(),
                            static_cast<long long>(scene->model().tick), games);
        }
        std::printf("monkey (x%d): %lld s of play, %d games finished (%d wins, %d fails), %d revives, %d prop taps, %d pauses, %d saves, "
                    "%d speed taps; worst frame %.1f ms; %s\n",
                    spd, args.monkey, games, wins, fails, revives, props, pauses, saves, speedTaps, worstMs,
                    rc == 0 ? "no crash, no lock-up" : "FAILED");
    } else if (args.speedCheck) {
        rc = runSpeedCheck(args, res, *host);
    } else if (args.soundCheck) {
        rc = runSoundCheck(args, *scene, res);
    } else if (offline) {
        if (args.speed == 2) scene->setSpeed(2);  // shows the x2 button (screenshots); ticks stay one per frame
        rc = runOffline(args, viewport, *scene, saver, res, strings);
    } else {
        // one frame of the interactive game (a plain loop on desktop; the browser calls it per
        // animation frame on the web, see below)
        app::AudioGate audio;
        if (!rendering) audio.startup();  // a render mixes offline: no device
        // Step 5: recording and rendering run on the frame clock (frame / 60 s), so the game, the
        // menus and every sound cue land on the same frames in the live session and its render.
        long long frameNo = 0;
        const bool frameClock = rendering || recordingInput;
        const double wallStart = GetTime();
        auto clockNow = [&] { return frameClock ? static_cast<double>(frameNo) / 60.0 : GetTime() - wallStart; };
        std::ofstream hlog;
        if (rendering && !args.renderLog.empty()) {
            hlog.open(args.renderLog);
            highlight = [&](const std::string& what) {
                const long long f = frameNo;
                char t[32];
                std::snprintf(t, sizeof t, "%02lld:%05.2f", f / 3600, static_cast<double>(f % 3600) / 60.0);
                hlog << t << "  frame " << f << "  " << what << "\n";
            };
        }
        // D44: sound listens to the scene's buses (rules + buttons); offline runs stay silent.
        // A render captures the cues instead of playing them and mixes them into the video.
        AudioView sound(res, *host, rendering ? AudioView::Mode::Capture : AudioView::Mode::Live);
        sound.setClock(clockNow);
        bool soundLoaded = false;
        auto ensureSound = [&] {
            if (soundLoaded || (!rendering && !audio.ready())) return;
            std::string err;
            soundLoaded = sound.load(&err);
            std::fprintf(stderr, soundLoaded ? "sound on (music %s, effects %s)\n" : "sound off: %s\n",
                         soundLoaded ? (host->flag(AudioView::kMuteMusicPref) ? "muted" : "playing") : err.c_str(),
                         host->flag(AudioView::kMuteSfxPref) ? "muted" : "on");
        };
        ensureSound();
        onSceneCreated = [&sound, rendering, &highlight](GameScene& s) {
            highlight("关卡开始 " + s.levelId());
            GameScene* sp = &s;
            s.onEvent([&sound, &highlight, sp](const GameEvent& e) {
                sound.onGame(e);
                switch (e.type) {
                    case EventType::RefillCommitted:
                        if (e.b > 0) highlight("补给飞入 " + std::to_string(e.b) + " 个（补位共 " + std::to_string(e.a) + " 步）");
                        if (e.c > 0) {
                            static int fallbacks = 0;
                            highlight("兜底补位（D52）第 " + std::to_string(++fallbacks) + " 次：" + std::to_string(e.c) +
                                      " 格从相邻径向补入，逻辑 tick " + std::to_string(e.tick));
                        }
                        break;
                    case EventType::PropUsed: highlight(e.a == 0 ? "道具：飞碟" : e.a == 1 ? "道具：抓钩" : "道具：刷新"); break;
                    case EventType::TimerTick:
                        if (e.a == 10) highlight("倒计时最后 10 秒");
                        break;
                    case EventType::OutcomeChanged: {
                        const auto o = static_cast<Outcome>(e.a);
                        if (o == Outcome::Win) highlight("胜利");
                        else if (o == Outcome::Playing) highlight("复活 / 解围，回到对局");
                        else
                            highlight(std::string(static_cast<FailCause>(e.b) == FailCause::Timeout ? "失败：超时" : "失败：死局") +
                                      "（还能复活 " + std::to_string(sp->revivesLeft()) + " 次" +
                                      (sp->revivesLeft() == 0 ? "，面板提示复活次数已用完" : "") + "）");
                        break;
                    }
                    case EventType::QuotaChanged: break;
                    default: break;
                }
            });
            s.onUi([&sound, &highlight](UiEvent e) {
                sound.onUi(e);
                if (e == UiEvent::SpeedX2) highlight("切到 ×2");
                if (e == UiEvent::SpeedX1) highlight("切回 ×1");
            });
            if (rendering) s.setFpsLabel(60);  // the F1 panel: same pixels in every render
        };
        onSceneCreated(*scene);
        app::installInput();
        // Start screen first (unless --level was given), and every level change through the iris
        // transition: the scene is swapped while the screen is covered (step 3).
        std::vector<LevelEntry> levels;
        for (int i = 1; FileExists(res.path("levels/L" + std::to_string(i) + ".json").c_str()); ++i) {
            const nlohmann::json lj = readJsonFile(res.path("levels/L" + std::to_string(i) + ".json"));
            levels.push_back({"L" + std::to_string(i), lj.is_object() ? lj.value("name", std::string()) : std::string()});
        }
        auto startScreen = std::make_unique<StartScreen>(res, strings, levels);
        startScreen->onUi([&sound](UiEvent e) { sound.onUi(e); });
        bool onStart = !args.levelGiven && startState.is_null();
        const double startedAt = clockNow();
        LevelTransition transition;
        std::string nextLevel;  // "" + transition: back to the start screen
        auto levelTitle = [&](const std::string& id) {
            std::string t = strings.value("level_title", std::string("{n}"));
            for (const auto& l : levels)
                if (l.id == id) {
                    if (const auto k = t.find("{n}"); k != std::string::npos) t.replace(k, 3, id.substr(1));
                    if (const auto k = t.find("{name}"); k != std::string::npos) t.replace(k, 6, l.name);
                }
            return t;
        };
        auto goLevel = [&](const std::string& id) {
            if (id.empty() || transition.active()) return;
            nextLevel = id;
            transition.start(clockNow(), levelTitle(id));
        };
        auto goHome = [&] {
            if (transition.active()) return;
            nextLevel.clear();
            transition.start(clockNow(), "");
        };
        // Step 5: where the player touches, drawn over the video (on by default, --no-hand)
        double pressedAt = -1e9;
        auto drawHand = [&](Vec2f at, bool down, double now) {
            if (!rendering || !args.hand) return;
            const double since = now - pressedAt;
            if (since >= 0.0 && since < 0.35) {  // a ripple on every press
                const float r = static_cast<float>(since / 0.35);
                DrawRing(rv(at), 20.f + 46.f * r, 27.f + 46.f * r, 0.f, 360.f, 48, withAlpha(WHITE, 0.85f * (1.f - r)));
            }
            const Texture2D& hand = res.texture("ui/hand_point.png");
            const float sc = (down ? 150.f : 165.f) / static_cast<float>(hand.height);  // pressed: a little smaller
            const float w = static_cast<float>(hand.width) * sc, h = static_cast<float>(hand.height) * sc;
            // hand_point.png points up-left with its fingertip at (3.8%, 3.4%) of the image
            const Vector2 tip{0.038f * w, 0.034f * h};
            const Rectangle src{0, 0, static_cast<float>(hand.width), static_cast<float>(hand.height)};
            DrawTexturePro(hand, src, {at.x - tip.x + 10.f, at.y - tip.y + 12.f, w, h}, {0, 0}, 0.f, {40, 30, 20, 70});
            DrawTexturePro(hand, src, {at.x - tip.x, at.y - tip.y, w, h}, {0, 0}, 0.f, WHITE);
        };
        size_t inputCursor = 0;
        auto frame = [&] {
            const app::Insets safe = app::fitWindow();
            viewport.setInsets(safe.l, safe.t, safe.r, safe.b);
            const double now = clockNow();
            if (transition.takeSwap(now)) {  // covered: swap what is shown underneath
                if (nextLevel.empty()) {
                    if (scene) scene->setPaused(false);
                    onStart = true;
                } else {
                    load(nextLevel);
                    onStart = false;
                }
            }
            app::InputFrame in;
            if (rendering) {
                in = inputLog.at(frameNo, inputCursor);
            } else {
                const app::Pointer ptr = app::pointer();
                const Vec2f m = fv(viewport.screenToLogical(ptr.pos));
                in.x = m.x;
                in.y = m.y;
                in.down = ptr.down;
                in.keys = static_cast<uint8_t>((IsKeyPressed(KEY_F1) ? app::kKeyF1 : 0) | (IsKeyPressed(KEY_R) ? app::kKeyR : 0) |
                                               (IsKeyPressed(KEY_P) ? app::kKeyP : 0) | (IsKeyPressed(KEY_S) ? app::kKeyS : 0) |
                                               (IsKeyPressed(KEY_L) ? app::kKeyL : 0) | (IsKeyPressed(KEY_F2) ? app::kKeyF2 : 0));
                if (recordingInput) inputLog.push(frameNo, in);
            }
            const Vec2f mouse{in.x, in.y};
            const bool down = in.down;
            if (down && !wasDown) {
                audio.onPress();
                pressedAt = now;
            }
            ensureSound();  // web: the device opens on the first press
            sound.update();
            if (onStart) {
                const std::string chosen = transition.active() ? std::string() : startScreen->pointer(mouse, down, now);
                wasDown = down;
                if (!chosen.empty()) goLevel(chosen);
                viewport.beginLogical();
                startScreen->draw(now - startedAt);
                transition.draw(res, now);
                drawHand(mouse, down, now);
                viewport.endLogical();
                BeginDrawing();
                viewport.present({40, 32, 24, 255});
                EndDrawing();
                return;
            }
            scene->setHeld(host->dialogOpen());  // D40: the countdown waits while an ad dialog is open
            if (!transition.active()) {
                if (in.keys & app::kKeyF1) {
                    scene->debug = !scene->debug;
                    highlight(scene->debug ? "F1 调试面板打开" : "F1 调试面板关闭");
                }
                if (in.keys & app::kKeyF2) {
                    scene->debugPanel = (scene->debugPanel + 1) % 3;  // bottom / top / lines only
                    const char* where[3] = {"底部", "顶部", "只显示调试线"};
                    highlight(std::string("F2 面板切到") + where[scene->debugPanel]);
                }
                if (in.keys & app::kKeyR) goLevel(scene->levelId());
                if (in.keys & app::kKeyP) scene->setPaused(!scene->paused());
                if (in.keys & app::kKeyS) saveGame();
                if (in.keys & app::kKeyL) loadGame();
                if (host->dialogOpen()) {  // modal: the game is held underneath (D40)
                    if (down && !wasDown)
                        for (int i = 0; i < 3; ++i)
                            if (CheckCollisionPointRec(rv(mouse), AdDialog::button(i))) dialog.pressed = i;
                    if (!down && wasDown) {
                        if (dialog.pressed >= 0 && CheckCollisionPointRec(rv(mouse), AdDialog::button(dialog.pressed))) {
                            dialog.answered(now);
                            host->answerDialog(dialog.pressed == 0);
                        }
                        dialog.pressed = -1;
                    }
                } else {
                    scene->pointer(mouse, down);
                }
            }
            wasDown = down;
            switch (scene->takeRequest()) {
                case SceneRequest::Retry: goLevel(scene->levelId()); break;
                case SceneRequest::NextLevel: goLevel(scene->nextLevelId()); break;
                case SceneRequest::GoLevel: goLevel(scene->requestedLevel()); break;
                case SceneRequest::Home: goHome(); break;
                case SceneRequest::Save: saveGame(); break;
                case SceneRequest::Load: loadGame(); break;
                default: break;
            }
            scene->update(frameClock ? 1.0 / 60.0 : GetFrameTime());
            saver.save(*scene);
            renderFrame(viewport, *scene, [&] {
                dialog.draw(res, strings, now, host->dialogOpen(), host->dialogKind());
                transition.draw(res, now);
                drawHand(mouse, down, now);
            });
        };
#ifdef __EMSCRIPTEN__
        // the browser drives the frames; main never returns, so everything above stays alive
        static std::function<void()> webFrame;
        webFrame = [&] {
            frame();
            ++frameNo;
        };
        emscripten_set_main_loop([] { webFrame(); }, 0, 1);
#else
        // the game state as both runs print it: "L1 tick 526, state hash 9a81d58a5c1b5de8"
        auto stateHex = [&] {
            char h[17];
            std::snprintf(h, sizeof h, "%016llx", static_cast<unsigned long long>(stateHash(scene->model())));
            return std::string(h);
        };
        auto stateLine = [&] {
            return scene->levelId() + " tick " + std::to_string(scene->model().tick) + ", state hash " + stateHex();
        };
        if (rendering) {
            bool endOk = true;
            rc = renderVideo(args, inputLog, viewport, sound, [&] {
                frame();
                ++frameNo;
                if (frameNo != inputLog.frames) return;  // the recording's last frame: compare before the tail
                const bool known = !inputLog.endHash.empty();
                endOk = !known || (inputLog.endLevel == scene->levelId() && inputLog.endTick == scene->model().tick &&
                                   inputLog.endHash == stateHex());
                std::printf("end of recording (frame %lld): %s -> %s\n", frameNo, stateLine().c_str(),
                            !known ? "the recording has no end state to compare"
                            : endOk ? "matches the recording"
                                    : ("MISMATCH, recorded " + inputLog.endLevel + " tick " + std::to_string(inputLog.endTick) +
                                       ", state hash " + inputLog.endHash).c_str());
            });
            std::printf("after %lld tail frames: %s\n", args.renderTail, stateLine().c_str());
            if (rc == 0 && !endOk) rc = 1;
            if (hlog) hlog << "end of recording frame " << inputLog.frames << " (" << static_cast<double>(inputLog.frames) / 60.0 << " s): "
                           << (endOk ? "matches the recording" : "MISMATCH") << "\n";
        } else {
            const long long limit = args.recordSeconds > 0 ? static_cast<long long>(args.recordSeconds * 60.0) : -1;
            while (!WindowShouldClose() && (limit < 0 || frameNo < limit)) {
                frame();
                ++frameNo;
            }
        }
        if (recordingInput) {  // the end state goes into the file: the render checks it on the same frame
            inputLog.endLevel = scene->levelId();
            inputLog.endTick = scene->model().tick;
            inputLog.endHash = stateHex();
            int presses = 0;
            bool was = false;
            for (const auto& [f, in] : inputLog.events) {
                presses += in.down && !was;
                was = in.down;
            }
            std::ofstream(args.recordInput) << inputLog.toJson().dump() << "\n";
            std::printf("end of recording (frame %lld): %s\n", inputLog.frames, stateLine().c_str());
            if (args.verbose) std::printf("window: %s\n", app::windowUnits().c_str());
            std::printf("recorded input: %lld frames (%.1f s), %zu changes, %d presses -> %s\n  render: farm2 --render %s out.mp4\n",
                        inputLog.frames, static_cast<double>(inputLog.frames) / 60.0, inputLog.events.size(), presses,
                        args.recordInput.c_str(), args.recordInput.c_str());
        }
#endif
        saver.save(*scene, !scene->recording().commands.empty());
    }
    releaseGraphics();
    CloseWindow();
    return rc;
}
