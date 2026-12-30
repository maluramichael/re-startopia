// The floor of the sub deck as the original lays it out when a level is loaded: every cell gets its tile in one of
// eight positions, and a few cells a tile with a decal.
#pragma once
#include <cstdint>
#include <vector>

#include "core/random.h"

namespace startopia {

// The seed the oracle gives every level of the original (docs/oracle.md). A new game takes its seed from the clock.
constexpr uint32_t kOracleLevelSeed = 0x2A3D5;

constexpr int kDeckCellsAlong = 256;  // sixteen segments

struct FloorCell {
    int tile = 0;  // NN of flooring/deckNN.tga
    int turn = 0;  // bit 0 mirrors the picture's u, bit 1 its v, bit 2 swaps the two
};

using LevelRandom = Random;

// All cells of the deck, y * kDeckCellsAlong + x.
std::vector<FloorCell> lay_floor(uint32_t seed);

}  // namespace startopia
