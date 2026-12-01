#include "core/game/LevelConfig.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "core/common/Assert.h"
#include "core/common/Rng.h"

namespace farm {
namespace {
nlohmann::json readJson(const std::string& path) {
    std::ifstream in(path);
    return in ? nlohmann::json::parse(in, nullptr, false) : nlohmann::json(nlohmann::json::value_t::discarded);
}
} // namespace

ColorId ColorTable::find(const std::string& key) const {
    for (size_t i = 0; i < keys.size(); ++i)
        if (keys[i] == key) return static_cast<ColorId>(i);
    return kInvalidColor;
}

std::optional<ColorTable> loadColorTable(const std::string& path, std::string* error) {
    const auto j = readJson(path);
    if (j.is_discarded() || !j.contains("colors")) {
        if (error) *error = "cannot read color table " + path;
        return std::nullopt;
    }
    ColorTable t;
    for (const auto& c : j["colors"]) {
        t.keys.push_back(c.at("key").get<std::string>());
        t.fruits.push_back(c.at("fruit").get<std::string>());
        t.cars.push_back(c.at("car").get<std::string>());
    }
    return t;
}

std::vector<int> LevelConfig::fruitCountByColor(size_t colorCount) const {
    std::vector<int> n(colorCount, 0);
    for (const auto& ring : rings)
        for (ColorId c : ring) ++n.at(static_cast<size_t>(c));
    for (const auto& [c, k] : supply) n.at(static_cast<size_t>(c)) += k;
    return n;
}

std::vector<int> LevelConfig::shortestRunByColor(size_t colorCount) const {
    std::vector<int> best(colorCount, 0);
    for (const auto& ring : rings)
        for (size_t i = 0; i < ring.size();) {
            size_t k = i;
            while (k < ring.size() && ring[k] == ring[i]) ++k;  // runs do not wrap (the ring ends at the legs)
            int& b = best[static_cast<size_t>(ring[i])];
            const int n = static_cast<int>(k - i);
            b = b == 0 ? n : std::min(b, n);
            i = k;
        }
    return best;
}

std::vector<float> LevelConfig::colorUrgency(size_t colorCount) const {
    std::vector<int> firstSeen(colorCount, -1);
    int order = 0;
    for (const auto& ring : rings)
        for (ColorId c : ring)
            if (firstSeen[static_cast<size_t>(c)] < 0) firstSeen[static_cast<size_t>(c)] = order++;
    std::vector<float> u(colorCount, 0.f);
    for (size_t c = 0; c < colorCount; ++c)
        if (firstSeen[c] >= 0)
            u[c] = order <= 1 ? 1.f : 1.f - static_cast<float>(firstSeen[c]) / static_cast<float>(order - 1);
    return u;
}

std::optional<LevelConfig> loadLevelConfig(const std::string& path, const ColorTable& colors,
                                           int perRing, std::string* error) {
    auto fail = [&](const std::string& m) -> std::optional<LevelConfig> {
        if (error) *error = path + ": " + m;
        return std::nullopt;
    };
    const auto j = readJson(path);
    if (j.is_discarded()) return fail("invalid json");
    try {
        LevelConfig L;
        L.id = j.at("id").get<std::string>();
        L.name = j.value("name", L.id);
        L.seed = j.at("seed").get<uint64_t>();
        L.slots = j.value("slots", 5);
        L.timeLimitSeconds = j.value("timeLimit", 0);
        L.introHint = j.value("introHint", std::string());
        L.maxRevives = j.value("revives", 2);
        L.reviveSeconds = j.value("reviveSeconds", 30);
        // "rings": [ [["green", 6], ["yellow", 6], ...], ... ]  runs in travel order
        for (const auto& ring : j.at("rings")) {
            std::vector<ColorId> cells;
            for (const auto& run : ring) {
                const ColorId c = colors.find(run.at(0).get<std::string>());
                if (c == kInvalidColor) return fail("unknown color " + run.at(0).get<std::string>());
                cells.insert(cells.end(), static_cast<size_t>(run.at(1).get<int>()), c);
            }
            if (static_cast<int>(cells.size()) != perRing)
                return fail("ring " + std::to_string(L.rings.size()) + " has " + std::to_string(cells.size()) +
                            " fruits, layout.json perRing is " + std::to_string(perRing));
            L.rings.push_back(std::move(cells));
        }
        L.ringCount = static_cast<int>(L.rings.size());
        const auto& p = j.at("parking");
        L.parking.minDepth = p.at("minDepth").get<int>();
        L.parking.maxDepth = p.at("maxDepth").get<int>();
        L.parking.verticalChance = p.value("verticalChance", 0.35f);
        L.parking.inwardBias = p.value("inwardBias", 0.5f);
        L.parking.urgentBurial = p.value("urgentBurial", 0.f);
        L.parking.minUrgentDepth = p.value("minUrgentDepth", 1);
        L.parking.maxUrgentDepth = p.value("maxUrgentDepth", 99);
        L.parking.seed = L.seed;
        if (const auto sp = j.find("supply"); sp != j.end()) {  // D39
            for (const auto& run : sp->at("fruits")) {
                const ColorId c = colors.find(run.at(0).get<std::string>());
                if (c == kInvalidColor) return fail("supply: unknown color " + run.at(0).get<std::string>());
                L.supply.push_back({c, run.at(1).get<int>()});
            }
            L.urgentPos = sp->value("urgentPos", 0.5f);
            L.supplySeed = sp->value("seed", L.seed);
            if (sp->contains("segment")) {
                L.supplySegMin = (*sp)["segment"].at(0).get<int>();
                L.supplySegMax = (*sp)["segment"].at(1).get<int>();
            }
            if (L.supplySegMin < 1 || L.supplySegMax < L.supplySegMin) return fail("supply: bad segment lengths");
        }
        if (p.contains("mix")) {
            L.mixSmall = p["mix"].value("small", 1.f);
            L.mixMedium = p["mix"].value("medium", 2.f);
            L.mixLarge = p["mix"].value("large", 2.f);
        }
        for (size_t c = 0; c < colors.keys.size(); ++c) {
            const int n = L.fruitCountByColor(colors.keys.size())[c];
            if (n != 0 && (n % 2 != 0 || n < 4))  // capacities 4 / 6 / 8 make every even count >= 4
                return fail("color " + colors.keys[c] + " has " + std::to_string(n) + " fruits: no set of car capacities (4/6/8) fits");
        }
        return L;
    } catch (const nlohmann::json::exception& e) {
        return fail(e.what());
    }
}

std::vector<CarRequest> carsForLevel(const LevelConfig& level, size_t colorCount) {
    return carsForFruits(level.fruitCountByColor(colorCount), level.seed, level.mixSmall, level.mixMedium,
                         level.mixLarge, level.colorUrgency(colorCount), level.shortestRunByColor(colorCount));
}

std::vector<ColorId> buildSupply(const LevelConfig& level, const ParkingLot& lot, size_t colorCount, ColorId* urgentOut) {
    std::vector<int> count(colorCount, 0);
    for (const auto& [c, k] : level.supply) count[static_cast<size_t>(c)] += k;
    // the deepest buried color among the supplied ones
    std::vector<int> minDepth(colorCount, 1 << 20);
    for (const auto& [id, depth] : blockerDepths(lot)) {
        const ParkingCar* car = lot.find(id);
        if (car) minDepth[static_cast<size_t>(car->color)] = std::min(minDepth[static_cast<size_t>(car->color)], depth);
    }
    const auto urgency = level.colorUrgency(colorCount);
    ColorId urgent = kInvalidColor;
    for (size_t c = 0; c < colorCount; ++c) {
        if (count[c] == 0) continue;
        const auto u = static_cast<size_t>(urgent);
        if (urgent == kInvalidColor || minDepth[c] > minDepth[u] || (minDepth[c] == minDepth[u] && urgency[c] > urgency[u]))
            urgent = static_cast<ColorId>(c);
    }
    if (urgentOut) *urgentOut = urgent;
    // single-color segments of segMin..segMax fruits (a short rest joins the last segment)
    Rng rng(level.supplySeed ^ 0x5D9911ull);
    struct Segment { ColorId color; int n; };
    std::vector<Segment> others, urgentBlock;
    for (size_t c = 0; c < colorCount; ++c) {
        int left = count[c];
        while (left > 0) {
            int n = level.supplySegMin + static_cast<int>(rng.below(static_cast<uint32_t>(level.supplySegMax - level.supplySegMin + 1)));
            if (n >= left || left - n < level.supplySegMin) n = left;
            (static_cast<ColorId>(c) == urgent ? urgentBlock : others).push_back({static_cast<ColorId>(c), n});
            left -= n;
        }
    }
    rng.shuffle(others.begin(), others.end());
    for (size_t i = 1; i < others.size(); ++i)  // no two segments of one color in a row where avoidable
        if (others[i].color == others[i - 1].color)
            for (size_t k = i + 1; k < others.size(); ++k)
                if (others[k].color != others[i - 1].color) { std::swap(others[i], others[k]); break; }
    const float pos = std::clamp(level.urgentPos, 0.f, 1.f);
    const auto at = static_cast<std::ptrdiff_t>(std::lround(pos * static_cast<float>(others.size())));
    others.insert(others.begin() + at, urgentBlock.begin(), urgentBlock.end());
    std::vector<ColorId> out;
    for (const Segment& s : others) out.insert(out.end(), static_cast<size_t>(s.n), s.color);
    return out;
}

int urgentColorDepth(const LevelConfig& level, const ParkingLot& lot, size_t colorCount) {
    const auto urgency = level.colorUrgency(colorCount);
    const auto top = static_cast<ColorId>(std::max_element(urgency.begin(), urgency.end()) - urgency.begin());
    int best = 1 << 20;
    for (const auto& [id, depth] : blockerDepths(lot)) {
        const ParkingCar* car = lot.find(id);
        if (car && car->color == top) best = std::min(best, depth);
    }
    return best == (1 << 20) ? 0 : best;
}

std::vector<CarRequest> carsForFruits(const std::vector<int>& countByColor, uint64_t seed,
                                      float mixSmall, float mixMedium, float mixLarge,
                                      const std::vector<float>& urgencyByColor,
                                      const std::vector<int>& maxCapByColor) {
    Rng rng(seed ^ 0xC0FFEEull);
    std::vector<CarRequest> out;
    const VehicleSize sizes[3] = {VehicleSize::Small, VehicleSize::Medium, VehicleSize::Large};
    const float weights[3] = {mixSmall, mixMedium, mixLarge};
    for (size_t color = 0; color < countByColor.size(); ++color) {
        int left = countByColor[color];
        const int minCap = carSpec(VehicleSize::Small).capacity;
        FARM_ASSERT(left == 0 || left >= minCap, "a color with fewer fruits than the smallest car cannot be served");
        while (left > 0) {
            float total = 0;
            float w[3];
            for (int i = 0; i < 3; ++i) {
                const int cap = carSpec(sizes[i]).capacity;
                const int rest = left - cap;
                const bool fits = maxCapByColor.empty() || maxCapByColor[color] == 0 || cap <= maxCapByColor[color];  // D47
                w[i] = fits && (rest == 0 || rest >= minCap) ? weights[i] : 0.f;  // never leave less than one small car
                total += w[i];
            }
            FARM_ASSERT(total > 0.f, "carsForFruits: no capacity fits");
            float pick = rng.unit() * total;
            int chosen = 2;
            for (int i = 0; i < 3; ++i) {
                if (w[i] <= 0.f) continue;
                chosen = i;
                if (pick < w[i]) break;
                pick -= w[i];
            }
            const float urgency = color < urgencyByColor.size() ? urgencyByColor[color] : 0.f;
            out.push_back({sizes[chosen], static_cast<ColorId>(color), urgency});
            left -= carSpec(sizes[chosen]).capacity;
        }
    }
    return out;
}

} // namespace farm
