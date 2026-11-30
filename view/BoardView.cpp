#include "view/BoardView.h"

#include <algorithm>
#include <cstdio>

#include "view/DrawUtil.h"
#include "view/Interp.h"
#include "view/Skin.h"
#include "view/TextUtil.h"

namespace farm::view {
namespace {
constexpr Color kBg{240, 228, 203, 255};
constexpr Color kBgDeep{230, 214, 184, 255};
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
    // the waiting plaza between the corridors (step 3): a paved platform with a curb, not an
    // empty patch of ground; the legs of the track cover its top
    const float hw = L.laneWidth * 0.5f;
    {
        const Rectangle plaza{L.leftCorridorX + hw + 4.f, 930.f, L.rightCorridorX - L.leftCorridorX - L.laneWidth - 8.f,
                              L.laneY - hw - 930.f - 4.f};
        DrawRectangleRounded({plaza.x - 4, plaza.y - 4, plaza.width + 8, plaza.height + 10}, 0.08f, 12, {196, 178, 146, 255});  // curb
        DrawRectangleRounded(plaza, 0.08f, 12, {238, 229, 210, 255});
        DrawRectangleGradientV(static_cast<int>(plaza.x + 6), static_cast<int>(plaza.y + plaza.height - 26), static_cast<int>(plaza.width - 12),
                               20, {238, 229, 210, 0}, {214, 200, 172, 120});  // soft shade along the curb
        for (float x = plaza.x + 70.f; x < plaza.x + plaza.width - 20.f; x += 70.f)  // paving joints
            DrawLineEx({x, plaza.y + 8}, {x, plaza.y + plaza.height - 8}, 2.f, {214, 202, 178, 110});
        for (float y = plaza.y + 70.f; y < plaza.y + plaza.height - 20.f; y += 70.f)
            DrawLineEx({plaza.x + 8, y}, {plaza.x + plaza.width - 8, y}, 2.f, {214, 202, 178, 110});
    }
    // corridors + lane in the track's own road colour, with its white edge lines, a dashed
    // centre line and flow chevrons (step 3: they were beige strips that read as a sketch)
    const Color road{120, 136, 164, 255}, roadEdge{96, 108, 134, 255}, white{255, 255, 255, 150}, chevron{255, 255, 255, 70};
    const float leftTopY = 900.f, rightTopY = 930.f;
    const Vec2f segs[3][2] = {{{L.leftCorridorX, L.laneY + hw}, {L.leftCorridorX, leftTopY}},
                              {{L.rightCorridorX, L.laneY + hw}, {L.rightCorridorX, rightTopY}},
                              {{-60.f, L.laneY}, {1140.f, L.laneY}}};
    for (const auto& sg : segs) DrawLineEx(rv(sg[0]), rv(sg[1]), L.laneWidth + 6.f, roadEdge);  // all edges first,
    for (const auto& sg : segs) DrawLineEx(rv(sg[0]), rv(sg[1]), L.laneWidth, road);            // then the asphalt
    const float in = hw - 7.f;  // white edge lines 7 px inside the edge, like the track
    DrawLineEx({-60.f, L.laneY - in}, {L.leftCorridorX - in, L.laneY - in}, 4.f, white);
    DrawLineEx({L.leftCorridorX + in, L.laneY - in}, {L.rightCorridorX - in, L.laneY - in}, 4.f, white);
    DrawLineEx({L.rightCorridorX + in, L.laneY - in}, {1140.f, L.laneY - in}, 4.f, white);
    DrawLineEx({-60.f, L.laneY + in}, {1140.f, L.laneY + in}, 4.f, white);
    for (float x : {L.leftCorridorX - in, L.leftCorridorX + in}) DrawLineEx({x, leftTopY}, {x, L.laneY - in}, 4.f, white);
    for (float x : {L.rightCorridorX - in, L.rightCorridorX + in}) DrawLineEx({x, rightTopY}, {x, L.laneY - in}, 4.f, white);
    for (float x = 120.f; x < 960.f; x += 52.f) DrawLineEx({x, L.laneY}, {x + 24.f, L.laneY}, 4.f, {255, 255, 255, 110});
    auto chev = [&](Vec2f tip, Vec2f d) {  // a double chevron pointing along d (as on the track)
        const Vec2f n{-d.y, d.x};
        for (float k : {0.f, -16.f}) {
            const Vec2f a = tip + d * k, l = a - d * 16.f + n * 15.f, r = a - d * 16.f - n * 15.f;
            DrawLineEx(rv(l), rv(a), 6.f, chevron);
            DrawLineEx(rv(r), rv(a), 6.f, chevron);
        }
    };
    for (float x = 1000.f; x > 140.f; x -= 210.f) chev({x - 10.f, L.laneY}, {-1.f, 0.f});           // lane: leftwards
    for (float y = 1180.f; y > 1000.f; y -= 150.f) chev({L.leftCorridorX, y - 10.f}, {0.f, -1.f});   // left corridor: up
    for (float y = 1010.f; y < 1200.f; y += 150.f) chev({L.rightCorridorX, y + 10.f}, {0.f, 1.f});   // right corridor: down
    // parking floor: striped border, faint bay grid
    const float hc = L.halfCell(), gx = L.parkingOriginX(), gy = L.parkingOriginY;
    const float gw = static_cast<float>(L.parkingCols) * hc, gh = static_cast<float>(L.parkingRows) * hc;
    // (D37 #6) the frame is the popups' panel skin at a small scale, 20 px outside the cars (so it
    // never runs under them, and ends above the prop bar), a light floor with a soft shade under
    // the top edge, and faint bay lines
    const Skin skin(c_.res);
    DrawRectangleRounded({gx - 16, gy - 10, gw + 32, gh + 32}, 0.08f, 12, {120, 84, 40, 50});  // drop shadow
    skin.tile({gx - 20, gy - 20, gw + 40, gh + 40});
    DrawRectangleRounded({gx - 7, gy - 7, gw + 14, gh + 14}, 0.06f, 10, {236, 224, 198, 255});
    DrawRectangleGradientV(static_cast<int>(gx - 4), static_cast<int>(gy - 6), static_cast<int>(gw + 8), 26, {190, 166, 126, 90},
                           {236, 224, 198, 0});
    for (int cx = 1; cx < L.parkingCols / 2; ++cx)
        DrawLineEx({gx + static_cast<float>(cx) * 2.f * hc, gy + 4}, {gx + static_cast<float>(cx) * 2.f * hc, gy + gh - 4}, 2.f,
                   {255, 252, 244, 110});
    for (int cy = 1; cy < L.parkingRows / 2; ++cy)
        DrawLineEx({gx + 4, gy + static_cast<float>(cy) * 2.f * hc}, {gx + gw - 4, gy + static_cast<float>(cy) * 2.f * hc}, 2.f,
                   {255, 252, 244, 110});
    EndTextureMode();
}

void BoardView::drawGround() {
    const LayoutConfig& L = c_.layout();
    DrawTexturePro(ground_.texture, {0, 0, 1080, -1920}, {0, 0, 1080, 1920}, {0, 0}, 0.f, WHITE);
    // painted bays on the plaza (step 3): white lines with round caps shared between neighbours
    // and a wheel stop at the nose end of every unlocked bay; the bays "+" can still unlock are
    // dashed and faint. Positions and sizes stay those of layout.json (stalls).
    const Vec2f u = c_.world.net.stallHeading(), n{-u.y, u.x};
    const float half = L.stallLineLength * 0.5f, lw = L.stallLineWidth;
    const Color line{255, 255, 255, 215}, dashed{255, 255, 255, 90};
    const int open = c_.model.slots.capacity(), all = c_.model.slots.maxCapacity();
    for (int i = 0; i <= all; ++i) {
        const Vec2f m = L.stallCenter(i) - Vec2f{L.stallPitch * 0.5f, 0.f};
        const Vec2f p0 = m - u * half, p1 = m + u * half;
        if (i <= open) {
            DrawLineEx(rv(p0 + Vec2f{1.5f, 2.f}), rv(p1 + Vec2f{1.5f, 2.f}), lw, {150, 130, 100, 50});  // faint shadow
            DrawLineEx(rv(p0), rv(p1), lw, line);
            DrawCircleV(rv(p0), lw * 0.5f, line);
            DrawCircleV(rv(p1), lw * 0.5f, line);
        } else {
            for (float k = 0.f; k < 1.f; k += 0.16f) {
                const Vec2f a = p0 + (p1 - p0) * k, b = p0 + (p1 - p0) * std::min(1.f, k + 0.09f);
                DrawLineEx(rv(a), rv(b), lw, dashed);
            }
        }
    }
    for (int i = 0; i < all; ++i) {  // wheel stops
        const Vec2f stop = L.stallCenter(i) + u * (half - 16.f);
        const Vec2f a = stop - n * 24.f, b = stop + n * 24.f;
        if (i < open) {
            DrawLineEx(rv(a + Vec2f{0, 4}), rv(b + Vec2f{0, 4}), 11.f, {120, 100, 70, 70});
            DrawLineEx(rv(a), rv(b), 11.f, {214, 196, 160, 255});
            DrawLineEx(rv(a + Vec2f{0, -2}), rv(b + Vec2f{0, -2}), 4.f, {240, 228, 204, 255});
        } else {
            DrawLineEx(rv(a), rv(b), 9.f, {214, 196, 160, 90});
        }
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

    // Every fruit in its own bright colors (D30: the outer rings are no longer dimmed).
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
            const float e = c_.timing.refillEasing == "linear" ? t : easeOutCubic(t);
            it.pos = lerp(fruitPosition(mv.from.ring, mv.from.index), cell.center, e);
            it.size = rings.fruitSize(mv.from.ring) + (rings.fruitSize(cell.ring) - rings.fruitSize(mv.from.ring)) * e;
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
    drawTextOutlined(c_.zh(), text.c_str(), {plus.width > 0 ? c.x - 28 : c.x, c.y}, 62, 2, {40, 52, 110, 255}, {40, 52, 110, 255}, 1.6f, false);
    if (plus.width > 0) {
        DrawRectangleRounded(plus, 0.3f, 6, {82, 190, 70, 255});
        drawTextCentered(c_.zh(), "+", {plus.x + plus.width / 2, c.y}, 56, 0, WHITE);
    }
}

} // namespace farm::view
