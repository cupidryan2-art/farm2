#pragma once
// Parking lot: a half-cell grid (one cell = one car width = 2 half cells).
// Cars face Up / Left / Right only. Footprint: 2 half cells wide, lengthHalf() long along
// the heading. A car can leave when every half cell between its front and the grid
// boundary (its "exit ray", 2 half cells wide) is empty.
#include <optional>
#include <vector>

#include "core/common/Types.h"

namespace farm {

struct CarSizeSpec {
    int lengthHalf;  // footprint length along the heading, in half cells
    int capacity;    // fruits it can carry
};
// FARM2_PLAN.md 3.0: small 1.5 / medium 2 / large 2.5 cells; capacity 2 / 3 / 4.
CarSizeSpec carSpec(VehicleSize size);

struct ParkingCar {
    VehicleId id = kInvalidId;
    VehicleSize size = VehicleSize::Medium;
    ColorId color = kInvalidColor;
    Dir4 dir = Dir4::Up;  // Up, Left or Right
    int x = 0, y = 0;     // top-left of the footprint, half cells

    int width() const;    // footprint extent along x (half cells)
    int height() const;   // footprint extent along y
};

struct HalfCellRect {
    int x = 0, y = 0, w = 0, h = 0;
    bool empty() const { return w <= 0 || h <= 0; }
};

class ParkingLot {
public:
    ParkingLot() = default;
    ParkingLot(int cols, int rows);

    int cols() const { return cols_; }
    int rows() const { return rows_; }

    bool inBounds(const ParkingCar& car) const;
    bool fits(const ParkingCar& car) const;          // in bounds and footprint free
    void place(const ParkingCar& car);               // asserts fits()
    void remove(VehicleId id);                       // asserts present
    bool contains(VehicleId id) const;
    const ParkingCar* find(VehicleId id) const;
    const std::vector<ParkingCar>& cars() const { return cars_; }
    VehicleId at(int x, int y) const;                // kInvalidId if empty / out of bounds

    static HalfCellRect exitRay(const ParkingCar& car, int cols, int rows);
    // Cars standing in the exit ray, nearest first (the first one is what a bump hits).
    std::vector<VehicleId> blockers(VehicleId id) const;
    bool canExit(VehicleId id) const { return blockers(id).empty(); }
    bool rayClear(const ParkingCar& car) const;      // for a hypothetical car

    int occupiedHalfCells() const;
    float occupancy() const;                         // occupied / total

private:
    int index(int x, int y) const { return y * cols_ + x; }
    int cols_ = 0, rows_ = 0;
    std::vector<ParkingCar> cars_;
    std::vector<VehicleId> grid_;
};

} // namespace farm
