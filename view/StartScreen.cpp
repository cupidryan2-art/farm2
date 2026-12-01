#include "view/StartScreen.h"

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "view/DrawUtil.h"
#include "view/Interp.h"
#include "view/TextUtil.h"

namespace farm::view {
namespace {
constexpr Color kInk{110, 72, 40, 255};
constexpr float kPi = 3.14159265f;
const char* kFruits[] = {"watermelon", "lemon", "orange", "strawberry", "plum", "blueberry", "dragonfruit"};
const char* kCars[] = {"green", "yellow", "red", "blue", "purple", "orange"};
} // namespace

StartScreen::StartScreen(ResourceManager& res, nlohmann::json strings, std::vector<LevelEntry> levels)
    : res_(res), strings_(std::move(strings)), levels_(std::move(levels)), skin_(res) {}

const Font& StartScreen::zh() const { return res_.uiFont(); }
std::string StartScreen::str(const char* key) const {
    return strings_.contains(key) && strings_[key].is_string() ? strings_[key].get<std::string>() : std::string(key);
}

std::vector<PanelButton> StartScreen::buttons() const {
    std::vector<PanelButton> b;
    if (!levelsPage_) {
        b.push_back({{200, 1300, 680, 124}, str("start_game"), SceneRequest::GoLevel, kStyleGreen, levels_.empty() ? "L1" : levels_.front().id, {}, false});
        b.push_back({{200, 1452, 680, 112}, str("select_level"), SceneRequest::Levels, kStyleBlue, {}, {}, false});
        return b;
    }
    // the panel (ribbon included) stays between the subtitle (y 860) and the road (y 1650)
    float y = 1100;
    for (const LevelEntry& l : levels_) {
        std::string label = str("level");
        if (const auto k = label.find("{n}"); k != std::string::npos) label.replace(k, 3, l.id.substr(1));
        b.push_back({{200, y, 680, 104}, label + " · " + l.name, SceneRequest::GoLevel, kStyleBlue, l.id, {}, false});
        y += 124;
    }
    b.push_back({{200, y + 8, 680, 96}, str("home"), SceneRequest::Back, kStyleGray, {}, {}, false});
    return b;
}

std::string StartScreen::onButton(const PanelButton& b) {
    ui_.publish(UiEvent::Button);
    switch (b.action) {
        case SceneRequest::GoLevel: return b.level;
        case SceneRequest::Levels: levelsPage_ = true; return {};
        case SceneRequest::Back: levelsPage_ = false; return {};
        default: return {};
    }
}

std::string StartScreen::pointer(Vec2f p, bool down, double now) {
    now_ = now;
    const bool pressed = down && !wasDown_, released = !down && wasDown_;
    wasDown_ = down;
    const auto b = buttons();
    if (pressed) {
        pressed_ = -1;
        for (size_t i = 0; i < b.size(); ++i)
            if (CheckCollisionPointRec(rv(p), b[i].rect)) pressed_ = static_cast<int>(i);
    } else if (released) {
        const int i = std::exchange(pressed_, -1);
        if (i >= 0) { releasedIdx_ = i; releasedAt_ = now; }
        if (i >= 0 && i < static_cast<int>(b.size()) && CheckCollisionPointRec(rv(p), b[static_cast<size_t>(i)].rect))
            return onButton(b[static_cast<size_t>(i)]);
    }
    return {};
}

std::string StartScreen::tap(Vec2f p) {
    for (const PanelButton& b : buttons())
        if (CheckCollisionPointRec(rv(p), b.rect)) return onButton(b);
    return {};
}

void StartScreen::draw(double seconds) {
    now_ = std::max(now_, seconds);
    const float t = static_cast<float>(seconds);
    // background: warm ground with a soft light behind the title
    DrawRectangleGradientV(0, 0, 1080, 1920, {255, 240, 208, 255}, {236, 214, 170, 255});
    DrawCircleGradient(540, 620, 620, {255, 250, 232, 200}, {255, 250, 232, 0});
    // an arc of fruits, gently bobbing (the ring of the game); its ends stay above the title
    // (209..331 degrees around a centre at y 700: the last fruits sit at y ~530, the title at 605..795)
    for (int i = 0; i < 13; ++i) {
        const float a = kPi * (1.16f + 0.68f * static_cast<float>(i) / 12.f);
        const float r = 430.f;
        const Vector2 c{540.f + std::cos(a) * r, 700.f + std::sin(a) * r * 0.82f + std::sin(t * 2.f + static_cast<float>(i)) * 8.f};
        const Texture2D& tex = res_.texture(std::string("fruits/fruit_") + kFruits[i % 7] + ".png");
        const float size = 112.f + 10.f * std::sin(static_cast<float>(i) * 1.7f);
        DrawEllipse(static_cast<int>(c.x + 4), static_cast<int>(c.y + size * 0.42f), size * 0.36f, size * 0.1f, {90, 60, 30, 40});
        drawSpriteScaled(tex, c, size / static_cast<float>(std::max(tex.width, tex.height)), 10.f * std::sin(t * 1.3f + static_cast<float>(i)));
    }
    // title
    const float pop = 1.f + 0.03f * std::sin(t * 2.2f);
    drawTextOutlined(zh(), str("title").c_str(), {540, 700}, 190.f * pop, 10, {255, 214, 70, 255}, {150, 70, 20, 255}, 9.f);
    drawTextCentered(zh(), str("start_subtitle").c_str(), {540, 860}, 48, 6, kInk);
    // a road with cars driving by (the game's look)
    const float roadY = 1720.f;
    DrawRectangle(0, static_cast<int>(roadY - 70), 1080, 140, {120, 132, 156, 255});
    DrawRectangle(0, static_cast<int>(roadY - 74), 1080, 6, {245, 245, 250, 255});
    DrawRectangle(0, static_cast<int>(roadY + 68), 1080, 6, {245, 245, 250, 255});
    for (float x = std::fmod(t * 90.f, 120.f) - 120.f; x < 1080.f; x += 120.f) DrawRectangle(static_cast<int>(x), static_cast<int>(roadY - 3), 60, 6, {230, 234, 244, 200});
    for (int i = 0; i < 3; ++i) {
        const float x = std::fmod(t * 170.f + 430.f * static_cast<float>(i), 1500.f) - 200.f;
        const Texture2D& car = res_.texture(std::string("cars/car_m_right_") + kCars[(i * 2 + static_cast<int>(t / 8.8f)) % 6] + ".png");
        const float s = 120.f / static_cast<float>(car.height);
        drawSpriteScaled(car, {x, roadY + std::sin(t * 9.f + static_cast<float>(i)) * 1.5f}, s);
    }
    // buttons
    if (levelsPage_) {
        const auto b = buttons();
        const float top = b.front().rect.y - 130.f, bottom = b.back().rect.y + b.back().rect.height + 52.f;
        skin_.panel({150, top, 780, bottom - top});
        skin_.ribbon({540, top + 6}, 620);
        drawTextOutlined(zh(), str("select_level").c_str(), {540, top - 2}, 60, 6, WHITE, {140, 16, 24, 255}, 4.f);
    }
    const auto b = buttons();
    for (size_t i = 0; i < b.size(); ++i) {
        float press = pressed_ == static_cast<int>(i) ? 1.f : 0.f;
        if (pressed_ < 0 && releasedIdx_ == static_cast<int>(i)) {
            const float dt = static_cast<float>(now_ - releasedAt_);
            if (dt < 0.45f) press = std::exp(-9.f * dt) * std::cos(16.f * dt);
        }
        const SkinButton kind = b[i].style == kStyleGreen ? SkinButton::Green : b[i].style == kStyleBlue ? SkinButton::Blue : SkinButton::Gray;
        const Rectangle f = skin_.button(b[i].rect, kind, press);
        const Vector2 c{f.x + f.width / 2, f.y + f.height / 2 - 4};
        const float size = b[i].rect.height > 120.f ? 58.f : 48.f;
        if (kind == SkinButton::Gray) drawTextCentered(zh(), b[i].label.c_str(), c, size, 4, kInk);
        else drawTextOutlined(zh(), b[i].label.c_str(), c, size, 4, WHITE, Skin::plinthColor(kind), 3.f, false);
    }
}

// ---------------------------------------------------------------------------------------------

void LevelTransition::start(double now, std::string title) {
    start_ = now;
    swapped_ = false;
    title_ = std::move(title);
}

bool LevelTransition::takeSwap(double now) {
    if (!active() || swapped_ || now - start_ < kClose) return false;
    swapped_ = true;
    return true;
}

void LevelTransition::draw(ResourceManager& res, double now) {
    if (!active()) return;
    const double t = now - start_;
    if (t >= kClose + kHold + kOpen) { start_ = -1.0; return; }
    // the iris: a dark ring whose hole shrinks to nothing, holds, then grows again
    const float full = 1200.f;
    float hole;
    if (t < kClose) hole = full * (1.f - easeOutCubic(static_cast<float>(t / kClose)));
    else if (t < kClose + kHold) hole = 0.f;
    else hole = full * easeOutCubic(static_cast<float>((t - kClose - kHold) / kOpen));
    const Color dark{48, 32, 22, 255};
    if (hole <= 1.f) DrawRectangle(0, 0, 1080, 1920, dark);
    else DrawRing({540, 900}, hole, 2400.f, 0.f, 360.f, 96, dark);
    // the title card while covered
    const float a = t < kClose ? clamp01(static_cast<float>((t - kClose * 0.6) / (kClose * 0.4)))
                  : t < kClose + kHold ? 1.f
                  : 1.f - clamp01(static_cast<float>((t - kClose - kHold) / (kOpen * 0.5)));
    if (a <= 0.f || title_.empty()) return;
    const Font& zh = res.uiFont();
    uiAlpha() = a;
    const Skin skin(res);
    skin.ribbon({540, 900}, 720);
    drawTextOutlined(zh, title_.c_str(), {540, 892}, 64, 6, WHITE, {140, 16, 24, 255}, 4.f);
    uiAlpha() = 1.f;
}

} // namespace farm::view
