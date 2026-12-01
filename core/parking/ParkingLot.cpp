#include "core/parking/ParkingLot.h"

#include <algorithm>
#include <cstddef>
#include <vector>

#include "core/common/Assert.h"

namespace farm {

CarSizeSpec carSpec(VehicleSize size) {
    switch (size) {
        // D41 capacities 4 / 6 / 8 (brought forward with the supply pool, D47)
        case VehicleSize::Small: return {3, 4};
        case VehicleSize::Medium: return {4, 6};
        case VehicleSize::Large: return {5, 8};
    }
    return {4, 6};
}

int ParkingCar::width() const { return dir == Dir4::Up || dir == Dir4::Down ? 2 : carSpec(size).lengthHalf; }
int ParkingCar::height() const { return dir == Dir4::Up || dir == Dir4::Down ? carSpec(size).lengthHalf : 2; }

ParkingLot::ParkingLot(int cols, int rows)
    : cols_(cols), rows_(rows), grid_(static_cast<size_t>(cols * rows), kInvalidId) {
    FARM_ASSERT(cols > 0 && rows > 0, "ParkingLot: empty grid");
}

bool ParkingLot::inBounds(const ParkingCar& c) const {
    return c.x >= 0 && c.y >= 0 && c.x + c.width() <= cols_ && c.y + c.height() <= rows_;
}

bool ParkingLot::fits(const ParkingCar& c) const {
    if (!inBounds(c)) return false;
    for (int y = c.y; y < c.y + c.height(); ++y)
        for (int x = c.x; x < c.x + c.width(); ++x)
            if (grid_[static_cast<size_t>(index(x, y))] != kInvalidId) return false;
    return true;
}

void ParkingLot::place(const ParkingCar& c) {
    FARM_ASSERT(c.dir != Dir4::Down, "parking cars never face down");
    FARM_ASSERT(!contains(c.id), "ParkingLot::place: duplicate id");
    FARM_ASSERT(fits(c), "ParkingLot::place: footprint not free");
    for (int y = c.y; y < c.y + c.height(); ++y)
        for (int x = c.x; x < c.x + c.width(); ++x) grid_[static_cast<size_t>(index(x, y))] = c.id;
    cars_.push_back(c);
}

void ParkingLot::remove(VehicleId id) {
    auto it = std::find_if(cars_.begin(), cars_.end(), [&](const ParkingCar& c) { return c.id == id; });
    FARM_ASSERT(it != cars_.end(), "ParkingLot::remove: unknown car");
    for (int y = it->y; y < it->y + it->height(); ++y)
        for (int x = it->x; x < it->x + it->width(); ++x) grid_[static_cast<size_t>(index(x, y))] = kInvalidId;
    cars_.erase(it);
}

bool ParkingLot::contains(VehicleId id) const { return find(id) != nullptr; }

const ParkingCar* ParkingLot::find(VehicleId id) const {
    for (const auto& c : cars_)
        if (c.id == id) return &c;
    return nullptr;
}

VehicleId ParkingLot::at(int x, int y) const {
    if (x < 0 || y < 0 || x >= cols_ || y >= rows_) return kInvalidId;
    return grid_[static_cast<size_t>(index(x, y))];
}

HalfCellRect ParkingLot::exitRay(const ParkingCar& c, int cols, int /*rows*/) {
    switch (c.dir) {
        case Dir4::Up: return {c.x, 0, c.width(), c.y};
        case Dir4::Left: return {0, c.y, c.x, c.height()};
        case Dir4::Right: return {c.x + c.width(), c.y, cols - (c.x + c.width()), c.height()};
        case Dir4::Down: break;
    }
    return {};
}

bool ParkingLot::rayClear(const ParkingCar& c) const {
    const HalfCellRect r = exitRay(c, cols_, rows_);
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x)
            if (grid_[static_cast<size_t>(index(x, y))] != kInvalidId) return false;
    return true;
}

std::vector<VehicleId> ParkingLot::blockers(VehicleId id) const {
    const ParkingCar* c = find(id);
    FARM_ASSERT(c != nullptr, "ParkingLot::blockers: unknown car");
    std::vector<VehicleId> out;
    // Walk the ray from the car's front outward so the nearest blocker comes first.
    auto visit = [&](int x, int y) {
        const VehicleId v = grid_[static_cast<size_t>(index(x, y))];
        if (v != kInvalidId && std::find(out.begin(), out.end(), v) == out.end()) out.push_back(v);
    };
    switch (c->dir) {
        case Dir4::Up:
            for (int y = c->y - 1; y >= 0; --y)
                for (int x = c->x; x < c->x + c->width(); ++x) visit(x, y);
            break;
        case Dir4::Left:
            for (int x = c->x - 1; x >= 0; --x)
                for (int y = c->y; y < c->y + c->height(); ++y) visit(x, y);
            break;
        case Dir4::Right:
            for (int x = c->x + c->width(); x < cols_; ++x)
                for (int y = c->y; y < c->y + c->height(); ++y) visit(x, y);
            break;
        case Dir4::Down: break;
    }
    return out;
}

int ParkingLot::occupiedHalfCells() const {
    return static_cast<int>(std::count_if(grid_.begin(), grid_.end(), [](VehicleId v) { return v != kInvalidId; }));
}

float ParkingLot::occupancy() const {
    return static_cast<float>(occupiedHalfCells()) / static_cast<float>(cols_ * rows_);
}

} // namespace farm
