#include "view/GameScene.h"

#include <raylib.h>

#include <cstdio>
#include <fstream>
#include <optional>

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
    SceneRequest request = SceneRequest::None;
    std::string nextLevel;

    Impl(ResourceManager& r, IGameHost& h) : res(r), host(h) {}

    void tick() {
        vehicles->capturePrevious();
        ctl->stepOnce();  // rules first; the bus notifies the views afterwards
        for (const RefillPlan& p : ctl->rules().drainRefills()) board->onRefill(p);
        if (model.outcome != Outcome::Playing && ctx->outcomeTick < 0) ctx->outcomeTick = static_cast<double>(model.tick);
    }

    void drawRoute(const Route& r, Color col) {
        const auto& p = r.path.points();
        for (size_t i = 1; i < p.size(); ++i) DrawLineEx(rv(p[i - 1]), rv(p[i]), 3.f, col);
    }

    // F1 only: centerline, contact points, junctions, stall routes, live routes of moving cars.
    void drawDebug() {
        const RouteNetwork& net = world.net;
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
        // unready fruits
        for (const auto& cell : world.rings.cells()) {
            const Fruit& f = model.board.at(cell.ring, cell.index);
            if (f.valid() && f.readyTick > model.tick) DrawCircleLinesV(rv(cell.center), world.rings.fruitSize(cell.ring) * 0.5f, MAGENTA);
        }
        char line[160];
        std::snprintf(line, sizeof line, "%d fps  tick %lld  quota %d/%d  fruits %d", GetFPS(),
                      static_cast<long long>(model.tick), model.slots.used(), model.slots.capacity(), model.board.remaining());
        DrawRectangle(0, 110, 1080, 40, {0, 0, 0, 140});
        DrawText(line, 20, 118, 26, WHITE);
        int y = 156;
        for (const auto& v : model.vehicles) {
            if (v.state == VehicleState::InParking || v.state == VehicleState::Gone) continue;
            std::snprintf(line, sizeof line, "#%d %s load %d/%d stall %d s %.0f%s", v.id, nameOf(v.state), v.load, v.capacity,
                          v.stall, static_cast<double>(v.s), v.waiting ? " (waiting)" : "");
            DrawText(line, 20, y, 22, {255, 255, 255, 230});
            y += 26;
        }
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
    if (const auto anim = nlohmann::json::parse(ain, nullptr, false); !anim.is_discarded() && anim.contains("view")) {
        vt.fruitFlightSeconds = anim["view"].value("fruitFlightSeconds", vt.fruitFlightSeconds);
        vt.toastSeconds = anim["view"].value("toastSeconds", vt.toastSeconds);
        vt.snapDistance = anim["view"].value("snapDistance", vt.snapDistance);
    }
    d.ctx.emplace(SceneContext{res, d.world, d.model, d.ctl->rules(), std::move(strings), vt});

    d.board = std::make_unique<BoardView>(*d.ctx);
    if (!d.board->ok()) return fail("track placement failed");
    d.vehicles = std::make_unique<VehicleView>(*d.ctx);
    d.fx = std::make_unique<FxView>(*d.ctx, *d.vehicles);
    d.ctl->bus().subscribe([&d](const GameEvent& e) { d.fx->onEvent(e); });

    const int n = levelId.size() > 1 ? std::atoi(levelId.c_str() + 1) : 1;
    const std::string next = "L" + std::to_string(n + 1);
    if (FileExists(res.path("levels/" + next + ".json").c_str())) d.nextLevel = next;
    d.hud = std::make_unique<HudView>(*d.ctx, host, n, !d.nextLevel.empty());
    return s;
}

void GameScene::update(double frameSeconds) {
    Impl& d = *d_;
    constexpr double kTick = 1.0 / kTicksPerSecond;
    d.accumulator += frameSeconds;
    int steps = 0;
    while (d.accumulator >= kTick && steps < 8) {  // at most 8 ticks per frame (no spiral of death)
        d.accumulator -= kTick;
        tick();
        ++steps;
    }
    if (steps == 8) d.accumulator = 0.0;
    setAlpha(static_cast<float>(d.accumulator / kTick));
}

void GameScene::tick() { d_->tick(); }

void GameScene::submit(const Command& c) { d_->ctl->rules().submit(c); }

void GameScene::setAlpha(float alpha) {
    d_->ctx->alpha = alpha;
    d_->ctx->renderTick = static_cast<double>(d_->model.tick) - 1.0 + static_cast<double>(alpha);
}

void GameScene::draw() {
    Impl& d = *d_;
    d.board->drawGround();
    d.board->drawTrack();
    d.board->drawFruits();
    d.board->drawSign();
    d.vehicles->draw();
    d.fx->drawFlights();
    d.fx->drawToasts();
    d.hud->drawTopBar();
    d.hud->drawProps();
    d.hud->drawResult();
    if (debug) d.drawDebug();
}

void GameScene::tap(Vec2f p) {
    Impl& d = *d_;
    for (const PanelButton& b : d.hud->resultButtons())
        if (CheckCollisionPointRec(rv(p), b.rect)) {
            d.request = b.action;
            return;
        }
    if (d.model.outcome != Outcome::Playing) return;
    const Rectangle plus = d.board->plusRect();
    if (plus.width > 0 && CheckCollisionPointRec(rv(p), {plus.x - 12, plus.y - 12, plus.width + 24, plus.height + 24})) {
        d.ctl->tapPlus();
        return;
    }
    if (const VehicleId v = d.vehicles->hit(p); v != kInvalidId) d.ctl->tapVehicle(v);
}

bool GameScene::tapVehicleOnScreen(VehicleId v) {
    Impl& d = *d_;
    const Pose p = d.vehicles->pose(v);
    if (!p.visible || d.vehicles->hit(p.pos) != v) {
        std::fprintf(stderr, "tick %lld: a click on car %d would not hit it\n", static_cast<long long>(d.model.tick), v);
        return false;
    }
    tap(p.pos);
    return true;
}

SceneRequest GameScene::takeRequest() { return std::exchange(d_->request, SceneRequest::None); }
const Replay& GameScene::recording() const { return d_->ctl->recording(); }
const GameModel& GameScene::model() const { return d_->model; }
const std::string& GameScene::levelId() const { return d_->world.level.id; }
std::string GameScene::nextLevelId() const { return d_->nextLevel; }

} // namespace farm::view
