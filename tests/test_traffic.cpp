// D15: traffic stress test. Cars are dispatched and re-sent as fast as the rules allow (random
// legal actions, several seeds, 7 quotas); every tick, no two car bodies may overlap and the
// traffic must never lock up (cars that want to move must eventually move).
#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>

#include "core/common/Obb.h"
#include "core/common/Rng.h"
#include "core/game/RuleEngine.h"

using namespace farm;


namespace {
const std::string kAssets = FARM2_ASSET_DIR;

// Car body on screen (layout.json carSize), shrunk by 2 px per side: touching is not overlapping.
Obb body(const RuleEngine& e, const Vehicle& v) {
    const World& w = e.world();
    if (v.state == VehicleState::InParking) {  // the lot footprint
        const ParkingCar& c = v.lotPose;
        const bool vertical = c.dir == Dir4::Up;
        const float hc = w.layout.halfCell();
        return {w.net.lotCarCenter(c), vertical ? Vec2f{0, -1} : Vec2f{1, 0},
                static_cast<float>(vertical ? c.height() : c.width()) * hc - 4.f,
                static_cast<float>(vertical ? c.width() : c.height()) * hc - 4.f};
    }
    return {e.position(v.id), e.heading(v.id), w.carLength(v.size) - 4.f, w.carWidth(v.size) - 4.f};
}

bool onScreenish(const RuleEngine& e, const Vehicle& v) {
    return v.state != VehicleState::Gone && v.state != VehicleState::Stashed && (v.state != VehicleState::Leaving ||
                                                                                 e.position(v.id).x < 1200.f);
}

struct Stats {
    int overlaps = 0;
    int lockups = 0;
    long long ticks = 0;
    int dispatched = 0, resent = 0, maxMoving = 0;
    std::string first;
};

void runTraffic(const char* level, uint64_t seed, Stats& st) {
    std::string err;
    auto w = loadWorld(kAssets, level, &err);
    REQUIRE_MESSAGE(w.has_value(), err);
    GameModel m;
    REQUIRE(newGame(*w, m, &err));
    RuleEngine e(*w, m);
    e.submit({0, CommandType::ExpandSlots, kInvalidId});
    e.submit({0, CommandType::ExpandSlots, kInvalidId});
    Rng rng(seed);
    std::vector<float> lastS(m.vehicles.size(), -1.f);
    long long stuckSince = -1;
    for (int t = 0; t < 60 * 60 * 6 && m.outcome == Outcome::Playing; ++t) {
        // fastest play: whenever something is legal, do one random legal action (most ticks)
        if (rng.below(100) < 60) {
            std::vector<Command> legal;
            for (const auto& v : m.vehicles) {
                if (v.state == VehicleState::InParking && e.canDispatch(v.id)) legal.push_back({m.tick, CommandType::TapLotCar, v.id});
                if (v.state == VehicleState::Parked) legal.push_back({m.tick, CommandType::TapStallCar, v.id});
            }
            if (!legal.empty()) {
                const Command c = legal[rng.below(static_cast<uint32_t>(legal.size()))];
                (c.type == CommandType::TapLotCar ? st.dispatched : st.resent)++;
                e.submit(c);
            }
        }
        e.step();
        ++st.ticks;

        std::vector<const Vehicle*> live;
        int moving = 0;
        bool progressed = false, wantsToMove = false;
        for (const auto& v : m.vehicles) {
            if (!onScreenish(e, v)) continue;
            live.push_back(&v);
            if (v.moving()) {
                ++moving;
                wantsToMove = true;
                const float s = v.s + static_cast<float>(v.route) * 100000.f + static_cast<float>(v.state) * 1e6f;
                if (s != lastS[static_cast<size_t>(v.id)]) progressed = true;
                lastS[static_cast<size_t>(v.id)] = s;
            }
        }
        st.maxMoving = std::max(st.maxMoving, moving);
        for (size_t i = 0; i < live.size(); ++i)
            for (size_t j = i + 1; j < live.size(); ++j) {
                const Vehicle &a = *live[i], &b = *live[j];
                if (a.state == VehicleState::InParking && b.state == VehicleState::InParking) continue;
                if (!overlaps(body(e, a), body(e, b))) continue;
                if (std::getenv("FARM2_TRAFFIC_DUMP")) {
                    const Vec2f pa = e.position(a.id), pb = e.position(b.id);
                    std::printf("OVL %s %d %d/%d %d/%d %.0f %.0f %.0f %.0f\n", level, static_cast<int>(m.tick), static_cast<int>(a.state), static_cast<int>(a.route),
                                static_cast<int>(b.state), static_cast<int>(b.route), static_cast<double>(pa.x), static_cast<double>(pa.y),
                                static_cast<double>(pb.x), static_cast<double>(pb.y));
                }
                if (st.overlaps++ == 0)
                    st.first = std::string(level) + " seed " + std::to_string(seed) + " tick " + std::to_string(m.tick) +
                               ": #" + std::to_string(a.id) + " " + nameOf(a.state) + "/" + std::to_string(static_cast<int>(a.route)) +
                               " s=" + std::to_string(static_cast<int>(a.s)) + " vs #" + std::to_string(b.id) + " " +
                               nameOf(b.state) + "/" + std::to_string(static_cast<int>(b.route)) +
                               " s=" + std::to_string(static_cast<int>(b.s));
            }
        // lock-up: cars want to move but nobody has moved for 10 s
        if (wantsToMove && !progressed) {
            if (stuckSince < 0) stuckSince = m.tick;
            if (m.tick - stuckSince > 600) {
                ++st.lockups;
                if (std::getenv("FARM2_TRAFFIC_DUMP")) {
                    std::printf("LOCK %s seed %llu tick %lld zones:", level, static_cast<unsigned long long>(seed), static_cast<long long>(m.tick));
                    for (VehicleId z : m.zoneHolder) std::printf(" %d", z);
                    std::printf("\n");
                    for (const auto& v : m.vehicles)
                        if (v.moving()) {
                            const Vec2f p = e.position(v.id), h = e.heading(v.id);
                            std::printf("  #%d %s route %d s %.0f hold %.0f req %lld wait %d pos %.0f,%.0f h %.2f,%.2f\n", v.id, nameOf(v.state),
                                        static_cast<int>(v.route), static_cast<double>(v.s), static_cast<double>(v.holdUntil),
                                        static_cast<long long>(v.requestTick), v.waiting, static_cast<double>(p.x), static_cast<double>(p.y),
                                        static_cast<double>(h.x), static_cast<double>(h.y));
                        }
                }
                if (st.first.empty()) st.first = std::string(level) + " seed " + std::to_string(seed) + ": lock-up at tick " + std::to_string(m.tick);
                break;
            }
        } else {
            stuckSince = -1;
        }
    }
}
} // namespace

// FARM2_TRAFFIC_DUMP=1 prints every overlap and the state at a lock-up (debugging aid).
TEST_CASE("Traffic (D15): fastest random dispatch / re-send, many seeds: no overlapping cars, no lock-up") {
    for (const char* level : {"L1", "L2", "L3"}) {
        Stats st;
        for (uint64_t seed = 1; seed <= 12; ++seed) runTraffic(level, seed, st);
        MESSAGE(std::string(level) << ": " << st.ticks << " ticks, " << st.dispatched << " dispatches, " << st.resent << " re-sends, up to "
                      << st.maxMoving << " cars moving at once; overlapping ticks " << st.overlaps << ", lock-ups " << st.lockups
                      << (st.first.empty() ? "" : "; first: " + st.first));
        CHECK(st.overlaps == 0);
        CHECK(st.lockups == 0);
        CHECK(st.maxMoving >= 4);
    }
}
