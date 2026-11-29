#include "app/LayoutPreview.h"

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <fstream>

#include <nlohmann/json.hpp>

#include "core/board/RingLayout.h"
#include "core/board/TrackPath.h"
#include "core/game/LayoutConfig.h"
#include "core/game/LevelConfig.h"
#include "core/parking/ParkingGenerator.h"
#include "view/ResourceManager.h"
#include "view/SpriteDir.h"
#include "view/TextUtil.h"

namespace farm::app {
namespace {

using view::ResourceManager;

constexpr Color kBg{240, 228, 203, 255};
constexpr Color kBgDeep{230, 214, 184, 255};
constexpr Color kFloor{222, 203, 168, 255};
constexpr Color kFloorLine{208, 187, 150, 255};
constexpr Color kInk{110, 72, 40, 255};

Vector2 rv(Vec2f v) { return {v.x, v.y}; }

void drawSpriteFit(const Texture2D& t, Vector2 center, float scale, float rot = 0.f, Color tint = WHITE) {
    const float w = static_cast<float>(t.width) * scale, h = static_cast<float>(t.height) * scale;
    DrawTexturePro(t, {0, 0, static_cast<float>(t.width), static_cast<float>(t.height)}, {center.x, center.y, w, h},
                   {w * 0.5f, h * 0.5f}, rot, tint);
}

void roundedPanel(Rectangle r, float radius, Color fill, Color shadow) {
    const float rr = radius / std::min(r.width, r.height) * 2.f;
    DrawRectangleRounded({r.x, r.y + 6, r.width, r.height}, rr, 10, shadow);
    DrawRectangleRounded(r, rr, 10, fill);
}

const char* sizeKey(VehicleSize s) {
    switch (s) {
        case VehicleSize::Small: return "s";
        case VehicleSize::Medium: return "m";
        case VehicleSize::Large: return "l";
    }
    return "m";
}

class Preview final : public LayoutPreview {
public:
    Preview(ResourceManager& res) : res_(res) {}

    bool init(const std::string& levelId) {
        std::string err;
        auto layout = loadLayoutConfig(res_.path("layout.json"), &err);
        auto colors = layout ? loadColorTable(res_.path("color_table.json"), &err) : std::nullopt;
        if (!layout || !colors) return fail(err);
        layout_ = *layout;
        colors_ = *colors;
        auto level = loadLevelConfig(res_.path("levels/" + levelId + ".json"), colors_, layout_.rings.perRing, &err);
        if (!level) return fail(err);
        level_ = *level;
        levelNumber_ = levelId.size() > 1 ? std::atoi(levelId.c_str() + 1) : 1;
        std::ifstream sin(res_.path("i18n/strings_zh.json"));
        strings_ = nlohmann::json::parse(sin, nullptr, false);
        if (strings_.is_discarded()) return fail("cannot read strings_zh.json");

        const std::string cl = res_.path("route_centerline.json");
        auto placement = TrackPath::fitPlacement(cl, layout_.loopOuterDiameter, layout_.loopCenter, &err);
        auto track = placement ? TrackPath::loadCenterline(cl, placement->scale, placement->offset, &err) : std::nullopt;
        if (!track) return fail(err);
        placement_ = *placement;
        track_ = *track;

        RingLayoutParams rp = layout_.rings;
        rp.ringCount = level_.ringCount;
        if (!rings_.build(track_, rp, &err)) return fail(err);

        const auto cars = carsForLevel(level_, colors_.keys.size());
        ParkingGenParams pp = level_.parking;
        pp.cols = layout_.parkingCols;
        pp.rows = layout_.parkingRows;
        pp.maxHoleHalfCells = layout_.maxHoleHalfCells;
        auto gen = generateParking(pp, cars);
        if (!gen) return fail("parking generation failed for " + levelId);
        lot_ = gen->lot;
        std::printf("preview %s: %d rings x %d fruits, span %.0f deg, fruit %.0f..%.0f px | parking %zu cars, "
                    "occupancy %.0f%%, depth %d, urgent color depth %d, largest hole %d half cells\n",
                    levelId.c_str(), level_.ringCount, layout_.rings.perRing, rings_.spanDeg(), rings_.fruitSize(0),
                    rings_.fruitSize(level_.ringCount - 1), lot_.cars().size(), lot_.occupancy() * 100.f, gen->maxDepth,
                    urgentColorDepth(level_, lot_, colors_.keys.size()), largestHole(lot_));
        return true;
    }

    void draw(bool debug) override {
        drawBackground();
        drawLanes();
        DrawTextureEx(res_.texture("track/route.png"), rv(placement_.offset), 0.f, placement_.scale, WHITE);
        drawFruits();
        drawSign();
        drawTrackCarSample();
        drawStalls();
        drawParking();
        drawProps();
        drawTopBar();
        if (debug) drawDebug();
    }

private:
    bool fail(const std::string& m) {
        std::fprintf(stderr, "layout preview: %s\n", m.c_str());
        return false;
    }

    float roadWidth() const { return track_.halfWidth() * 2.f; }

    void drawBackground() {
        DrawRectangleGradientV(0, 0, 1080, 960, {246, 236, 214, 255}, kBg);
        DrawRectangleGradientV(0, 960, 1080, 960, kBg, kBgDeep);
    }

    // The plaza below the legs is drivable (as in the reference image); the parking lot is a
    // darker floor with a dashed guide line marking the outer lane around it.
    void drawLanes() {
        const float hc = layout_.halfCell();
        const float gx = layout_.parkingOriginX(), gy = layout_.parkingOriginY;
        const float gw = static_cast<float>(layout_.parkingCols) * hc, gh = static_cast<float>(layout_.parkingRows) * hc;
        roundedPanel({gx - 10, gy - 10, gw + 20, gh + 20}, 22, kFloor, kFloorLine);
        const float off = 10.f + layout_.laneWidth * 0.5f;
        const Color dash{255, 252, 244, 200};
        auto dashed = [&](Vector2 a, Vector2 b) {
            const float len = std::hypot(b.x - a.x, b.y - a.y);
            for (float t = 0; t < len; t += 34.f) {
                const float t1 = std::min(len, t + 18.f);
                DrawLineEx({a.x + (b.x - a.x) * t / len, a.y + (b.y - a.y) * t / len},
                           {a.x + (b.x - a.x) * t1 / len, a.y + (b.y - a.y) * t1 / len}, 5.f, dash);
            }
        };
        dashed({gx - off, gy + gh}, {gx - off, gy - off});
        dashed({gx - off, gy - off}, {gx + gw + off, gy - off});
        dashed({gx + gw + off, gy - off}, {gx + gw + off, gy + gh});
    }

    void drawFruits() {
        for (const auto& c : rings_.cells()) {
            const ColorId color = level_.rings[static_cast<size_t>(c.ring)][static_cast<size_t>(c.index)];
            const Texture2D& t = res_.texture("fruits/fruit_" + colors_.fruits[static_cast<size_t>(color)] + ".png");
            const float s = rings_.fruitSize(c.ring) / static_cast<float>(std::max(t.width, t.height));
            drawSpriteFit(t, rv(c.center), s);
        }
    }

    void drawSign() {
        const Vector2 c{layout_.loopCenter.x + layout_.signOffset.x, layout_.loopCenter.y + layout_.signOffset.y};
        const float w = layout_.signSize.x, h = layout_.signSize.y;
        // posts
        DrawRectangleRounded({c.x - w * 0.32f, c.y + h * 0.3f, 12, 40}, 0.5f, 4, {60, 70, 120, 255});
        DrawRectangleRounded({c.x + w * 0.32f - 12, c.y + h * 0.3f, 12, 40}, 0.5f, 4, {60, 70, 120, 255});
        roundedPanel({c.x - w / 2, c.y - h / 2, w, h}, 22, {58, 72, 140, 255}, {38, 46, 92, 255});
        DrawRectangleRounded({c.x - w / 2 + 7, c.y - h / 2 + 7, w - 14, h - 14}, 0.35f, 8, {232, 238, 250, 255});
        const Font& hud = res_.bmFont("fonts/btn_prop_num.fnt");
        view::drawTextCentered(hud, "0/5", {c.x - 28, c.y}, 58, 1, {40, 52, 110, 255});
        DrawRectangleRounded({c.x + 40, c.y - 27, 54, 54}, 0.3f, 6, {82, 190, 70, 255});
        view::drawTextCentered(hud, "+", {c.x + 67, c.y}, 56, 0, WHITE);
    }

    // One car at the top of the loop, at the specified size, with its capacity badge at the tail.
    void drawTrackCarSample() {
        float sTop = track_.loop().sBegin, yMin = 1e9f;
        for (float s = track_.loop().sBegin; s < track_.loop().sEnd; s += 2.f)
            if (track_.positionAt(s).y < yMin) { yMin = track_.positionAt(s).y; sTop = s; }
        const float s = sTop - 60.f;
        const Vec2f pos = track_.positionAt(s), tan = track_.tangentAt(s);
        const auto pick = view::pickSpriteDir(tan.x, tan.y);
        const std::string colorKey = colors_.cars[static_cast<size_t>(level_.rings[0][0])];
        const Texture2D& up = res_.texture("cars/car_m_up_" + colorKey + ".png");
        const float scale = carScaleFor(VehicleSize::Medium, colorKey);  // same scale as in the lot
        drawSpriteFit(res_.texture(std::string("cars/car_m_") + view::kDir8Keys[pick.index] + "_" + colorKey + ".png"),
                      rv(pos), scale, pick.residualDeg);
        drawBadge(pos, tan, static_cast<float>(up.height) * scale, static_cast<float>(up.width) * scale, 3);
    }

    // Waiting stalls on the plaza: one faint ground-colored guide line per available stall
    // (no boxes); a parked car covers its line. Stalls unlocked by "+" add their line.
    void drawStalls() {
        const float a = layout_.stallHeadingDeg * DEG2RAD;
        const Vec2f u{std::cos(a), std::sin(a)};
        const float half = layout_.stallLineLength * 0.5f;
        const Color line{static_cast<unsigned char>(layout_.stallLineColor[0]),
                         static_cast<unsigned char>(layout_.stallLineColor[1]),
                         static_cast<unsigned char>(layout_.stallLineColor[2]),
                         static_cast<unsigned char>(255.f * layout_.stallLineAlpha)};
        for (int i = 0; i < layout_.stallCount; ++i) {
            const Vec2f c = layout_.stallCenter(i);
            const Vec2f p0 = c - u * half, p1 = c + u * half;
            DrawLineEx(rv(p0), rv(p1), layout_.stallLineWidth, line);
            DrawCircleV(rv(p0), layout_.stallLineWidth * 0.5f, line);
            DrawCircleV(rv(p1), layout_.stallLineWidth * 0.5f, line);
        }
        // two sample cars (not yet full) with their remaining-capacity badge
        const ColorId c0 = level_.rings[0].front();
        const ColorId c1 = level_.rings[0].back();
        drawParkedCar(0, VehicleSize::Medium, c0, 2);
        drawParkedCar(1, VehicleSize::Large, c1, 3);
    }

    void drawParkedCar(int stall, VehicleSize size, ColorId color, int remaining) {
        const float a = layout_.stallHeadingDeg * DEG2RAD;
        const Vec2f u{std::cos(a), std::sin(a)};
        const auto pick = view::pickSpriteDir(u.x, u.y);
        const std::string key = colors_.cars[static_cast<size_t>(color)];
        const float scale = carScaleFor(size, key);
        const Texture2D& t = res_.texture(std::string("cars/car_") + sizeKey(size) + "_" + view::kDir8Keys[pick.index] +
                                          "_" + key + ".png");
        const Vec2f c = layout_.stallCenter(stall);
        drawSpriteFit(t, rv(c), scale, pick.residualDeg);
        const Texture2D& up = res_.texture(std::string("cars/car_") + sizeKey(size) + "_up_" + key + ".png");
        drawBadge(c, u, static_cast<float>(up.height) * scale, static_cast<float>(up.width) * scale, remaining);
    }

    // Remaining-capacity badge: small round plate beside the tail, never over the roof arrow.
    void drawBadge(Vec2f center, Vec2f heading, float length, float width, int remaining) {
        const Vec2f side{-heading.y, heading.x};
        const Vec2f p = center - heading * (length * 0.5f - 10.f) + side * (width * 0.5f + 4.f);
        DrawCircleV(rv(p), 24, {40, 52, 110, 255});
        DrawCircleV(rv(p), 20, {72, 92, 170, 255});
        view::drawTextCentered(res_.bmFont("fonts/fnt_bian.fnt"), std::to_string(remaining).c_str(), rv(p), 40, 0, WHITE);
    }

    void drawParking() {
        const float hc = layout_.halfCell();
        const float gx = layout_.parkingOriginX(), gy = layout_.parkingOriginY;
        std::vector<ParkingCar> cars = lot_.cars();
        std::sort(cars.begin(), cars.end(), [](const ParkingCar& a, const ParkingCar& b) {
            return a.y + a.height() < b.y + b.height();
        });
        for (const auto& c : cars) {
            const std::string dir = c.dir == Dir4::Up ? "up" : (c.dir == Dir4::Left ? "left" : "right");
            const Texture2D& t = res_.texture(std::string("cars/car_") + sizeKey(c.size) + "_" + dir + "_" +
                                              colors_.cars[static_cast<size_t>(c.color)] + ".png");
            const float scale = carScaleFor(c.size, colors_.cars[static_cast<size_t>(c.color)]);
            const Vector2 center{gx + (static_cast<float>(c.x) + static_cast<float>(c.width()) * 0.5f) * hc,
                                 gy + (static_cast<float>(c.y) + static_cast<float>(c.height()) * 0.5f) * hc};
            drawSpriteFit(t, center, scale);
        }
    }

    float carScaleFor(VehicleSize size, const std::string& colorKey) {
        const Texture2D& up = res_.texture(std::string("cars/car_") + sizeKey(size) + "_up_" + colorKey + ".png");
        const Texture2D& side = res_.texture(std::string("cars/car_") + sizeKey(size) + "_right_" + colorKey + ".png");
        const CarSpriteDims d{static_cast<float>(up.width), static_cast<float>(up.height), static_cast<float>(side.width),
                              static_cast<float>(side.height)};
        return carScale(layout_, carSpec(size).lengthHalf, d);
    }

    void drawProps() {
        const char* names[3] = {"ufo", "claw", "shuffle"};
        const Font& zh = res_.ttfFont("fonts/ui_zh.otf", "fonts/ui_zh_charset.txt", 64);
        const Font& hud = res_.bmFont("fonts/btn_prop_num.fnt");
        for (int i = 0; i < 3; ++i) {
            const float cx = 540.f + layout_.propsPitch * static_cast<float>(i - 1);
            const Rectangle r{cx - layout_.propSize.x / 2, layout_.propsCenterY - layout_.propSize.y / 2, layout_.propSize.x,
                              layout_.propSize.y};
            roundedPanel(r, 26, {252, 240, 222, 255}, {214, 190, 156, 255});
            const Vector2 ic{cx - 10, layout_.propsCenterY - 12};
            drawPropIcon(i, ic);
            const std::string label = strings(names[i]);
            view::drawTextCentered(zh, label.c_str(), {cx - 10, r.y + r.height - 22}, 30, 1, kInk);
            DrawCircleV({r.x + r.width - 18, r.y + 18}, 22, {230, 76, 60, 255});
            view::drawTextCentered(hud, "3", {r.x + r.width - 18, r.y + 18}, 34, 0, WHITE);
        }
    }

    // Placeholder vector icons (no prop art in the provided assets; see docs/AI_USAGE.md).
    void drawPropIcon(int which, Vector2 c) {
        if (which == 0) {  // UFO
            DrawEllipse(static_cast<int>(c.x), static_cast<int>(c.y + 8), 44, 14, {150, 160, 180, 255});
            DrawCircleSector({c.x, c.y + 4}, 22, 180, 360, 24, {120, 200, 240, 255});
            DrawEllipse(static_cast<int>(c.x), static_cast<int>(c.y + 6), 44, 9, {196, 204, 220, 255});
            for (int k = -1; k <= 1; ++k) DrawCircleV({c.x + static_cast<float>(k) * 22, c.y + 8}, 4, {250, 210, 70, 255});
        } else if (which == 1) {  // claw
            DrawRectangleRounded({c.x - 5, c.y - 34, 10, 26}, 0.5f, 4, {150, 150, 160, 255});
            DrawCircleV({c.x, c.y - 6}, 13, {230, 90, 70, 255});
            DrawRing({c.x - 14, c.y + 14}, 8, 14, 90, 270, 16, {170, 170, 180, 255});
            DrawRing({c.x + 14, c.y + 14}, 8, 14, -90, 90, 16, {170, 170, 180, 255});
        } else {  // shuffle
            DrawRing(c, 20, 28, 20, 160, 24, {70, 150, 230, 255});
            DrawRing(c, 20, 28, 200, 340, 24, {240, 120, 60, 255});
            DrawTriangle({c.x + 30, c.y - 14}, {c.x + 16, c.y - 4}, {c.x + 34, c.y + 2}, {70, 150, 230, 255});
            DrawTriangle({c.x - 30, c.y + 14}, {c.x - 16, c.y + 4}, {c.x - 34, c.y - 2}, {240, 120, 60, 255});
        }
    }

    void drawTopBar() {
        const Font& zh = res_.ttfFont("fonts/ui_zh.otf", "fonts/ui_zh_charset.txt", 64);
        std::string title = strings_["level"].get<std::string>();
        title.replace(title.find("{n}"), 3, std::to_string(levelNumber_));
        title += " · " + level_.name;
        const float y = layout_.topBarY, h = layout_.topBarH;
        roundedPanel({340, y, 400, h}, 30, {255, 248, 232, 235}, {220, 200, 164, 200});
        view::drawTextCentered(zh, title.c_str(), {540, y + h / 2}, 38, 2, kInk);
        roundedPanel({30, y, h, h}, 30, {255, 248, 232, 235}, {220, 200, 164, 200});
        DrawRectangleRounded({30 + h * 0.31f, y + h * 0.25f, 8, h * 0.5f}, 0.5f, 4, kInk);
        DrawRectangleRounded({30 + h * 0.56f, y + h * 0.25f, 8, h * 0.5f}, 0.5f, 4, kInk);
    }

    void drawDebug() {
        const auto& pts = track_.points();
        for (size_t i = 1; i < pts.size(); ++i) DrawLineEx(rv(pts[i - 1]), rv(pts[i]), 3.f, RED);
        for (int j = 0; j < rings_.perRing(); ++j) DrawCircleV(rv(track_.positionAt(rings_.contactS(j))), 6, YELLOW);
    }

    std::string strings(const char* propKey) const { return strings_["props"][propKey].get<std::string>(); }

    ResourceManager& res_;
    LayoutConfig layout_;
    ColorTable colors_;
    LevelConfig level_;
    TrackPath::Placement placement_;
    TrackPath track_;
    RingLayout rings_;
    ParkingLot lot_;
    nlohmann::json strings_;
    int levelNumber_ = 1;
};

} // namespace

std::unique_ptr<LayoutPreview> LayoutPreview::create(view::ResourceManager& res, const std::string& levelId) {
    auto p = std::make_unique<Preview>(res);
    if (!p->init(levelId)) return nullptr;
    return p;
}

} // namespace farm::app
