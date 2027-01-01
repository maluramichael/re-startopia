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
// The segment a cell belongs to; those before the player's first one count down from -1.
constexpr int segment_of(int x) {
    return x >= 0 ? x / kSegmentCellsAlong : -((kSegmentCellsAlong - 1 - x) / kSegmentCellsAlong);
}
constexpr int within_segment(int x) {
    return x - segment_of(x) * kSegmentCellsAlong;
}
// Sixteen segments close the ring. A cell or segment has one number, those on the far side count down from the start:
// segments -8 to 7. What is counted on across the seam between 7 and -8 comes back to it here.
constexpr int kRingSegments = 16, kRingCells = kRingSegments * kSegmentCellsAlong;
constexpr int segment_on_ring(int segment) {
    return ((segment + kRingSegments / 2) & (kRingSegments - 1)) - kRingSegments / 2;
}
constexpr int cell_on_ring(int x) {
    return ((x + kRingCells / 2) & (kRingCells - 1)) - kRingCells / 2;
}
// The short way round from one cell to another, negative towards the lower ones.
constexpr int way_along(int from, int to) {
    return cell_on_ring(to - from);
}
// Each leaf of a bulkhead slides this far to its side, 16 a round (the exe, 0x4F9110); a cell is 256.
constexpr int kBulkheadOpen = 3534;

// A player's segments of one deck along the ring. 0 is the one the mission starts with, whatever is opened later.
// first and end() count on across the seam of the ring, so that end() is never below first, and so do the numbers of
// the segments behind the two ends: with one segment missing that is the same one, by a bulkhead each.
struct Span {
    int first = 0, count = 1;
    int moving = 0;              // the bulkhead opened last: the one between the segments moving - 1 and moving
    int opened = kBulkheadOpen;  // how far that has opened; all others stand open
    // Bulkheads open to a neighbour, broken or unlocked by two friends: 1 the one below first, 2 the one at end().
    int broken = 0;
    std::array<int, 2> forced{};               // how far those two have slid apart, like opened
    int end() const { return first + count; }  // the segment behind the last one
    int first_cell() const { return first * kSegmentCellsAlong; }
    int end_cell() const { return end() * kSegmentCellsAlong; }
    // The number of a segment of the ring as first and end() count, the first one from first on.
    int number_of(int segment) const { return first + ((segment - first) & (kRingSegments - 1)); }
    bool has(int segment) const { return number_of(segment) < end(); }
    bool closed() const { return count == kRingSegments; }  // the whole ring: no end is left
    // Whether the bulkhead between the segments behind - 1 and behind is the one that is opening. The last segment of
    // the ring opens on both sides.
    bool opening(int behind) const {
        return opened < kBulkheadOpen &&
               (number_of(behind) == number_of(moving) || (closed() && number_of(behind) == first));
    }
};

// A door or a piece of furniture in a room of free size. quarter_turns: a door's wall (north 0, east 1, south 2,
// west 3); for a bunk at 0 its entrance lies south of the pod, and each turn goes on clockwise.
struct Fitting {
    std::string type;  // "door", "bunk", "cell", "health_charts", "waiting_couch", "dispenser", "medi_bed",
                       // "x_ray_machine", "clock", ...
    int x = 0, y = 0;  // cell of the deck
    int quarter_turns = 0;
};

// The third of the work a room is in: 0 its scaffold grows, 1 its insides, 2 its shell; 3 finished.
constexpr int kStageBuilt = 3;
constexpr int kStagePlan = -1;  // of a room that is still being furnished
// What a factory can have in its queue (the exe, 0x47F460).
constexpr size_t kFactoryQueue = 9;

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
    float rot = 0;  // how far it has spoiled, at 1 it is damaged goods
    int rots = 0;   // the round of the next step of that, 0: not drawn yet
    int value = 0;  // damaged goods: what they still bring in the recycler. A scuzzer: Scuzzer::junk_value
    // Not a crate but what the player beamed up as it was: kBeamedScuzzer, content as in its crate; kDeadBody, somebody
    // who has died, content: the race; kBeamedPiece, a piece of furniture out of a room, content: Fitting::type.
    int battery = 0, condition = 0, junk = 0;  // a scuzzer's
    int number = 0, died = 0, skin = 0;        // a body's: the number of the peep, the round of its death, Peep::skin
};
constexpr const char *kBeamedScuzzer = "scuzzer", *kDeadBody = "body", *kBeamedPiece = "furniture";
// A piece of furniture that goes into a room as it is: beamed up, or in the crate a demolished room leaves.
inline bool is_piece(const PortablePlacement& p) {
    return p.type == kBeamedPiece || p.type == "furniture_crate";
}

// How much of its rot is to be seen on a crate: from the half on, 0 to 8.
inline int rot_look(const PortablePlacement& crate) {
    return crate.rot < 0.5f ? 0 : static_cast<int>((crate.rot - 0.5f) * 16);
}

// The shelves of a cargo hold: six rows of six places, the first at the top.
constexpr int kCargoSlots = 36, kCargoColumns = 6;
struct StoredCrate {
    PortablePlacement crate;
    int slot = 0;
    bool waiting = false;  // the droid has not brought it to its place yet
};

struct RoomPlacement {
    std::string type;
    int x = 0, y = 0;  // grid cell of the corner with the smallest numbers
    Deck deck = Deck::kSub;
    int quarter_turns = 0;  // north 0, east 1, south 2, west 3
    // Only for a room of free size: the floor plan as drawn, and what is in it.
    int along = 0, across = 0;
    std::vector<Fitting> fittings;
    int stage = kStageBuilt;         // kStagePlan: only its furniture is drawn, over the blueprint
    std::vector<StoredCrate> cargo;  // of a cargo hold
};

// Energy that came or went somewhere: the number that rises over the place (docs/engine/interface.md, "Interface").
struct PriceTag {
    int amount = 0;      // what the station got, below zero: what it paid
    float x = 0, y = 0;  // cells of the sub deck
    int round = 0;       // when
    int lift = 0;        // how far above its place it starts, over the one before it
    Deck deck = Deck::kSub;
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
    int research_halves = 2;       // half points a work step in a laboratory counts
    // Exterior model folders below the game folder; these are the original's own defaults.
    std::string torus = "data/exteriors/torus1", hub = "data/exteriors/hub1", space = "data/exteriors/space/1";
};

struct Footprint {
    int along = 0, across = 0;
};
// Cells a room covers, after its rotation. Throws for a room type that is not known yet.
Footprint room_footprint(const RoomPlacement& room);
bool room_known(const std::string& type);
// Every type room_footprint knows.
std::vector<std::string> room_type_names();
// The exe's number of the room, by which the tuning values go: "ROOM_DETERIORATIONS_LASER_0037". 0: not known.
int room_number(const std::string& type);
// "sub_deck", "mid_deck", "bio_deck"; throws for any other name.
Deck deck_named(const std::string& name);
// The player draws its floor plan and furnishes it.
bool room_scalable(const std::string& type);
// Whether it is one piece of furniture that stands where it is put, bench, lamp or litter bin, and not a room: it can
// be beamed up and set down on any free cells (World::beam_free).
bool room_is_furniture(const std::string& type);
// The row of the moods files a passing peep gets from admiring this piece, nullptr: nobody stops for it.
const char* admired_mood(const std::string& type);
// The Rough, Cocktail or Beer Bar.
bool bar_room(const std::string& type);
// The least side of a room of free size, 0: only the mission's ROOM_MIN_SIZE counts.
int room_least(const std::string& type);
// The stars of a hotel, 1 for the motel, 0: no hotel.
int hotel_stars(const std::string& type);
// Whether it has to stand at one of the two long walls of the hull, its back to it (the exe's flag 8).
bool room_at_wall(const std::string& type);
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
// player: whose script, as load_mission_script.
MissionStart load_mission(const std::string& game_dir, int number, const ScriptOptions& options = {}, int player = 1);

}  // namespace startopia
