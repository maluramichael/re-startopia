// What the files of the autopilot share.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <re/log.h>

#include "autopilot.h"

namespace startopia {

constexpr int kAfterClick = Autopilot::kFramesPerSecond / 4;
constexpr int kSiren = 9;  // the folder of mission 10

inline int cell_of(float v) {
    return static_cast<int>(std::floor(v / kCellSize));
}

// A click on that cell of the bio deck would not beam up a crate.
inline bool clear_of_crates(const World& world, int x, int y) {
    return std::none_of(world.portables.begin(), world.portables.end(), [&](const PortablePlacement& p) {
        return p.deck == Deck::kBio && std::abs(way_along(x, p.x)) < 3 && std::abs(p.y - y) < 3;
    });
}

// Whether the brush can be set down next to that spot at all: among crates that lie close together the click never
// comes, and the pilot would wait there for good.
inline bool brushable(const World& world, int x, int y) {
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (clear_of_crates(world, x + dx, y + dy)) return true;
    return false;
}

// Opponents that are not out yet.
inline int opponents_left(const World& world) {
    int left = 0;
    for (int other = 1; other < kStationSides; ++other) left += !world.war().is_out(other);
    return left;
}

inline void say(const std::string& line) {
    re::log_line("autopilot: %s", line.c_str());
    std::fprintf(stderr, "autopilot: %s\n", line.c_str());
    std::fflush(stderr);
}

}  // namespace startopia
