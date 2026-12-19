// The start of a mission as its script describes it: missions/NN/mishNN.txt and the files it includes.
// ponytail: only the commands that shape the start view, taken from the ":autorun" blocks and the opening block
// (the first one that moves the camera). Conditions, variables and all other commands come with the script VM.
#pragma once
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace startopia {

enum class Deck { kSub, kMid, kBio };

// A segment of a deck: 16 cells along the ring, 32 across the tube.
constexpr int kSegmentCellsAlong = 16, kSegmentCellsAcross = 32;

struct RoomPlacement {
    std::string type;
    int x = 0, y = 0;  // grid cell of the corner with the smallest numbers
    Deck deck = Deck::kSub;
    int quarter_turns = 0;  // north 0, east 1, south 2, west 3
};

struct PortablePlacement {
    std::string type, content;  // content: what a crate holds, may be empty
    int x = 0, y = 0;
    Deck deck = Deck::kSub;
    int angle = 0;  // 2048 per turn
};

struct MissionStart {
    std::vector<Deck> locked_decks;
    std::vector<RoomPlacement> rooms;
    std::vector<PortablePlacement> portables;
    int energy = 0;                             // "set energy"
    std::optional<std::array<int, 5>> cam_pos;  // the numbers as written; their meaning comes with the camera
    // Exterior model folders below the game folder; these are the original's own defaults.
    std::string torus = "data/exteriors/torus1", hub = "data/exteriors/hub1", space = "data/exteriors/space/1";
};

// Cells a room covers, after its rotation. Throws for a room type that is not known yet.
struct Footprint {
    int along = 0, across = 0;
};
Footprint room_footprint(const RoomPlacement& room);

// Throws if a file is missing or one of the commands above is malformed.
MissionStart load_mission(const std::string& game_dir, int number);

}  // namespace startopia
