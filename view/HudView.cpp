#include "view/HudView.h"

#include "view/DrawUtil.h"
#include "view/TextUtil.h"

namespace farm::view {
namespace {
constexpr Color kInk{110, 72, 40, 255};
constexpr double kResultDelayTicks = 45;  // let the last fruit land / cars start leaving first
} // namespace

void HudView::drawTopBar() {
    std::string title = c_.str("level");
    if (auto p = title.find("{n}"); p != std::string::npos) title.replace(p, 3, std::to_string(levelNumber_));
    title += " · " + c_.world.level.name;
    const float y = c_.layout().topBarY, h = c_.layout().topBarH;
    roundedPanel({340, y, 400, h}, 30, {255, 248, 232, 235}, {220, 200, 164, 200});
    drawTextCentered(c_.zh(), title.c_str(), {540, y + h / 2}, 38, 2, kInk);
    // pause button (wired in Phase 3)
    roundedPanel({30, y, h, h}, 30, {255, 248, 232, 235}, {220, 200, 164, 200});
    DrawRectangleRounded({30 + h * 0.31f, y + h * 0.25f, 8, h * 0.5f}, 0.5f, 4, kInk);
    DrawRectangleRounded({30 + h * 0.56f, y + h * 0.25f, 8, h * 0.5f}, 0.5f, 4, kInk);
}

void HudView::drawProps() {
    const char* names[3] = {"ufo", "claw", "shuffle"};
    const LayoutConfig& L = c_.layout();
    for (int i = 0; i < 3; ++i) {
        const float cx = 540.f + L.propsPitch * static_cast<float>(i - 1);
        const Rectangle r{cx - L.propSize.x / 2, L.propsCenterY - L.propSize.y / 2, L.propSize.x, L.propSize.y};
        roundedPanel(r, 26, {252, 240, 222, 255}, {214, 190, 156, 255});
        drawPropIcon(i, {cx - 10, L.propsCenterY - 12});
        const std::string label = c_.strings["props"][names[i]].get<std::string>();
        drawTextCentered(c_.zh(), label.c_str(), {cx - 10, r.y + r.height - 22}, 30, 1, kInk);
        DrawCircleV({r.x + r.width - 18, r.y + 18}, 22, {230, 76, 60, 255});
        const std::string n = std::to_string(host_.propCount(static_cast<PropType>(i)));
        drawTextCentered(c_.hudDigits(), n.c_str(), {r.x + r.width - 18, r.y + 18}, 34, 0, WHITE);
    }
}

// Placeholder vector icons (no prop art in the provided assets; see docs/AI_USAGE.md).
void HudView::drawPropIcon(int which, Vector2 c) {
    if (which == 0) {
        DrawEllipse(static_cast<int>(c.x), static_cast<int>(c.y + 8), 44, 14, {150, 160, 180, 255});
        DrawCircleSector({c.x, c.y + 4}, 22, 180, 360, 24, {120, 200, 240, 255});
        DrawEllipse(static_cast<int>(c.x), static_cast<int>(c.y + 6), 44, 9, {196, 204, 220, 255});
        for (int k = -1; k <= 1; ++k) DrawCircleV({c.x + static_cast<float>(k) * 22, c.y + 8}, 4, {250, 210, 70, 255});
    } else if (which == 1) {
        DrawRectangleRounded({c.x - 5, c.y - 34, 10, 26}, 0.5f, 4, {150, 150, 160, 255});
        DrawCircleV({c.x, c.y - 6}, 13, {230, 90, 70, 255});
        DrawRing({c.x - 14, c.y + 14}, 8, 14, 90, 270, 16, {170, 170, 180, 255});
        DrawRing({c.x + 14, c.y + 14}, 8, 14, -90, 90, 16, {170, 170, 180, 255});
    } else {
        DrawRing(c, 20, 28, 20, 160, 24, {70, 150, 230, 255});
        DrawRing(c, 20, 28, 200, 340, 24, {240, 120, 60, 255});
        DrawTriangle({c.x + 30, c.y - 14}, {c.x + 16, c.y - 4}, {c.x + 34, c.y + 2}, {70, 150, 230, 255});
        DrawTriangle({c.x - 30, c.y + 14}, {c.x - 16, c.y + 4}, {c.x - 34, c.y - 2}, {240, 120, 60, 255});
    }
}

bool HudView::resultVisible() const {
    return c_.model.outcome != Outcome::Playing && c_.outcomeTick >= 0 && c_.renderTick - c_.outcomeTick >= kResultDelayTicks;
}

std::vector<PanelButton> HudView::resultButtons() const {
    if (!resultVisible()) return {};
    const bool win = c_.model.outcome == Outcome::Win;
    std::vector<PanelButton> b;
    const float y = 1010, w = 300, h = 104;
    if (win && hasNext_) {
        b.push_back({{540 - w - 20, y, w, h}, c_.str("retry"), SceneRequest::Retry, false});
        b.push_back({{560, y, w, h}, c_.str("next"), SceneRequest::NextLevel, true});
    } else {
        b.push_back({{540 - w / 2, y, w, h}, c_.str("retry"), SceneRequest::Retry, true});
    }
    return b;
}

void HudView::drawResult() {
    if (!resultVisible()) return;
    const bool win = c_.model.outcome == Outcome::Win;
    const float fade = static_cast<float>((c_.renderTick - c_.outcomeTick - kResultDelayTicks) / 12.0);
    DrawRectangle(0, 0, 1080, 1920, withAlpha({30, 22, 14, 255}, 0.55f * (fade < 1.f ? fade : 1.f)));
    const Rectangle panel{120, 640, 840, 540};
    roundedPanel(panel, 48, {255, 248, 232, 255}, {196, 168, 128, 255});
    const Rectangle ribbon{220, 600, 640, 120};
    roundedPanel(ribbon, 40, win ? Color{96, 186, 72, 255} : Color{226, 104, 72, 255},
                 win ? Color{60, 130, 44, 255} : Color{160, 66, 44, 255});
    const std::string title = c_.str(win ? "win_title" : "fail_title");
    drawTextCentered(c_.zh(), title.c_str(), {540, 660}, 60, 4, WHITE);
    const std::string desc = c_.str(win ? "win_desc" : "fail_desc");
    drawTextCentered(c_.zh(), desc.c_str(), {540, 820}, win ? 44 : 34, 2, kInk);
    if (win) {
        const std::string n = std::to_string(c_.world.level.ringCount * c_.world.rings.perRing());
        drawTextCentered(c_.hudDigits(), n.c_str(), {540, 920}, 72, 2, {226, 140, 40, 255});
    }
    for (const PanelButton& btn : resultButtons()) {
        roundedPanel(btn.rect, 36, btn.primary ? Color{96, 186, 72, 255} : Color{240, 226, 200, 255},
                     btn.primary ? Color{60, 130, 44, 255} : Color{200, 176, 140, 255});
        drawTextCentered(c_.zh(), btn.label.c_str(), {btn.rect.x + btn.rect.width / 2, btn.rect.y + btn.rect.height / 2}, 46,
                         3, btn.primary ? WHITE : kInk);
    }
}

} // namespace farm::view
