#include "core/game/RuleEngine.h"

#include <algorithm>
#include <cmath>

#include "core/common/Assert.h"
#include "core/parking/ParkingGenerator.h"

namespace farm {

// ---------------------------------------------------------------------------------------------
// new game

bool newGame(const World& w, GameModel& m, std::string* error) {
    m = GameModel{};
    m.levelId = w.level.id;
    m.rng = Rng(w.level.seed ^ 0x5EEDull);
    m.board = BoardModel(w.level.ringCount, w.layout.rings.perRing);
    for (int k = 0; k < w.level.ringCount; ++k)
        for (int j = 0; j < w.layout.rings.perRing; ++j)
            m.board.spawn(k, j, w.level.rings[static_cast<size_t>(k)][static_cast<size_t>(j)], 0);

    const auto cars = carsForLevel(w.level, w.colors.keys.size());
    ParkingGenParams p = w.level.parking;
    p.cols = w.layout.parkingCols;
    p.rows = w.layout.parkingRows;
    p.maxHoleHalfCells = w.layout.maxHoleHalfCells;
    auto gen = generateParking(p, cars);
    if (!gen) {
        if (error) *error = "parking generation failed for " + w.level.id;
        return false;
    }
    m.lot = gen->lot;
    m.vehicles.resize(cars.size());
    for (const auto& pc : m.lot.cars()) {
        Vehicle& v = m.vehicles[static_cast<size_t>(pc.id)];
        v.id = pc.id;
        v.size = pc.size;
        v.color = pc.color;
        v.capacity = carSpec(pc.size).capacity;
        v.lotPose = pc;
    }
    m.slots = SlotManager(w.level.slots, w.layout.stallMax);
    return true;
}

// ---------------------------------------------------------------------------------------------

RuleEngine::RuleEngine(const World& world, GameModel& model) : world_(world), m_(model) { rebuildRoutes(); }

void RuleEngine::rebuildRoutes() {
    routes_.assign(m_.vehicles.size(), Route{});
    for (auto& v : m_.vehicles) {
        const auto kind = v.route;
        if (kind != RouteKind::None) {
            const float s = v.s;
            startRoute(v, kind);
            v.s = s;
        }
    }
}

void RuleEngine::emit(EventType t, VehicleId v, int a, int b, int c, double time) {
    events_.push_back(GameEvent{t, m_.tick, v, a, b, c, time});
}

std::vector<GameEvent> RuleEngine::drainEvents() { return std::exchange(events_, {}); }
std::vector<RefillPlan> RuleEngine::drainRefills() { return std::exchange(refills_, {}); }

void RuleEngine::submit(Command cmd) {
    cmd.tick = std::max(cmd.tick, m_.tick);
    m_.pending.push_back(cmd);
}

void RuleEngine::setState(Vehicle& v, VehicleState s) {
    if (v.state == s) return;
    emit(EventType::StateChanged, v.id, static_cast<int>(v.state), static_cast<int>(s));
    v.state = s;
}

void RuleEngine::startRoute(Vehicle& v, RouteKind kind) {
    const RouteNetwork& n = world_.net;
    Route r;
    switch (kind) {
        case RouteKind::LotExit: r = n.lotExit(v.lotPose); break;
        case RouteKind::StallToMerge: r = n.stallToMerge(v.stall); break;
        case RouteKind::DivertToStall: r = n.divertToStall(v.stall); break;
        case RouteKind::Lift: r = n.lift(); break;
        case RouteKind::None: break;
    }
    if (routes_.size() < m_.vehicles.size()) routes_.resize(m_.vehicles.size());
    routes_[static_cast<size_t>(v.id)] = std::move(r);
    v.route = kind;
    v.s = 0.f;
    v.waiting = false;
}

const Route* RuleEngine::route(VehicleId id) const {
    const Vehicle& v = m_.vehicles.at(static_cast<size_t>(id));
    return v.route == RouteKind::None ? nullptr : &routes_[static_cast<size_t>(id)];
}

Vec2f RuleEngine::position(VehicleId id) const {
    const Vehicle& v = m_.vehicles.at(static_cast<size_t>(id));
    switch (v.state) {
        case VehicleState::InParking: return world_.net.lotCarCenter(v.lotPose);
        case VehicleState::Parked: return world_.net.stallCenter(v.stall);
        case VehicleState::Stashed: return {world_.layout.loopCenter.x, world_.layout.loopCenter.y};
        default: break;
    }
    if (const Route* r = route(id)) return r->path.positionAt(v.s);
    return world_.net.track().positionAt(v.s);
}

Vec2f RuleEngine::heading(VehicleId id) const {
    const Vehicle& v = m_.vehicles.at(static_cast<size_t>(id));
    switch (v.state) {
        case VehicleState::InParking:
            switch (v.lotPose.dir) {
                case Dir4::Up: return {0, -1};
                case Dir4::Left: return {-1, 0};
                case Dir4::Right: return {1, 0};
                case Dir4::Down: return {0, 1};
            }
            break;
        case VehicleState::Parked: return world_.net.stallHeading();
        case VehicleState::Stashed: return {0, -1};
        default: break;
    }
    if (const Route* r = route(id)) return r->headingAt(v.s);
    return world_.net.track().tangentAt(v.s);
}

bool RuleEngine::canDispatch(VehicleId id) const {
    const Vehicle& v = m_.vehicles.at(static_cast<size_t>(id));
    return m_.outcome == Outcome::Playing && v.state == VehicleState::InParking && m_.lot.canExit(id) &&
           m_.slots.hasFree();
}

// ---------------------------------------------------------------------------------------------
// commands

void RuleEngine::apply(const Command& c) {
    auto vehicle = [&](VehicleId id) -> Vehicle* {
        if (id < 0 || id >= static_cast<VehicleId>(m_.vehicles.size())) return nullptr;
        return &m_.vehicles[static_cast<size_t>(id)];
    };
    const bool playing = m_.outcome == Outcome::Playing;
    switch (c.type) {
        case CommandType::TapLotCar: {
            Vehicle* v = vehicle(c.target);
            if (!playing || !v || v->state != VehicleState::InParking) { emit(EventType::NotWaiting, c.target); return; }
            const auto blockers = m_.lot.blockers(v->id);
            if (!blockers.empty()) { emit(EventType::Bumped, v->id, blockers.front()); return; }  // state unchanged
            if (!m_.slots.hasFree()) { emit(EventType::SlotsFull, v->id); return; }
            v->stall = m_.slots.reserve(v->id);  // quota taken now, bound to a stall
            m_.lot.remove(v->id);
            startRoute(*v, RouteKind::LotExit);
            setState(*v, VehicleState::ToEntrance);
            emit(EventType::Dispatched, v->id, v->stall);
            emit(EventType::QuotaChanged, kInvalidId, m_.slots.used(), m_.slots.capacity());
            break;
        }
        case CommandType::TapStallCar: {
            Vehicle* v = vehicle(c.target);
            if (!playing || !v || v->state != VehicleState::Parked) { emit(EventType::NotWaiting, c.target); return; }
            startRoute(*v, RouteKind::StallToMerge);
            setState(*v, VehicleState::ToEntrance);
            break;
        }
        case CommandType::TapStash: {
            Vehicle* v = vehicle(m_.stash);
            if (!playing || !v) { emit(EventType::NotWaiting, c.target); return; }
            if (!m_.slots.hasFree()) { emit(EventType::SlotsFull, v->id); return; }
            v->stall = m_.slots.reserve(v->id);
            m_.stash = kInvalidId;
            startRoute(*v, RouteKind::Lift);
            setState(*v, VehicleState::ToEntrance);
            emit(EventType::StashChanged, kInvalidId, -1);
            emit(EventType::QuotaChanged, kInvalidId, m_.slots.used(), m_.slots.capacity());
            break;
        }
        case CommandType::ExpandSlots:
            if (m_.slots.expand()) emit(EventType::QuotaChanged, kInvalidId, m_.slots.used(), m_.slots.capacity());
            break;
        case CommandType::Revive:
            if (m_.outcome != Outcome::Fail || m_.reviveUsed) return;
            m_.reviveUsed = true;
            m_.slots.expand();
            m_.outcome = Outcome::Playing;
            emit(EventType::QuotaChanged, kInvalidId, m_.slots.used(), m_.slots.capacity());
            emit(EventType::OutcomeChanged, kInvalidId, static_cast<int>(m_.outcome));
            break;
        case CommandType::PropUfo: {
            Vehicle* v = vehicle(c.target);
            if (!playing || !v || v->state != VehicleState::InParking) { emit(EventType::NotWaiting, c.target); return; }
            if (!m_.slots.hasFree()) { emit(EventType::SlotsFull, v->id); return; }
            v->stall = m_.slots.reserve(v->id);  // still takes a quota
            m_.lot.remove(v->id);                // lifted over the blockers
            startRoute(*v, RouteKind::Lift);
            setState(*v, VehicleState::ToEntrance);
            emit(EventType::Dispatched, v->id, v->stall);
            emit(EventType::QuotaChanged, kInvalidId, m_.slots.used(), m_.slots.capacity());
            break;
        }
        case CommandType::PropClaw: {
            Vehicle* v = vehicle(c.target);
            if (!playing || !v || v->state != VehicleState::Parked || m_.stash != kInvalidId) {
                emit(EventType::NotWaiting, c.target);
                return;
            }
            setState(*v, VehicleState::Stashed);
            release(*v);  // the stash does not count against the quota
            m_.stash = v->id;
            emit(EventType::StashChanged, v->id, v->id);
            break;
        }
        case CommandType::PropShuffle: {
            if (!playing) return;
            // permute colors among lot cars of the same size: every color keeps its capacity sum
            for (VehicleSize size : {VehicleSize::Small, VehicleSize::Medium, VehicleSize::Large}) {
                std::vector<VehicleId> ids;
                for (const auto& pc : m_.lot.cars())
                    if (pc.size == size) ids.push_back(pc.id);
                std::sort(ids.begin(), ids.end());
                std::vector<ColorId> colors;
                for (VehicleId id : ids) colors.push_back(m_.vehicles[static_cast<size_t>(id)].color);
                m_.rng.shuffle(colors.begin(), colors.end());
                ParkingLot lot = m_.lot;
                for (size_t i = 0; i < ids.size(); ++i) {
                    Vehicle& v = m_.vehicles[static_cast<size_t>(ids[i])];
                    v.color = colors[i];
                    v.lotPose.color = colors[i];
                    lot.remove(v.id);
                    lot.place(v.lotPose);
                }
                m_.lot = lot;
            }
            emit(EventType::LotShuffled);
            break;
        }
    }
}

// ---------------------------------------------------------------------------------------------
// movement

void RuleEngine::release(Vehicle& v) {
    FARM_ASSERT(v.state == VehicleState::Gone || v.state == VehicleState::Stashed,
                "quota may only be released for a car that is Gone (or stashed by the claw)");
    if (m_.slots.release(v.id)) emit(EventType::QuotaChanged, kInvalidId, m_.slots.used(), m_.slots.capacity());
    v.stall = -1;
}

// Track: single lane. Cars move front to back; each keeps a bumper gap to the car ahead.
void RuleEngine::moveTrack(std::vector<Contact>& contacts, bool& loopExited) {
    const RouteNetwork& net = world_.net;
    std::vector<Vehicle*> onTrack;
    for (auto& v : m_.vehicles)
        if (v.state == VehicleState::OnTrack || v.state == VehicleState::Leaving) onTrack.push_back(&v);
    std::sort(onTrack.begin(), onTrack.end(), [](const Vehicle* a, const Vehicle* b) {
        return a->s != b->s ? a->s > b->s : a->id < b->id;
    });
    // cars that just left for the stalls still overlap the track for a while: treat as leaders
    struct Leader { float s; float halfLen; };
    std::vector<Leader> leaders;
    for (const auto& v : m_.vehicles)
        if (v.state == VehicleState::ToSlot && v.s < 2.f * world_.layout.runIn)
            leaders.push_back({net.leaveS() + v.s, len(v) * 0.5f});

    const int N = world_.rings.perRing();
    for (Vehicle* v : onTrack) {
        float limit = v->s + world_.timing.trackSpeed;
        for (const Leader& l : leaders)
            if (l.s > v->s) limit = std::min(limit, l.s - l.halfLen - len(*v) * 0.5f - world_.timing.minGap);
        const float s0 = v->s, s1 = std::max(s0, limit);
        if (v->state == VehicleState::OnTrack && s1 > s0) {
            for (int j = 0; j < N; ++j) {
                const float c = world_.rings.contactS(j);
                if (c > s0 && c <= s1)
                    contacts.push_back({static_cast<double>(m_.tick) + static_cast<double>((c - s0) / (s1 - s0)), v->id, j});
            }
            if (s0 < net.loopEndS() && s1 >= net.loopEndS()) loopExited = true;
        }
        v->s = s1;
        leaders.push_back({v->s, len(*v) * 0.5f});

        if (v->state == VehicleState::OnTrack && v->s >= net.leaveS()) {
            if (v->full()) {
                setState(*v, VehicleState::Leaving);
            } else {  // not full: turn off at the diverge point and wait in the bound stall
                const float over = v->s - net.leaveS();
                startRoute(*v, RouteKind::DivertToStall);
                v->s = over;
                setState(*v, VehicleState::ToSlot);
            }
        }
        if (v->state == VehicleState::Leaving && v->s >= world_.goneS[static_cast<size_t>(v->size)]) {
            setState(*v, VehicleState::Gone);  // fully off screen: only now the quota is released
            release(*v);
            emit(EventType::Gone, v->id);
        }
    }
}

bool RuleEngine::blockedAhead(const Vehicle& v, Vec2f from, Vec2f to, Vec2f dir, VehicleId* blocker) const {
    for (const auto& u : m_.vehicles) {
        if (u.id == v.id) continue;
        const bool relevant = u.state == VehicleState::ToEntrance || u.state == VehicleState::ToSlot ||
                              ((u.state == VehicleState::OnTrack) && u.s < world_.net.joinS() + 400.f);
        if (!relevant) continue;
        const Vec2f p = position(u.id);
        const Vec2f rel = p - to;
        const float need = (len(v) + len(u)) * 0.5f + world_.timing.minGap;
        if (rel.lengthSq() >= need * need) continue;
        if ((p - from).dot(dir) <= 0.f) continue;  // behind us
        const float lateral = std::abs(rel.cross(dir));
        if (lateral >= (world_.carWidth(v.size) + world_.carWidth(u.size)) * 0.5f) continue;  // side by side
        if (blocker) *blocker = u.id;
        return true;
    }
    return false;
}

bool RuleEngine::mergeGapFree(const Vehicle& v) const {
    const float join = world_.net.joinS();
    for (const auto& u : m_.vehicles) {
        if (u.id == v.id || (u.state != VehicleState::OnTrack && u.state != VehicleState::Leaving)) continue;
        const float need = (len(v) + len(u)) * 0.5f + world_.timing.minGap;
        if (u.s >= join - need && u.s < join + need) return false;
    }
    return true;
}

// Off-track routes: one-way lanes; a car only waits for a car in front of it. If two cars wait
// for each other (a car reversing out of a stall meets lane traffic), the lower id goes first.
void RuleEngine::moveRoutes() {
    std::vector<Vehicle*> movers;
    for (auto& v : m_.vehicles)
        if (v.state == VehicleState::ToEntrance || v.state == VehicleState::ToSlot) movers.push_back(&v);
    for (Vehicle* v : movers) {
        const Route& r = routes_[static_cast<size_t>(v->id)];
        if (v->state == VehicleState::ToEntrance && v->s >= r.path.length() - 1e-3f) {
            v->waiting = !mergeGapFree(*v);
            if (!v->waiting) {
                v->route = RouteKind::None;
                v->s = world_.net.joinS();
                ++v->laps;
                setState(*v, VehicleState::OnTrack);
                emit(EventType::Merged, v->id);
            }
            continue;
        }
        const float speed = v->s < r.reverseEnd ? world_.timing.reverseSpeed : world_.timing.offTrackSpeed;
        const float target = std::min(v->s + speed, r.path.length());
        const Vec2f from = r.path.positionAt(v->s), to = r.path.positionAt(target);
        const Vec2f dir = (to - from).lengthSq() > 0.f ? (to - from).normalized() : r.path.tangentAt(v->s);
        VehicleId b = kInvalidId;
        if (blockedAhead(*v, from, to, dir, &b)) {
            // mutual wait: the other car is also blocked by us -> lower id proceeds
            const Vehicle& u = m_.vehicles[static_cast<size_t>(b)];
            bool mutual = false;
            if (u.route != RouteKind::None) {
                const Route& ur = routes_[static_cast<size_t>(u.id)];
                const float ut = std::min(u.s + world_.timing.offTrackSpeed, ur.path.length());
                const Vec2f uf = ur.path.positionAt(u.s), uto = ur.path.positionAt(ut);
                const Vec2f ud = (uto - uf).lengthSq() > 0.f ? (uto - uf).normalized() : ur.path.tangentAt(u.s);
                VehicleId back = kInvalidId;
                mutual = blockedAhead(u, uf, uto, ud, &back) && back == v->id;
            }
            if (!(mutual && v->id < u.id)) continue;
        }
        v->s = target;
        if (v->state == VehicleState::ToSlot && v->s >= r.path.length() - 1e-3f) {
            v->route = RouteKind::None;
            setState(*v, VehicleState::Parked);
        }
    }
}

void orderContacts(std::vector<Contact>& contacts) {
    std::sort(contacts.begin(), contacts.end(), [](const Contact& a, const Contact& b) {
        return a.time != b.time ? a.time < b.time : a.vehicle < b.vehicle;
    });
}

void RuleEngine::resolveContacts(std::vector<Contact>& contacts) {
    orderContacts(contacts);
    for (const Contact& c : contacts) {
        Vehicle& v = m_.vehicles[static_cast<size_t>(c.vehicle)];
        if (v.full()) continue;  // a full car never collects
        if (!m_.board.occupied(0, c.column)) continue;
        const Fruit& f = m_.board.at(0, c.column);
        if (f.color != v.color || f.readyTick > m_.tick) continue;  // other color, or still moving in
        const Fruit taken = m_.board.take(0, c.column);
        ++v.load;
        emit(EventType::FruitCollected, v.id, taken.id, c.column, taken.color, c.time);
    }
    lastContacts_ = contacts;
}

void RuleEngine::refillIfNeeded() {
    if (m_.board.emptyInner().empty()) return;
    const RefillTiming timing{world_.timing.refillMoveTicks, world_.timing.refillWaveGapTicks};
    RefillPlan plan = planRefill(m_.board, m_.tick, timing);
    if (plan.empty()) return;
    std::string why;
    const bool ok = commitRefill(m_.board, plan, &why);
    FARM_ASSERT(ok, "planned refill failed validation: " + why);
    emit(EventType::RefillCommitted, kInvalidId, static_cast<int>(plan.moves.size()));
    refills_.push_back(std::move(plan));
}

bool RuleEngine::quiescent() const {
    if (!m_.pending.empty() || !m_.board.settled(m_.tick)) return false;
    for (const auto& v : m_.vehicles)
        if (v.moving()) return false;
    return true;
}

std::vector<VehicleId> RuleEngine::parkedUseful() const {
    std::vector<VehicleId> out;
    for (const auto& v : m_.vehicles)
        if (v.state == VehicleState::Parked && m_.board.innerHasColor(v.color)) out.push_back(v.id);
    return out;
}

bool RuleEngine::deadlocked() const {
    // RULES.md fail rule, checked only at rest:
    //  (1) no lot car can leave, or the quota is full; and
    //  (2) none of the waiting cars (stalls, stash) has a color on the current inner ring.
    bool lotCanGo = false;
    if (m_.slots.hasFree())
        for (const auto& pc : m_.lot.cars())
            if (m_.lot.canExit(pc.id)) { lotCanGo = true; break; }
    bool waitingUseful = !parkedUseful().empty();
    if (m_.stash != kInvalidId && m_.slots.hasFree() &&
        m_.board.innerHasColor(m_.vehicles[static_cast<size_t>(m_.stash)].color))
        waitingUseful = true;
    return !lotCanGo && !waitingUseful;
}

void RuleEngine::evaluateOutcome() {
    if (m_.outcome != Outcome::Playing) return;
    if (m_.board.cleared()) {
        m_.outcome = Outcome::Win;
        emit(EventType::OutcomeChanged, kInvalidId, static_cast<int>(m_.outcome));
        return;
    }
    if (quiescent() && deadlocked()) {
        m_.outcome = Outcome::Fail;
        emit(EventType::OutcomeChanged, kInvalidId, static_cast<int>(m_.outcome));
    }
}

void RuleEngine::step() {
    // 1. commands for this tick, in submission order
    std::vector<Command> now, later;
    for (const auto& c : m_.pending) (c.tick <= m_.tick ? now : later).push_back(c);
    m_.pending = std::move(later);
    for (const auto& c : now) apply(c);

    // 2. movement
    std::vector<Contact> contacts;
    bool loopExited = false;
    moveTrack(contacts, loopExited);
    moveRoutes();

    // 3. contacts in exact time order, 4. end of a round -> refill
    resolveContacts(contacts);
    if (loopExited) refillIfNeeded();

    m_.peakQuota = std::max(m_.peakQuota, m_.slots.used());
    ++m_.tick;
    // 5. outcome (evaluated on the state at the end of the tick)
    evaluateOutcome();
}

void RuleEngine::run(int ticks) {
    for (int i = 0; i < ticks; ++i) step();
}

int RuleEngine::runUntilQuiet(int maxTicks) {
    const Outcome before = m_.outcome;
    int n = 0;
    while (n < maxTicks) {
        step();
        ++n;
        if (m_.outcome != before || quiescent()) break;
    }
    return n;
}

} // namespace farm
