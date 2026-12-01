#include "core/board/TrackPath.h"

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "core/common/Assert.h"

namespace farm {

TrackPath::TrackPath(std::vector<Vec2f> points) : points_(std::move(points)) {
    FARM_ASSERT(points_.size() >= 2, "TrackPath needs at least two points");
    cumulative_.reserve(points_.size());
    cumulative_.push_back(0.f);
    for (size_t i = 1; i < points_.size(); ++i) {
        cumulative_.push_back(cumulative_.back() + distance(points_[i - 1], points_[i]));
    }
}

std::optional<TrackPath> TrackPath::loadCenterline(const std::string& jsonPath, float scale,
                                                   Vec2f offset, std::string* error) {
    auto fail = [&](const std::string& msg) -> std::optional<TrackPath> {
        if (error) *error = msg;
        return std::nullopt;
    };
    std::ifstream in(jsonPath);
    if (!in) return fail("cannot open " + jsonPath);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, /*allow_exceptions=*/false);
    if (j.is_discarded() || !j.contains("points")) return fail("invalid centerline json: " + jsonPath);

    std::vector<Vec2f> pts;
    for (const auto& p : j["points"]) {
        pts.push_back(Vec2f{p[0].get<float>(), p[1].get<float>()} * scale + offset);
    }
    if (pts.size() < 2) return fail("centerline has fewer than two points");

    TrackPath path(std::move(pts));
    path.halfWidth_ = j.value("halfWidth", 0.f) * scale;
    if (j.contains("loop")) {
        const auto& l = j["loop"];
        path.loop_.center = Vec2f{l["center"][0].get<float>(), l["center"][1].get<float>()} * scale + offset;
        path.loop_.radius = l["radius"].get<float>() * scale;
        path.loop_.outerEdgeRadius = l["outerEdgeRadius"]["median"].get<float>() * scale;
        path.loop_.sBegin = l["arcLengthRange"][0].get<float>() * scale;
        path.loop_.sEnd = l["arcLengthRange"][1].get<float>() * scale;
    }
    return path;
}

std::optional<TrackPath::Placement> TrackPath::fitPlacement(const std::string& jsonPath,
                                                            float loopOuterDiameter, Vec2f loopCenter,
                                                            std::string* error) {
    std::ifstream in(jsonPath);
    nlohmann::json j = in ? nlohmann::json::parse(in, nullptr, false) : nlohmann::json();
    if (j.is_discarded() || !j.contains("loop")) {
        if (error) *error = "invalid centerline json: " + jsonPath;
        return std::nullopt;
    }
    const auto& l = j["loop"];
    const float outer = l["outerEdgeRadius"]["median"].get<float>();
    const Vec2f srcCenter{l["center"][0].get<float>(), l["center"][1].get<float>()};
    Placement p;
    p.scale = loopOuterDiameter / (2.f * outer);
    p.offset = loopCenter - srcCenter * p.scale;
    return p;
}

TrackPath TrackPath::extended(float extra, float step) const {
    std::vector<Vec2f> pts = points_;
    const Vec2f dir = (points_.back() - points_[points_.size() - 2]).normalized();
    for (float d = step; d <= extra + 1e-3f; d += step) pts.push_back(points_.back() + dir * d);
    TrackPath out(std::move(pts));
    out.halfWidth_ = halfWidth_;
    out.loop_ = loop_;
    return out;
}

size_t TrackPath::segmentAt(float s) const {
    const auto it = std::upper_bound(cumulative_.begin(), cumulative_.end(), s);
    const auto idx = static_cast<size_t>(std::distance(cumulative_.begin(), it));
    return std::min(idx == 0 ? 0 : idx - 1, points_.size() - 2);
}

Vec2f TrackPath::positionAt(float s) const {
    FARM_ASSERT(points_.size() >= 2, "empty TrackPath");
    s = std::clamp(s, 0.f, length());
    const size_t i = segmentAt(s);
    const float segLen = cumulative_[i + 1] - cumulative_[i];
    const float t = segLen > 0.f ? (s - cumulative_[i]) / segLen : 0.f;
    return lerp(points_[i], points_[i + 1], t);
}

Vec2f TrackPath::tangentAt(float s) const {
    FARM_ASSERT(points_.size() >= 2, "empty TrackPath");
    s = std::clamp(s, 0.f, length());
    const size_t i = segmentAt(s);
    return (points_[i + 1] - points_[i]).normalized();
}

} // namespace farm
