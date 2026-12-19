#include "world/floor.h"

namespace startopia {

std::vector<FloorCell> lay_floor(uint32_t seed) {
    constexpr int kCells = kDeckCellsAlong * 32;
    // Which position the low three bits of a cell's byte stand for (0x642A80).
    constexpr int kTurns[8] = {5, 0, 6, 3, 4, 1, 7, 2};
    // What the original draws before the floor: one number in the mission loader, then heights, water and temperature
    // of the bio deck, 31 rows of 256 each. Measured in mission 1.
    constexpr int kBefore = 1 + 3 * 31 * kDeckCellsAlong;

    LevelRandom random{seed};
    for (int i = 0; i < kBefore; ++i) random.next();
    std::vector<FloorCell> cells(kCells);
    for (FloorCell& cell : cells) cell.turn = kTurns[random.next() & 7];
    // The other deck's cells, and one number nobody reads.
    for (int i = 0; i < kCells + 1; ++i) random.next();
    // ponytail: deck02 to deck20 on fewer than 1000 cells, the numbers the original holds in mission 1; read them
    // from their source when another mission differs.
    for (int n = random.next() % 1000; n > 0; --n) {
        const int cell = random.next() & (kCells - 1);
        cells[cell].tile = 2 + random.next() % 19;
    }
    return cells;
}

}  // namespace startopia
