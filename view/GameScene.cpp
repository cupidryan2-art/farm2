#include "view/GameScene.h"

#include <raylib.h>
#include <rlgl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <deque>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "view/BoardView.h"
#include "view/DrawUtil.h"
#include "view/FxView.h"
#include "view/VehicleView.h"

namespace farm::view {

struct GameScene::Impl {
    ResourceManager& res;
    IGameHost& host;
    World world;
    GameModel model;
    std::unique_ptr<GameController> ctl;
    std::optional<SceneContext> ctx;
    std::unique_ptr<BoardView> board;
    std::unique_ptr<VehicleView> vehicles;
    std::unique_ptr<FxView> fx;
    std::unique_ptr<HudView> hud;
    double accumulator = 0.0;
    int speed = 1;              // D42: logic ticks per 1/60 s of wall time in update()
    bool pressedSpeed = false;
    int fpsLabel = -1;  // step 5: the F1 panel shows this instead of the measured fps (video renders)
    UiBus ui;  // D44: buttons announce themselves here (sound); the rules never see it
    std::function<void()> beforeTick;
    SceneRequest request = SceneRequest::None;
    int select = -1;        // prop waiting for its target (PropType index), -1 none
    int pressedPanel = -1, pressedProp = -1, pressedOverlay = -1;
    double pressedPropAt = 0.0;  // uiClock when the prop button went down (long press: explanation)
    bool longPressed = false;
    bool pressedPause = false;
    bool wasDown = false;
    Overlay overlay = Overlay::None;
    Overlay closingOverlay = Overlay::None;  // shrinking and fading out (D33)
    double closingAt = -1e9;
    double uiClock = 0.0, overlayOpened = 0.0;  // wall seconds (menus animate while the game is frozen)
    std::string requestedLevel;
    std::deque<GameEvent> recent;  // F1: the latest contact / traffic events
    // L1 tutorial: 0 = point at a useful car until the first dispatch, 1 = "cars collect the same
    // color" until the first fruit is collected + 2 s, 2 = "a car whose way is blocked cannot
    // leave" for 3 s (D46; L1 has no clock), 3 = done
    int tutorial = 3;
    double tutorialUntil = -1.0;
    bool held = false;  // D40: the app's ad dialog is open, the logic clock (and the countdown) waits
    VehicleId tutorialCar() const {  // a lot car that can leave now and collects on the inner ring
        if (!model.slots.hasFree()) return kInvalidId;
        for (const auto& pc : model.lot.cars())
            if (model.lot.canExit(pc.id) && model.board.innerHasColor(model.vehicles[static_cast<size_t>(pc.id)].color)) return pc.id;
        return kInvalidId;
    }

    void openOverlay(Overlay o) {
        if (overlay != Overlay::None && o != overlay) {
            closingOverlay = overlay;
            closingAt = uiClock;
        }
        overlay = o;
        overlayOpened = uiClock;
        pressedOverlay = -1;
        if (o != Overlay::None) select = -1;
    }
    bool canPause() const { return hud->resultButtons().empty(); }

    bool propTarget(int prop, VehicleId v) const { return ctl->prop(static_cast<PropType>(prop)).canUse(ctl->rules(), v); }
    bool anyTarget(int prop) const {
        const IPropHandler& h = ctl->prop(static_cast<PropType>(prop));
        if (!h.needsTarget()) return h.canUse(ctl->rules(), kInvalidId);
        for (const auto& v : model.vehicles)
            if (h.canUse(ctl->rules(), v.id)) return true;
        return false;
    }
    bool propsLive() const {
        return model.outcome == Outcome::Playing || (model.outcome == Outcome::Fail && model.propsAllowed() && hud->hidden());
    }
    std::array<PropUi, 3> propStates() const {
        std::array<PropUi, 3> st{};
        for (int i = 0; i < 3; ++i) {
            const bool ok = propsLive() && anyTarget(i);  // none owned: still tappable (ad, D31)
            st[static_cast<size_t>(i)] = select == i ? PropUi::Active : ok ? PropUi::Normal : PropUi::Disabled;
        }
        return st;
    }
    void toast(const char* key) { fx->toast(ctx->str(key), ctx->renderTick); }

    // A prop button was tapped (D31): a prop that cannot be used now says why; with none owned,
    // or the first time one is owned, the explanation panel opens (watch an ad / use); after
    // that a tap goes straight to using it (target selection, or the shuffle at once).
    static std::string seenKey(int i) { return std::string("prop_info_seen_") + nameOf(static_cast<PropType>(i)); }
    void onPropTap(int i) {
        if (select == i) { select = -1; return; }
        const PropType t = static_cast<PropType>(i);
        if (!propsLive()) return;
        if (!anyTarget(i)) {
            if (t == PropType::Ufo) return toast(model.slots.hasFree() ? "prop_no_target_ufo" : "slots_full");
            if (t == PropType::Claw) return toast(model.stash != kInvalidId ? "prop_stash_full" : "prop_no_target_claw");
            return toast("prop_shuffle_none");
        }
        if (host.propCount(t) <= 0 || !host.flag(seenKey(i))) return openPropInfo(i);
        usePropNow(i);
    }
    void openPropInfo(int i) {
        if (host.propCount(static_cast<PropType>(i)) > 0) host.setFlag(seenKey(i));  // explained once it is owned
        select = -1;
        hud->setPropInfo(i);
        openOverlay(Overlay::PropInfo);
    }
    void usePropNow(int i) {
        const PropType t = static_cast<PropType>(i);
        if (!propsLive() || !anyTarget(i) || host.propCount(t) <= 0) return;
        if (!ctl->prop(t).needsTarget()) {
            ctl->useProp(t);  // counted by the rules when applied (GameStats)
            select = -1;
            return;
        }
        select = i;
    }

    void onRequest(SceneRequest r) {
        switch (r) {
            case SceneRequest::Revive: ctl->requestRevive(); break;
            case SceneRequest::UseProps:
                hud->beginResultClose();
                hud->setHidden(true);
                break;
            case SceneRequest::Resume: openOverlay(Overlay::None); break;
            case SceneRequest::ToggleMusic:  // D44: host preferences, read by the audio view every frame
            case SceneRequest::ToggleSfx: {
                const char* key = r == SceneRequest::ToggleMusic ? "pref_mute_music" : "pref_mute_sfx";
                if (host.flag(key)) host.clearFlag(key);
                else host.setFlag(key);
                break;
            }
            case SceneRequest::Levels: openOverlay(Overlay::Levels); break;
            case SceneRequest::Back: openOverlay(Overlay::Pause); break;
            case SceneRequest::PropUse: {
                const int i = hud->propInfo();
                openOverlay(Overlay::None);
                usePropNow(i);
                break;
            }
            case SceneRequest::PropAd: {  // the host's ad; once watched, straight into using it
                const int i = hud->propInfo();
                openOverlay(Overlay::None);
                ctl->requestPropAd(static_cast<PropType>(i), [this, i](bool granted) {
                    if (!granted) return;
                    host.setFlag(seenKey(i));
                    usePropNow(i);
                });
                break;
            }
            default: request = r; break;
        }
    }
    void onButton(const PanelButton& b) {
        ui.publish(UiEvent::Button);
        if (b.action == SceneRequest::GoLevel) requestedLevel = b.level;
        onRequest(b.action);
    }
    std::string nextLevel;

    Impl(ResourceManager& r, IGameHost& h) : res(r), host(h) {}

    void setSpeed(int s) {
        speed = s == 2 ? 2 : 1;
        if (speed == 2) host.setFlag(kSpeedPref);
        else host.clearFlag(kSpeedPref);
    }
    static constexpr const char* kSpeedPref = "pref_speed_x2";
    bool speedLive() const { return hud->resultButtons().empty(); }

    void tick() {
        if (beforeTick) beforeTick();
        vehicles->capturePrevious();
        ctl->stepOnce();  // rules first; the bus notifies the views afterwards
        for (const RefillPlan& p : ctl->rules().drainRefills()) board->onRefill(p);
        if (model.outcome != Outcome::Playing && ctx->outcomeTick < 0) ctx->outcomeTick = static_cast<double>(model.tick);
        if (model.outcome == Outcome::Playing && ctx->outcomeTick >= 0) {  // revived / rescued by a prop
            if (!hud->hidden()) hud->beginResultClose();
            ctx->outcomeTick = -1.0;
            hud->setHidden(false);
        }
    }

    void drawRoute(const Route& r, Color col) {
        const auto& p = r.path.points();
        for (size_t i = 1; i < p.size(); ++i) DrawLineEx(rv(p[i - 1]), rv(p[i]), 3.f, col);
    }

    // F1 only: centerline, contact points, junctions, stall routes, live routes of moving cars.
    void drawDebug(int panel) {
        const RouteNetwork& net = world.net;
        // D15 conflict zones: outline, filled while held (holder id in the corner)
        const auto& zones = net.conflictZones();
        for (size_t z = 0; z < zones.size(); ++z) {
            const ConflictZone& c = zones[z];
            const Rectangle r{c.x0, c.y0, c.x1 - c.x0, c.y1 - c.y0};
            const VehicleId h = z < model.zoneHolder.size() ? model.zoneHolder[z] : kInvalidId;
            if (h != kInvalidId) DrawRectangleRec(r, {255, 140, 0, 50});
            DrawRectangleLinesEx(r, 2.f, {255, 140, 0, 160});
            char id[48];  // "Z" + a size_t + ":#" + an int: room for the widest values (GCC -Wformat-truncation)
            std::snprintf(id, sizeof id, "Z%zu%s%d", z, h != kInvalidId ? ":#" : "", h != kInvalidId ? h : 0);
            DrawText(h != kInvalidId ? id : TextFormat("Z%zu", z), static_cast<int>(std::max(4.f, c.x0 + 4)), static_cast<int>(c.y0 + 4), 20,
                     {160, 80, 0, 230});
        }
        const auto& pts = net.track().points();
        for (size_t i = 1; i < pts.size(); ++i) DrawLineEx(rv(pts[i - 1]), rv(pts[i]), 3.f, RED);
        for (int j = 0; j < world.rings.perRing(); ++j) DrawCircleV(rv(net.track().positionAt(world.rings.contactS(j))), 6, YELLOW);
        for (int i = 0; i < world.layout.stallMax; ++i) {
            drawRoute(net.divertToStall(i), {230, 120, 0, 160});
            drawRoute(net.stallToMerge(i), {0, 120, 230, 160});
        }
        for (const auto& v : model.vehicles)
            if (const Route* r = ctl->rules().route(v.id)) drawRoute(*r, {0, 160, 60, 220});
        DrawCircleV(rv(net.mergePoint()), 10, BLACK);
        DrawCircleV(rv(net.divergePoint()), 10, BLACK);
        // fruits not ready yet (refill in flight): filled, with the ticks left
        for (const auto& cell : world.rings.cells()) {
            const Fruit& f = model.board.at(cell.ring, cell.index);
            if (!f.valid() || f.readyTick <= model.tick) continue;
            DrawCircleV(rv(cell.center), world.rings.fruitSize(cell.ring) * 0.45f, {255, 0, 255, 90});
            DrawText(TextFormat("%lld", static_cast<long long>(f.readyTick - model.tick)), static_cast<int>(cell.center.x - 12),
                     static_cast<int>(cell.center.y - 10), 20, WHITE);
        }
        // text panel over the parking lot (the rings and the track stay visible): clock, quota, cars, latest events
        std::vector<std::string> lines;
        char line[200];
        std::snprintf(line, sizeof line, "%d fps  tick %lld  quota %d/%d (max %d)  fruits %d  %s", fpsLabel >= 0 ? fpsLabel : GetFPS(),
                      static_cast<long long>(model.tick), model.slots.used(), model.slots.capacity(), model.slots.maxCapacity(),
                      model.board.remaining(), model.outcome == Outcome::Playing ? "playing" : model.outcome == Outcome::Win ? "WIN" : "FAIL");
        lines.push_back(line);
        for (const auto& v : model.vehicles) {
            if (v.state == VehicleState::InParking || v.state == VehicleState::Gone) continue;
            std::snprintf(line, sizeof line, "#%d %s %s load %d/%d stall %d s %.0f%s", v.id, world.colors.keys[static_cast<size_t>(v.color)].c_str(),
                          nameOf(v.state), v.load, v.capacity, v.stall, static_cast<double>(v.s), v.waiting ? " (waiting)" : "");
            lines.push_back(line);
        }
        lines.push_back("-- latest events --");
        for (const GameEvent& e : recent) {
            switch (e.type) {
                case EventType::FruitCollected:
                    std::snprintf(line, sizeof line, "%lld contact #%d column %d %s at t=%.3f", static_cast<long long>(e.tick), e.vehicle, e.b,
                                  world.colors.keys[static_cast<size_t>(e.c)].c_str(), e.t);
                    break;
                case EventType::Bumped: std::snprintf(line, sizeof line, "%lld bump #%d by #%d", static_cast<long long>(e.tick), e.vehicle, e.a); break;
                case EventType::Merged: std::snprintf(line, sizeof line, "%lld merge #%d", static_cast<long long>(e.tick), e.vehicle); break;
                case EventType::Gone: std::snprintf(line, sizeof line, "%lld gone #%d (quota released)", static_cast<long long>(e.tick), e.vehicle); break;
                default: std::snprintf(line, sizeof line, "%lld refill committed (%d moves)", static_cast<long long>(e.tick), e.a); break;
            }
            lines.push_back(line);
        }
        // F2 layout: 0 = bottom (over the prop bar, the lot and the track stay visible), 1 = top
        // (under the top bar), 2 = the debug lines only, no text panel
        if (panel == 2) return;
        const size_t ev = static_cast<size_t>(std::find(lines.begin(), lines.end(), std::string("-- latest events --")) - lines.begin());
        const size_t maxLines = panel == 0 ? 7 : 14, maxEvents = panel == 0 ? 2 : 6;
        std::vector<std::string> shown{lines[0]};
        const size_t cars = ev > 0 ? ev - 1 : 0, events = ev < lines.size() ? lines.size() - ev - 1 : 0;
        const size_t evShown = std::min(events, maxEvents);
        const size_t carRoom = maxLines - 2 - evShown;
        for (size_t i = 0; i < std::min(cars, carRoom); ++i) shown.push_back(lines[1 + i]);
        if (cars > carRoom) shown.back() = "... +" + std::to_string(cars - carRoom + 1) + " more cars";
        if (ev < lines.size()) shown.push_back(lines[ev]);
        for (size_t i = 0; i < evShown; ++i) shown.push_back(lines[ev + 1 + i]);
        constexpr int kFont = 18, kLine = 20, kWidth = 600;
        const int h = 10 + kLine * static_cast<int>(shown.size());
        const int top = panel == 0 ? 1920 - h - 4 : 100;
        DrawRectangle(0, top, kWidth, h, {0, 0, 0, 115});  // ~45% opaque
        for (size_t i = 0; i < shown.size(); ++i)
            DrawText(shown[i].c_str(), 12, top + 5 + kLine * static_cast<int>(i), kFont, i == 0 ? YELLOW : Color{255, 255, 255, 235});
    }
};

GameScene::GameScene() = default;
GameScene::~GameScene() = default;

std::unique_ptr<GameScene> GameScene::create(ResourceManager& res, const std::string& levelId, IGameHost& host,
                                             std::string* error) {
    auto fail = [&](const std::string& m) -> std::unique_ptr<GameScene> {
        if (error) *error = m;
        return nullptr;
    };
    std::unique_ptr<GameScene> s(new GameScene());
    s->d_ = std::make_unique<Impl>(res, host);
    Impl& d = *s->d_;
    std::string err;
    auto w = loadWorld(res.root(), levelId, &err);
    if (!w) return fail(err);
    d.world = std::move(*w);
    if (!newGame(d.world, d.model, &err)) return fail(err);
    d.ctl = std::make_unique<GameController>(d.world, d.model, host);

    std::ifstream sin(res.path("i18n/strings_zh.json"));
    auto strings = nlohmann::json::parse(sin, nullptr, false);
    if (strings.is_discarded()) return fail("cannot read i18n/strings_zh.json");
    ViewTiming vt;
    std::ifstream ain(res.path("anim_config.json"));
    if (const auto anim = nlohmann::json::parse(ain, nullptr, false); !anim.is_discarded() && anim.contains("view"))
        vt.load(anim["view"]);
    d.ctx.emplace(SceneContext{res, d.world, d.model, d.ctl->rules(), std::move(strings), vt, 0.0, 1.f, -1.0, {}});

    d.board = std::make_unique<BoardView>(*d.ctx);
    if (!d.board->ok()) return fail("track placement failed");
    d.vehicles = std::make_unique<VehicleView>(*d.ctx);
    d.fx = std::make_unique<FxView>(*d.ctx, *d.vehicles);
    d.ctx->fruitsInFlight = [&d](VehicleId v) { return d.fx->inFlight(v); };
    d.ctl->bus().subscribe([&d](const GameEvent& e) {
        d.fx->onEvent(e);
        d.vehicles->onEvent(e);
        if (d.tutorial == 0 && e.type == EventType::Dispatched) d.tutorial = 1;
        if (d.tutorial == 1 && e.type == EventType::FruitCollected && d.tutorialUntil < 0)
            d.tutorialUntil = static_cast<double>(e.tick) + 2.0 * kTicksPerSecond;
        if (e.type == EventType::FruitCollected || e.type == EventType::Bumped || e.type == EventType::Merged ||
            e.type == EventType::Gone || e.type == EventType::RefillCommitted) {
            d.recent.push_front(e);
            if (d.recent.size() > 8) d.recent.pop_back();
        }
    });

    const int n = levelId.size() > 1 ? std::atoi(levelId.c_str() + 1) : 1;
    const std::string next = "L" + std::to_string(n + 1);
    if (FileExists(res.path("levels/" + next + ".json").c_str())) d.nextLevel = next;
    d.hud = std::make_unique<HudView>(*d.ctx, host, n, !d.nextLevel.empty());
    std::vector<LevelEntry> levels;  // L1, L2, ... as long as the files exist
    for (int i = 1; FileExists(res.path("levels/L" + std::to_string(i) + ".json").c_str()); ++i) {
        std::ifstream lin(res.path("levels/L" + std::to_string(i) + ".json"));
        const auto lj = nlohmann::json::parse(lin, nullptr, false);
        levels.push_back({"L" + std::to_string(i), lj.is_discarded() ? std::string() : lj.value("name", std::string())});
    }
    d.hud->setLevels(std::move(levels));
    d.speed = host.flag(Impl::kSpeedPref) ? 2 : 1;  // D42: the player's last choice
    if (levelId == "L1") d.tutorial = 0;
    return s;
}

void GameScene::update(double frameSeconds) {
    Impl& d = *d_;
    constexpr double kTick = 1.0 / kTicksPerSecond;
    d.uiClock += frameSeconds;
    if (d.overlay != Overlay::None || d.held) return;  // paused / ad dialog: the logic clock (and every game animation) stops
    d.accumulator += frameSeconds * d.speed;  // D42: x2 = two logic ticks per 1/60 s
    const int maxSteps = 8 * d.speed;          // no spiral of death
    int steps = 0;
    while (d.accumulator >= kTick && steps < maxSteps) {
        d.accumulator -= kTick;
        d.tick();  // the UI clock already advanced by frameSeconds (wall time)
        ++steps;
    }
    if (steps == maxSteps) d.accumulator = 0.0;
    setAlpha(static_cast<float>(d.accumulator / kTick));
}

void GameScene::tick() {
    d_->uiClock += 1.0 / kTicksPerSecond;
    if (d_->overlay == Overlay::None) d_->tick();
}
void GameScene::setSpeed(int speed) { d_->setSpeed(speed); }
void GameScene::setHeld(bool held) { d_->held = held; }
int GameScene::revivesLeft() const { return d_->hud->revivesLeft(); }
int GameScene::speed() const { return d_->speed; }
void GameScene::onBeforeTick(std::function<void()> f) { d_->beforeTick = std::move(f); }
void GameScene::onEvent(std::function<void(const GameEvent&)> f) { d_->ctl->bus().subscribe(std::move(f)); }
void GameScene::onUi(UiBus::Handler f) { d_->ui.subscribe(std::move(f)); }
void GameScene::setFpsLabel(int fps) { d_->fpsLabel = fps; }

void GameScene::submit(const Command& c) { d_->ctl->replay(c); }

void GameScene::setAlpha(float alpha) {
    d_->ctx->alpha = alpha;
    d_->ctx->renderTick = static_cast<double>(d_->model.tick) - 1.0 + static_cast<double>(alpha);
}

void GameScene::draw() {
    Impl& d = *d_;
    d.hud->setUiTime(d.uiClock);
    d.board->drawGround();
    d.board->drawTrack();
    d.board->drawFruits();
    d.board->drawSign();
    d.vehicles->draw();
    d.fx->drawFlights();
    d.fx->drawBursts();
    if (d.select >= 0) {  // prop target selection: everything dimmed but the valid targets
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(d.ctx->renderTick) * 0.18f);
        DrawRectangle(0, 0, 1080, 1920, {20, 14, 8, 130});
        for (const auto& v : d.model.vehicles)
            if (d.propTarget(d.select, v.id)) d.vehicles->drawHighlighted(v.id, pulse);
        d.hud->drawBanner(d.ctx->str(d.select == 0 ? "prop_hint_ufo" : "prop_hint_claw") + " · " + d.ctx->str("prop_cancel_hint"),
                          pulse, d.select == 0 ? "ui/icon_ufo.png" : "ui/icon_claw.png");
    } else if (d.model.outcome == Outcome::Fail && d.hud->hidden()) {
        d.hud->drawBanner(d.ctx->str("use_props_banner"), 0.f, "ui/icon_prop_count.png");
    } else if (d.tutorial < 3 && d.model.outcome == Outcome::Playing) {  // L1 tutorial
        if (d.tutorial == 1 && d.tutorialUntil >= 0 && d.ctx->renderTick > d.tutorialUntil) {
            d.tutorial = 2;
            d.tutorialUntil = d.ctx->renderTick + 3.0 * kTicksPerSecond;
        }
        if (d.tutorial == 2 && d.ctx->renderTick > d.tutorialUntil) d.tutorial = 3;
        const float t = static_cast<float>(d.ctx->renderTick);
        if (d.tutorial == 0) {
            if (const VehicleId v = d.tutorialCar(); v != kInvalidId) {
                d.hud->drawBanner(d.ctx->str("tutorial_tap"), 0.5f + 0.5f * std::sin(t * 0.1f), "ui/hand_point.png");
                d.hud->drawHand(d.vehicles->pose(v).pos, t);
            }
        } else if (d.tutorial == 1) {
            d.hud->drawBanner(d.ctx->str("tutorial_collect"), 0.f);
        } else if (d.tutorial == 2) {
            d.hud->drawBanner(d.ctx->str("tutorial_blocked"), 0.5f + 0.5f * std::sin(t * 0.1f));
        }
    } else if (!d.world.level.introHint.empty() && d.model.outcome == Outcome::Playing &&
               d.ctx->renderTick < 3.0 * kTicksPerSecond) {  // D46: e.g. L2 "the clock starts with this level"
        d.hud->drawBanner(d.ctx->str(d.world.level.introHint.c_str()), 0.5f + 0.5f * std::sin(static_cast<float>(d.ctx->renderTick) * 0.1f),
                          "ui/icon_clock.png");
    }
    d.fx->drawToasts();
    d.hud->drawTopBar(d.pressedPause);
    d.hud->drawProps(d.propStates(), d.pressedProp);
    d.hud->drawSpeedButton(d.speed, d.pressedSpeed, d.speedLive());
    // F1 debug drawing sits above the game and the HUD but under every panel and menu
    if (debug) d.drawDebug(debugPanel);
    // the win / fail panel steps aside while the app's ad dialog is up (revive / extra slot),
    // like the prop explanation panel below (drawing only)
    if (!d.held) d.hud->drawResult(d.pressedPanel);
    // a closing menu shrinks away, unless the app's ad dialog has taken over (held): the prop
    // explanation panel must not show through the "get a prop" dialog (drawing only)
    if (const double k = (d.uiClock - d.closingAt) / HudView::kCloseSeconds; k >= 0.0 && k < 1.0 && !d.held)
        d.hud->drawOverlay(d.closingOverlay, 1.f, -1, static_cast<float>(std::max(k, 1e-3)));
    d.hud->drawOverlay(d.overlay, static_cast<float>(d.uiClock - d.overlayOpened), d.pressedOverlay);
}

void GameScene::tap(Vec2f p) {
    Impl& d = *d_;
    if (d.overlay != Overlay::None) {  // menus are modal
        for (const PanelButton& b : d.hud->overlayButtons(d.overlay))
            if (CheckCollisionPointRec(rv(p), b.rect)) return d.onButton(b);
        return;
    }
    if (d.canPause() && CheckCollisionPointRec(rv(p), d.hud->pauseRect())) return d.openOverlay(Overlay::Pause);
    const auto buttons = d.hud->resultButtons();
    for (const PanelButton& b : buttons)
        if (CheckCollisionPointRec(rv(p), b.rect)) return d.onButton(b);
    if (!buttons.empty()) return;  // the panel is modal
    if (CheckCollisionPointRec(rv(p), d.hud->speedHitRect())) return d.setSpeed(3 - d.speed);  // D42, keeps a prop target choice
    for (int i = 0; i < 3; ++i)
        if (CheckCollisionPointRec(rv(p), d.hud->propHitRect(i))) return d.onPropTap(i);
    if (d.select >= 0) {  // choosing the prop's target: a valid car uses it, anything else cancels
        const int prop = d.select;
        d.select = -1;
        const VehicleId v = d.vehicles->hit(p);
        if (v != kInvalidId && d.propTarget(prop, v)) d.ctl->useProp(static_cast<PropType>(prop), v);
        return;
    }
    if (d.model.outcome == Outcome::Fail) {  // rescue mode: tapping the field shows the panel again
        d.hud->setHidden(false);
        return;
    }
    if (d.model.outcome != Outcome::Playing) return;
    const Rectangle plus = d.board->plusRect();
    if (plus.width > 0 && CheckCollisionPointRec(rv(p), {plus.x - 12, plus.y - 12, plus.width + 24, plus.height + 24})) {
        d.ctl->tapPlus();
        return;
    }
    if (const VehicleId v = d.vehicles->hit(p); v != kInvalidId) {
        // the same press for every car: the lot does not reveal which cars can leave (a blocked
        // one bounces off its blocker a tick later; D40: that only costs time)
        d.vehicles->press(v);
        d.ctl->tapVehicle(v);
    }
}

void GameScene::pointer(Vec2f p, bool down) {
    Impl& d = *d_;
    const bool pressed = down && !d.wasDown, released = !down && d.wasDown;
    d.wasDown = down;
    if (pressed && d.overlay != Overlay::None) {
        const auto ob = d.hud->overlayButtons(d.overlay);
        for (size_t i = 0; i < ob.size(); ++i)
            if (CheckCollisionPointRec(rv(p), ob[i].rect)) d.pressedOverlay = static_cast<int>(i);
        return;
    }
    if (released && d.overlay != Overlay::None) {
        const auto ob = d.hud->overlayButtons(d.overlay);
        const int i = std::exchange(d.pressedOverlay, -1);
        if (i >= 0) d.hud->noteRelease(HudView::kKeyOverlay + i);
        if (i >= 0 && i < static_cast<int>(ob.size()) && CheckCollisionPointRec(rv(p), ob[static_cast<size_t>(i)].rect))
            d.onButton(ob[static_cast<size_t>(i)]);
        return;
    }
    if (pressed && d.canPause() && CheckCollisionPointRec(rv(p), d.hud->pauseRect())) {
        d.pressedPause = true;
        return;
    }
    if (pressed && d.speedLive() && CheckCollisionPointRec(rv(p), d.hud->speedHitRect())) {
        d.pressedSpeed = true;
        return;
    }
    if (released && d.pressedSpeed) {
        d.pressedSpeed = false;
        d.hud->noteRelease(HudView::kKeySpeed);
        if (d.speedLive() && CheckCollisionPointRec(rv(p), d.hud->speedHitRect())) {
            d.setSpeed(3 - d.speed);
            d.ui.publish(d.speed == 2 ? UiEvent::SpeedX2 : UiEvent::SpeedX1);
        }
        return;
    }
    if (released && d.pressedPause) {
        d.pressedPause = false;
        d.hud->noteRelease(HudView::kKeyPause);
        if (CheckCollisionPointRec(rv(p), d.hud->pauseRect())) {
            d.ui.publish(UiEvent::Button);
            d.openOverlay(Overlay::Pause);
        }
        return;
    }
    if (pressed) {
        const auto buttons = d.hud->resultButtons();
        for (size_t i = 0; i < buttons.size(); ++i)
            if (CheckCollisionPointRec(rv(p), buttons[i].rect)) { d.pressedPanel = static_cast<int>(i); return; }
        if (buttons.empty())
            for (int i = 0; i < 3; ++i)
                if (CheckCollisionPointRec(rv(p), d.hud->propHitRect(i))) {
                    d.pressedProp = i;
                    d.pressedPropAt = d.uiClock;
                    d.longPressed = false;
                    return;
                }
        tap(p);  // cars, "+", targets: react on press
    } else if (down && d.pressedProp >= 0 && !d.longPressed && d.uiClock - d.pressedPropAt >= 0.45) {
        d.longPressed = true;  // long press: the explanation again (D31)
        const int i = std::exchange(d.pressedProp, -1);
        if (d.propsLive()) d.openPropInfo(i);
    } else if (released) {
        const auto buttons = d.hud->resultButtons();
        if (d.pressedPanel >= 0 && d.pressedPanel < static_cast<int>(buttons.size()) &&
            CheckCollisionPointRec(rv(p), buttons[static_cast<size_t>(d.pressedPanel)].rect))
            d.onButton(buttons[static_cast<size_t>(d.pressedPanel)]);
        if (d.pressedPanel >= 0) d.hud->noteRelease(HudView::kKeyResult + d.pressedPanel);
        if (d.pressedProp >= 0) d.hud->noteRelease(HudView::kKeyProp + d.pressedProp);
        if (d.pressedProp >= 0 && CheckCollisionPointRec(rv(p), d.hud->propHitRect(d.pressedProp))) {
            d.ui.publish(UiEvent::Button);
            d.onPropTap(d.pressedProp);
        }
        d.pressedPanel = d.pressedProp = -1;
    }
}

bool GameScene::tapVehicleOnScreen(VehicleId v) {
    Impl& d = *d_;
    const Pose p = d.vehicles->pose(v);
    if (!p.visible || d.vehicles->hit(p.pos) != v) {
        std::fprintf(stderr, "tick %lld: a click on car %d (state %s, at %.0f,%.0f%s) would hit car %d\n",
                     static_cast<long long>(d.model.tick), v, nameOf(d.model.vehicles[static_cast<size_t>(v)].state), p.pos.x, p.pos.y,
                     p.visible ? "" : ", hidden", d.vehicles->hit(p.pos));
        return false;
    }
    tap(p.pos);
    return true;
}

SceneRequest GameScene::takeRequest() { return std::exchange(d_->request, SceneRequest::None); }
std::string GameScene::requestedLevel() const { return d_->requestedLevel; }
void GameScene::setPaused(bool p) {
    if (p == paused()) return;
    if (p && !d_->canPause()) return;
    d_->openOverlay(p ? Overlay::Pause : Overlay::None);
}
bool GameScene::paused() const { return d_->overlay != Overlay::None; }
Vec2f GameScene::propInfoAction() const {
    if (d_->overlay != Overlay::PropInfo) return {-1.f, -1.f};
    const Rectangle r = d_->hud->overlayButtons(Overlay::PropInfo).back().rect;
    return {r.x + r.width / 2, r.y + r.height / 2};
}
void GameScene::openPropInfo(int prop) { d_->openPropInfo(prop); }
void GameScene::toast(const std::string& key) { d_->toast(key.c_str()); }

nlohmann::json GameScene::saveState() const {
    const Impl& d = *d_;
    return {{"format", "farm2-save"},       {"version", 1},
            {"level", d.world.level.id},   {"snapshot", d.ctl->save()},
            {"recording", replayToJson(d.ctl->recording())}, {"speed", d.speed}};
}

bool GameScene::loadState(const nlohmann::json& j, std::string* error) {
    Impl& d = *d_;
    auto fail = [&](const std::string& m) {
        if (error) *error = m;
        return false;
    };
    if (!j.is_object() || j.value("format", "") != "farm2-save") return fail("not a farm2 save");
    if (j.value("level", "") != d.world.level.id) return fail("the save is for level " + j.value("level", std::string("?")));
    std::string err;
    auto rec = j.contains("recording") ? replayFromJson(j["recording"], &err) : std::nullopt;
    if (!rec) return fail("recording: " + err);
    if (!j.contains("snapshot") || !d.ctl->load(j["snapshot"], &err)) return fail("snapshot: " + err);
    d.ctl->setRecording(std::move(*rec));
    if (j.contains("speed")) d.setSpeed(j.value("speed", 1));  // D42 (older saves keep the current speed)
    // views: drop every running animation; cars snap to the loaded poses
    d.fx.reset();
    d.vehicles = std::make_unique<VehicleView>(*d.ctx);
    d.fx = std::make_unique<FxView>(*d.ctx, *d.vehicles);
    d.board->clearMoves();
    d.hud->clearFx();
    d.select = -1;
    d.hud->setHidden(false);
    d.ctx->outcomeTick = d.model.outcome != Outcome::Playing ? static_cast<double>(d.model.tick) : -1.0;
    d.accumulator = 0.0;
    d.openOverlay(Overlay::None);
    setAlpha(1.f);
    return true;
}
const Replay& GameScene::recording() const { return d_->ctl->recording(); }
const GameModel& GameScene::model() const { return d_->model; }
const std::string& GameScene::levelId() const { return d_->world.level.id; }
std::string GameScene::nextLevelId() const { return d_->nextLevel; }

} // namespace farm::view
