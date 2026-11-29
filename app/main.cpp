// Phase 0 bring-up scene: track + fruits + a car driving the extracted centerline,
// Chinese UI font and BMFont digits. Replaced by GameScene in Phase 2.
//
//   farm2 [--assets DIR] [--screenshot out.png] [--time SECONDS] [--debug] [--preview L2]
//
// --preview <level> shows the static layout of a level (rings, track, waiting stalls, generated
// parking, prop bar) from assets/layout.json, for the layout review before Phase 1.
//
// --screenshot renders the scene at the given simulated time on a hidden window, writes the
// full-resolution 1080x1920 logical canvas and exits (used for acceptance screenshots).
#include <raylib.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "core/board/TrackPath.h"
#include "app/LayoutPreview.h"
#include "core/common/Types.h"
#include "view/ResourceManager.h"
#include "view/SpriteDir.h"
#include "view/TextUtil.h"
#include "view/Viewport.h"

using namespace farm;
using namespace farm::view;

namespace {

struct Args {
    std::string assets;
    std::string screenshot;
    double time = 2.4;
    bool debug = false;
    std::string preview;  // level id: static layout preview
};

Args parseArgs(int argc, char** argv) {
    Args a;
#ifdef FARM2_ASSET_DIR
    a.assets = FARM2_ASSET_DIR;
#endif
    if (FileExists("assets/color_table.json")) a.assets = "assets";
    for (int i = 1; i < argc; ++i) {
        const std::string k = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (k == "--assets") a.assets = next();
        else if (k == "--screenshot") a.screenshot = next();
        else if (k == "--time") a.time = std::atof(next().c_str());
        else if (k == "--debug") a.debug = true;
        else if (k == "--preview") a.preview = next();
    }
    return a;
}

nlohmann::json loadJson(const std::string& path) {
    std::ifstream in(path);
    return nlohmann::json::parse(in, nullptr, false);
}

Color hexColor(const std::string& hex) {
    const unsigned v = static_cast<unsigned>(std::strtoul(hex.c_str() + 1, nullptr, 16));
    return {static_cast<unsigned char>(v >> 16), static_cast<unsigned char>(v >> 8),
            static_cast<unsigned char>(v), 255};
}

// Phase 0 placement of route.png in the logical canvas (revisited with the full layout in Phase 2).
constexpr float kTrackScale = 0.75f;
const Vector2 kTrackOffset{(kLogicalW - 1414 * kTrackScale) * 0.5f, 420.f};
constexpr float kCarScale = 0.62f;
constexpr float kCarSpeed = 320.f;  // logical px per second

void drawSprite(const Texture2D& tex, Vector2 center, float scale, float rotationDeg,
                Color tint = WHITE) {
    const float w = static_cast<float>(tex.width) * scale, h = static_cast<float>(tex.height) * scale;
    DrawTexturePro(tex, {0, 0, static_cast<float>(tex.width), static_cast<float>(tex.height)},
                   {center.x, center.y, w, h}, {w * 0.5f, h * 0.5f}, rotationDeg, tint);
}

struct Scene {
    ResourceManager& res;
    const TrackPath& track;
    nlohmann::json colors;   // color_table.json "colors"
    nlohmann::json strings;  // strings_zh.json
    bool debug = false;

    void draw(double timeSec) {
        // background: warm gradient for the board, sand for the parking area
        DrawRectangleGradientV(0, 0, kLogicalW, 1040, {250, 243, 226, 255}, {240, 226, 196, 255});
        DrawRectangleGradientV(0, 1040, kLogicalW, kLogicalH - 1040, {231, 212, 176, 255},
                               {219, 197, 157, 255});

        const Font& zh = res.ttfFont("fonts/ui_zh.otf", "fonts/ui_zh_charset.txt", 64);
        const Font& digits = res.bmFont("fonts/fnt_bian.fnt");
        const Font& hud = res.bmFont("fonts/btn_prop_num.fnt");

        drawTextCentered(zh, strings["title"].get<std::string>().c_str(), {540, 90}, 72, 4,
                         {120, 72, 32, 255});
        drawTextCentered(zh, strings["demo_caption"].get<std::string>().c_str(), {540, 170}, 40,
                         2, {150, 110, 70, 255});

        // track
        const Texture2D& route = res.texture("track/route.png");
        DrawTextureEx(route, kTrackOffset, 0.f, kTrackScale, WHITE);

        // innermost fruit ring sample: 7 enabled colors just outside the road's outer edge
        const auto& loop = track.loop();
        const float fruitSize = 58.f;
        const float ringR = loop.outerEdgeRadius + fruitSize * 0.5f + 4.f;
        for (size_t i = 0; i < colors.size(); ++i) {
            const float deg = 160.f - 140.f * static_cast<float>(i) / static_cast<float>(colors.size() - 1);
            const float rad = deg * DEG2RAD;
            const Vector2 p{loop.center.x + std::cos(rad) * ringR, loop.center.y - std::sin(rad) * ringR};
            const Texture2D& t = res.texture("fruits/fruit_" + colors[i]["fruit"].get<std::string>() + ".png");
            drawSprite(t, p, fruitSize / static_cast<float>(t.height), 0.f);
        }
        // one larger outer-ring fruit to show the size progression
        {
            const float deg = 90.f * DEG2RAD;
            const float r2 = ringR + 70.f;
            const Texture2D& t = res.texture("fruits/fruit_strawberry.png");
            drawSprite(t, {loop.center.x + std::cos(deg) * r2, loop.center.y - std::sin(deg) * r2},
                       72.f / static_cast<float>(t.height), 0.f);
        }

        // "2/5 +" sign inside the loop
        const Vector2 sign{loop.center.x, loop.center.y + 10.f};
        DrawRectangleRounded({sign.x - 95, sign.y - 42, 190, 84}, 0.35f, 8, {52, 64, 128, 255});
        DrawRectangleRounded({sign.x - 89, sign.y - 36, 178, 72}, 0.35f, 8, {72, 92, 170, 255});
        drawTextCentered(hud, "2/5", {sign.x - 22, sign.y}, 54, 1, WHITE);
        DrawRectangleRounded({sign.x + 34, sign.y - 24, 48, 48}, 0.3f, 6, {88, 196, 72, 255});
        drawTextCentered(hud, "+", {sign.x + 58, sign.y}, 50, 0, WHITE);

        // car driving the centerline (wraps around)
        const float s = std::fmod(static_cast<float>(timeSec) * kCarSpeed, track.length());
        const Vector2 pos{track.positionAt(s).x, track.positionAt(s).y};
        const Vec2f tan = track.tangentAt(s);
        const SpriteDirPick pick = pickSpriteDir(tan.x, tan.y);
        const Texture2D& car = res.texture(std::string("cars/car_m_") + kDir8Keys[pick.index] + "_green.png");
        drawSprite(car, pos, kCarScale, pick.residualDeg);
        drawTextCentered(digits, "8", {pos.x, pos.y - 4}, 56, 0, WHITE);

        // asset strip: 7 car colors (small, up) and the three sizes
        DrawRectangleRounded({40, 1180, 1000, 560}, 0.06f, 8, {255, 250, 238, 200});
        for (size_t i = 0; i < colors.size(); ++i) {
            const float x = 120.f + static_cast<float>(i) * 140.f;
            const std::string key = colors[i]["car"].get<std::string>();
            drawSprite(res.texture("cars/car_s_up_" + key + ".png"), {x, 1290}, 0.9f, 0.f);
            const Texture2D& f = res.texture("fruits/fruit_" + colors[i]["fruit"].get<std::string>() + ".png");
            drawSprite(f, {x, 1420}, 0.9f, 0.f);
            DrawCircleV({x, 1490}, 12, hexColor(colors[i]["hex"].get<std::string>()));
        }
        const char* sizes[3] = {"s", "m", "l"};
        const int caps[3] = {4, 8, 12};
        for (int i = 0; i < 3; ++i) {
            const Vector2 p{300.f + static_cast<float>(i) * 240.f, 1620};
            drawSprite(res.texture(std::string("cars/car_") + sizes[i] + "_right_purple.png"), p, 1.0f, 0.f);
            drawTextCentered(digits, std::to_string(caps[i]).c_str(), {p.x, p.y - 6}, 56, 0, WHITE);
        }

        if (debug) drawDebug();
    }

    void drawDebug() {  // F1 only: centerline, loop fit, sample points
        const auto& pts = track.points();
        for (size_t i = 1; i < pts.size(); ++i) {
            DrawLineEx({pts[i - 1].x, pts[i - 1].y}, {pts[i].x, pts[i].y}, 3.f, RED);
        }
        const auto& loop = track.loop();
        DrawCircleLinesV({loop.center.x, loop.center.y}, loop.radius, GREEN);
        DrawCircleLinesV({loop.center.x, loop.center.y}, loop.outerEdgeRadius, BLUE);
    }
};

} // namespace

int main(int argc, char** argv) {
    const Args args = parseArgs(argc, argv);
    const bool capture = !args.screenshot.empty();

    SetConfigFlags(FLAG_WINDOW_HIGHDPI | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE |
                   (capture ? FLAG_WINDOW_HIDDEN : 0));
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(540, 960, "Farm 2");
    SetTargetFPS(60);

    ResourceManager res(args.assets);
    for (const char* required : {"fonts/ui_zh.otf", "fonts/ui_zh_charset.txt", "fonts/fnt_bian.fnt",
                                 "fonts/btn_prop_num.fnt", "track/route.png"}) {
        if (!FileExists(res.path(required).c_str())) {
            std::fprintf(stderr, "missing asset %s (run tools/process_assets.py and tools/subset_font.py)\n",
                         res.path(required).c_str());
            CloseWindow();
            return 1;
        }
    }
    std::string err;
    const auto track = TrackPath::loadCenterline(res.path("route_centerline.json"), kTrackScale,
                                                 {kTrackOffset.x, kTrackOffset.y}, &err);
    const auto colorTable = loadJson(res.path("color_table.json"));
    const auto strings = loadJson(res.path("i18n/strings_zh.json"));
    if (!track || colorTable.is_discarded() || strings.is_discarded()) {
        std::fprintf(stderr, "failed to load assets from %s: %s\n", args.assets.c_str(), err.c_str());
        CloseWindow();
        return 1;
    }

    Viewport viewport;
    viewport.init();
    Scene scene{res, *track, colorTable["colors"], strings, args.debug};
    std::unique_ptr<farm::app::LayoutPreview> preview;
    if (!args.preview.empty()) {
        preview = farm::app::LayoutPreview::create(res, args.preview);
        if (!preview) {
            CloseWindow();
            return 1;
        }
    }

    // Fixed 60 Hz logic clock decoupled from rendering; the view interpolates within a tick.
    Tick tick = 0;
    double accumulator = 0.0;
    const double dt = 1.0 / kTicksPerSecond;
    if (capture) tick = static_cast<Tick>(std::llround(args.time * kTicksPerSecond));

    int frames = 0;
    while (!WindowShouldClose()) {
        if (!capture) {
            accumulator += GetFrameTime();
            while (accumulator >= dt) { ++tick; accumulator -= dt; }
            if (IsKeyPressed(KEY_F1)) scene.debug = !scene.debug;
        }
        const double alpha = capture ? 0.0 : accumulator / dt;

        viewport.beginLogical();
        if (preview) preview->draw(scene.debug);
        else scene.draw((static_cast<double>(tick) + alpha) * dt);
        viewport.endLogical();

        BeginDrawing();
        viewport.present({40, 32, 24, 255});
        EndDrawing();

        if (capture && ++frames >= 2) {
            const bool ok = viewport.exportPng(args.screenshot.c_str());
            std::printf("%s %s (tick %lld)\n", ok ? "saved" : "FAILED to save", args.screenshot.c_str(),
                        static_cast<long long>(tick));
            break;
        }
    }
    CloseWindow();
    return 0;
}
