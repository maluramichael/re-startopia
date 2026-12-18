// What lies behind the menu controls: the nebula and, in 3D in front of it, the game's avatar model
// (data/Avatar/avatar.SSM) holding up the screen of the menu.
#pragma once
#include <string>

#include "gfx/image.h"

namespace startopia {

// The menus differ in the screen the avatar holds up: a square one with its body to the right (profile, main menu) or
// to the left (missions), or a low wide one with its body above (a new name).
struct Backdrops {
    Image panel, list, name;
};

// Pictures of 640x480 from data/Avatar and data/Screens below game_dir. Throws if a file is missing or broken.
Backdrops render_backdrops(const std::string& game_dir);

}  // namespace startopia
