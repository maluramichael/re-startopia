// The station's grid and its first segment as a 3D scene.
// One cell is 256 model units. x runs along the ring (16 cells per segment), y across the tube (32 cells), the floor
// is at z = 0 and the models have z pointing down.
#pragma once
#include <array>
#include <memory>
#include <string>
#include <vector>

#include "formats/ssm.h"
#include "gfx/image.h"
#include "gfx/raster.h"
#include "world/camera.h"
#include "world/floor.h"
#include "world/mission.h"

namespace startopia {

constexpr float kCellSize = 256;

// Where a placed thing's model origin goes, on the floor.
Vec3 room_position(const RoomPlacement& room);
Vec3 portable_position(const PortablePlacement& portable);

// A lamp of the sub deck: every surface in its range is lit by it.
struct Lamp {
    Vec3 position;                // grid coordinates, z down
    std::array<float, 3> colour;  // 0 to 1
    float range;
};

// The first segment with what the mission puts on it. Models and textures are read once.
class StationScene {
public:
    // level_seed: what turns the floor tiles and sprinkles decals in.
    StationScene(const std::string& game_dir, const MissionStart& start, uint32_t level_seed = kOracleLevelSeed);
    ~StationScene();
    StationScene(const StationScene&) = delete;
    StationScene& operator=(const StationScene&) = delete;

    // What the camera sees so many seconds into the mission, projected for a kSceneWidth x kSceneHeight picture.
    // opening: the script has run its opening block, which puts the crates down. The textures live as long as the
    // scene.
    std::vector<Triangle> view(const Camera& camera, double seconds = 0, bool opening = false) const;

    const std::vector<Lamp>& lamps() const;

private:
    struct Parts;
    std::unique_ptr<const Parts> parts_;
};

// The picture of the start camera, drawn in software.
Image render_station(const std::string& game_dir, const MissionStart& start);

}  // namespace startopia
