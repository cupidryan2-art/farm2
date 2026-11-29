#include "view/HudView.h"

#include <rlgl.h>

#include <cmath>
#include <cstdlib>
#include <cstdio>

#include "view/DrawUtil.h"
#include "view/Interp.h"
#include "view/TextUtil.h"

namespace farm::view {
namespace {
constexpr Color kInk{110, 72, 40, 255};
constexpr Color kOutline{92, 52, 22, 255};

const ButtonStyle& styleOf(int s) { return s == 0 ? kBtnGreen : s == 2 ? kBtnBlue : kBtnCream; }

// Mixed run: Latin part in a stylized font, CJK part in Noto, centred together.
void drawMixed(const Font& latin, const std::string& a, const Font& cjk, const std::string& b, Vector2 c, float sizeA,
               float sizeB, Color fill, Color outline) {
    const float wa = measureVisible(latin, a.c_str(), sizeA, 1).width, wb = measureVisible(cjk, b.c_str(), sizeB, 2).width;
    const float gap = 18.f, x0 = c.x - (wa + gap + wb) * 0.5f;
    drawTextOutlined(latin, a.c_str(), {x0 + wa * 0.5f, c.y}, sizeA, 1, fill, outline, 3.f, false);
    drawTextCentered(cjk, b.c_str(), {x0 + wa + gap + wb * 0.5f, c.y}, sizeB, 2, kInk);
}
} // namespace

Rectangle HudView::pauseRect() const {
    const float y = c_.layout().topBarY, h = c_.layout().topBarH;
    return {30, y - 4, h + 4, h + 4};
}

void HudView::drawTopBar(bool pausePressed) {
    const float y = c_.layout().topBarY, h = c_.layout().topBarH;
    // level pill: "LEVEL 1" (stylized) + level name
    const Rectangle pill{300, y, 480, h};
    DrawRectangleRounded({pill.x, pill.y + 6, pill.width, pill.height}, 0.9f, 12, {200, 170, 120, 160});
    DrawRectangleRounded(pill, 0.9f, 12, {255, 248, 232, 245});
    DrawRectangleRoundedLinesEx(pill, 0.9f, 12, 3.f, {226, 196, 150, 255});
    drawMixed(c_.poetsen(), "LEVEL " + std::to_string(levelNumber_), c_.zh(), c_.world.level.name, {540, y + h / 2}, 44, 36,
              {255, 196, 60, 255}, kOutline);
    const Rectangle face = drawButton3D(pauseRect(), 22, kBtnCream, pausePressed ? 1.f : 0.f);
    const Texture2D& pause = c_.res.texture("ui/icon_pause.png");
    drawSpriteScaled(pause, {face.x + face.width / 2, face.y + face.height / 2},
                     face.height * 0.56f / static_cast<float>(std::max(pause.width, pause.height)));
    drawHearts();
}

// ---------------------------------------------------------------------------------------------
// hearts

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kHeartSize = 58.f, kHeartPitch = 72.f;
const char* kHeartTex = "ui/icon_heart.png";
} // namespace

Vector2 HudView::heartCenter(int i) const {
    const float y = c_.layout().topBarY + c_.layout().topBarH / 2;
    return {1040.f - kHeartPitch * static_cast<float>(c_.world.level.hearts - 1 - i) - kHeartSize / 2 + 6.f, y};
}

void HudView::onHeartLost(double tick, int index, Vec2f carPos) { lost_.push_back({tick, index, carPos}); }
void HudView::onHeartsRestored(double tick) {
    restoredAt_ = tick;
    lost_.clear();
}

Vec2f HudView::shake() const {
    if (lost_.empty()) return {};
    const float t = static_cast<float>((c_.renderTick - lost_.back().start) / c_.timing.ticks(c_.timing.shakeSeconds));
    if (t < 0.f || t >= 1.f) return {};
    const float a = c_.timing.shakePixels * (1.f - t) * (1.f - t);
    return {a * std::sin(t * 55.f), a * 0.6f * std::cos(t * 43.f)};
}

void HudView::drawHearts() {
    const int max = c_.world.level.hearts;
    const Texture2D& tex = c_.res.texture(kHeartTex);
    const float base = kHeartSize / static_cast<float>(std::max(tex.width, tex.height));
    // tray behind the hearts
    const Vector2 first = heartCenter(0), last = heartCenter(max - 1);
    const Rectangle tray{first.x - 46, c_.layout().topBarY, last.x - first.x + 92, c_.layout().topBarH};
    DrawRectangleRounded({tray.x, tray.y + 6, tray.width, tray.height}, 0.9f, 12, {200, 170, 120, 160});
    DrawRectangleRounded(tray, 0.9f, 12, {255, 248, 232, 245});
    DrawRectangleRoundedLinesEx(tray, 0.9f, 12, 3.f, {226, 196, 150, 255});
    const double now = c_.renderTick;
    const double shatter = c_.timing.ticks(c_.timing.heartShatterSeconds);
    for (int i = 0; i < max; ++i) {
        const Vector2 c = heartCenter(i);
        if (i < c_.model.hearts) {
            // revive: the hearts pop back in one after another
            const float k = clamp01(static_cast<float>((now - restoredAt_ - 6.0 * i) / 18.0));
            const float s = k >= 1.f ? 1.f : easeOutBack(k);
            if (s > 0.01f) drawSpriteScaled(tex, c, base * s);
            continue;
        }
        drawSpriteScaled(tex, c, base * 0.92f, 0.f, {120, 90, 70, 70});  // empty socket
        for (const LostHeart& l : lost_) {
            if (l.index != i) continue;
            const float t = static_cast<float>((now - l.start) / shatter);
            if (t < 0.f || t >= 1.f) continue;
            if (t < 0.18f) {  // swell and flash white
                const float k = t / 0.18f;
                drawSpriteScaled(tex, c, base * (1.f + 0.35f * std::sin(k * kPi * 0.5f)));
                drawSpriteScaled(tex, c, base * (1.f + 0.35f * std::sin(k * kPi * 0.5f)), 0.f, withAlpha(WHITE, 0.7f * k));
                continue;
            }
            // two halves break apart and fall; small shards fly out
            const float k = (t - 0.18f) / 0.82f, fade = 1.f - clamp01((k - 0.4f) / 0.6f);
            const float w = static_cast<float>(tex.width), h = static_cast<float>(tex.height), sc = base * 1.1f;
            for (int side = 0; side < 2; ++side) {
                const float dir = side == 0 ? -1.f : 1.f;
                const Rectangle src{side == 0 ? 0.f : w / 2, 0, w / 2, h};
                const Vector2 at{c.x + dir * (6.f + 46.f * k), c.y + 8.f * k + 150.f * k * k};
                const Rectangle dst{at.x, at.y, w / 2 * sc, h * sc};
                const Vector2 origin{side == 0 ? w / 2 * sc : 0.f, h * sc * 0.5f};
                DrawTexturePro(tex, src, dst, origin, dir * 50.f * k, withAlpha(WHITE, fade));
            }
            for (int j = 0; j < 7; ++j) {
                const float ang = -kPi * 0.9f + kPi * 0.8f * static_cast<float>(j) / 6.f + 0.25f * std::sin(static_cast<float>(j) * 7.3f);
                const float sp = 70.f + 25.f * static_cast<float>((j * 37) % 5);
                const Vector2 q{c.x + std::cos(ang) * sp * k, c.y + std::sin(ang) * sp * k + 120.f * k * k};
                DrawPoly(q, 3, 6.f + static_cast<float>(j % 3) * 2.f, 40.f * static_cast<float>(j) + 300.f * k, withAlpha({235, 40, 60, 255}, fade));
            }
        }
    }
}

void HudView::drawHeartPops() {
    const Texture2D& tex = c_.res.texture(kHeartTex);
    const double dur = c_.timing.ticks(c_.timing.heartPopSeconds);
    for (const LostHeart& l : lost_) {
        const float t = static_cast<float>((c_.renderTick - l.start) / dur);
        if (t < 0.f || t >= 1.f) continue;
        const float rise = easeOutCubic(t) * 90.f, a = 1.f - clamp01((t - 0.55f) / 0.45f);
        const float pop = t < 0.2f ? easeOutBack(t / 0.2f) : 1.f;
        const Vector2 at{l.car.x - 22.f, l.car.y - 40.f - rise};
        drawSpriteScaled(tex, at, 46.f / static_cast<float>(std::max(tex.width, tex.height)) * pop, 0.f, withAlpha(WHITE, a));
        drawTextOutlined(c_.poetsen(), "-1", {at.x + 46.f, at.y + 2.f}, 50.f * pop, 1, withAlpha({255, 80, 90, 255}, a),
                         withAlpha(WHITE, a), 4.f);
    }
}

// ---------------------------------------------------------------------------------------------
// prop explanation: a small looping sketch of what the prop does (D31), driven by wall seconds
// since the panel opened (the game is paused under it)

void HudView::drawMiniCar(const char* colorKey, Vector2 c, float height, float rotationDeg, float squashX, Color tint) {
    const Texture2D& t = c_.res.texture(std::string("cars/car_m_up_") + colorKey + ".png");
    const float s = height / static_cast<float>(t.height);
    const float w = static_cast<float>(t.width) * s * squashX, h = static_cast<float>(t.height) * s;
    DrawTexturePro(t, {0, 0, static_cast<float>(t.width), static_cast<float>(t.height)}, {c.x, c.y, w, h}, {w / 2, h / 2},
                   rotationDeg, tint);
}

void HudView::drawPropDemo(int which, Rectangle box, float seconds) {
    const float period = 3.2f, k = std::fmod(seconds, period) / period;
    auto seg = [&](float a, float b) { return clamp01((k - a) / (b - a)); };
    const float cx = box.x + box.width / 2;
    BeginScissorMode(static_cast<int>(box.x), static_cast<int>(box.y), static_cast<int>(box.width), static_cast<int>(box.height));
    if (which == 0) {  // UFO: a blocked car is lifted over the car in front and set down on the road
        const Rectangle road{box.x + 120, box.y + 52, box.width - 150, 40};
        DrawRectangleRounded(road, 0.5f, 8, {120, 130, 150, 255});
        for (int i = 0; i < 4; ++i) drawTextCentered(c_.zh(), ">", {road.x + 60 + 110 * static_cast<float>(i), road.y + road.height / 2}, 30, 0, {230, 235, 245, 200});
        const char* cols[2][4] = {{"yellow", "orange", "blue", "green"}, {"orange", "red", "yellow", "orange"}};
        const Vector2 target{cx + 50, box.y + 250};
        for (int r = 0; r < 2; ++r)
            for (int c = 0; c < 4; ++c) {
                const Vector2 at{cx - 150 + 100 * static_cast<float>(c), box.y + 160 + 90 * static_cast<float>(r)};
                if (r == 1 && c == 2) continue;  // the lifted one is drawn below
                drawMiniCar(cols[r][c], at, 86);
            }
        const float lift = seg(0.3f, 0.75f), e = easeOutCubic(lift);
        const Vector2 to{road.x + road.width - 120, road.y + road.height / 2};
        Vector2 p{target.x + (to.x - target.x) * e, target.y + (to.y - target.y) * e - std::sin(lift * kPi) * 12.f};
        const float rot = 90.f * seg(0.55f, 0.75f);
        if (k < 0.3f) DrawRing(target, 52, 58, 0, 360, 32, withAlpha({255, 200, 60, 255}, 0.5f + 0.5f * std::sin(seconds * 9.f)));
        drawMiniCar(cols[1][2], p, 86 * (1.f + 0.15f * std::sin(lift * kPi)), rot);
        const float in = seg(0.1f, 0.3f), out = seg(0.8f, 0.95f);
        const Vector2 u{p.x, p.y - 70 - (1.f - in) * 160.f - out * 180.f};
        if (in > 0 && out < 1) {
            DrawTriangle({u.x - 20, u.y + 8}, {p.x - 46, p.y + 30}, {p.x + 46, p.y + 30}, {150, 230, 255, 90});
            DrawTriangle({u.x - 20, u.y + 8}, {p.x + 46, p.y + 30}, {u.x + 20, u.y + 8}, {150, 230, 255, 90});
            const Texture2D& ufo = c_.res.texture("ui/ufo_side.png");
            drawSpriteScaled(ufo, {u.x, u.y - 2}, 110.f / static_cast<float>(ufo.width));
        }
    } else if (which == 1) {  // claw: a waiting car goes to the stash, the quota sign drops by one
        const char* cols[3] = {"purple", "green", "blue"};
        const Rectangle stash{box.x + box.width - 150, box.y + 150, 120, 120};
        DrawRectangleRounded(stash, 0.3f, 8, {250, 240, 220, 255});
        DrawRectangleRoundedLinesEx(stash, 0.3f, 8, 3.f, {200, 170, 120, 255});
        drawTextCentered(c_.zh(), c_.str("stash").c_str(), {stash.x + 60, stash.y + 104}, 26, 1, {150, 110, 70, 255});
        const bool moved = k >= 0.75f;
        const std::string sign = std::string(moved ? "2" : "3") + "/5";
        DrawRectangleRounded({box.x + 140, box.y + 24, 120, 56}, 0.3f, 8, {40, 60, 110, 255});
        drawTextOutlined(c_.passion(), sign.c_str(), {box.x + 200, box.y + 52}, 44, 0, WHITE, {20, 30, 60, 255}, 2.f, false);
        for (int i = 0; i < 3; ++i) {
            if (i == 1) continue;
            drawMiniCar(cols[i], {box.x + 110 + 120 * static_cast<float>(i), box.y + 210}, 96, -8.f);
        }
        const Vector2 from{box.x + 230, box.y + 210}, to{stash.x + 60, stash.y + 50};
        const float carry = seg(0.4f, 0.72f), e = easeOutCubic(carry);
        Vector2 car{from.x + (to.x - from.x) * e, from.y + (to.y - from.y) * e - std::sin(carry * kPi) * 70.f};
        const float sc = 1.f - 0.4f * seg(0.62f, 0.75f);
        drawMiniCar(cols[1], car, 96 * sc, -8.f * (1.f - e));
        const float down = seg(0.08f, 0.32f), up = seg(0.8f, 0.95f);
        const Vector2 clawAt{k < 0.4f ? from.x : car.x, (k < 0.4f ? from.y - 60 - (1.f - down) * 150.f : car.y - 60) - up * 200.f};
        const bool closed = k >= 0.32f && k < 0.75f;  // holding the car
        const Texture2D& claw = c_.res.texture(closed ? "ui/claw_closed.png" : "ui/claw_open.png");
        const float csc = 84.f / static_cast<float>(claw.height);
        DrawLineEx({clawAt.x, box.y}, {clawAt.x, clawAt.y - 40}, 5, {170, 140, 100, 255});
        DrawTexturePro(claw, {0, 0, static_cast<float>(claw.width), static_cast<float>(claw.height)},
                       {clawAt.x, clawAt.y - 40, static_cast<float>(claw.width) * csc, 84.f},
                       {static_cast<float>(claw.width) * csc / 2, 0}, 0.f, WHITE);
    } else {  // shuffle: lot cars of the same size swap colors
        const char* a[6] = {"red", "blue", "green", "yellow", "purple", "orange"};
        const char* b[6] = {"green", "yellow", "purple", "red", "orange", "blue"};
        auto flip = [&](float t0) { return seg(t0, t0 + 0.12f); };
        const float f1 = flip(0.25f), f2 = flip(0.72f);
        const bool showB = (f1 >= 0.5f && f2 < 0.5f);
        const float f = f1 > 0.f && f1 < 1.f ? f1 : f2;
        const float squash = (f > 0.f && f < 1.f) ? std::abs(std::cos(f * kPi)) : 1.f;
        for (int i = 0; i < 6; ++i) {
            const Vector2 at{cx - 200 + 80 * static_cast<float>(i), box.y + 180 + (i % 2 ? 18.f : -18.f)};
            drawMiniCar(showB ? b[i] : a[i], at, 96, 0.f, squash);
        }
    }
    EndScissorMode();
}

Rectangle HudView::propRect(int i) const {
    const LayoutConfig& L = c_.layout();
    const float cx = 540.f + L.propsPitch * static_cast<float>(i - 1);
    return {cx - L.propSize.x / 2, L.propsCenterY - L.propSize.y / 2 - 8.f, L.propSize.x, L.propSize.y};
}

void HudView::drawProps(const std::array<PropUi, 3>& states, int pressed) {
    const char* names[3] = {"ufo", "claw", "shuffle"};
    for (int i = 0; i < 3; ++i) {
        const Rectangle r = propRect(i);
        const PropUi st = states[static_cast<size_t>(i)];
        const float bob = st == PropUi::Active ? -0.5f - 0.3f * std::sin(static_cast<float>(c_.renderTick) * 0.2f) : 0.f;
        const ButtonStyle& style = st == PropUi::Disabled ? kBtnGrey : st == PropUi::Active ? kBtnOrange : kBtnCream;
        const Rectangle f = drawButton3D(r, 26, style, pressed == i ? 1.f : bob);
        const float alpha = st == PropUi::Disabled ? 0.45f : 1.f;
        drawPropIcon(i, {f.x + f.width / 2 - 8, f.y + f.height / 2 - 16}, alpha, 80.f);
        const std::string label = c_.strings["props"][names[i]].get<std::string>();
        drawTextCentered(c_.zh(), label.c_str(), {f.x + f.width / 2 - 8, f.y + f.height - 22}, 30, 1, withAlpha(kInk, alpha));
        // badge (D31): the count while some are owned, an ad mark at 0 (tap: watch an ad for one)
        const int n = host_.propCount(static_cast<PropType>(i));
        const Vector2 b{f.x + f.width - 16, f.y + 14};
        DrawCircleV({b.x, b.y + 3}, 25, {120, 30, 20, 120});
        if (n > 0) {
            DrawCircleV(b, 24, Color{236, 78, 60, 255});
            DrawCircleLinesV(b, 24, WHITE);
            drawTextOutlined(c_.passion(), std::to_string(n).c_str(), b, 38, 0, WHITE, {120, 30, 20, 255}, 2.f, false);
        } else {
            DrawCircleV(b, 26, WHITE);
            const Texture2D& ad = c_.res.texture("ui/icon_ad.png");
            drawSpriteScaled(ad, b, 40.f / static_cast<float>(std::max(ad.width, ad.height)), 0.f, withAlpha(WHITE, std::max(alpha, 0.7f)));
        }
    }
}

// Prop icons (AI-generated by the user, assets/ui, see docs/AI_USAGE.md), `size` = longer side.
void HudView::drawPropIcon(int which, Vector2 c, float a, float size) {
    static const char* tex[3] = {"ui/icon_ufo.png", "ui/icon_claw.png", "ui/icon_shuffle.png"};
    const Texture2D& t = c_.res.texture(tex[which]);
    drawSpriteScaled(t, c, size / static_cast<float>(std::max(t.width, t.height)), 0.f, withAlpha(WHITE, a));
}

void HudView::drawBanner(const std::string& text, float pulse) {
    const float y = c_.layout().topBarY + c_.layout().topBarH + 26.f;
    const TextBox tb = measureVisible(c_.zh(), text.c_str(), 40, 2);
    const float w = tb.width + 90.f;
    const Rectangle r{540 - w / 2, y, w, 76};
    DrawRectangleRounded({r.x, r.y + 6, r.width, r.height}, 0.9f, 12, {60, 40, 20, 90});
    DrawRectangleRounded(r, 0.9f, 12, withAlpha({255, 214, 90, 255}, 0.92f + 0.08f * pulse));
    DrawRectangleRoundedLinesEx(r, 0.9f, 12, 4.f, {214, 150, 40, 255});
    drawTextCentered(c_.zh(), text.c_str(), {540, y + 38}, 40, 2, kInk);
}

void HudView::drawHand(Vec2f tip, float t) {
    // loop of 60 ticks: the hand moves in, presses (ripple at the fingertip), lifts off
    const float k = std::fmod(t, 60.f) / 60.f;
    const float press = k < 0.4f ? 1.f - k / 0.4f : k < 0.55f ? 0.f : (k - 0.55f) / 0.45f;  // 0 = touching
    const Vec2f at = tip + Vec2f{18.f, 22.f} * press;
    if (k > 0.35f && k < 0.9f) {  // ripple
        const float r = (k - 0.35f) / 0.55f;
        DrawRing(rv(tip), 18.f + 40.f * r, 24.f + 40.f * r, 0.f, 360.f, 40, withAlpha(WHITE, 0.9f * (1.f - r)));
    }
    // hand_point.png points up-left with its fingertip at (3.8%, 3.4%) of the image
    const Texture2D& hand = c_.res.texture("ui/hand_point.png");
    const float sc = 170.f / static_cast<float>(hand.height);
    const Vector2 tipPx{0.038f * static_cast<float>(hand.width) * sc, 0.034f * static_cast<float>(hand.height) * sc};
    const float w = static_cast<float>(hand.width) * sc, h = static_cast<float>(hand.height) * sc;
    DrawTexturePro(hand, {0, 0, static_cast<float>(hand.width), static_cast<float>(hand.height)},
                   {at.x - tipPx.x + 10.f, at.y - tipPx.y + 12.f, w, h}, {0, 0}, 0.f, {40, 30, 20, 70});  // shadow
    DrawTexturePro(hand, {0, 0, static_cast<float>(hand.width), static_cast<float>(hand.height)},
                   {at.x - tipPx.x, at.y - tipPx.y, w, h}, {0, 0}, 0.f, WHITE);
}

bool HudView::resultVisible() const {
    return !hidden_ && c_.model.outcome != Outcome::Playing && c_.outcomeTick >= 0 &&
           c_.renderTick - c_.outcomeTick >= c_.timing.ticks(c_.timing.panelDelaySeconds);
}

float HudView::popScale() const {
    const float t = clamp01(static_cast<float>((c_.renderTick - c_.outcomeTick - c_.timing.ticks(c_.timing.panelDelaySeconds)) / c_.timing.ticks(c_.timing.panelPopSeconds)));
    return 0.6f + 0.4f * easeOutBack(t);
}

std::vector<PanelButton> HudView::resultButtons() const {
    if (!resultVisible()) return {};
    std::vector<PanelButton> b;
    if (c_.model.outcome == Outcome::Win) {
        const float y = 1050, w = 300, h = 108;
        if (hasNext_) {
            b.push_back({{540 - w - 16, y, w, h}, c_.str("retry"), SceneRequest::Retry, 1, {}, {}, false});
            b.push_back({{556, y, w, h}, c_.str("next"), SceneRequest::NextLevel, 0, {}, {}, false});
        } else {
            b.push_back({{540 - w / 2, y, w, h}, c_.str("retry"), SceneRequest::Retry, 0, {}, {}, false});
        }
    } else if (c_.model.failCause == FailCause::Hearts) {
        // hearts fail: only the revive (all hearts back) or a retry; props cannot rescue it
        float y = 1040;
        if (!c_.model.reviveUsed) {
            b.push_back({{200, y, 680, 112}, c_.str("revive_hearts_btn"), SceneRequest::Revive, 0, {}, "ui/icon_revive.png", true});
            y += 140;
        }
        b.push_back({{375, y, 330, 104}, c_.str("retry"), SceneRequest::Retry, 1, {}, {}, false});
    } else {
        float y = 1040;
        if (!c_.model.reviveUsed && c_.model.slots.capacity() < c_.model.slots.maxCapacity()) {
            b.push_back({{200, y, 680, 112}, c_.str("revive_btn"), SceneRequest::Revive, 0, {}, "ui/icon_revive.png", true});
            y += 140;
        }
        b.push_back({{200, y, 330, 104}, c_.str("use_props"), SceneRequest::UseProps, 2, {}, {}, false});
        b.push_back({{550, y, 330, 104}, c_.str("retry"), SceneRequest::Retry, 1, {}, {}, false});
    }
    return b;
}

void HudView::drawStatCard(Rectangle r, const std::string& label, const std::string& value, Color accent, const char* icon) {
    DrawRectangleRounded(r, 0.35f, 10, {250, 236, 210, 255});
    DrawRectangleRoundedLinesEx(r, 0.35f, 10, 3.f, {226, 200, 160, 255});
    float lx = r.x + r.width / 2;
    if (icon) {  // icon + label centred together
        const Texture2D& t = c_.res.texture(icon);
        const float lw = measureVisible(c_.zh(), label.c_str(), 38, 2).width, iw = 50.f, gap = 10.f;
        const float x0 = r.x + r.width / 2 - (iw + gap + lw) / 2;
        drawSpriteScaled(t, {x0 + iw / 2, r.y + 38}, iw / static_cast<float>(std::max(t.width, t.height)));
        lx = x0 + iw + gap + lw / 2;
    }
    drawTextCentered(c_.zh(), label.c_str(), {lx, r.y + 38}, 38, 2, {150, 110, 70, 255});
    drawTextOutlined(c_.poetsen(), value.c_str(), {r.x + r.width / 2, r.y + r.height - 50}, 68, 2, accent, kOutline, 4.f);
}

void HudView::drawConfetti(float t) {
    // deterministic particles: position is a function of time since the panel opened
    const Color cols[6] = {{255, 90, 90, 255}, {255, 200, 60, 255}, {90, 200, 110, 255},
                           {80, 170, 250, 255}, {200, 110, 240, 255}, {255, 150, 60, 255}};
    uint32_t seed = 12345u;
    auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return static_cast<float>(seed >> 8) / 16777216.f; };
    for (int i = 0; i < c_.timing.confettiCount; ++i) {
        const float delay = rnd() * 40.f, x0 = 540.f + (rnd() - 0.5f) * 300.f, vx = (rnd() - 0.5f) * 22.f;
        const float vy = -14.f - rnd() * 16.f, spin = (rnd() - 0.5f) * 0.4f, w = 10.f + rnd() * 10.f;
        const Color col = cols[i % 6];
        const float k = t - delay;
        if (k < 0.f) continue;
        const float x = x0 + vx * k, y = 700.f + vy * k + 0.35f * k * k;
        if (y > 1960.f) continue;
        const float wob = std::abs(std::cos(spin * k * 3.f));
        DrawRectanglePro({x, y, w, w * 0.6f * wob + 2.f}, {w / 2, w * 0.3f}, spin * k * 57.3f, col);
    }
}

void HudView::drawResult(int pressedButton) {
    if (!resultVisible()) return;
    const bool win = c_.model.outcome == Outcome::Win;
    const float t = static_cast<float>(c_.renderTick - c_.outcomeTick - c_.timing.ticks(c_.timing.panelDelaySeconds));
    DrawRectangle(0, 0, 1080, 1920, withAlpha({30, 22, 14, 255}, 0.6f * clamp01(t / static_cast<float>(c_.timing.ticks(c_.timing.maskFadeSeconds)))));
    if (win) drawConfetti(t);

    const float s = popScale();
    rlPushMatrix();
    rlTranslatef(540.f, 900.f, 0.f);
    rlScalef(s, s, 1.f);
    rlTranslatef(-540.f, -900.f, 0.f);

    const float top = 620.f, bottom = win ? 1200.f : 1340.f;
    const bool hearts = !win && c_.model.failCause == FailCause::Hearts;
    drawPanelFrame(top, bottom, c_.str(win ? "win_title" : hearts ? "fail_hearts_title" : "fail_title"), win ? kBtnGreen : kBtnOrange,
                   win ? Color{40, 110, 30, 255} : Color{150, 60, 20, 255});

    if (win) {
        drawTextCentered(c_.zh(), c_.str("win_desc").c_str(), {540, 730}, 42, 2, kInk);
        const int secs = static_cast<int>(c_.outcomeTick / kTicksPerSecond);
        char time[16];
        std::snprintf(time, sizeof time, "%d:%02d", secs / 60, secs % 60);
        drawStatCard({200, 790, 320, 200}, c_.str("time_used"), time, {255, 196, 60, 255}, "ui/icon_clock.png");
        drawStatCard({560, 790, 320, 200}, c_.str("props_used"), std::to_string(propsUsed_), {120, 200, 255, 255},
                     "ui/icon_prop_count.png");
    } else {
        std::string desc = c_.str(hearts ? "fail_hearts_desc" : "fail_desc");
        const auto comma = desc.find("，");
        const std::string l1 = comma == std::string::npos ? desc : desc.substr(0, comma + 3);
        const std::string l2 = comma == std::string::npos ? "" : desc.substr(comma + 3);
        drawTextCentered(c_.zh(), l1.c_str(), {540, 712}, 40, 2, kInk);
        if (!l2.empty()) drawTextCentered(c_.zh(), l2.c_str(), {540, 766}, 40, 2, kInk);
        drawStatCard({330, 800, 420, 170}, c_.str("fruits_left"), std::to_string(c_.model.board.remaining()),
                     {255, 140, 70, 255});
        drawTextCentered(c_.zh(), c_.str(hearts ? "revive_once_hint" : "fail_props_hint").c_str(), {540, 1004}, 36, 2,
                         {150, 110, 70, 255});
    }
    drawButtons(resultButtons(), pressedButton);
    rlPopMatrix();
}

void HudView::drawPanelFrame(float top, float bottom, const std::string& title, const ButtonStyle& ribbon, Color titleEdge) {
    const Rectangle panel{150, top, 780, bottom - top};
    DrawRectangleRounded({panel.x, panel.y + 14, panel.width, panel.height}, 0.12f, 16, {40, 24, 10, 90});  // shadow
    DrawRectangleRounded({panel.x - 8, panel.y - 8, panel.width + 16, panel.height + 16}, 0.13f, 16, {226, 186, 120, 255});
    DrawRectangleRounded(panel, 0.12f, 16, {255, 248, 232, 255});
    drawButton3D({230, top - 52, 620, 112}, 40, ribbon);  // title ribbon
    drawTextOutlined(c_.zh(), title.c_str(), {540, top + 2}, 64, 6, WHITE, titleEdge, 4.f);
}

void HudView::drawButtons(const std::vector<PanelButton>& buttons, int pressedButton) {
    for (size_t i = 0; i < buttons.size(); ++i) {
        const PanelButton& b = buttons[i];
        const Rectangle f = drawButton3D(b.rect, 34, styleOf(b.style), pressedButton == static_cast<int>(i) ? 1.f : 0.f);
        const bool light = b.style != 1;
        const float size = b.label.size() > 18 ? 42.f : 48.f;
        float cx = f.x + f.width / 2;
        if (!b.icon.empty()) {  // icon + label centred together
            const Texture2D& t = c_.res.texture(b.icon);
            const float iw = f.height * 0.72f, gap = 14.f, lw = measureVisible(c_.zh(), b.label.c_str(), size, 3).width;
            const float x0 = cx - (iw + gap + lw) / 2;
            drawSpriteScaled(t, {x0 + iw / 2, f.y + f.height / 2}, iw / static_cast<float>(std::max(t.width, t.height)));
            cx = x0 + iw + gap + lw / 2;
        }
        if (light)
            drawTextOutlined(c_.zh(), b.label.c_str(), {cx, f.y + f.height / 2}, size, 3, WHITE,
                             withAlpha(styleOf(b.style).edge, 1.f), 3.f, false);
        else
            drawTextCentered(c_.zh(), b.label.c_str(), {cx, f.y + f.height / 2}, size, 3, kInk);
        if (b.ad) {
            const Texture2D& ad = c_.res.texture("ui/icon_ad.png");
            drawSpriteScaled(ad, {f.x + f.width - 8, f.y + 4}, 54.f / static_cast<float>(std::max(ad.width, ad.height)));
        }
    }
}

// Pause menu: resume / retry / levels / save / load. Level select: one button per level (the
// current one green), then back.
std::vector<PanelButton> HudView::overlayButtons(Overlay o) const {
    std::vector<PanelButton> b;
    if (o == Overlay::Pause) {
        b.push_back({{200, 730, 680, 112}, c_.str("resume"), SceneRequest::Resume, 0, {}, {}, false});
        b.push_back({{200, 870, 330, 104}, c_.str("retry"), SceneRequest::Retry, 1, {}, {}, false});
        b.push_back({{550, 870, 330, 104}, c_.str("select_level"), SceneRequest::Levels, 2, {}, {}, false});
        b.push_back({{200, 1000, 330, 104}, c_.str("save_game"), SceneRequest::Save, 1, {}, {}, false});
        b.push_back({{550, 1000, 330, 104}, c_.str("load_game"), SceneRequest::Load, 1, {}, {}, false});
    } else if (o == Overlay::PropInfo) {
        // D31: owned -> "use"; none left -> watch an ad for one (then straight into using it)
        const bool owned = host_.propCount(static_cast<PropType>(propInfo_)) > 0;
        b.push_back({{200, 1150, 330, 104}, c_.str("cancel"), SceneRequest::Resume, 1, {}, {}, false});
        b.push_back({{550, 1150, 330, 104}, c_.str(owned ? "prop_use" : "prop_get_ad"), owned ? SceneRequest::PropUse : SceneRequest::PropAd,
                     0, {}, {}, !owned});
    } else if (o == Overlay::Levels) {
        float y = 730;
        for (const LevelEntry& l : levels_) {
            const bool current = l.id == c_.world.level.id;
            const int n = std::atoi(l.id.c_str() + 1);
            std::string label = c_.str("level");
            if (const auto k = label.find("{n}"); k != std::string::npos) label.replace(k, 3, std::to_string(n));
            b.push_back({{200, y, 680, 108}, label + " · " + l.name, SceneRequest::GoLevel, current ? 0 : 2, l.id, {}, false});
            y += 132;
        }
        b.push_back({{200, y + 8, 680, 100}, c_.str("home"), SceneRequest::Back, 1, {}, {}, false});
    }
    return b;
}

void HudView::drawOverlay(Overlay o, float seconds, int pressedButton) {
    if (o == Overlay::None) return;
    DrawRectangle(0, 0, 1080, 1920, withAlpha({30, 22, 14, 255}, 0.6f * clamp01(seconds / 0.2f)));
    const float s = 0.6f + 0.4f * easeOutBack(clamp01(seconds / 0.25f));
    rlPushMatrix();
    rlTranslatef(540.f, 900.f, 0.f);
    rlScalef(s, s, 1.f);
    rlTranslatef(-540.f, -900.f, 0.f);
    const auto buttons = overlayButtons(o);
    const float bottom = buttons.empty() ? 1100.f : buttons.back().rect.y + buttons.back().rect.height + 50.f;
    if (o == Overlay::Pause) {
        drawPanelFrame(600, bottom, c_.str("pause"), kBtnBlue, {40, 80, 150, 255});
        drawTextCentered(c_.zh(), c_.str("paused").c_str(), {540, 690}, 38, 2, kInk);
    } else if (o == Overlay::PropInfo) {
        const char* keys[3] = {"ufo", "claw", "shuffle"};
        const char* key = keys[propInfo_];
        drawPanelFrame(560, bottom, c_.strings["props"][key].get<std::string>(), kBtnOrange, {150, 60, 20, 255});
        const Rectangle box{230, 640, 620, 300};
        DrawRectangleRounded(box, 0.12f, 12, {244, 230, 204, 255});
        DrawRectangleRoundedLinesEx(box, 0.12f, 12, 3.f, {226, 200, 160, 255});
        drawPropDemo(propInfo_, box, seconds);
        drawPropIcon(propInfo_, {box.x + 66, box.y + 66}, 1.f, 96.f);  // the prop button's icon, top left
        const auto& lines = c_.strings["prop_desc"][key];
        float y = 985;
        for (const auto& l : lines) {
            drawTextCentered(c_.zh(), l.get<std::string>().c_str(), {540, y}, 38, 2, kInk);
            y += 50;
        }
        std::string owned = c_.str("prop_owned");
        if (const auto k = owned.find("{n}"); k != std::string::npos)
            owned.replace(k, 3, std::to_string(host_.propCount(static_cast<PropType>(propInfo_))));
        drawTextCentered(c_.zh(), owned.c_str(), {540, y + 8}, 32, 2, {150, 110, 70, 255});
    } else {
        drawPanelFrame(620, bottom, c_.str("select_level"), kBtnBlue, {40, 80, 150, 255});
    }
    drawButtons(buttons, pressedButton);
    rlPopMatrix();
}

} // namespace farm::view
