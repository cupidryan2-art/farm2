#include "core/parking/ParkingGenerator.h"

#include <algorithm>
#include <cstdlib>  // std::abs(int)
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/common/Assert.h"
#include "core/common/Rng.h"

namespace farm {
namespace {

struct Slot {  // a packed footprint before heading / color are known
    int request = -1;
    int x = 0, y = 0;
    bool vertical = false;
};

// Rebuilds a lot from packed slots + headings; ids are request indices.
ParkingLot buildLot(const ParkingGenParams& p, const std::vector<CarRequest>& req, const std::vector<Slot>& slots,
                    const std::vector<Dir4>& dirs) {
    ParkingLot lot(p.cols, p.rows);
    for (size_t i = 0; i < slots.size(); ++i) {
        const Slot& s = slots[i];
        lot.place({s.request, req[static_cast<size_t>(s.request)].size, req[static_cast<size_t>(s.request)].color,
                   dirs[i], s.x, s.y});
    }
    return lot;
}

// Cycle check on the blocked-by graph (DFS colors).
bool acyclic(const ParkingLot& lot, std::vector<VehicleId>* cycleMembers = nullptr) {
    std::unordered_map<VehicleId, int> state;  // 0 new, 1 on stack, 2 done
    std::vector<VehicleId> stack;
    std::function<bool(VehicleId)> dfs = [&](VehicleId v) -> bool {
        state[v] = 1;
        stack.push_back(v);
        for (VehicleId b : lot.blockers(v)) {
            if (state[b] == 1) {
                if (cycleMembers) {
                    auto it = std::find(stack.begin(), stack.end(), b);
                    cycleMembers->assign(it, stack.end());
                }
                return false;
            }
            if (state[b] == 0 && !dfs(b)) return false;
        }
        stack.pop_back();
        state[v] = 2;
        return true;
    };
    for (const auto& c : lot.cars())
        if (state[c.id] == 0 && !dfs(c.id)) return false;
    return true;
}

// Randomised backtracking tiling. At the first undecided half cell (row-major) either anchor a
// remaining car there (its top-left corner; vertical or horizontal) or leave that half cell
// empty. Empty cells: exactly gridArea - carArea of them,
// empty regions (8-connected: diagonal neighbours count) of at most maxHole cells and no empty
// 2x2 block, so they read as
// gaps between cars rather than missing cars.
class Tiler {
public:
    Tiler(const ParkingGenParams& p, const std::vector<CarRequest>& req, Rng& rng)
        : p_(p), req_(req), rng_(rng), W_(p.cols), H_(p.rows), cell_(static_cast<size_t>(W_ * H_), kFree) {}

    bool run(std::vector<Slot>& out) {
        for (size_t i = 0; i < req_.size(); ++i) pending_[static_cast<int>(req_[i].size)].push_back(static_cast<int>(i));
        for (auto& v : pending_) rng_.shuffle(v.begin(), v.end());
        int area = 0;
        for (const auto& r : req_) area += 2 * carSpec(r.size).lengthHalf;
        holes_ = W_ * H_ - area;
        if (holes_ < 0) return false;
        maxHole_ = p_.maxHoleHalfCells > 0 ? p_.maxHoleHalfCells : 1 << 20;
        nodes_ = 0;
        if (!dfs(0)) return false;
        out = slots_;
        return true;
    }

private:
    static constexpr int kFree = -1, kHole = -2;

    int& at(int x, int y) { return cell_[static_cast<size_t>(y * W_ + x)]; }
    bool fits(int x, int y, int w, int h) {
        if (x + w > W_ || y + h > H_) return false;
        for (int yy = y; yy < y + h; ++yy)
            for (int xx = x; xx < x + w; ++xx)
                if (at(xx, yy) != kFree) return false;
        return true;
    }
    void fill(int x, int y, int w, int h, int v) {
        for (int yy = y; yy < y + h; ++yy)
            for (int xx = x; xx < x + w; ++xx) at(xx, yy) = v;
    }
    int holeComponent(int x0, int y0) {  // size of the 8-connected empty region containing (x0, y0)
        std::vector<char> seen(cell_.size(), 0);
        std::vector<std::pair<int, int>> st{{x0, y0}};
        seen[static_cast<size_t>(y0 * W_ + x0)] = 1;
        int n = 0;
        while (!st.empty()) {
            auto [x, y] = st.back();
            st.pop_back();
            ++n;
            const int nb[8][2] = {{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1},
                                  {x + 1, y + 1}, {x - 1, y - 1}, {x + 1, y - 1}, {x - 1, y + 1}};
            for (const auto& q : nb) {
                if (q[0] < 0 || q[1] < 0 || q[0] >= W_ || q[1] >= H_) continue;
                const auto qi = static_cast<size_t>(q[1] * W_ + q[0]);
                if (seen[qi] || cell_[qi] != kHole) continue;
                seen[qi] = 1;
                st.push_back({q[0], q[1]});
            }
        }
        return n;
    }

    // would (x, y) complete an empty 2x2 block with already-decided holes (up / left)?
    bool squareAt(int x, int y) {
        auto hole = [&](int xx, int yy) { return xx >= 0 && yy >= 0 && at(xx, yy) == kHole; };
        return hole(x - 1, y) && hole(x, y - 1) && hole(x - 1, y - 1);
    }

    bool dfs(int from) {
        if (++nodes_ > 60000) return false;
        int idx = from;
        while (idx < W_ * H_ && cell_[static_cast<size_t>(idx)] != kFree) ++idx;
        if (idx == W_ * H_) return holes_ == 0 && pending_[0].empty() && pending_[1].empty() && pending_[2].empty();
        const int x = idx % W_, y = idx / W_;

        // candidate moves in random order; a hole competes with cars in proportion to the
        // remaining hole budget so the gaps spread over the whole lot
        struct Move { int size; bool vertical; bool hole; float key; };
        std::vector<Move> moves;
        for (int s = 0; s < 3; ++s) {
            if (pending_[s].empty()) continue;
            moves.push_back({s, true, false, rng_.unit() + (rng_.unit() < p_.verticalChance ? 1.f : 0.f)});
            moves.push_back({s, false, false, rng_.unit() + (rng_.unit() < p_.verticalChance ? 0.f : 1.f)});
        }
        if (holes_ > 0) {
            const int undecided = static_cast<int>(std::count(cell_.begin() + idx, cell_.end(), kFree));
            const float share = static_cast<float>(holes_) / static_cast<float>(std::max(1, undecided));
            moves.push_back({-1, false, true, rng_.unit() * 2.f * share * 4.f});
        }
        std::sort(moves.begin(), moves.end(), [](const Move& a, const Move& b) { return a.key > b.key; });

        for (const Move& m : moves) {
            if (m.hole) {
                at(x, y) = kHole;
                --holes_;
                if (holeComponent(x, y) <= maxHole_ && !squareAt(x, y) && dfs(idx + 1)) return true;
                ++holes_;
                at(x, y) = kFree;
                continue;
            }
            const int len = carSpec(static_cast<VehicleSize>(m.size)).lengthHalf;
            const int w = m.vertical ? 2 : len, h = m.vertical ? len : 2;
            if (!fits(x, y, w, h)) continue;
            const int r = pending_[m.size].back();
            pending_[m.size].pop_back();
            fill(x, y, w, h, r);
            slots_.push_back({r, x, y, m.vertical});
            if (dfs(idx + 1)) return true;
            slots_.pop_back();
            fill(x, y, w, h, kFree);
            pending_[m.size].push_back(r);
        }
        return false;
    }

    const ParkingGenParams& p_;
    const std::vector<CarRequest>& req_;
    Rng& rng_;
    int W_, H_;
    std::vector<int> cell_;
    std::vector<int> pending_[3];
    std::vector<Slot> slots_;
    int holes_ = 0, maxHole_ = 0, nodes_ = 0;
};

bool pack(const ParkingGenParams& p, const std::vector<CarRequest>& req, Rng& rng, std::vector<Slot>& out) {
    Tiler t(p, req, rng);
    return t.run(out);
}

} // namespace

int urgentDepth(const ParkingLot& lot, const std::vector<CarRequest>& requests) {
    float top = -1.f;
    for (const auto& r : requests) top = std::max(top, r.urgency);
    int best = 0;
    for (const auto& [id, d] : blockerDepths(lot)) {
        if (requests.at(static_cast<size_t>(id)).urgency == top && (best == 0 || d < best)) best = d;
    }
    return best;
}

bool hasSquareHole(const ParkingLot& lot) {
    for (int y = 0; y + 1 < lot.rows(); ++y)
        for (int x = 0; x + 1 < lot.cols(); ++x)
            if (lot.at(x, y) == kInvalidId && lot.at(x + 1, y) == kInvalidId && lot.at(x, y + 1) == kInvalidId &&
                lot.at(x + 1, y + 1) == kInvalidId)
                return true;
    return false;
}

int largestHole(const ParkingLot& lot) {
    const int W = lot.cols(), H = lot.rows();
    std::vector<char> seen(static_cast<size_t>(W * H), 0);
    int best = 0;
    std::vector<std::pair<int, int>> stack;
    for (int y0 = 0; y0 < H; ++y0)
        for (int x0 = 0; x0 < W; ++x0) {
            if (seen[static_cast<size_t>(y0 * W + x0)] || lot.at(x0, y0) != kInvalidId) continue;
            int n = 0;
            stack.assign(1, {x0, y0});
            seen[static_cast<size_t>(y0 * W + x0)] = 1;
            while (!stack.empty()) {
                const auto [x, y] = stack.back();
                stack.pop_back();
                ++n;
                const int nb[8][2] = {{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1},
                                      {x + 1, y + 1}, {x - 1, y - 1}, {x + 1, y - 1}, {x - 1, y + 1}};
                for (const auto& q : nb) {
                    if (q[0] < 0 || q[1] < 0 || q[0] >= W || q[1] >= H) continue;
                    const auto qi = static_cast<size_t>(q[1] * W + q[0]);
                    if (seen[qi] || lot.at(q[0], q[1]) != kInvalidId) continue;
                    seen[qi] = 1;
                    stack.push_back({q[0], q[1]});
                }
            }
            best = std::max(best, n);
        }
    return best;
}

std::vector<std::pair<VehicleId, int>> blockerDepths(const ParkingLot& lot) {
    std::unordered_map<VehicleId, int> memo;
    std::function<int(VehicleId, int)> depth = [&](VehicleId id, int guard) -> int {
        FARM_ASSERT(guard < 1000, "blockerDepths: cyclic lot");
        if (auto it = memo.find(id); it != memo.end()) return it->second;
        int d = 1;
        for (VehicleId b : lot.blockers(id)) d = std::max(d, 1 + depth(b, guard + 1));
        memo[id] = d;
        return d;
    };
    std::vector<std::pair<VehicleId, int>> out;
    for (const auto& c : lot.cars()) out.emplace_back(c.id, depth(c.id, 0));
    return out;
}

int maxBlockerDepth(const ParkingLot& lot) {
    int m = 0;
    for (const auto& [id, d] : blockerDepths(lot)) m = std::max(m, d);
    return m;
}

std::vector<VehicleId> exitOrder(ParkingLot lot) {
    std::vector<VehicleId> order;
    while (!lot.cars().empty()) {
        VehicleId next = kInvalidId;
        for (const auto& c : lot.cars())
            if (lot.canExit(c.id) && (next == kInvalidId || c.id < next)) next = c.id;
        if (next == kInvalidId) return {};
        order.push_back(next);
        lot.remove(next);
    }
    return order;
}

std::optional<ParkingGenResult> generateParking(const ParkingGenParams& p, const std::vector<CarRequest>& requests) {
    Rng rng(p.seed);
    for (int attempt = 1; attempt <= p.maxAttempts; ++attempt) {
        std::vector<Slot> slots;
        if (!pack(p, requests, rng, slots)) continue;

        // headings: vertical -> up; horizontal -> toward the nearer side, flipped by inwardBias
        std::vector<Dir4> dirs(slots.size());
        std::vector<size_t> horizontal;
        for (size_t i = 0; i < slots.size(); ++i) {
            if (slots[i].vertical) { dirs[i] = Dir4::Up; continue; }
            horizontal.push_back(i);
            const int len = carSpec(requests[static_cast<size_t>(slots[i].request)].size).lengthHalf;
            const bool nearLeft = slots[i].x < p.cols - (slots[i].x + len);
            const bool inward = rng.unit() < p.inwardBias;
            dirs[i] = (nearLeft != inward) ? Dir4::Left : Dir4::Right;
        }
        auto flip = [&](size_t i) { dirs[i] = dirs[i] == Dir4::Left ? Dir4::Right : Dir4::Left; };
        auto slotOf = [&](VehicleId id) {
            for (size_t i = 0; i < slots.size(); ++i)
                if (slots[i].request == id) return i;
            return slots.size();
        };

        bool ok = false;
        for (int step = 0; step < 200; ++step) {
            ParkingLot lot = buildLot(p, requests, slots, dirs);
            std::vector<VehicleId> cycle;
            if (!acyclic(lot, &cycle)) {  // break the cycle: flip one horizontal car on it
                std::vector<size_t> cand;
                for (VehicleId v : cycle) {
                    const size_t i = slotOf(v);
                    if (i < slots.size() && !slots[i].vertical) cand.push_back(i);
                }
                if (cand.empty()) break;
                flip(cand[rng.below(static_cast<uint32_t>(cand.size()))]);
                continue;
            }
            const int depth = maxBlockerDepth(lot);
            if (depth >= p.minDepth && depth <= p.maxDepth) { ok = true; break; }
            if (horizontal.empty()) break;
            // random walk toward the target depth: try a flip, keep it if acyclic and not worse
            const size_t i = horizontal[rng.below(static_cast<uint32_t>(horizontal.size()))];
            flip(i);
            ParkingLot trial = buildLot(p, requests, slots, dirs);
            if (!acyclic(trial)) { flip(i); continue; }
            const int d2 = maxBlockerDepth(trial);
            const int target = depth < p.minDepth ? p.minDepth : p.maxDepth;
            if (std::abs(d2 - target) > std::abs(depth - target)) flip(i);
        }
        if (!ok) continue;

        // colors: per size, sort positions by depth and requests by urgency, then match
        ParkingLot lot = buildLot(p, requests, slots, dirs);
        if (p.maxHoleHalfCells > 0 && largestHole(lot) > p.maxHoleHalfCells) continue;
        std::unordered_map<VehicleId, int> depthOf;
        for (const auto& [id, d] : blockerDepths(lot)) depthOf[id] = d;
        std::vector<CarRequest> assigned = requests;
        for (VehicleSize size : {VehicleSize::Small, VehicleSize::Medium, VehicleSize::Large}) {
            std::vector<int> pos, reqs;  // request indices (positions are keyed by the request packed there)
            for (size_t i = 0; i < requests.size(); ++i)
                if (requests[i].size == size) { pos.push_back(static_cast<int>(i)); reqs.push_back(static_cast<int>(i)); }
            std::vector<float> jitter(requests.size());
            for (auto& j : jitter) j = rng.unit();
            std::sort(pos.begin(), pos.end(), [&](int a, int b) {  // deepest first
                return static_cast<float>(depthOf[a]) * 10.f + jitter[static_cast<size_t>(a)] >
                       static_cast<float>(depthOf[b]) * 10.f + jitter[static_cast<size_t>(b)];
            });
            const float noise = 1.f - std::min(1.f, std::abs(p.urgentBurial));
            std::sort(reqs.begin(), reqs.end(), [&](int a, int b) {
                const float ka = requests[static_cast<size_t>(a)].urgency * p.urgentBurial + noise * rng.unit();
                const float kb = requests[static_cast<size_t>(b)].urgency * p.urgentBurial + noise * rng.unit();
                return ka > kb;
            });
            for (size_t k = 0; k < pos.size(); ++k) {  // color and its urgency travel together
                assigned[static_cast<size_t>(pos[k])].color = requests[static_cast<size_t>(reqs[k])].color;
                assigned[static_cast<size_t>(pos[k])].urgency = requests[static_cast<size_t>(reqs[k])].urgency;
            }
        }
        lot = buildLot(p, assigned, slots, dirs);
        const int ud = urgentDepth(lot, assigned);
        if (ud < p.minUrgentDepth || ud > p.maxUrgentDepth) continue;
        auto order = exitOrder(lot);
        FARM_ASSERT(order.size() == lot.cars().size(), "acyclic lot must be fully exitable");
        std::reverse(order.begin(), order.end());
        const int depth = maxBlockerDepth(lot);
        return ParkingGenResult{std::move(lot), std::move(order), depth, attempt};
    }
    return std::nullopt;
}

} // namespace farm
