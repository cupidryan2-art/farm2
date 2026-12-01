#include "view/HudView.h"

#include <rlgl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "view/DrawUtil.h"
#include "view/Interp.h"
#include "view/TextUtil.h"

namespace farm::view {
namespace {
constexpr Color kInk{110, 72, 40, 255};
constexpr Color kOutline{92, 52, 22, 255};

} // namespace

Rectangle HudView::pauseRect() const {
    const float y = c_.layout().topBarY, h = c_.layout().topBarH;
    return {24, y, h, h};  // (D37 #7) as tall as the pills, 24 px from the edge
}

Rectangle HudView::speedRect() const {
    const Vec2f c = c_.layout().speedButtonCenter;
    const float n = c_.layout().speedButtonSize;
    return {c.x - n / 2, c.y - n / 2, n, n};
}

Rectangle HudView::speedHitRect() const {
    const Rectangle r = speedRect();
    const float m = r.width * c_.layout().propHitMargin;
    return {r.x - m, r.y - m, r.width + 2.f * m, r.height + 2.f * m};
}

void HudView::drawSpeedButton(int speed, bool pressed, bool live) {
    // round pill like the pause button (shadow, plinth, face that sinks when pressed); x2 lights
    // up warm yellow (the reference's badge), x1 is the plain cream face
    const Rectangle r = speedRect();
    const bool fast = speed == 2;
    const float press = pressOf(kKeySpeed, pressed);
    uiAlpha() = live ? 1.f : 0.55f;
    skin_.pill({r.x + 2, r.y + 10, r.width - 4, r.height}, {40, 24, 10, 60});
    skin_.pill({r.x, r.y + 7, r.width, r.height}, fast ? Color{196, 120, 10, 255} : Color{150, 70, 14, 255});
    const Rectangle face{r.x, r.y + 7.f * std::clamp(press, -0.6f, 1.f), r.width, r.height};
    skin_.pill(face, fast ? Color{255, 206, 64, 255} : WHITE);
    const std::string label = c_.str(fast ? "speed_x2" : "speed_x1");
    const Vector2 c{face.x + face.width / 2, face.y + face.height / 2 - 2.f};
    if (fast) drawTextOutlined(c_.zh(), label.c_str(), c, 44, 1, WHITE, kOutline, 3.f, false);
    else drawTextCentered(c_.zh(), label.c_str(), c, 44, 1, kInk);
    uiAlpha() = 1.f;
}

std::string HudView::levelTitle() const {
    // "第1关 · 教学": one font, no Chinese / English mix (step 3)
    std::string title = c_.str("level_title");
    if (const auto k = title.find("{n}"); k != std::string::npos) title.replace(k, 3, std::to_string(levelNumber_));
    if (const auto k = title.find("{name}"); k != std::string::npos) title.replace(k, 6, c_.world.level.name);
    return title;
}

void HudView::drawTopBar(bool pausePressed) {
    const float y = c_.layout().topBarY, h = c_.layout().topBarH;
    // D40: pause | fruits left | countdown. The level name only shows on the transition card and
    // in the pause menu.
    // a hint takes the fruit count's place (D37 #4) over 0.2 s (wall time: hints also show while the
    // game is frozen), one after the other, never both at once: the count fades out in the first
    // half, then the hint fades in (and the reverse when the hint goes)
    // frames that are not drawn continuously (offline screenshots draw only some frames) jump
    // straight to the target instead of fading
    const double gap = uiTime_ - hintTime_;
    hintTime_ = uiTime_;
    if (!hint_.empty()) { shownHint_ = hint_; shownIcon_ = hintIcon_; }
    const float target = hint_.empty() ? 0.f : 1.f;
    if (gap < 0.0 || gap > 0.1) hintK_ = target;
    else hintK_ = std::clamp(hintK_ + static_cast<float>(gap / 0.2) * (target > 0.f ? 1.f : -1.f), 0.f, 1.f);
    const float countAlpha = std::clamp(1.f - 2.f * hintK_, 0.f, 1.f);
    const float hintAlpha = std::clamp(2.f * hintK_ - 1.f, 0.f, 1.f);
    if (countAlpha > 0.f) drawFruitCount(countAlpha);
    if (hintAlpha > 0.f && !shownHint_.empty()) {
        // the hint pill spans the space between the pause button and the countdown
        const float x0 = pauseRect().x + pauseRect().width + 16.f, x1 = timerRect().x - 16.f;
        const float s = 1.f + 0.03f * hintPulse_, cx = (x0 + x1) / 2, w = (x1 - x0) * s, hh = (h + 8.f) * s;
        const Rectangle r{cx - w / 2, y - 4.f - (hh - h - 8.f) / 2, w, hh};
        uiAlpha() = hintAlpha;
        skin_.pill({r.x + 3, r.y + 7, r.width - 6, r.height}, {40, 24, 10, 60});
        skin_.pill(r, {255, 236, 170, 255});
        float size = 36.f;
        const float iconW = shownIcon_ ? 46.f : 0.f;
        float tw = measureVisible(c_.zh(), shownHint_.c_str(), size, 2).width;
        if (tw + iconW + 48.f > r.width) {
            size *= (r.width - iconW - 48.f) / tw;
            tw = measureVisible(c_.zh(), shownHint_.c_str(), size, 2).width;
        }
        const float left = cx - (tw + iconW) / 2;
        if (shownIcon_) {
            const Texture2D& t = c_.res.texture(shownIcon_);
            drawSpriteScaled(t, {left + 18.f, r.y + r.height / 2}, 40.f / static_cast<float>(std::max(t.width, t.height)));
        }
        drawTextCentered(c_.zh(), shownHint_.c_str(), {left + iconW + tw / 2, r.y + r.height / 2}, size, 2, kInk);
        uiAlpha() = 1.f;
    }
    hint_.clear();
    const Rectangle r = pauseRect();
    const float press = pressOf(kKeyPause, pausePressed);
    skin_.pill({r.x + 2, r.y + 9, r.width - 4, r.height}, {40, 24, 10, 60});  // shadow
    skin_.pill({r.x, r.y + 6, r.width, r.height}, {150, 70, 14, 255});         // plinth
    const Rectangle face{r.x, r.y + 6.f * std::clamp(press, -0.6f, 1.f), r.width, r.height};
    skin_.pill(face);
    const Texture2D& pause = c_.res.texture("ui/icon_pause.png");
    drawSpriteScaled(pause, {face.x + face.width / 2, face.y + face.height / 2},
                     face.height * 0.5f / static_cast<float>(std::max(pause.width, pause.height)));
    drawTimer();
}

// ---------------------------------------------------------------------------------------------
// top bar (D40): fruits left in the middle, the countdown on the right

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kTimerW = 212.f, kCountW = 300.f;
constexpr Color kAlarm{214, 40, 40, 255};
} // namespace

Rectangle HudView::timerRect() const {
    // (D37 #7) 24 px from the right edge, as the pause button is from the left
    return {1080.f - 24.f - kTimerW, c_.layout().topBarY, kTimerW, c_.layout().topBarH};
}

Rectangle HudView::countRect() const { return {540.f - kCountW / 2, c_.layout().topBarY, kCountW, c_.layout().topBarH}; }

void HudView::drawFruitCount(float alpha) {
    // a fruit of the level's first ring color + how many fruits are left to collect
    const Rectangle r = countRect();
    uiAlpha() = alpha;
    DrawRectangleRounded({r.x + 4, r.y + 7, r.width - 8, r.height}, 0.9f, 12, ua({120, 80, 30, 60}));
    skin_.pill(r);
    const std::string n = std::to_string(c_.model.board.total());  // D39: board + supply pool
    const float size = 46.f, tw = measureVisible(c_.zh(), n.c_str(), size, 2).width, iw = 50.f, gap = 12.f;
    const float x0 = r.x + r.width / 2 - (iw + gap + tw) / 2, cy = r.y + r.height / 2;
    if (!c_.world.level.rings.empty() && !c_.world.level.rings[0].empty()) {
        const ColorId col = c_.world.level.rings[0][0];
        const Texture2D& t = c_.res.texture("fruits/fruit_" + c_.world.colors.fruits[static_cast<size_t>(col)] + ".png");
        drawSpriteScaled(t, {x0 + iw / 2, cy}, iw / static_cast<float>(std::max(t.width, t.height)));
    }
    drawTextOutlined(c_.zh(), n.c_str(), {x0 + iw + gap + tw / 2, cy}, size, 2, WHITE, kOutline, 3.f, false);
    uiAlpha() = 1.f;
}

void HudView::drawTimer() {
    const Tick left = c_.model.timeLeft;
    const Rectangle r = timerRect();
    if (left < 0) {  // D46: a level without a limit (L1 tutorial) counts the time used, frozen at the outcome
        const double used = c_.outcomeTick >= 0 ? c_.outcomeTick : static_cast<double>(c_.model.tick);
        const int secs = static_cast<int>(used / kTicksPerSecond);
        char text[16];
        std::snprintf(text, sizeof text, "%d:%02d", secs / 60, secs % 60);
        DrawRectangleRounded({r.x + 4, r.y + 7, r.width - 8, r.height}, 0.9f, 12, ua({120, 80, 30, 60}));
        skin_.pill(r);
        const Texture2D& clock = c_.res.texture("ui/icon_clock.png");
        const float cy = r.y + r.height / 2, iconX = r.x + 40.f;
        drawSpriteScaled(clock, {iconX, cy}, 44.f / static_cast<float>(std::max(clock.width, clock.height)));
        drawTextOutlined(c_.zh(), text, {iconX + 28.f + (r.x + r.width - 18.f - iconX - 28.f) / 2, cy}, 44.f, 2, WHITE, kOutline, 3.f, false);
        return;
    }
    // the last 10 s (while playing): red figures that jump at every second, a reddish pill
    const bool alarm = c_.model.outcome == Outcome::Playing && left <= 10 * kTicksPerSecond;
    const bool out = left == 0;
    DrawRectangleRounded({r.x + 4, r.y + 7, r.width - 8, r.height}, 0.9f, 12, ua({120, 80, 30, 60}));
    skin_.pill(r, alarm || out ? Color{255, 214, 204, 255} : WHITE);
    const int secs = static_cast<int>((left + kTicksPerSecond - 1) / kTicksPerSecond);  // 0:00 only when it ran out
    char text[16];
    std::snprintf(text, sizeof text, "%d:%02d", secs / 60, secs % 60);
    float pulse = 1.f;
    if (alarm) {  // a jump at the start of every second, settling within it
        const double k = std::fmod(static_cast<double>(left) / kTicksPerSecond, 1.0);  // 1 -> 0 over the second
        pulse = 1.f + 0.22f * static_cast<float>(k * k);
    }
    const Texture2D& clock = c_.res.texture("ui/icon_clock.png");
    const float cy = r.y + r.height / 2, iconX = r.x + 40.f;
    drawSpriteScaled(clock, {iconX, cy}, 44.f / static_cast<float>(std::max(clock.width, clock.height)));
    const Vector2 c{iconX + 28.f + (r.x + r.width - 18.f - iconX - 28.f) / 2, cy};
    if (alarm || out) drawTextOutlined(c_.zh(), text, c, 44.f * pulse, 2, kAlarm, WHITE, 3.f, false);
    else drawTextOutlined(c_.zh(), text, c, 44.f, 2, WHITE, kOutline, 3.f, false);
}

// Stars on the win panel (D40): by the share of the time limit left; a revived game gets at most 2.
// D46: a level without a limit (L1) always gives 3 (2 if revived).
int HudView::starsEarned() const {
    int stars = 3;
    if (c_.world.level.timeLimitSeconds > 0 && c_.model.timeLeft >= 0) {
        const double share = static_cast<double>(c_.model.timeLeft) / (c_.world.level.timeLimitSeconds * static_cast<double>(kTicksPerSecond));
        stars = share >= 0.40 ? 3 : share >= 0.15 ? 2 : 1;
    }
    if (c_.model.stats.revives > 0) stars = std::min(stars, 2);
    return stars;
}

int HudView::revivesLeft() const { return std::max(0, c_.world.level.maxRevives - c_.model.stats.revives); }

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
        drawTextOutlined(c_.zh(), sign.c_str(), {box.x + 200, box.y + 52}, 44, 0, WHITE, {20, 30, 60, 255}, 2.f, false);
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

Rectangle HudView::propHitRect(int i) const {
    const Rectangle r = propRect(i);
    const float mx = r.width * c_.layout().propHitMargin, my = r.height * c_.layout().propHitMargin;
    return {r.x - mx, r.y - my, r.width + 2.f * mx, r.height + 2.f * my};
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
        const float press = pressed == i ? 1.f : st == PropUi::Active ? bob : pressOf(kKeyProp + i, false);
        const float depth = 12.f, sink = depth * std::clamp(press, -0.6f, 1.f);
        // soft shadow, plinth, then the tile (the panel frame at a smaller scale)
        // (the plinth and the shadow are the tile itself, tinted: same rounded shape)
        skin_.tile({r.x + 4, r.y + depth + 8, r.width - 8, r.height}, {40, 24, 10, 60});
        skin_.tile({r.x, r.y + depth, r.width, r.height}, st == PropUi::Disabled ? Color{110, 100, 92, 255} : Color{150, 70, 14, 255});
        const Rectangle f{r.x, r.y + sink, r.width, r.height};
        skin_.tile(f, st == PropUi::Disabled ? Color{185, 180, 175, 255} : WHITE);
        if (st == PropUi::Active)  // selecting a target: a pulsing glow around the tile
            DrawRectangleRoundedLinesEx({f.x - 6, f.y - 6, f.width + 12, f.height + 12}, 0.3f, 12, 6.f,
                                        withAlpha({255, 220, 80, 255}, 0.6f + 0.4f * std::sin(static_cast<float>(c_.renderTick) * 0.2f)));
        const float alpha = st == PropUi::Disabled ? 0.45f : 1.f;
        drawPropIcon(i, {f.x + f.width / 2, f.y + f.height * 0.38f}, alpha, f.height * 0.66f);
        const std::string label = c_.strings["props"][names[i]].get<std::string>();
        drawTextCentered(c_.zh(), label.c_str(), {f.x + f.width / 2, f.y + f.height - 22}, 32, 1, withAlpha(kInk, alpha));
        // badge (D31): the count while some are owned, an ad mark at 0 (tap: watch an ad for one)
        const int n = host_.propCount(static_cast<PropType>(i));
        const Vector2 b{f.x + f.width - 14, f.y + 12};
        if (n > 0) {
            skin_.badge(b, 56);
            drawTextOutlined(c_.zh(), std::to_string(n).c_str(), {b.x, b.y - 1}, 38, 0, WHITE, {120, 20, 20, 255}, 2.f, false);
        } else {
            DrawCircleV({b.x, b.y + 3}, 27, {40, 24, 10, 60});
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

void HudView::drawBanner(const std::string& text, float pulse, const char* icon) {
    hint_ = text;
    hintIcon_ = icon;
    hintPulse_ = pulse;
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

// ---------------------------------------------------------------------------------------------
// popups (D33): one layout for all of them -- title ribbon, content, rows of buttons
//   panel x 150..930; buttons 108 high, full width 680 or two of 328 with a 24 gap; rows 24
//   apart; 52 below the last row; the close button sits on the top-right corner.

namespace {
constexpr float kPanelX = 150.f, kPanelW = 780.f, kBtnH = 108.f, kGap = 24.f, kPad = 52.f;
constexpr float kCloseSize = 88.f;

void addRow(std::vector<PanelButton>& out, float& y, std::vector<PanelButton> row) {
    const float x0 = kPanelX + 50.f, w = kPanelW - 100.f;
    const float bw = row.size() == 1 ? w : (w - kGap * static_cast<float>(row.size() - 1)) / static_cast<float>(row.size());
    for (size_t k = 0; k < row.size(); ++k) {
        row[k].rect = {x0 + (bw + kGap) * static_cast<float>(k), y, bw, kBtnH};
        out.push_back(row[k]);
    }
    y += kBtnH + kGap;
}
PanelButton btn(std::string label, SceneRequest a, int style, std::string icon = {}, bool ad = false) {
    return {{0, 0, 0, 0}, std::move(label), a, style, {}, std::move(icon), ad};
}
PanelButton closeBtn(float top, SceneRequest a) {
    return {{kPanelX + kPanelW - 34.f - kCloseSize / 2, top - 6.f - kCloseSize / 2, kCloseSize, kCloseSize}, "", a, kStyleClose, {}, {}, false};
}
float panelBottom(const std::vector<PanelButton>& b) {
    float y = 0.f;
    for (const auto& x : b)
        if (x.style != kStyleClose) y = std::max(y, x.rect.y + x.rect.height);
    return y + kPad;
}
} // namespace

// tops of the popups (content offsets are relative to these)
float HudView::resultTop(Outcome o) const { return o == Outcome::Win ? 640.f : 600.f; }

std::vector<PanelButton> HudView::resultButtonsFor(Outcome o, FailCause cause) const {
    std::vector<PanelButton> b;
    float y = resultTop(o);
    if (o == Outcome::Win) {
        y += 500.f;  // below the stars and the stat cards
        if (hasNext_) addRow(b, y, {btn(c_.str("retry"), SceneRequest::Retry, kStyleGray), btn(c_.str("next"), SceneRequest::NextLevel, kStyleGreen)});
        else addRow(b, y, {btn(c_.str("retry"), SceneRequest::Retry, kStyleGreen)});
    } else if (cause == FailCause::Timeout) {
        // D40 timeout: only the revive (+time) or a retry; props add no time
        y += 440.f;
        if (revivesLeft() > 0) {
            std::string label = c_.str("revive_time_btn");
            if (const auto k = label.find("{s}"); k != std::string::npos) label.replace(k, 3, std::to_string(c_.world.level.reviveSeconds));
            addRow(b, y, {btn(label, SceneRequest::Revive, kStyleGreen, "ui/icon_revive.png", true)});
        }
        addRow(b, y, {btn(c_.str("retry"), SceneRequest::Retry, kStyleGray)});
    } else {
        y += 440.f;
        if (revivesLeft() > 0 && c_.model.slots.capacity() < c_.model.slots.maxCapacity())
            addRow(b, y, {btn(c_.str("revive_btn"), SceneRequest::Revive, kStyleGreen, "ui/icon_revive.png", true)});
        addRow(b, y, {btn(c_.str("use_props"), SceneRequest::UseProps, kStyleBlue), btn(c_.str("retry"), SceneRequest::Retry, kStyleGray)});
    }
    return b;
}

std::vector<PanelButton> HudView::resultButtons() const {
    if (!resultVisible()) return {};
    return resultButtonsFor(c_.model.outcome, c_.model.failCause);
}

void HudView::beginResultClose() {
    if (shownOutcome_ != Outcome::Playing) resultClosingAt_ = uiTime_;
}

void HudView::drawStatCard(Rectangle r, const std::string& label, const std::string& value, Color accent, const char* icon) {
    skin_.tile(r);  // (D37 #10) the small panel skin, like the prop buttons
    float lx = r.x + r.width / 2;
    if (icon) {  // icon + label centred together
        const Texture2D& t = c_.res.texture(icon);
        const float lw = measureVisible(c_.zh(), label.c_str(), 38, 2).width, iw = 50.f, gap = 10.f;
        const float x0 = r.x + r.width / 2 - (iw + gap + lw) / 2;
        drawSpriteScaled(t, {x0 + iw / 2, r.y + 38}, iw / static_cast<float>(std::max(t.width, t.height)));
        lx = x0 + iw + gap + lw / 2;
    }
    drawTextCentered(c_.zh(), label.c_str(), {lx, r.y + 38}, 38, 2, {150, 110, 70, 255});
    drawTextOutlined(c_.zh(), value.c_str(), {r.x + r.width / 2, r.y + r.height - 50}, 68, 2, accent, kOutline, 4.f);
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
        DrawRectanglePro({x, y, w, w * 0.6f * wob + 2.f}, {w / 2, w * 0.3f}, spin * k * 57.3f, ua(col));
    }
}

void HudView::drawResult(int pressedButton) {
    // open: pop in after a short delay; closed by a revive / "use props": shrink and fade out
    const bool open = resultVisible();
    const float closeK = open ? 0.f : static_cast<float>((uiTime_ - resultClosingAt_) / kCloseSeconds);
    if (!open && (closeK < 0.f || closeK >= 1.f)) return;
    if (open) {
        shownOutcome_ = c_.model.outcome;
        shownCause_ = c_.model.failCause;
        resultClosingAt_ = -1e9;
    }
    const Outcome outcome = shownOutcome_;
    const bool win = outcome == Outcome::Win, timeout = !win && shownCause_ == FailCause::Timeout;
    const float t = static_cast<float>(c_.renderTick - c_.outcomeTick - c_.timing.ticks(c_.timing.panelDelaySeconds));
    const float mask = open ? clamp01(t / static_cast<float>(c_.timing.ticks(c_.timing.maskFadeSeconds))) : 1.f - closeK;
    DrawRectangle(0, 0, 1080, 1920, withAlpha({30, 22, 14, 255}, 0.6f * mask));
    if (win && open) drawConfetti(t);

    const float s = open ? popScale() : 1.f - 0.25f * easeOutCubic(closeK);
    uiAlpha() = open ? 1.f : 1.f - closeK;
    rlPushMatrix();
    rlTranslatef(540.f, 900.f, 0.f);
    rlScalef(s, s, 1.f);
    rlTranslatef(-540.f, -900.f, 0.f);

    const auto buttons = resultButtonsFor(outcome, shownCause_);
    const float top = resultTop(outcome);
    drawPanelFrame(top, panelBottom(buttons), c_.str(win ? "win_title" : timeout ? "fail_timeout_title" : "fail_title"));
    if (win) {
        drawTextCentered(c_.zh(), c_.str("win_desc").c_str(), {540, top + 106}, 42, 2, kInk);
        drawStars(top + 186, open ? t : 1e6f);
        const int secs = static_cast<int>(c_.outcomeTick / kTicksPerSecond);
        char time[16];
        std::snprintf(time, sizeof time, "%d:%02d", secs / 60, secs % 60);
        // time, props used, revives (GameStats: counted by the rules, so saves and replays keep them)
        drawStatCard({186, top + 262, 224, 200}, c_.str("time_used"), time, {255, 196, 60, 255}, "ui/icon_clock.png");
        drawStatCard({428, top + 262, 224, 200}, c_.str("props_used"), std::to_string(c_.model.stats.propsUsed),
                     {120, 200, 255, 255}, "ui/icon_prop_count.png");
        drawStatCard({670, top + 262, 224, 200}, c_.str("revives_used"), std::to_string(c_.model.stats.revives),
                     {120, 220, 120, 255}, "ui/icon_revive.png");
    } else {
        std::string desc = c_.str(timeout ? "fail_timeout_desc" : "fail_desc");
        const auto comma = desc.find("，");
        const std::string l1 = comma == std::string::npos ? desc : desc.substr(0, comma + 3);
        const std::string l2 = comma == std::string::npos ? "" : desc.substr(comma + 3);
        drawTextCentered(c_.zh(), l1.c_str(), {540, top + 104}, 40, 2, kInk);
        if (!l2.empty()) drawTextCentered(c_.zh(), l2.c_str(), {540, top + 156}, 40, 2, kInk);
        drawStatCard({330, top + 196, 420, 170}, c_.str("fruits_left"), std::to_string(c_.model.board.total()),
                     {255, 140, 70, 255});
        // revives left this level (D40: shared by both causes); a deadlock may also be rescued by props
        std::string hint = c_.str(revivesLeft() > 0 ? "revives_left_hint" : "no_revive_hint");
        if (const auto k = hint.find("{n}"); k != std::string::npos) hint.replace(k, 3, std::to_string(revivesLeft()));
        if (!timeout) hint += "，" + c_.str("fail_props_hint");
        drawTextCentered(c_.zh(), hint.c_str(), {540, top + 404}, 36, 2, {150, 110, 70, 255});
    }
    drawButtons(buttons, open ? pressedButton : -1, kKeyResult);
    rlPopMatrix();
    uiAlpha() = 1.f;
}

// (D37 #10) win stars (D40: starsEarned, by the time left), popping in one after another with a
// sparkle once the panel is up; the stars not earned are grey sockets. Display only.
void HudView::drawStars(float cy, float t) {
    const int max = 3, earned = starsEarned();
    auto star = [](Vector2 c, float r, float rot, Color fill, Color edge) {
        Vector2 pts[10];
        for (int k = 0; k < 10; ++k) {
            const float a = rot + static_cast<float>(k) * kPi / 5.f - kPi / 2.f, rr = k % 2 ? r * 0.48f : r;
            pts[k] = {c.x + std::cos(a) * rr, c.y + std::sin(a) * rr};
        }
        for (int k = 0; k < 10; ++k) DrawTriangle(c, pts[(k + 1) % 10], pts[k], edge);
        Vector2 in[10];
        for (int k = 0; k < 10; ++k) in[k] = {c.x + (pts[k].x - c.x) * 0.8f, c.y + (pts[k].y - c.y) * 0.8f};
        for (int k = 0; k < 10; ++k) DrawTriangle(c, in[(k + 1) % 10], in[k], fill);
    };
    for (int i = 0; i < max; ++i) {
        const Vector2 c{540.f + 120.f * (static_cast<float>(i) - static_cast<float>(max - 1) / 2.f), cy + (i == 1 ? -14.f : 0.f)};
        const float r = i == 1 ? 50.f : 42.f;
        star(c, r, 0.f, ua({214, 200, 180, 255}), ua({176, 156, 128, 255}));  // socket
        if (i >= earned) continue;
        const float k = clamp01((t - 18.f - 14.f * static_cast<float>(i)) / 16.f);  // ticks after the panel pops in
        if (k <= 0.f) continue;
        const float s = easeOutBack(k);
        star(c, r * s, (1.f - k) * 1.2f, ua({255, 208, 60, 255}), ua({214, 120, 20, 255}));
        if (k < 1.f) DrawRing(c, r * (1.f + k), r * (1.f + k) + 6.f, 0, 360, 32, ua(withAlpha({255, 240, 160, 255}, 1.f - k)));
    }
}

void HudView::drawPanelFrame(float top, float bottom, const std::string& title) {
    skin_.panel({kPanelX, top, kPanelW, bottom - top});
    skin_.ribbon({540.f, top + 6.f}, 620.f);
    drawTextOutlined(c_.zh(), title.c_str(), {540, top - 2.f}, 60, 6, WHITE, {140, 16, 24, 255}, 4.f);
}

float HudView::pressOf(int key, bool pressed) const {
    if (pressed) return 1.f;
    if (key != releasedKey_) return 0.f;
    const float dt = static_cast<float>(uiTime_ - releasedAt_);
    return dt < 0.45f ? std::exp(-9.f * dt) * std::cos(16.f * dt) : 0.f;  // sinks back up, overshoots, settles
}

void HudView::noteRelease(int key) {
    releasedKey_ = key;
    releasedAt_ = uiTime_;
}

void HudView::drawButtons(const std::vector<PanelButton>& buttons, int pressedButton, int keyBase) {
    for (size_t i = 0; i < buttons.size(); ++i) {
        const PanelButton& b = buttons[i];
        const float press = pressOf(keyBase + static_cast<int>(i), pressedButton == static_cast<int>(i));
        if (b.style == kStyleClose) {
            skin_.close({b.rect.x + b.rect.width / 2, b.rect.y + b.rect.height / 2}, b.rect.width, press);
            continue;
        }
        const SkinButton kind = b.style == kStyleGreen ? SkinButton::Green : b.style == kStyleBlue ? SkinButton::Blue
                              : b.style == kStyleOrange ? SkinButton::Orange : SkinButton::Gray;
        const Rectangle f = skin_.button(b.rect, kind, press);
        const float size = b.label.size() > 18 ? 42.f : 48.f;
        const float cy = f.y + f.height / 2 - 4.f;  // the sprite's face is a little above its middle
        float cx = f.x + f.width / 2;
        if (!b.icon.empty()) {  // icon + label centred together
            const Texture2D& t = c_.res.texture(b.icon);
            const float iw = f.height * 0.72f, gap = 14.f, lw = measureVisible(c_.zh(), b.label.c_str(), size, 3).width;
            const float x0 = cx - (iw + gap + lw) / 2;
            drawSpriteScaled(t, {x0 + iw / 2, cy}, iw / static_cast<float>(std::max(t.width, t.height)));
            cx = x0 + iw + gap + lw / 2;
        }
        if (kind == SkinButton::Gray)
            drawTextCentered(c_.zh(), b.label.c_str(), {cx, cy}, size, 3, kInk);
        else
            drawTextOutlined(c_.zh(), b.label.c_str(), {cx, cy}, size, 3, WHITE, Skin::plinthColor(kind), 3.f, false);
        if (b.ad) {
            const Texture2D& ad = c_.res.texture("ui/icon_ad.png");
            drawSpriteScaled(ad, {f.x + f.width - 10, f.y + 6}, 54.f / static_cast<float>(std::max(ad.width, ad.height)));
        }
    }
}

// Pause menu: resume / retry / levels / save / load. Level select: one button per level (the
// current one green), then back. Prop info (D31): cancel + use / watch an ad.
float HudView::overlayTop(Overlay o) const {
    switch (o) {
        case Overlay::Pause: return 620.f;
        case Overlay::PropInfo: return 500.f;
        default: return 640.f;
    }
}

std::vector<PanelButton> HudView::overlayButtons(Overlay o) const {
    std::vector<PanelButton> b;
    const float top = overlayTop(o);
    float y = top;
    if (o == Overlay::Pause) {
        b.push_back(closeBtn(top, SceneRequest::Resume));
        y += 150.f;
        addRow(b, y, {btn(c_.str("resume"), SceneRequest::Resume, kStyleGreen)});
        addRow(b, y, {btn(c_.str("retry"), SceneRequest::Retry, kStyleGray), btn(c_.str("select_level"), SceneRequest::Levels, kStyleBlue)});
        addRow(b, y, {btn(c_.str("save_game"), SceneRequest::Save, kStyleGray), btn(c_.str("load_game"), SceneRequest::Load, kStyleGray)});
        addRow(b, y, {btn(c_.str("home_page"), SceneRequest::Home, kStyleGray)});
        // D44: music and sound effects switch separately (host preferences, see AudioView)
        const bool musicOn = !host_.flag("pref_mute_music"), sfxOn = !host_.flag("pref_mute_sfx");
        addRow(b, y, {btn(c_.str(musicOn ? "music_on" : "music_off"), SceneRequest::ToggleMusic, musicOn ? kStyleGreen : kStyleGray),
                      btn(c_.str(sfxOn ? "sfx_on" : "sfx_off"), SceneRequest::ToggleSfx, sfxOn ? kStyleGreen : kStyleGray)});
    } else if (o == Overlay::PropInfo) {
        const bool owned = host_.propCount(static_cast<PropType>(propInfo_)) > 0;
        b.push_back(closeBtn(top, SceneRequest::Resume));
        y += 600.f;
        addRow(b, y, {btn(c_.str("cancel"), SceneRequest::Resume, kStyleGray),
                      btn(c_.str(owned ? "prop_use" : "prop_get_ad"), owned ? SceneRequest::PropUse : SceneRequest::PropAd, kStyleGreen, {}, !owned)});
    } else if (o == Overlay::Levels) {
        b.push_back(closeBtn(top, SceneRequest::Back));
        y += 100.f;
        for (const LevelEntry& l : levels_) {
            const bool current = l.id == c_.world.level.id;
            const int n = std::atoi(l.id.c_str() + 1);
            std::string label = c_.str("level");
            if (const auto k = label.find("{n}"); k != std::string::npos) label.replace(k, 3, std::to_string(n));
            PanelButton p = btn(label + " · " + l.name, SceneRequest::GoLevel, current ? kStyleGreen : kStyleBlue);
            p.level = l.id;
            addRow(b, y, {p});
        }
        addRow(b, y, {btn(c_.str("home"), SceneRequest::Back, kStyleGray)});
    }
    return b;
}

void HudView::drawOverlay(Overlay o, float seconds, int pressedButton, float closeK) {
    if (o == Overlay::None) return;
    const bool closing = closeK > 0.f;
    const float mask = closing ? 1.f - closeK : clamp01(seconds / 0.2f);
    DrawRectangle(0, 0, 1080, 1920, withAlpha({30, 22, 14, 255}, 0.6f * mask));
    const float s = closing ? 1.f - 0.25f * easeOutCubic(closeK) : 0.6f + 0.4f * easeOutBack(clamp01(seconds / 0.25f));
    uiAlpha() = closing ? 1.f - closeK : 1.f;
    rlPushMatrix();
    rlTranslatef(540.f, 900.f, 0.f);
    rlScalef(s, s, 1.f);
    rlTranslatef(-540.f, -900.f, 0.f);
    const auto buttons = overlayButtons(o);
    const float top = overlayTop(o), bottom = panelBottom(buttons);
    if (o == Overlay::Pause) {
        drawPanelFrame(top, bottom, c_.str("pause"));
        drawTextCentered(c_.zh(), levelTitle().c_str(), {540, top + 100}, 40, 2, kInk);  // D40: the level name lives here
    } else if (o == Overlay::PropInfo) {
        const char* keys[3] = {"ufo", "claw", "shuffle"};
        const char* key = keys[propInfo_];
        drawPanelFrame(top, bottom, c_.strings["props"][key].get<std::string>());
        const Rectangle box{230, top + 90, 620, 300};
        DrawRectangleRounded(box, 0.12f, 12, ua({244, 230, 204, 255}));
        DrawRectangleRoundedLinesEx(box, 0.12f, 12, 3.f, ua({226, 200, 160, 255}));
        drawPropDemo(propInfo_, box, seconds);
        drawPropIcon(propInfo_, {box.x + 66, box.y + 66}, 1.f, 96.f);  // the prop button's icon, top left
        const auto& lines = c_.strings["prop_desc"][key];
        float y = top + 436;
        for (const auto& l : lines) {
            drawTextCentered(c_.zh(), l.get<std::string>().c_str(), {540, y}, 38, 2, kInk);
            y += 50;
        }
        std::string owned = c_.str("prop_owned");
        if (const auto k = owned.find("{n}"); k != std::string::npos)
            owned.replace(k, 3, std::to_string(host_.propCount(static_cast<PropType>(propInfo_))));
        drawTextCentered(c_.zh(), owned.c_str(), {540, y + 6}, 32, 2, {150, 110, 70, 255});
    } else {
        drawPanelFrame(top, bottom, c_.str("select_level"));
    }
    drawButtons(buttons, closing ? -1 : pressedButton, kKeyOverlay);
    rlPopMatrix();
    uiAlpha() = 1.f;
}

} // namespace farm::view
