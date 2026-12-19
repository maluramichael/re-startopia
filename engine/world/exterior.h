// What the bio deck shows and what lies outside: the hull of all sixteen segments, the bio doors between them, the hub
// in the middle of the ring and space around it (docs/architecture.md, Exterior).
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "gfx/raster.h"
#include "world/camera.h"
#include "world/mission.h"

namespace startopia {

// How fast space and the sun turn around the ring's axis, in degrees a second, and how many times as far the planet
// spins in the same time (both measured in the original).
constexpr double kSpaceDegreesPerSecond = 2.25, kPlanetSpin = 1.884;

// Models and textures of the mission's exterior folders, read once.
class Exterior {
public:
    Exterior(const std::string& game_dir, const MissionStart& start);
    ~Exterior();
    Exterior(const Exterior&) = delete;
    Exterior& operator=(const Exterior&) = delete;

    // What the camera sees, projected for a kSceneWidth x kSceneHeight picture, back to front where it matters:
    // space, then the station, then what is see-through. The textures live as long as this object.
    std::vector<Triangle> view(const Camera& camera, double seconds = 0) const;

private:
    struct Parts;
    std::unique_ptr<const Parts> parts_;
};

}  // namespace startopia
