// What lies behind the menu controls: the nebula and, in 3D in front of it, the game's avatar model
// (data/Avatar/avatar.SSM) holding up the screen of the menu.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "gfx/image.h"
#include "gfx/raster.h"

namespace startopia {

struct AvatarScene;

// The avatar: its body holds up the screen of a menu with one arm. A hold is one take of the file (`rightarm1out`,
// `leftarm1out`, `rightarm2out`: profile and main menu, missions, a new name); the ship opens (`<hold>toopen`) and
// closes on the next one (`opento<hold>`) when the menu changes the arm.
class Avatar {
public:
    // Reads data/Avatar and data/Screens below game_dir. Throws if a file is missing or broken.
    explicit Avatar(const std::string& game_dir);

    // A take `frame` frames after its start, the last frame held past the end, in front of the nebula: triangles in
    // design pixels of the 640x480 picture for drawing in order. The window shows the design area from (left, top) to
    // (right, bottom): the nebula covers it without distortion. The textures live as long as this object.
    std::vector<Triangle> scene(const std::string& take, double frame, float left, float top, float right,
                                float bottom) const;
    // The frames of a take. Throws for an unknown take.
    int frames(const std::string& take) const;
    // Frames a second of the model file.
    double rate() const;

private:
    std::shared_ptr<const AvatarScene> scene_;
};

}  // namespace startopia
