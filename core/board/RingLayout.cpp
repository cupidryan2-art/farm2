#include "core/board/RingLayout.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "core/common/Assert.h"

namespace farm {
namespace {
constexpr float kPi = 3.14159265358979f;
float toRad(float deg) { return deg * kPi / 180.f; }
Vec2f polar(Vec2f c, float r, float deg) {  // math angle, screen y down
    return {c.x + r * std::cos(toRad(deg)), c.y - r * std::sin(toRad(deg))};
}
} // namespace

TrackProjection projectOntoTrack(const TrackPath& track, Vec2f p, float sMin, float sMax) {
    const auto& pts = track.points();
    TrackProjection best{1e30f, 0.f};
    float s0 = 0.f;
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const Vec2f a = pts[i], b = pts[i + 1];
        const Vec2f ab = b - a;
        const float len = ab.length();
        const float s1 = s0 + len;
        if (s1 >= sMin && s0 <= sMax && len > 0.f) {
            const float t = std::clamp((p - a).dot(ab) / (len * len), 0.f, 1.f);
            const float d = distance(p, a + ab * t);
            if (d < best.distance) best = {d, s0 + len * t};
        }
        s0 = s1;
    }
    return best;
}

const RingCell& RingLayout::cell(int ring, int index) const {
    FARM_ASSERT(ring >= 0 && ring < params_.ringCount && index >= 0 && index < params_.perRing,
                "RingLayout::cell out of range");
    return cells_[static_cast<size_t>(ring * params_.perRing + index)];
}

float RingLayout::edgeRadiusAt(float deg) const {
    const float f = (deg - kProfileStartDeg) / kProfileStepDeg;
    const int n = static_cast<int>(edgeProfile_.size());
    const int i = std::clamp(static_cast<int>(std::floor(f)), 0, n - 2);
    const float t = std::clamp(f - static_cast<float>(i), 0.f, 1.f);
    return edgeProfile_[static_cast<size_t>(i)] * (1.f - t) + edgeProfile_[static_cast<size_t>(i + 1)] * t;
}

bool RingLayout::build(const TrackPath& track, const RingLayoutParams& params, std::string* error) {
    FARM_ASSERT(params.ringCount >= 1 && params.perRing >= 2, "RingLayout: bad params");
    params_ = params;
    // Outer road edge of the loop section, once: radius where distance to the centerline = hw.
    // Search outward from the centerline radius (starting inside the island would find the
    // inner edge instead).
    const Vec2f c = track.loop().center;
    edgeProfile_.clear();
    for (float deg = kProfileStartDeg; deg <= 270.f + 1e-3f; deg += kProfileStepDeg) {
        float lo = track.loop().radius * 0.8f, hi = track.loop().outerEdgeRadius * 2.f;
        for (int b = 0; b < 30; ++b) {
            const float mid = 0.5f * (lo + hi);
            const float d = projectOntoTrack(track, polar(c, mid, deg), track.loop().sBegin, track.loop().sEnd).distance;
            (d >= track.halfWidth() ? hi : lo) = mid;
        }
        edgeProfile_.push_back(hi);
    }
    // Widest span first; spans shrink until every fruit clears the road (legs included).
    for (float span = params.maxSpanDeg; span >= 180.f; span -= params.spanStepDeg) {
        if (tryBuild(track, span)) return true;
    }
    if (error) *error = "RingLayout: no angular span >= 180 deg keeps all fruits off the road";
    return false;
}

bool RingLayout::tryBuild(const TrackPath& track, float spanDeg) {
    const int R = params_.ringCount, N = params_.perRing;
    const auto Rz = static_cast<size_t>(R), Nz = static_cast<size_t>(N);
    const Vec2f c = track.loop().center;
    const float hw = track.halfWidth();
    const float g = 1.f + params_.gapRatio;
    const float startDeg = 90.f + spanDeg * 0.5f;  // left end; travel is clockwise
    const float endDeg = 90.f - spanDeg * 0.5f;

    // --- ring 0: equal arc length along the curve "road edge + size/2 + clearance" ----------
    std::vector<float> angles(Nz);
    float size0 = 60.f;
    for (int iter = 0; iter < 4; ++iter) {
        const float off = size0 * 0.5f + params_.roadClearance;
        std::vector<float> sampleDeg, sampleS;
        Vec2f prev{};
        float acc = 0.f;
        for (float d = startDeg; d >= endDeg - 1e-4f; d -= 0.25f) {
            const Vec2f p = polar(c, edgeRadiusAt(d) + off, d);
            if (!sampleDeg.empty()) acc += distance(prev, p);
            sampleDeg.push_back(d);
            sampleS.push_back(acc);
            prev = p;
        }
        const float spacing = acc / static_cast<float>(N);
        size0 = spacing / g;
        for (int j = 0; j < N; ++j) {   // inverse arc length -> angle
            const float target = spacing * (static_cast<float>(j) + 0.5f);
            const auto it = std::lower_bound(sampleS.begin(), sampleS.end(), target);
            const size_t i = std::clamp<size_t>(static_cast<size_t>(it - sampleS.begin()), 1, sampleS.size() - 1);
            const float t = (target - sampleS[i - 1]) / std::max(1e-6f, sampleS[i] - sampleS[i - 1]);
            angles[static_cast<size_t>(j)] = sampleDeg[i - 1] + (sampleDeg[i] - sampleDeg[i - 1]) * t;
        }
    }

    std::vector<std::vector<float>> radii(Rz, std::vector<float>(Nz));
    std::vector<float> sizes(Rz);
    sizes[0] = size0;
    // exact radius per fruit: smallest radius where the fruit disc clears the loop section
    for (size_t j = 0; j < Nz; ++j) {
        const float need = hw + size0 * 0.5f + params_.roadClearance;
        float lo = track.loop().radius, hi = track.loop().outerEdgeRadius * 3.f;
        for (int b = 0; b < 30; ++b) {
            const float mid = 0.5f * (lo + hi);
            const float d = projectOntoTrack(track, polar(c, mid, angles[j]), track.loop().sBegin, track.loop().sEnd).distance;
            (d >= need ? hi : lo) = mid;
        }
        radii[0][j] = hi;
    }

    // --- outer rings on the same radial lines; size from the ring's mean neighbour spacing ---
    auto meanSpacing = [&](const std::vector<float>& r) {
        float sum = 0.f;
        for (size_t j = 0; j + 1 < Nz; ++j) sum += distance(polar(c, r[j], angles[j]), polar(c, r[j + 1], angles[j + 1]));
        return sum / static_cast<float>(N - 1);
    };
    for (size_t k = 1; k < Rz; ++k) {
        float sk = sizes[k - 1] * 1.25f;
        for (int iter = 0; iter < 6; ++iter) {
            const float step = (sizes[k - 1] + sk) * 0.5f * g;
            for (size_t j = 0; j < Nz; ++j) radii[k][j] = radii[k - 1][j] + step;
            sk = meanSpacing(radii[k]) / g;
        }
        // Outer rings inherit ring 0's angles, so their spacing varies a little with the loop's
        // shape. Keep the widest gap <= maxGapRatio and never let neighbours overlap.
        float minSp = 1e30f, maxSp = 0.f;
        for (size_t j = 0; j + 1 < Nz; ++j) {
            const float d = distance(polar(c, radii[k][j], angles[j]), polar(c, radii[k][j + 1], angles[j + 1]));
            minSp = std::min(minSp, d);
            maxSp = std::max(maxSp, d);
        }
        sk = std::min(std::max(sk, maxSp / (1.f + params_.maxGapRatio)), minSp);
        sizes[k] = sk;
        const float step = (sizes[k - 1] + sk) * 0.5f * g;
        for (size_t j = 0; j < Nz; ++j) radii[k][j] = radii[k - 1][j] + step;
    }

    // --- validate: every fruit (any ring) clears the whole road, legs included ---------------
    float minClear = 1e30f;
    for (size_t k = 0; k < Rz; ++k)
        for (size_t j = 0; j < Nz; ++j) {
            const Vec2f p = polar(c, radii[k][j], angles[j]);
            minClear = std::min(minClear, projectOntoTrack(track, p).distance - hw - sizes[k] * 0.5f);
        }
    if (minClear < params_.roadClearance - 0.5f) return false;

    spanDeg_ = spanDeg;
    sizes_ = sizes;
    minClearance_ = minClear;
    cells_.clear();
    maxGapRatio_ = -1e30f;
    minGapRatio_ = 1e30f;
    for (size_t k = 0; k < Rz; ++k) {
        for (size_t j = 0; j < Nz; ++j)
            cells_.push_back({static_cast<int>(k), static_cast<int>(j), polar(c, radii[k][j], angles[j]), angles[j], radii[k][j]});
        for (size_t j = 0; j + 1 < Nz; ++j) {
            const float gap = (distance(cells_[k * Nz + j].center, cells_[k * Nz + j + 1].center) - sizes[k]) / sizes[k];
            maxGapRatio_ = std::max(maxGapRatio_, gap);
            minGapRatio_ = std::min(minGapRatio_, gap);
        }
    }
    contactS_.assign(Nz, 0.f);
    for (int j = 0; j < N; ++j) {
        contactS_[static_cast<size_t>(j)] =
            projectOntoTrack(track, cell(0, j).center, track.loop().sBegin - 200.f, track.loop().sEnd + 200.f).s;
    }
    return true;
}

} // namespace farm
