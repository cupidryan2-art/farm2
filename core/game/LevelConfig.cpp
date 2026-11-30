#include "core/game/LevelConfig.h"

#include <algorithm>
#include <fstream>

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
    return n;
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
        if (p.contains("mix")) {
            L.mixSmall = p["mix"].value("small", 1.f);
            L.mixMedium = p["mix"].value("medium", 2.f);
            L.mixLarge = p["mix"].value("large", 2.f);
        }
        for (size_t c = 0; c < colors.keys.size(); ++c) {
            const int n = L.fruitCountByColor(colors.keys.size())[c];
            if (n == 1) return fail("color " + colors.keys[c] + " has exactly 1 fruit: no car capacity fits");
        }
        return L;
    } catch (const nlohmann::json::exception& e) {
        return fail(e.what());
    }
}

std::vector<CarRequest> carsForLevel(const LevelConfig& level, size_t colorCount) {
    return carsForFruits(level.fruitCountByColor(colorCount), level.seed, level.mixSmall, level.mixMedium,
                         level.mixLarge, level.colorUrgency(colorCount));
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
                                      const std::vector<float>& urgencyByColor) {
    Rng rng(seed ^ 0xC0FFEEull);
    std::vector<CarRequest> out;
    const VehicleSize sizes[3] = {VehicleSize::Small, VehicleSize::Medium, VehicleSize::Large};
    const float weights[3] = {mixSmall, mixMedium, mixLarge};
    for (size_t color = 0; color < countByColor.size(); ++color) {
        int left = countByColor[color];
        FARM_ASSERT(left != 1, "a color with exactly one fruit cannot be served by any car");
        while (left > 0) {
            float total = 0;
            float w[3];
            for (int i = 0; i < 3; ++i) {
                const int cap = carSpec(sizes[i]).capacity;
                const int rest = left - cap;
                w[i] = (rest == 0 || rest >= 2) ? weights[i] : 0.f;  // never leave exactly 1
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
