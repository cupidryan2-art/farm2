#include "view/BoardView.h"

#include <algorithm>
#include <cstdio>

#include "view/DrawUtil.h"
#include "view/Interp.h"
#include "view/TextUtil.h"

namespace farm::view {
namespace {
constexpr Color kBg{240, 228, 203, 255};
constexpr Color kBgDeep{230, 214, 184, 255};
constexpr Color kFloor{222, 203, 168, 255};
constexpr Color kFloorLine{208, 187, 150, 255};
} // namespace

BoardView::BoardView(SceneContext& ctx) : c_(ctx) {
    std::string err;
    auto p = TrackPath::fitPlacement(c_.res.path("route_centerline.json"), c_.layout().loopOuterDiameter,
                                     c_.layout().loopCenter, &err);
    if (!p) {
        std::fprintf(stderr, "board view: %s\n", err.c_str());
        return;
    }
    placement_ = *p;
    ok_ = true;
    bakeGround();  // outside any texture mode (render textures cannot nest)
}

void BoardView::onRefill(const RefillPlan& plan) {
    for (const auto& m : plan.moves) moving_[m.fruit] = m;
}

BoardView::~BoardView() {
    if (ground_.id != 0) UnloadRenderTexture(ground_);
}

// Everything on the ground that never changes, drawn once into a texture: warm gradient with a
// faint grain, the one-way lane and the two corridors as paved strips (they carry the
// off-track traffic, so the band between stalls and lot reads as road, not empty space), the
// parking floor with a striped border and faint bay grid.
void BoardView::bakeGround() {
    const LayoutConfig& L = c_.layout();
    ground_ = LoadRenderTexture(1080, 1920);
    SetTextureFilter(ground_.texture, TEXTURE_FILTER_BILINEAR);
    BeginTextureMode(ground_);
    DrawRectangleGradientV(0, 0, 1080, 960, {246, 236, 214, 255}, kBg);
    DrawRectangleGradientV(0, 960, 1080, 960, kBg, kBgDeep);
    uint32_t seed = 7u;
    auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return static_cast<float>(seed >> 8) / 16777216.f; };
    for (int i = 0; i < 900; ++i) {  // grain
        const float x = rnd() * 1080.f, y = rnd() * 1920.f, r = 1.5f + rnd() * 3.f;
        DrawCircleV({x, y}, r, rnd() < 0.5f ? Color{255, 255, 255, 22} : Color{150, 110, 60, 18});
    }
    // paved lane + corridors (under the track texture, which covers the corridor ends)
    const Color pave{214, 196, 166, 255}, edge{250, 244, 230, 255}, dash{250, 244, 230, 200};
    const float hw = L.laneWidth * 0.5f;
    const float leftTopY = 900.f, rightTopY = 930.f;
    const Vec2f segs[3][2] = {{{L.leftCorridorX, L.laneY + hw}, {L.leftCorridorX, leftTopY}},
                              {{L.rightCorridorX, L.laneY + hw}, {L.rightCorridorX, rightTopY}},
                              {{-60.f, L.laneY}, {1140.f, L.laneY}}};
    for (const auto& sg : segs) DrawLineEx(rv(sg[0]), rv(sg[1]), L.laneWidth + 10.f, edge);  // all edges first,
    for (const auto& sg : segs) DrawLineEx(rv(sg[0]), rv(sg[1]), L.laneWidth, pave);         // then the paving
    for (float x = 120.f; x < 960.f; x += 52.f) DrawLineEx({x, L.laneY}, {x + 24.f, L.laneY}, 4.f, dash);
    for (float x = 1000.f; x > 140.f; x -= 210.f) {  // flow arrows on the lane (leftwards)
        DrawLineEx({x, L.laneY}, {x + 16.f, L.laneY - 14.f}, 5.f, {255, 255, 255, 90});
        DrawLineEx({x, L.laneY}, {x + 16.f, L.laneY + 14.f}, 5.f, {255, 255, 255, 90});
    }
    // parking floor: striped border, faint bay grid
    const float hc = L.halfCell(), gx = L.parkingOriginX(), gy = L.parkingOriginY;
    const float gw = static_cast<float>(L.parkingCols) * hc, gh = static_cast<float>(L.parkingRows) * hc;
    roundedPanel({gx - 14, gy - 14, gw + 28, gh + 28}, 24, {236, 206, 120, 255}, kFloorLine);
    for (float x = gx - 14; x < gx + gw + 14; x += 36.f)  // hazard stripes on the border
        DrawTriangle({x, gy - 14}, {x + 10, gy - 4}, {x + 18, gy - 14}, {255, 236, 170, 160});
    DrawRectangleRounded({gx - 6, gy - 6, gw + 12, gh + 12}, 0.06f, 8, kFloor);
    for (int cx = 1; cx < L.parkingCols / 2; ++cx)
        DrawLineEx({gx + static_cast<float>(cx) * 2.f * hc, gy + 4}, {gx + static_cast<float>(cx) * 2.f * hc, gy + gh - 4}, 2.f,
                   {255, 250, 236, 70});
    for (int cy = 1; cy < L.parkingRows / 2; ++cy)
        DrawLineEx({gx + 4, gy + static_cast<float>(cy) * 2.f * hc}, {gx + gw - 4, gy + static_cast<float>(cy) * 2.f * hc}, 2.f,
                   {255, 250, 236, 70});
    EndTextureMode();
}

void BoardView::drawGround() {
    const LayoutConfig& L = c_.layout();
    DrawTexturePro(ground_.texture, {0, 0, 1080, -1920}, {0, 0, 1080, 1920}, {0, 0}, 0.f, WHITE);
    // two faint lines per unlocked stall, shared between neighbours
    const Vec2f u = c_.world.net.stallHeading();
    const float half = L.stallLineLength * 0.5f;
    const Color line{static_cast<unsigned char>(L.stallLineColor[0]), static_cast<unsigned char>(L.stallLineColor[1]),
                     static_cast<unsigned char>(L.stallLineColor[2]), static_cast<unsigned char>(255.f * L.stallLineAlpha)};
    for (int i = 0; i <= c_.model.slots.capacity(); ++i) {
        const Vec2f m = L.stallCenter(i) - Vec2f{L.stallPitch * 0.5f, 0.f};
        const Vec2f p0 = m - u * half, p1 = m + u * half;
        DrawLineEx(rv(p0), rv(p1), L.stallLineWidth, line);
        DrawCircleV(rv(p0), L.stallLineWidth * 0.5f, line);
        DrawCircleV(rv(p1), L.stallLineWidth * 0.5f, line);
    }
}

void BoardView::drawTrack() {
    DrawTextureEx(c_.res.texture("track/route.png"), rv(placement_.offset), 0.f, placement_.scale, WHITE);
    {  // white edge lines along both road edges
        const TrackPath& tp = c_.world.net.track();
        const float off = c_.world.carWidth(VehicleSize::Large) / c_.layout().trackCarWidthOfRoad * 0.5f - 7.f;
        for (float sgn : {-1.f, 1.f}) {
            Vec2f last{};
            bool have = false;
            for (float s = 0.f; s <= tp.length(); s += 8.f) {
                const Vec2f p = tp.positionAt(s), d = tp.tangentAt(s), q = p + Vec2f{-d.y, d.x} * (off * sgn);
                if (have) DrawLineEx(rv(last), rv(q), 4.f, {255, 255, 255, 150});
                last = q;
                have = true;
            }
        }
    }
    const TrackPath& t = c_.world.net.track();
    const Color col{255, 255, 255, 70};
    for (float s = c_.world.net.joinS() + 40.f; s < t.length() - 60.f; s += 150.f) {
        const Vec2f p = t.positionAt(s), d = t.tangentAt(s), n{-d.y, d.x};
        const Vec2f tip = p + d * 14.f;
        for (float k : {0.f, -16.f}) {  // double chevron
            const Vec2f a = tip + d * k, l = a - d * 16.f + n * 15.f, r = a - d * 16.f - n * 15.f;
            DrawLineEx(rv(l), rv(a), 6.f, col);
            DrawLineEx(rv(r), rv(a), 6.f, col);
        }
    }
}

Vec2f BoardView::fruitPosition(int ring, int index) const { return c_.world.rings.cell(ring, index).center; }

void BoardView::drawFruits() {
    const RingLayout& rings = c_.world.rings;
    const double now = c_.renderTick;
    // forget finished moves
    for (auto it = moving_.begin(); it != moving_.end();)
        it = static_cast<double>(it->second.readyTick) <= now - 1.0 ? moving_.erase(it) : std::next(it);

    // D16: only the inner ring can be collected; the others are dimmed (outerRingBrightness)
    // and brighten while a refill carries them into the inner ring.
    const float dim = c_.timing.outerRingBrightness;
    struct Item { Vec2f pos; float size; ColorId color; int ring; float bright; };
    std::vector<Item> items;
    for (const auto& cell : rings.cells()) {
        const Fruit& f = c_.model.board.at(cell.ring, cell.index);
        if (!f.valid()) continue;
        Item it{cell.center, rings.fruitSize(cell.ring), f.color, cell.ring, cell.ring == 0 ? 1.f : dim};
        if (auto m = moving_.find(f.id); m != moving_.end() && m->second.to == CellRef{cell.ring, cell.index}) {
            const RefillMove& mv = m->second;
            const float t = clamp01(static_cast<float>((now - static_cast<double>(mv.startTick)) /
                                                       std::max<double>(1.0, static_cast<double>(mv.readyTick - mv.startTick))));
            const float e = c_.timing.refillEasing == "linear" ? t : easeOutCubic(t);
            it.pos = lerp(fruitPosition(mv.from.ring, mv.from.index), cell.center, e);
            it.size = rings.fruitSize(mv.from.ring) + (rings.fruitSize(cell.ring) - rings.fruitSize(mv.from.ring)) * e;
            const float b0 = mv.from.ring == 0 ? 1.f : dim, b1 = cell.ring == 0 ? 1.f : dim;
            it.bright = b0 + (b1 - b0) * e;
            it.ring = t < 1.f ? -1 : cell.ring;  // moving fruits are drawn above the resting ones
        }
        items.push_back(it);
    }
    std::stable_partition(items.begin(), items.end(), [](const Item& a) { return a.ring >= 0; });
    for (const Item& it : items)  // soft contact shadows first
        DrawEllipse(static_cast<int>(it.pos.x + 3), static_cast<int>(it.pos.y + it.size * 0.36f), it.size * 0.38f, it.size * 0.12f,
                    {90, 60, 30, 45});
    for (const Item& it : items) {
        const Texture2D& t = c_.res.texture("fruits/fruit_" + c_.world.colors.fruits[static_cast<size_t>(it.color)] + ".png");
        const auto b = static_cast<unsigned char>(255.f * clamp01(it.bright));
        drawSpriteScaled(t, rv(it.pos), it.size / static_cast<float>(std::max(t.width, t.height)), 0.f, {b, b, b, 255});
    }
}

Rectangle BoardView::plusRect() const {
    if (c_.model.slots.capacity() >= c_.model.slots.maxCapacity()) return {0, 0, 0, 0};
    const Vec2f c = c_.layout().loopCenter + c_.layout().signOffset;
    return {c.x + 40, c.y - 27, 54, 54};
}

void BoardView::drawSign() {
    const LayoutConfig& L = c_.layout();
    const Vec2f c = L.loopCenter + L.signOffset;
    const float w = L.signSize.x, h = L.signSize.y;
    DrawRectangleRounded({c.x - w * 0.32f, c.y + h * 0.3f, 12, 40}, 0.5f, 4, {60, 70, 120, 255});
    DrawRectangleRounded({c.x + w * 0.32f - 12, c.y + h * 0.3f, 12, 40}, 0.5f, 4, {60, 70, 120, 255});
    roundedPanel({c.x - w / 2, c.y - h / 2, w, h}, 22, {58, 72, 140, 255}, {38, 46, 92, 255});
    DrawRectangleRounded({c.x - w / 2 + 7, c.y - h / 2 + 7, w - 14, h - 14}, 0.35f, 8, {232, 238, 250, 255});
    const std::string text = std::to_string(c_.model.slots.used()) + "/" + std::to_string(c_.model.slots.capacity());
    const Rectangle plus = plusRect();
    drawTextCentered(c_.hudDigits(), text.c_str(), {plus.width > 0 ? c.x - 28 : c.x, c.y}, 58, 1, {40, 52, 110, 255});
    if (plus.width > 0) {
        DrawRectangleRounded(plus, 0.3f, 6, {82, 190, 70, 255});
        drawTextCentered(c_.hudDigits(), "+", {plus.x + plus.width / 2, c.y}, 56, 0, WHITE);
    }
}

} // namespace farm::view
