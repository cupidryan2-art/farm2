#pragma once
// Read-only state shared by the scene views of one game.
#include <functional>
#include <string>

#include <nlohmann/json.hpp>

#include "core/game/RuleEngine.h"
#include "view/ResourceManager.h"

namespace farm::view {

// Animation parameters of the view (assets/anim_config.json "view"). Logic timing lives in
// "logic" and is read by core; nothing here changes the rules.
struct ViewTiming {
    float fruitFlightSeconds = 0.3f, fruitFlightArc = 110.f, fruitLandScale = 0.45f;
    float bumpSeconds = 0.28f, bumpDistance = 26.f;
    float pressSeconds = 0.14f, pressScale = 0.92f;
    float toastSeconds = 1.4f;
    float snapDistance = 160.f;  // a pose jumping farther in one tick is not interpolated
    std::string refillEasing = "outCubic";
    float outerRingBrightness = 0.75f;  // D16: non-inner fruits are drawn darker
    float roofFruitSize = 30.f, roofFruitSpacing = 24.f;
    float roofOffsetY[8] = {-14, -9, -2, -9, -14, -9, -2, -9};  // per sprite direction (kDir8Keys)
    float clawSeconds = 0.8f, flipSeconds = 0.43f;
    float panelDelaySeconds = 0.75f, panelPopSeconds = 0.37f, maskFadeSeconds = 0.23f;
    int confettiCount = 140;
    float heartShatterSeconds = 0.7f, heartPopSeconds = 0.9f, shakeSeconds = 0.35f, shakePixels = 12.f;
    double ticks(float seconds) const { return static_cast<double>(seconds) * kTicksPerSecond; }
    void load(const nlohmann::json& v) {
        fruitFlightSeconds = v.value("fruitFlightSeconds", fruitFlightSeconds);
        fruitFlightArc = v.value("fruitFlightArc", fruitFlightArc);
        fruitLandScale = v.value("fruitLandScale", fruitLandScale);
        bumpSeconds = v.value("bumpSeconds", bumpSeconds);
        bumpDistance = v.value("bumpDistance", bumpDistance);
        pressSeconds = v.value("pressSeconds", pressSeconds);
        pressScale = v.value("pressScale", pressScale);
        toastSeconds = v.value("toastSeconds", toastSeconds);
        snapDistance = v.value("snapDistance", snapDistance);
        refillEasing = v.value("refillEasing", refillEasing);
        outerRingBrightness = v.value("outerRingBrightness", outerRingBrightness);
        roofFruitSize = v.value("roofFruitSize", roofFruitSize);
        roofFruitSpacing = v.value("roofFruitSpacing", roofFruitSpacing);
        if (v.contains("roofOffsetY"))
            for (size_t i = 0; i < 8 && i < v["roofOffsetY"].size(); ++i) roofOffsetY[i] = v["roofOffsetY"][i].get<float>();
        clawSeconds = v.value("clawSeconds", clawSeconds);
        flipSeconds = v.value("flipSeconds", flipSeconds);
        panelDelaySeconds = v.value("panelDelaySeconds", panelDelaySeconds);
        panelPopSeconds = v.value("panelPopSeconds", panelPopSeconds);
        maskFadeSeconds = v.value("maskFadeSeconds", maskFadeSeconds);
        confettiCount = v.value("confettiCount", confettiCount);
        heartShatterSeconds = v.value("heartShatterSeconds", heartShatterSeconds);
        heartPopSeconds = v.value("heartPopSeconds", heartPopSeconds);
        shakeSeconds = v.value("shakeSeconds", shakeSeconds);
        shakePixels = v.value("shakePixels", shakePixels);
    }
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
    // fruits still flying into a car (its badge and roof show only the landed ones)
    std::function<int(VehicleId)> fruitsInFlight;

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
