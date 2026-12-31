// The first lines of startopia.log: what a report of a player needs before the first thing that can fail.
#pragma once
#include <string>

namespace startopia {

// Version, system, game folder and the edition found there, a line each.
std::string log_head(const std::string& game_dir);

}  // namespace startopia
