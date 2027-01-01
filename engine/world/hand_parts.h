// What the files of Hand share. Internal to Hand.
#pragma once

#include <cmath>
#include <iterator>

#include "world/hand.h"

namespace startopia {

inline constexpr int kFontCell = 12;
// How wide the build window and the lists over the panel are.
inline constexpr int kWindowWide = 162;

// Its five kinds, as the original has them (tutorial 3): the picture, the label and what the pointer says.
struct Category {
    const char *icon, *label, *hint;
};
inline constexpr Category kCategories[] = {{"32cargo_hardplan", "BuildHardplan", "CargobayHardplan"},
                                           {"32cargo_furnitureplan", "BuildFurnitureplan", "CargobayFurnitureplan"},
                                           {"32cargo_technology", "BuildTechnology", "CargobayTechnologyplan"},
                                           {"32cargo_scuzzer", "BuildDroids", "CargobayScuzzerplan"},
                                           {"32cargo_luxury_item", "BuildCargo", "CargobayCargo"}};
inline constexpr int kCategoryCount = static_cast<int>(std::size(kCategories)), kCategoryHigh = 32;

inline int cell_of(float v) {
    return static_cast<int>(std::floor(v / kCellSize));
}

// The cell of the ring along x: the view may have counted on across its seam.
inline int column_of(float v) {
    return cell_on_ring(cell_of(v));
}

// The one with that number, nullptr once it has left.
const Peep* numbered(const World& world, int number);

}  // namespace startopia
