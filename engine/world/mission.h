// The start of a mission as its script describes it: missions/NN/mishNN.txt and the files it includes.
// ponytail: only the commands that shape the start view, taken from the ":autorun" blocks and the opening block
// (the first one that moves the camera). Conditions, variables and all other commands come with the script VM.
#pragma once
#include <array>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "world/sandbox.h"

namespace startopia {

enum class Deck { kSub, kMid, kBio };

// A segment of a deck: 16 cells along the ring, 32 across the tube.
constexpr int kSegmentCellsAlong = 16, kSegmentCellsAcross = 32;
// Each leaf of a bulkhead slides this far to its side, 16 a round (the exe, 0x4F9110); a cell is 256.
constexpr int kBulkheadOpen = 3534;

// A door or a piece of furniture in a room of free size. quarter_turns: a door's wall (north 0, east 1, south 2,
// west 3); for a bunk at 0 its entrance lies south of the pod, and each turn goes on clockwise.
struct Fitting {
    std::string type;  // "door", "bunk", "cell", "health_charts", "waiting_couch", "dispenser", "medi_bed",
                       // "x_ray_machine", "clock", ...
    int x = 0, y = 0;  // cell of the deck
    int quarter_turns = 0;
};

// How far a room is drawn: 0 a hologram, 1 its scaffold, 2 its insides, 3 finished.
constexpr int kStageBuilt = 3;
constexpr int kStagePlan = -1;  // of a room that is still being furnished
// What a factory can have in its queue (the exe, 0x47F460).
constexpr size_t kFactoryQueue = 9;

struct RoomPlacement {
    std::string type;
    int x = 0, y = 0;  // grid cell of the corner with the smallest numbers
    Deck deck = Deck::kSub;
    int quarter_turns = 0;  // north 0, east 1, south 2, west 3
    // Only for a room of free size: the floor plan as drawn, and what is in it.
    int along = 0, across = 0;
    std::vector<Fitting> fittings;
    int stage = kStageBuilt;  // kStagePlan: only its furniture is drawn, over the blueprint
};

struct PortablePlacement {
    std::string type, content;  // content: what a crate holds, may be empty
    int x = 0, y = 0;
    Deck deck = Deck::kSub;
    int angle = 0;       // 2048 per turn
    int landed = -1000;  // the round it was beamed down in, for the light around it
    int left_alone = 0;  // the round up to which no scuzzer clears it away: the player has just put it down
    int breeds = 0;      // junk only: the round after which vermin come out of it, 0: not drawn yet
    // Bombs only: the round in which it goes off, 0: defused. In the pattern buffer the rounds it has left: it does not
    // tick there.
    int fuse = 0;
};

// Energy that came or went somewhere: the number that rises over the place (docs/architecture.md, "Interface").
struct PriceTag {
    int amount = 0;      // what the station got, below zero: what it paid
    float x = 0, y = 0;  // cells of the sub deck
    int round = 0;       // when
    int lift = 0;        // how far above its place it starts, over the one before it
};
constexpr int kPriceTagRounds = 30;

struct MissionStart {
    std::vector<Deck> locked_decks;
    std::vector<RoomPlacement> rooms;
    std::vector<PortablePlacement> portables;
    int energy = 0;                             // "set energy"
    std::map<std::string, int> most_peeps;      // "set <race>_max" at the start
    std::optional<std::array<int, 5>> cam_pos;  // the numbers as written; their meaning comes with the camera
    // "load_builds 90", "load_class 90", "load_moods 91": files of another folder over the mission's own numbers.
    std::vector<std::pair<std::string, int>> loads;
    int collector_holds = 100000;  // energy per working collector
    // Exterior model folders below the game folder; these are the original's own defaults.
    std::string torus = "data/exteriors/torus1", hub = "data/exteriors/hub1", space = "data/exteriors/space/1";
};

struct Footprint {
    int along = 0, across = 0;
};
// Cells a room covers, after its rotation. Throws for a room type that is not known yet.
Footprint room_footprint(const RoomPlacement& room);
bool room_known(const std::string& type);
// The exe's number of the room, by which the tuning values go: "ROOM_DETERIORATIONS_LASER_0037". 0: not known.
int room_number(const std::string& type);
// "sub_deck", "mid_deck", "bio_deck"; throws for any other name.
Deck deck_named(const std::string& name);
// The player draws its floor plan and furnishes it.
bool room_scalable(const std::string& type);
// Whether the type may be built on that deck.
bool room_allowed(const std::string& type, Deck deck);

// Cells x to x + along - 1 and y to y + across - 1.
struct Area {
    int x, y, along, across;
};
// The two lifts, which every segment has in these places.
constexpr Area kLifts[] = {{0, 0, 3, 2}, {13, 30, 3, 2}};

// "placeportable type x y deck [angle [content]]", as the words of a script line.
PortablePlacement placed_portable(const std::vector<std::string>& words);
// Throws if a file is missing or one of the commands above is malformed.
MissionStart load_mission(const std::string& game_dir, int number, const ScriptOptions& options = {});

}  // namespace startopia
