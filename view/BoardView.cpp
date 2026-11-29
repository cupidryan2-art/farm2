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
}

void BoardView::onRefill(const RefillPlan& plan) {
    for (const auto& m : plan.moves) moving_[m.fruit] = m;
}

void BoardView::drawGround() {
    const LayoutConfig& L = c_.layout();
    DrawRectangleGradientV(0, 0, 1080, 960, {246, 236, 214, 255}, kBg);
    DrawRectangleGradientV(0, 960, 1080, 960, kBg, kBgDeep);
    // parking floor + a faint dashed guide for the one-way lane above it
    const float hc = L.halfCell(), gx = L.parkingOriginX(), gy = L.parkingOriginY;
    const float gw = static_cast<float>(L.parkingCols) * hc, gh = static_cast<float>(L.parkingRows) * hc;
    roundedPanel({gx - 10, gy - 10, gw + 20, gh + 20}, 22, kFloor, kFloorLine);
    const Color dash{255, 252, 244, 150};
    for (float x = 20.f; x < L.screenW - 20.f; x += 34.f) DrawLineEx({x, L.laneY}, {x + 18.f, L.laneY}, 4.f, dash);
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

    struct Item { Vec2f pos; float size; ColorId color; int ring; };
    std::vector<Item> items;
    for (const auto& cell : rings.cells()) {
        const Fruit& f = c_.model.board.at(cell.ring, cell.index);
        if (!f.valid()) continue;
        Item it{cell.center, rings.fruitSize(cell.ring), f.color, cell.ring};
        if (auto m = moving_.find(f.id); m != moving_.end() && m->second.to == CellRef{cell.ring, cell.index}) {
            const RefillMove& mv = m->second;
            const float t = clamp01(static_cast<float>((now - static_cast<double>(mv.startTick)) /
                                                       std::max<double>(1.0, static_cast<double>(mv.readyTick - mv.startTick))));
            it.pos = lerp(fruitPosition(mv.from.ring, mv.from.index), cell.center, t);
            it.size = rings.fruitSize(mv.from.ring) + (rings.fruitSize(cell.ring) - rings.fruitSize(mv.from.ring)) * t;
            it.ring = t < 1.f ? -1 : cell.ring;  // moving fruits are drawn above the resting ones
        }
        items.push_back(it);
    }
    std::stable_partition(items.begin(), items.end(), [](const Item& a) { return a.ring >= 0; });
    for (const Item& it : items) {
        const Texture2D& t = c_.res.texture("fruits/fruit_" + c_.world.colors.fruits[static_cast<size_t>(it.color)] + ".png");
        drawSpriteScaled(t, rv(it.pos), it.size / static_cast<float>(std::max(t.width, t.height)));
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
