#pragma once

// What station.cpp and station_poses.cpp share, nothing for other modules.

#include "world/world.h"

namespace startopia {

// The picture of each disease in data/disease, nullptr: it does not show.
extern const char* const kSkins[kDiseases];
bool shows(int disease);

}  // namespace startopia
