// What the files of the autopilot share.
#pragma once
#include <cmath>
#include <cstdio>
#include <string>

#include <re/log.h>

#include "autopilot.h"

namespace startopia {

constexpr int kAfterClick = Autopilot::kFramesPerSecond / 4;
constexpr int kSiren = 9;  // the folder of mission 10

inline int cell_of(float v) {
    return static_cast<int>(std::floor(v / kCellSize));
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
