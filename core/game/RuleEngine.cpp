#include "core/game/RuleEngine.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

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
    m.board.setSupply(w.supply);  // D39

    m.lot = w.lot.lot;  // World: baked or generated once per level load
    if (m.lot.cars().empty()) {
        if (error) *error = "level " + w.level.id + " has no parking lot";
        return false;
    }
    m.vehicles.resize(m.lot.cars().size());
    for (const auto& pc : m.lot.cars()) {
        Vehicle& v = m.vehicles[static_cast<size_t>(pc.id)];
        v.id = pc.id;
        v.size = pc.size;
        v.color = pc.color;
        v.capacity = carSpec(pc.size).capacity;
        v.lotPose = pc;
    }
    m.timeLeft = w.level.timeLimitSeconds > 0 ? static_cast<Tick>(w.level.timeLimitSeconds) * kTicksPerSecond : -1;
    m.slots = SlotManager(w.level.slots, w.layout.stallMax);
    m.zoneHolder.assign(w.net.conflictZones().size(), kInvalidId);
    return true;
}

// ---------------------------------------------------------------------------------------------

RuleEngine::RuleEngine(const World& world, GameModel& model) : world_(world), m_(model) { rebuildRoutes(); }

void RuleEngine::rebuildRoutes() {
    routes_.assign(m_.vehicles.size(), Route{});
    zoneSpans_.assign(m_.vehicles.size(), {});
    if (m_.zoneHolder.size() != world_.net.conflictZones().size())
        m_.zoneHolder.assign(world_.net.conflictZones().size(), kInvalidId);
    for (auto& v : m_.vehicles) {
        const auto kind = v.route;
        if (kind != RouteKind::None) {
            const Vehicle saved = v;  // startRoute resets the progress fields
            startRoute(v, kind);
            v.s = saved.s;
            v.waiting = saved.waiting;
            v.holdUntil = saved.holdUntil;
            v.requestTick = saved.requestTick;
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
        case RouteKind::Lift: r = n.lift(v.liftFrom); break;
        case RouteKind::None: break;
    }
    if (routes_.size() < m_.vehicles.size()) routes_.resize(m_.vehicles.size());
    routes_[static_cast<size_t>(v.id)] = std::move(r);
    v.route = kind;
    v.s = 0.f;
    v.waiting = false;
    v.requestTick = -1;
    computeZoneSpans(v.id);
    // Reversing out of a stall moves against the lane's flow: every zone the manoeuvre touches
    // (until the car has driven back past them) is reserved at once before it starts, so a car
    // never holds a zone while waiting for one behind it (no circular wait).
    v.holdUntil = 0.f;
    const Route& rt = routes_[static_cast<size_t>(v.id)];
    if (rt.reverseEnd > 0.f)
        for (const auto& sp : zoneSpans_[static_cast<size_t>(v.id)])
            if (sp.sIn <= rt.reverseEnd) v.holdUntil = std::max(v.holdUntil, sp.sOut);
}

bool RuleEngine::airborne(VehicleId id) const {
    const Vehicle& v = m_.vehicles.at(static_cast<size_t>(id));
    return v.route == RouteKind::Lift && v.s < routes_[static_cast<size_t>(id)].airEnd;
}

Obb RuleEngine::body(const Vehicle& v, Vec2f pos, Vec2f heading, float grow) const {
    return {pos, heading, world_.carLength(v.size) + 2.f * grow, world_.carWidth(v.size) + 2.f * grow};
}

Obb RuleEngine::body(VehicleId id) const {
    return body(m_.vehicles.at(static_cast<size_t>(id)), position(id), heading(id));
}

void RuleEngine::computeZoneSpans(VehicleId id) {
    if (zoneSpans_.size() < m_.vehicles.size()) zoneSpans_.resize(m_.vehicles.size());
    auto& spans = zoneSpans_[static_cast<size_t>(id)];
    spans.clear();
    const Vehicle& v = m_.vehicles[static_cast<size_t>(id)];
    const Route& r = routes_[static_cast<size_t>(id)];
    const auto& zones = world_.net.conflictZones();
    const float step = 3.f, len = r.path.length();
    std::vector<int> open(zones.size(), -1);  // index into spans of the zone's open interval
    for (float s = r.airEnd;; s = std::min(len, s + step)) {  // in the air nothing conflicts
        const Obb b = body(v, r.path.positionAt(s), r.headingAt(s), world_.layout.conflictMargin);
        for (size_t z = 0; z < zones.size(); ++z) {
            const bool in = overlaps(b, rectObb(zones[z].x0, zones[z].y0, zones[z].x1, zones[z].y1));
            if (in && open[z] < 0) {
                open[z] = static_cast<int>(spans.size());
                spans.push_back({static_cast<int>(z), s, s});
            } else if (in) {
                spans[static_cast<size_t>(open[z])].sOut = s;
            } else {
                open[z] = -1;
            }
        }
        if (s >= len) break;
    }
    // One interval per zone, from the first touch to the last: a car keeps a zone it will touch
    // again (a turning car's tail swinging back), it never has to win it back.
    std::vector<ZoneSpan> merged;
    for (const auto& sp : spans) {
        auto it = std::find_if(merged.begin(), merged.end(), [&](const ZoneSpan& m) { return m.zone == sp.zone; });
        if (it == merged.end()) merged.push_back(sp);
        else { it->sIn = std::min(it->sIn, sp.sIn); it->sOut = std::max(it->sOut, sp.sOut); }
    }
    spans = std::move(merged);
}

std::vector<int> RuleEngine::zonesOn(VehicleId id, float a, float b) const {
    std::vector<int> out;
    for (const auto& sp : zoneSpans_[static_cast<size_t>(id)])
        if (sp.sIn <= b && sp.sOut >= a && std::find(out.begin(), out.end(), sp.zone) == out.end()) out.push_back(sp.zone);
    return out;
}

float RuleEngine::nextUnheldZoneS(VehicleId id, float from, float to) const {
    float first = 1e30f;
    for (const auto& sp : zoneSpans_[static_cast<size_t>(id)])
        if (sp.sOut >= from && sp.sIn <= to && m_.zoneHolder[static_cast<size_t>(sp.zone)] != id)
            first = std::min(first, std::max(from, sp.sIn));
    return first;
}

void RuleEngine::releaseZones(Vehicle& v, bool all) {
    // keep: zones under the body (and the reversing window), plus reserved zones still ahead
    std::vector<int> keep = all ? std::vector<int>{} : zonesOn(v.id, v.s, std::max(v.s, v.holdUntil));
    if (!all)
        for (const auto& sp : zoneSpans_[static_cast<size_t>(v.id)])
            if (sp.sIn > v.s && m_.zoneHolder[static_cast<size_t>(sp.zone)] == v.id) keep.push_back(sp.zone);
    for (size_t z = 0; z < m_.zoneHolder.size(); ++z)
        if (m_.zoneHolder[z] == v.id && std::find(keep.begin(), keep.end(), static_cast<int>(z)) == keep.end())
            m_.zoneHolder[z] = kInvalidId;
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
        case VehicleState::Stashed: return world_.net.stashPoint();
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
        case VehicleState::Stashed: return {1, 0};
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
    // Props may also rescue a failed game (the fail panel offers them): a successful prop puts the
    // game back into play; the fail rule is evaluated again at the next rest point.
    // A timeout is not rescued by props: only the revive (+time) undoes it.
    const bool propOk = m_.propsAllowed();
    auto rescue = [&]() {
        if (m_.outcome != Outcome::Fail) return;
        m_.outcome = Outcome::Playing;
        m_.failCause = FailCause::None;
        emit(EventType::OutcomeChanged, kInvalidId, static_cast<int>(m_.outcome));
    };
    switch (c.type) {
        case CommandType::TapLotCar: {
            Vehicle* v = vehicle(c.target);
            if (!playing || !v || v->state != VehicleState::InParking) { emit(EventType::NotWaiting, c.target); return; }
            const auto blockers = m_.lot.blockers(v->id);
            if (!blockers.empty()) { bumpBlocked(*v, blockers); return; }  // checked before the quota
            if (!m_.slots.hasFree()) { emit(EventType::SlotsFull, v->id); return; }
            v->stall = m_.slots.reserve(v->id);  // quota taken now, bound to a stall
            // D15: the car stays in the lot grid until its body has left its own spot, so the
            // cars it still physically blocks keep bumping instead of driving into it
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
            v->liftFrom = world_.net.stashPoint();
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
            // D40: up to maxRevives per game, shared by both fail causes: timeout -> +reviveSeconds,
            // deadlock -> +1 slot (refused when every stall is already open: it would not help)
            if (m_.outcome != Outcome::Fail || m_.stats.revives >= world_.level.maxRevives) return;
            if (m_.failCause == FailCause::Timeout) {
                m_.timeLeft += static_cast<Tick>(world_.level.reviveSeconds) * kTicksPerSecond;
            } else {
                if (!m_.slots.expand()) return;
                emit(EventType::QuotaChanged, kInvalidId, m_.slots.used(), m_.slots.capacity());
            }
            m_.outcome = Outcome::Playing;
            m_.failCause = FailCause::None;
            ++m_.stats.revives;
            emit(EventType::OutcomeChanged, kInvalidId, static_cast<int>(m_.outcome));
            break;
        case CommandType::PropUfo: {
            Vehicle* v = vehicle(c.target);
            if (!propOk || !v || v->state != VehicleState::InParking) { emit(EventType::NotWaiting, c.target); return; }
            if (!m_.slots.hasFree()) { emit(EventType::SlotsFull, v->id); return; }
            emit(EventType::PropUsed, v->id, 0);
            v->stall = m_.slots.reserve(v->id);  // still takes a quota
            m_.lot.remove(v->id);                // lifted over the blockers
            v->liftFrom = world_.net.lotCarCenter(v->lotPose);
            startRoute(*v, RouteKind::Lift);
            setState(*v, VehicleState::ToEntrance);
            emit(EventType::Dispatched, v->id, v->stall);
            emit(EventType::QuotaChanged, kInvalidId, m_.slots.used(), m_.slots.capacity());
            ++m_.stats.propsUsed;
            rescue();
            break;
        }
        case CommandType::PropClaw: {
            Vehicle* v = vehicle(c.target);
            if (!propOk || !v || v->state != VehicleState::Parked || m_.stash != kInvalidId) {
                emit(EventType::NotWaiting, c.target);
                return;
            }
            emit(EventType::PropUsed, v->id, 1);
            setState(*v, VehicleState::Stashed);
            release(*v);  // the stash does not count against the quota
            m_.stash = v->id;
            emit(EventType::StashChanged, v->id, v->id);
            emit(EventType::QuotaChanged, kInvalidId, m_.slots.used(), m_.slots.capacity());
            ++m_.stats.propsUsed;
            rescue();
            break;
        }
        case CommandType::PropShuffle: {
            if (!propOk) return;
            // permute colors among lot cars of the same size: every color keeps its capacity sum
            for (VehicleSize size : {VehicleSize::Small, VehicleSize::Medium, VehicleSize::Large}) {
                std::vector<VehicleId> ids;
                for (const auto& pc : m_.lot.cars())  // parked ones only (not a car pulling out)
                    if (pc.size == size && m_.vehicles[static_cast<size_t>(pc.id)].state == VehicleState::InParking)
                        ids.push_back(pc.id);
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
            emit(EventType::PropUsed, kInvalidId, 2);
            emit(EventType::LotShuffled);
            ++m_.stats.propsUsed;
            rescue();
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
        const float s0 = v->s;
        float s1 = std::max(s0, limit);
        if (s1 > s0) {  // D15: on curves (the Ω neck) the arc gap is not enough; check the bodies
            const TrackPath& t = net.track();
            const Vec2f from = t.positionAt(s0);
            for (; s1 > s0; s1 = std::max(s0, s1 - 1.5f)) {
                const Vec2f pos = t.positionAt(s1);
                const Vec2f d = pos - from;
                if (!bodyBlocked(*v, from, pos, t.tangentAt(s1), d.lengthSq() > 1e-6f ? d.normalized() : t.tangentAt(s1))) break;
                if (s1 - 1.5f <= s0) { s1 = s0; break; }
            }
        }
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

bool RuleEngine::bodyBlocked(const Vehicle& v, Vec2f from, Vec2f pos, Vec2f heading, Vec2f moveDir) const {
    // The body grown by the bumper gap along its length (and a little sideways). A move is
    // refused when it would newly touch another moving car, or get closer to one it already
    // touches; moving away is always allowed (a turning car's swinging tail counts too).
    (void)moveDir;
    // Lengthwise the bumper gap is added; sideways the bodies are trimmed by 2 px a side, as
    // neighbouring rows in the lot are a car width apart (cars side by side never "touch").
    auto grown = [&](Vec2f p, Vec2f h) {
        Obb o = body(v, p, h);
        o.length += 2.f * world_.timing.minGap;
        o.width -= 4.f;
        return o;
    };
    const Obb next = grown(pos, heading);
    const Vec2f curHeading = this->heading(v.id);
    const float reach = len(v) * 0.5f + world_.timing.minGap + 4.f;
    for (const auto& u : m_.vehicles) {
        if (u.id == v.id || !u.moving()) continue;
        // a dispatched car that has not moved yet still stands in its lot spot like a parked car;
        // a car in the air (UFO / claw) is above everything
        if (u.route == RouteKind::LotExit && u.s <= 0.f) continue;
        if (airborne(u.id)) continue;
        const Vec2f pu = position(u.id);
        const float r = reach + len(u) * 0.5f;
        if ((pu - pos).lengthSq() > r * r) continue;
        Obb other = body(u.id);
        other.width -= 4.f;
        if (!overlaps(next, other)) continue;
        if (!overlaps(grown(from, curHeading), other)) return true;          // would newly touch
        if ((pu - pos).lengthSq() < (pu - from).lengthSq()) return true;    // would get closer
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
    // and no car body (track, or another route ending here) right at the merge pose
    const TrackPath& t = world_.net.track();
    Obb me = body(v, t.positionAt(join), t.tangentAt(join));
    me.length += 2.f * world_.timing.minGap;
    for (const auto& u : m_.vehicles)
        if (u.id != v.id && u.moving() && !airborne(u.id) && overlaps(me, body(u.id))) return false;
    return true;
}

// Off-track routes (D15). Two mechanisms, both evaluated inside the tick:
//  - conflict zones: before its body (grown by the zone margin) enters a zone, a car reserves
//    every zone it lacks on [s, max(target, holdUntil)] at once; if any is held by another car
//    it reserves nothing and stops short of the first zone it does not hold. Requests are served
//    in request order: waiting since the earliest tick first, then the lower vehicle id.
//  - body check: a car only advances as far as its body (plus the bumper gap) stays clear of
//    every moving car ahead of it (following on the lane, the corridors, inside the lot).
void RuleEngine::moveRoutes() {
    std::vector<Vehicle*> movers;
    for (auto& v : m_.vehicles)
        if (v.state == VehicleState::ToEntrance || v.state == VehicleState::ToSlot) movers.push_back(&v);
    const Tick now = m_.tick;
    std::sort(movers.begin(), movers.end(), [now](const Vehicle* a, const Vehicle* b) {
        const Tick ka = a->requestTick < 0 ? now : a->requestTick, kb = b->requestTick < 0 ? now : b->requestTick;
        return ka != kb ? ka < kb : a->id < b->id;
    });
    for (Vehicle* v : movers) {
        const Route& r = routes_[static_cast<size_t>(v->id)];
        const float len = r.path.length();
        if (v->state == VehicleState::ToEntrance && v->s >= len - 1e-3f) {
            v->waiting = !mergeGapFree(*v);
            if (!v->waiting) {
                releaseZones(*v, true);
                v->route = RouteKind::None;
                v->s = world_.net.joinS();
                v->holdUntil = 0.f;
                v->requestTick = -1;
                ++v->laps;
                setState(*v, VehicleState::OnTrack);
                emit(EventType::Merged, v->id);
            }
            continue;
        }
        const float speed = v->s < r.reverseEnd ? world_.timing.reverseSpeed : world_.timing.offTrackSpeed;
        float target = std::min(v->s + speed, len);

        // Conflict zones: all missing ones at once, or none. Global order (no circular wait):
        // zones are numbered left to right and traffic flows left, so a car may only ever WAIT
        // for zones numbered below every zone it holds. Any zone with a higher number that the
        // route will still touch later is therefore reserved together with the current ones.
        const float holdTo = std::max(target, v->holdUntil);
        bool missing = false, available = true;
        std::vector<int> need = zonesOn(v->id, v->s, holdTo);
        int lowest = 1 << 30;
        for (int z : need) lowest = std::min(lowest, z);
        for (size_t z = 0; z < m_.zoneHolder.size(); ++z)
            if (m_.zoneHolder[z] == v->id) lowest = std::min(lowest, static_cast<int>(z));
        for (const auto& sp : zoneSpans_[static_cast<size_t>(v->id)])
            if (sp.sIn > v->s && sp.zone > lowest && std::find(need.begin(), need.end(), sp.zone) == need.end())
                need.push_back(sp.zone);
        for (int z : need) {
            const VehicleId h = m_.zoneHolder[static_cast<size_t>(z)];
            if (h != v->id) {
                missing = true;
                if (h != kInvalidId) available = false;
            }
        }
        if (missing && available) {
            for (int z : need) m_.zoneHolder[static_cast<size_t>(z)] = v->id;
            v->requestTick = -1;
        } else if (missing) {
            if (v->requestTick < 0) v->requestTick = now;
            target = std::min(target, nextUnheldZoneS(v->id, v->s, holdTo) - 0.5f);
            if (target <= v->s) continue;  // wait outside the zone
        }

        // body check: back off in small steps until the new pose is clear (in the air nothing
        // is in the way; the landing pose is checked like any other)
        const Vec2f from = r.path.positionAt(v->s);
        float s = target;
        for (; s > v->s && s >= r.airEnd; s -= 1.5f) {
            const Vec2f pos = r.path.positionAt(s);
            Vec2f dir = pos - from;
            dir = dir.lengthSq() > 1e-6f ? dir.normalized() : r.path.tangentAt(s) * (s < r.reverseEnd ? -1.f : 1.f);
            if (!bodyBlocked(*v, from, pos, r.headingAt(s), dir)) break;
        }
        if (s <= v->s) continue;
        v->s = s;
        releaseZones(*v, false);
        if (v->route == RouteKind::LotExit && m_.lot.contains(v->id)) {  // left its spot: free the grid
            const ParkingCar& pc = v->lotPose;
            const Vec2f a = world_.net.lotCellToScreen(static_cast<float>(pc.x), static_cast<float>(pc.y));
            const Vec2f b = world_.net.lotCellToScreen(static_cast<float>(pc.x + pc.width()), static_cast<float>(pc.y + pc.height()));
            if (!overlaps(body(v->id), rectObb(a.x, a.y, b.x, b.y))) m_.lot.remove(v->id);
        }
        if (v->state == VehicleState::ToSlot && v->s >= len - 1e-3f) {
            releaseZones(*v, true);  // parked cars hold no zone
            v->route = RouteKind::None;
            v->holdUntil = 0.f;
            v->requestTick = -1;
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
    const RefillTiming timing{world_.timing.refillMoveTicks, world_.timing.refillWaveGapTicks, world_.timing.supplyMoveTicks};
    RefillPlan plan = planRefill(m_.board, m_.tick, timing);
    if (plan.empty()) return;
    std::string why;
    const bool ok = commitRefill(m_.board, plan, &why);
    FARM_ASSERT(ok, "planned refill failed validation: " + why);
    int fromSupply = 0;
    int alongRing = 0;
    for (const auto& m : plan.moves) {
        fromSupply += m.fromSupply ? 1 : 0;
        alongRing += m.alongRing ? 1 : 0;
    }
    emit(EventType::RefillCommitted, kInvalidId, static_cast<int>(plan.moves.size()), fromSupply, alongRing);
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

void RuleEngine::bumpBlocked(Vehicle& v, const std::vector<VehicleId>& blockers) {
    // The car bounces off its blocker and stays parked. D40: the tap costs nothing but time
    // (the hearts rule of D27 is gone). A repeated tap while it still bounces keeps the bounce.
    const bool repeat = m_.tick < v.bumpUntil;
    if (!repeat) v.bumpUntil = m_.tick + world_.timing.bumpTicks;
    // the view drives toward a parked blocker if there is one
    VehicleId shown = blockers.front();
    for (VehicleId b : blockers)
        if (m_.vehicles[static_cast<size_t>(b)].state == VehicleState::InParking) { shown = b; break; }
    emit(EventType::Bumped, v.id, shown, 0, repeat ? 1 : 0);
}

void RuleEngine::evaluateOutcome() {
    if (m_.outcome != Outcome::Playing) return;
    if (m_.board.cleared()) {
        m_.outcome = Outcome::Win;
        emit(EventType::OutcomeChanged, kInvalidId, static_cast<int>(m_.outcome));
        return;
    }
    if (m_.timeLeft == 0) {  // D40: at once, unlike the deadlock (cars already driving keep driving)
        m_.outcome = Outcome::Fail;
        m_.failCause = FailCause::Timeout;
        emit(EventType::OutcomeChanged, kInvalidId, static_cast<int>(m_.outcome), static_cast<int>(m_.failCause));
        return;
    }
    if (quiescent() && deadlocked()) {
        m_.outcome = Outcome::Fail;
        m_.failCause = FailCause::Deadlock;
        emit(EventType::OutcomeChanged, kInvalidId, static_cast<int>(m_.outcome), static_cast<int>(m_.failCause));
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
    // 5. time limit (D40), then the outcome (evaluated on the state at the end of the tick)
    if (m_.outcome == Outcome::Playing && m_.timeLeft > 0) {
        --m_.timeLeft;
        // D44: one notification per whole second in the last 10 s (the view's countdown tick sound)
        if (m_.timeLeft > 0 && m_.timeLeft % kTicksPerSecond == 0 && m_.timeLeft <= 10 * kTicksPerSecond)
            emit(EventType::TimerTick, kInvalidId, static_cast<int>(m_.timeLeft / kTicksPerSecond));
    }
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
