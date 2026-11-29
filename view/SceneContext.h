#pragma once
// Read-only state shared by the scene views of one game.
#include <string>

#include <nlohmann/json.hpp>

#include "core/game/RuleEngine.h"
#include "view/ResourceManager.h"

namespace farm::view {

// Animation parameters of the view (assets/anim_config.json "view"). Logic timing lives in
// "logic" and is read by core; nothing here changes the rules.
struct ViewTiming {
    float fruitFlightSeconds = 0.3f;
    float toastSeconds = 1.4f;
    float snapDistance = 160.f;  // a pose jumping farther in one tick is not interpolated
};

struct SceneContext {
    ResourceManager& res;
    const World& world;
    const GameModel& model;
    const RuleEngine& rules;
    nlohmann::json strings;  // i18n/strings_zh.json
    ViewTiming timing;
    // Time being rendered, in ticks: the frame shows the state between the last two ticks,
    // so renderTick = (model.tick - 1) + alpha. Every animation is driven by it (pauses and
    // deterministic recording come for free).
    double renderTick = 0.0;
    float alpha = 1.f;
    double outcomeTick = -1.0;  // tick at which the outcome was decided (-1: still playing)

    std::string str(const char* key) const {
        return strings.contains(key) && strings[key].is_string() ? strings[key].get<std::string>() : std::string(key);
    }
    const Font& zh() const { return res.ttfFont("fonts/ui_zh.otf", "fonts/ui_zh_charset.txt", 64); }
    const Font& digits() const { return res.bmFont("fonts/fnt_bian.fnt"); }
    const Font& hudDigits() const { return res.bmFont("fonts/btn_prop_num.fnt"); }
    // Stylized Latin fonts from the asset pack (no CJK glyphs): titles / buttons / numbers.
    const Font& poetsen() const { return res.ttfFont("fonts/poetsen_one.ttf", "fonts/latin_charset.txt", 96); }
    const Font& passion() const { return res.ttfFont("fonts/passion_one.ttf", "fonts/latin_charset.txt", 96); }
    const LayoutConfig& layout() const { return world.layout; }
};

} // namespace farm::view
