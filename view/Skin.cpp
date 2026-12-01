#include "view/Skin.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <string>

#include <nlohmann/json.hpp>

#include "view/DrawUtil.h"

namespace farm::view {

Skin::Skin(ResourceManager& res) : res_(res) {
    std::ifstream in(res.path("ui/skin/skin.json"));
    const auto j = nlohmann::json::parse(in, nullptr, false);
    if (j.is_object())
        for (auto it = j.begin(); it != j.end(); ++it)
            insets_[it.key()] = {it->value("left", 0), it->value("top", 0), it->value("right", 0), it->value("bottom", 0)};
}

void Skin::npatch(const std::string& name, Rectangle r, Color tint) const {
    const Texture2D& t = res_.texture("ui/skin/" + name + ".png");
    const auto it = insets_.find(name);
    const Insets in = it == insets_.end() ? Insets{} : it->second;
    NPatchInfo info{{0, 0, static_cast<float>(t.width), static_cast<float>(t.height)}, in.l, in.t, in.r, in.b,
                    in.t == 0 && in.b == 0 ? NPATCH_THREE_PATCH_HORIZONTAL : NPATCH_NINE_PATCH};
    DrawTextureNPatch(t, info, r, {0, 0}, 0.f, ua(tint));
}

void Skin::panel(Rectangle r) const {
    DrawRectangleRounded({r.x + 6, r.y + 18, r.width - 12, r.height - 6}, 0.12f, 16, ua({40, 24, 10, 70}));  // shadow
    npatch("ui_panel", r, WHITE);
}

void Skin::tile(Rectangle r, Color tint) const { npatch("ui_panel_s", r, tint); }
void Skin::pill(Rectangle r, Color tint) const { npatch("ui_panel_xs", r, tint); }

void Skin::ribbon(Vector2 c, float width) const {
    const float h = 130.f;
    npatch("ui_ribbon", {c.x - width / 2, c.y - h / 2, width, h}, WHITE);
}

Color Skin::plinthColor(SkinButton b) {
    switch (b) {
        case SkinButton::Green: return {46, 112, 24, 255};
        case SkinButton::Blue: return {22, 78, 160, 255};
        case SkinButton::Orange: return {176, 74, 14, 255};
        case SkinButton::Gray: return {104, 110, 128, 255};
    }
    return {80, 80, 80, 255};
}

Rectangle Skin::button(Rectangle r, SkinButton b, float press) const {
    static const char* names[4] = {"ui_btn_green", "ui_btn_blue", "ui_btn_orange", "ui_btn_gray"};
    const float depth = std::round(r.height * 0.12f), sink = depth * std::clamp(press, -0.6f, 1.f);
    const float round = 1.f;  // pill
    // soft shadow (two layers), then the plinth the button sinks onto
    DrawRectangleRounded({r.x + 6, r.y + depth + 10, r.width - 12, r.height - 4}, round, 16, ua({40, 24, 10, 34}));
    DrawRectangleRounded({r.x + 3, r.y + depth + 5, r.width - 6, r.height - 4}, round, 16, ua({40, 24, 10, 40}));
    DrawRectangleRounded({r.x + 2, r.y + depth, r.width - 4, r.height - 2}, round, 16, ua(plinthColor(b)));
    const Rectangle face{r.x, r.y + sink, r.width, r.height};
    npatch(names[static_cast<int>(b)], face, WHITE);
    return face;
}

void Skin::close(Vector2 c, float size, float press) const {
    const Texture2D& t = res_.texture("ui/skin/ui_close.png");
    DrawCircleV({c.x + 2, c.y + size * 0.1f}, size * 0.48f, ua({40, 24, 10, 60}));
    drawSpriteScaled(t, {c.x, c.y + size * 0.06f * std::clamp(press, 0.f, 1.f)}, size / static_cast<float>(t.height));
}

void Skin::badge(Vector2 c, float size) const {
    const Texture2D& t = res_.texture("ui/skin/ui_badge.png");
    drawSpriteScaled(t, c, size / static_cast<float>(t.height));
}

} // namespace farm::view
