// The doors of the rooms of free size as they are drawn (the exe, 0x615BC0 and 0x627A90).
#include <algorithm>
#include <cmath>

#include "world/station_parts.h"
#include "world/station_rooms.h"

namespace startopia {
namespace {

// How far a leaf on hinges has turned, open so far. It shuts like the door of a saloon: through the wall and back.
float turned(const RoomDoor& door, float open, float most) {
    if (door.state != RoomDoor::kShuts) return open * 5;
    return std::sin(open / most * 2 * kPi) * 256 * open / most;
}

}  // namespace

std::vector<DoorPose> door_poses(const World& world, float fraction, Deck deck) {
    std::vector<DoorPose> out;
    const float most = static_cast<float>(std::max(1, world.tuned("DOOR_OPEN_MAX", 108)));
    for (const Room& room : world.rooms()) {
        if (room.at.deck != deck || !room.built()) continue;
        for (size_t i = 0; i < room.doors.size() && i < room.at.fittings.size(); ++i) {
            const RoomDoor& door = room.doors[i];
            if (!door.open && !door.before) continue;
            const Fitting& piece = room.at.fittings[i];
            const float open = static_cast<float>(door.before) + static_cast<float>(door.open - door.before) * fraction;
            // Away from whoever pushes it.
            const float turn = turned(door, open, most) * (door.outwards ? -1.0f : 1.0f);
            out.push_back({piece.x, piece.y, piece.quarter_turns & 3, open, turn});
        }
    }
    return out;
}

void StationScene::draw_room_doors(Parts& parts, std::vector<WorldTriangle>& posed) {
    std::vector<Moving> moving;
    std::vector<BlinkingLight> blinking;
    Builder leaves(parts.data, parts.textures, parts.models, parts.lamps, posed, moving, blinking);
    for (const Parts::RoomDoor& door : parts.room_doors) {
        const auto pose = std::find_if(parts.swinging.begin(), parts.swinging.end(), [&](const DoorPose& p) {
            return p.x == door.piece.x && p.y == door.piece.y && p.quarter_turns == (door.piece.quarter_turns & 3);
        });
        const size_t first = posed.size();
        build_leaves(leaves, parts.data, door.room, door.piece, pose == parts.swinging.end() ? DoorPose{} : *pose);
        for (size_t i = first; i < posed.size(); ++i) posed[i].thing = door.thing;
    }
}

}  // namespace startopia
