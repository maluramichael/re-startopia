// The station's grid and a picture of its first segment.
// One cell is 256 model units. x runs along the ring (16 cells per segment), y across the tube (32 cells), the floor
// is at z = 0 and the models have z pointing down.
#pragma once
#include "formats/ssm.h"
#include "gfx/image.h"
#include "world/mission.h"

namespace startopia {

constexpr float kCellSize = 256;
constexpr int kSegmentCellsAlong = 16, kSegmentCellsAcross = 32;

// Cells a room covers, after its rotation. Throws for a room type that is not known yet.
struct Footprint {
    int along = 0, across = 0;
};
Footprint room_footprint(const RoomPlacement& room);

// Where a placed thing's model origin goes, on the floor.
Vec3 room_position(const RoomPlacement& room);
Vec3 portable_position(const PortablePlacement& portable);

// The first segment with what the mission puts on it, 640x480, from a fixed viewpoint near that of the original's
// first picture of mission 1.
Image render_station(const std::string& game_dir, const MissionStart& start);

}  // namespace startopia
