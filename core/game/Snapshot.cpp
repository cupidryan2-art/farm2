#include "core/game/Snapshot.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "core/common/Hash.h"

namespace farm {
namespace {
using nlohmann::json;

json carJson(const ParkingCar& c) {
    return {{"id", c.id}, {"size", static_cast<int>(c.size)}, {"color", c.color}, {"dir", static_cast<int>(c.dir)},
            {"x", c.x}, {"y", c.y}};
}
ParkingCar carFrom(const json& j) {
    ParkingCar c;
    c.id = j.at("id").get<VehicleId>();
    c.size = static_cast<VehicleSize>(j.at("size").get<int>());
    c.color = j.at("color").get<ColorId>();
    c.dir = static_cast<Dir4>(j.at("dir").get<int>());
    c.x = j.at("x").get<int>();
    c.y = j.at("y").get<int>();
    return c;
}
uint32_t bits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, sizeof u);
    return u;
}
} // namespace

json commandToJson(const Command& c) {
    return {{"tick", c.tick}, {"type", nameOf(c.type)}, {"target", c.target}};
}

std::optional<Command> commandFromJson(const json& j) {
    Command c;
    c.tick = j.at("tick").get<Tick>();
    c.target = j.at("target").get<VehicleId>();
    const std::string t = j.at("type").get<std::string>();
    for (int i = 0; i <= static_cast<int>(CommandType::PropShuffle); ++i)
        if (t == nameOf(static_cast<CommandType>(i))) {
            c.type = static_cast<CommandType>(i);
            return c;
        }
    return std::nullopt;
}

json saveSnapshot(const GameModel& m) {
    json j;
    j["version"] = 4;  // 2: hearts, failCause, per-car bumpUntil; 3: results stats; 4: timeLeft, no hearts (D40)
    j["level"] = m.levelId;
    j["tick"] = m.tick;
    const auto rs = m.rng.state();
    j["rng"] = {rs[0], rs[1], rs[2], rs[3]};
    json board;
    board["rings"] = m.board.ringCount();
    board["perRing"] = m.board.perRing();
    board["nextId"] = m.board.nextId();
    json cells = json::array();
    for (int r = 0; r < m.board.ringCount(); ++r)
        for (int k = 0; k < m.board.perRing(); ++k) {
            const Fruit& f = m.board.at(r, k);
            cells.push_back(f.valid() ? json{f.id, f.color, f.readyTick} : json(nullptr));
        }
    board["cells"] = cells;
    board["supply"] = m.board.supply();  // D39
    board["supplyTaken"] = m.board.supplyTaken();
    j["board"] = board;
    json lot;
    lot["cols"] = m.lot.cols();
    lot["rows"] = m.lot.rows();
    lot["cars"] = json::array();
    for (const auto& c : m.lot.cars()) lot["cars"].push_back(carJson(c));
    j["lot"] = lot;
    j["vehicles"] = json::array();
    for (const auto& v : m.vehicles)
        j["vehicles"].push_back({{"id", v.id}, {"size", static_cast<int>(v.size)}, {"color", v.color},
                                 {"capacity", v.capacity}, {"load", v.load}, {"state", nameOf(v.state)},
                                 {"route", static_cast<int>(v.route)}, {"stall", v.stall}, {"lotPose", carJson(v.lotPose)},
                                 {"s", v.s}, {"laps", v.laps}, {"waiting", v.waiting},
                                 {"holdUntil", v.holdUntil}, {"requestTick", v.requestTick},
                                 {"liftFrom", {v.liftFrom.x, v.liftFrom.y}}, {"bumpUntil", v.bumpUntil}});
    j["zoneHolder"] = m.zoneHolder;
    j["slots"] = {{"capacity", m.slots.capacity()}, {"stalls", m.slots.stalls()}};
    j["stash"] = m.stash;
    j["outcome"] = static_cast<int>(m.outcome);
    j["failCause"] = nameOf(m.failCause);
    j["timeLeft"] = m.timeLeft;
    j["peakQuota"] = m.peakQuota;
    j["stats"] = {{"propsUsed", m.stats.propsUsed}, {"revives", m.stats.revives}};
    j["pending"] = json::array();
    for (const auto& c : m.pending) j["pending"].push_back(commandToJson(c));
    return j;
}

bool loadSnapshot(const json& j, GameModel& out, std::string* error) {
    try {
        GameModel m;
        m.levelId = j.at("level").get<std::string>();
        m.tick = j.at("tick").get<Tick>();
        const auto& r = j.at("rng");
        m.rng.setState({r[0].get<uint32_t>(), r[1].get<uint32_t>(), r[2].get<uint32_t>(), r[3].get<uint32_t>()});
        const auto& b = j.at("board");
        m.board = BoardModel(b.at("rings").get<int>(), b.at("perRing").get<int>());
        const auto& cells = b.at("cells");
        for (int rr = 0; rr < m.board.ringCount(); ++rr)
            for (int k = 0; k < m.board.perRing(); ++k) {
                const auto& c = cells.at(static_cast<size_t>(rr * m.board.perRing() + k));
                if (!c.is_null()) m.board.put(rr, k, Fruit{c[0].get<BlockId>(), c[1].get<ColorId>(), c[2].get<Tick>()});
            }
        m.board.setNextId(b.at("nextId").get<BlockId>());
        if (b.contains("supply"))  // D39 (older saves: no pool)
            m.board.setSupply(b.at("supply").get<std::vector<ColorId>>(), b.value("supplyTaken", 0));
        const auto& l = j.at("lot");
        m.lot = ParkingLot(l.at("cols").get<int>(), l.at("rows").get<int>());
        for (const auto& c : l.at("cars")) m.lot.place(carFrom(c));
        for (const auto& vj : j.at("vehicles")) {
            Vehicle v;
            v.id = vj.at("id").get<VehicleId>();
            v.size = static_cast<VehicleSize>(vj.at("size").get<int>());
            v.color = vj.at("color").get<ColorId>();
            v.capacity = vj.at("capacity").get<int>();
            v.load = vj.at("load").get<int>();
            const std::string st = vj.at("state").get<std::string>();
            for (int i = 0; i <= static_cast<int>(VehicleState::Stashed); ++i)
                if (st == nameOf(static_cast<VehicleState>(i))) v.state = static_cast<VehicleState>(i);
            v.route = static_cast<RouteKind>(vj.at("route").get<int>());
            v.stall = vj.at("stall").get<int>();
            v.lotPose = carFrom(vj.at("lotPose"));
            v.s = vj.at("s").get<float>();
            v.laps = vj.at("laps").get<int>();
            v.waiting = vj.at("waiting").get<bool>();
            v.holdUntil = vj.value("holdUntil", 0.f);
            v.requestTick = vj.value("requestTick", Tick{-1});
            v.bumpUntil = vj.value("bumpUntil", Tick{-1});
            if (vj.contains("liftFrom")) v.liftFrom = {vj["liftFrom"][0].get<float>(), vj["liftFrom"][1].get<float>()};
            m.vehicles.push_back(v);
        }
        const auto& s = j.at("slots");
        m.slots.restore(s.at("capacity").get<int>(), s.at("stalls").get<std::vector<VehicleId>>());
        m.zoneHolder = j.value("zoneHolder", std::vector<VehicleId>{});
        m.stash = j.at("stash").get<VehicleId>();
        m.outcome = static_cast<Outcome>(j.at("outcome").get<int>());
        // version < 4 (hearts rule, no time limit): no timer; a hearts fail loads as a deadlock
        m.timeLeft = j.value("timeLeft", Tick{-1});
        const std::string fc = j.value("failCause", std::string("None"));
        m.failCause = m.outcome == Outcome::Fail ? FailCause::Deadlock : FailCause::None;  // v1: only deadlocks
        for (int i = 0; i <= static_cast<int>(FailCause::Timeout); ++i)
            if (fc == nameOf(static_cast<FailCause>(i)) && j.contains("failCause")) m.failCause = static_cast<FailCause>(i);
        m.peakQuota = j.at("peakQuota").get<int>();
        if (const auto st = j.find("stats"); st != j.end()) {  // version < 3: no stats (0)
            m.stats.propsUsed = st->value("propsUsed", 0);
            m.stats.revives = st->value("revives", 0);
        } else if (j.value("reviveUsed", false)) {
            m.stats.revives = 1;  // version < 3: the one revive (the revive limit counts it)
        }
        for (const auto& c : j.at("pending")) {
            auto cmd = commandFromJson(c);
            if (!cmd) throw std::runtime_error("bad pending command");
            m.pending.push_back(*cmd);
        }
        out = std::move(m);
        return true;
    } catch (const std::exception& e) {
        if (error) *error = std::string("snapshot: ") + e.what();
        return false;
    }
}

uint64_t stateHash(const GameModel& m) {
    Hasher h;
    h.addString(m.levelId).add(m.tick);
    for (uint32_t x : m.rng.state()) h.add(x);
    h.add(m.board.hash(true)).add(m.board.nextId());
    for (const auto& c : m.lot.cars())
        h.add(c.id).add(static_cast<int>(c.size)).add(c.color).add(static_cast<int>(c.dir)).add(c.x).add(c.y);
    for (const auto& v : m.vehicles)
        h.add(v.id).add(v.color).add(v.load).add(static_cast<int>(v.state)).add(static_cast<int>(v.route)).add(v.stall)
            .add(bits(v.s)).add(v.laps).add(v.waiting).add(bits(v.holdUntil)).add(v.requestTick)
            .add(bits(v.liftFrom.x)).add(bits(v.liftFrom.y)).add(v.bumpUntil);
    for (VehicleId z : m.zoneHolder) h.add(z);
    h.add(m.slots.capacity());
    for (VehicleId s : m.slots.stalls()) h.add(s);
    h.add(m.stash).add(static_cast<int>(m.outcome)).add(static_cast<int>(m.failCause)).add(m.timeLeft)
        .add(m.peakQuota).add(m.stats.propsUsed).add(m.stats.revives);
    for (const auto& c : m.pending) h.add(c.tick).add(static_cast<int>(c.type)).add(c.target);
    return h.value();
}

json replayToJson(const Replay& r) {
    json j{{"level", r.level}, {"commands", json::array()}};
    for (const auto& c : r.commands) j["commands"].push_back(commandToJson(c));
    return j;
}

std::optional<Replay> replayFromJson(const json& j, std::string* error) {
    try {
        Replay r;
        r.level = j.at("level").get<std::string>();
        for (const auto& c : j.at("commands")) {
            auto cmd = commandFromJson(c);
            if (!cmd) throw std::runtime_error("bad command");
            r.commands.push_back(*cmd);
        }
        return r;
    } catch (const std::exception& e) {
        if (error) *error = std::string("replay: ") + e.what();
        return std::nullopt;
    }
}

} // namespace farm
