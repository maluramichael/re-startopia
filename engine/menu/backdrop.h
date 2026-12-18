// What lies behind the menu controls: the nebula and, in front of it, the screen of the game's avatar model
// (data/Avatar/avatar.SSM, the pose of take "fullscreenpanel").
#pragma once
#include <string>

#include "gfx/image.h"

namespace startopia {

// glass: where the flat screen of the model lands on the 640x480 picture, in pixels.
struct Glass {
    float x = 0, y = 0, w = 0, h = 0;
};

Image render_backdrop(const std::string& game_dir, const Glass& glass);

}  // namespace startopia
