// The station while a mission is played, without window or renderer. It runs in rounds, six a second whatever the
// frame rate (docs/oracle.md), every round the rooms settle their energy and the scuzzers do their work
// (docs/engine/simulation.md, "Energy" and "Scuzzers").
#pragma once
#include <algorithm>
#include <array>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "formats/ssm.h"  // Vec3
#include "world/casino.h"
#include "world/class_data.h"
#include "world/disco.h"
#include "world/floor.h"
#include "world/fountain.h"
#include "world/holosuite.h"
#include "world/land.h"
#include "world/mission.h"
#include "world/orophux.h"
#include "world/room_doors.h"
#include "world/war.h"

namespace startopia {

// The numbers of the cells walkers go to, over a grid of the whole ring. x may count on across its seam.
constexpr int kGridCells = kRingCells * kSegmentCellsAcross;
constexpr int grid_cell(int x, int y) {
    return y * kRingCells + cell_on_ring(x) + kRingCells / 2;
}
constexpr int grid_x(int cell) {
    return cell % kRingCells - kRingCells / 2;
}
constexpr int grid_y(int cell) {
    return cell / kRingCells;
}
// The room with its pieces so many cells on along the ring.
RoomPlacement moved_along(RoomPlacement room, int cells);
constexpr int kBufferSlots = 10;  // of the pattern buffer
// A room takes this much work a cell of its floor; a scuzzer does SCUTTER_BUILD_RATE (15) x 4 of it a round.
constexpr int kWorkPerCell = 255, kWorkPerRound = 60;
constexpr int kWearMost = 65535;  // Room::wear

// The pieces a room of free size takes besides doors, in the order of the build window: the one it needs first, those
// that only look nice last.
std::vector<std::string> room_furniture(const std::string& room);
// The cells a door or a piece of furniture takes, its own cell first. floor_only: those its model brings a floor for.
std::vector<std::array<int, 2>> fitting_cells(const Fitting& piece, bool floor_only = false);
// The cell of the pointer that holds the piece where it is, and the other way round: the piece held at the pointer's
// cell, which comes in as its x and y.
std::array<int, 2> fitting_pointer(const Fitting& piece);
Fitting held_fitting(Fitting piece);
// Where a piece is used from: cells from the middle of its own one, and which way the user faces (north 0, east 1,
// south 2, west 3), both turned with the piece.
struct UseSpot {
    float x = 0, y = 0;
    int quarter_turns = 0;
};
std::vector<UseSpot> fitting_uses(const Fitting& piece);
// Whether the piece has a place in the plan beside what is in it: every cell inside and free, a door and what hangs on
// a wall at the wall it is turned to.
bool can_fit(const RoomPlacement& room, const Fitting& piece);
// Whether it is a door or hangs on a wall: the clock and the image projector.
bool on_wall(const std::string& type);
// That piece, one that hangs on a wall turned to a wall its cell lies on if it can.
Fitting against_wall(const RoomPlacement& room, Fitting piece);
// A door and the piece the room works with at least.
bool furnished(const RoomPlacement& room);

// The technology tree's name of a room or piece of furniture, and the way back (research.cpp).
std::string tech_name(const std::string& type);
std::string engine_tech(const std::string& tech);
bool in_tree(const std::string& tech);
// What a technology of the tree leads to, in the tree's order, and what is known along with it; "" where there is none.
struct TechLinks {
    std::array<std::string, 3> next;
    std::string along;
};
TechLinks tech_links(const std::string& tech);
// A piece of laboratory furniture: the rounds of one work step there and what it brings a scientist of that skill; 0
// for everything else.
int study_rounds(const std::string& piece);
int study_points(const std::string& piece, int skill);

// A crate on the floor that is opening, open, or on its way back: closing, or folding up once its content is out (the
// exe, 0x407D20). Only for the picture: not saved.
struct CrateShow {
    PortablePlacement crate;
    int opened = 0;     // the round its lid started
    int ends = -1;      // the round it starts to close or fold, -1: as long as it is in hand
    bool used = false;  // it folds up and is gone, instead of closing
};
// Rounds. assumption: 10 pictures a second of the model's takes, as the footage shows.
constexpr int kCrateOpening = 3, kCrateClosing = 3, kCrateFolding = 6;
constexpr int kScutterUnpack = 22;  // rounds a scuzzer's crate stays open (the exe, 0x407790)
constexpr int kStowAfter = 180;     // rounds a crate has to have stood there (the exe, 0x440940)

// A crate the factory is to make, and what was paid for it.
struct Product {
    std::string type, content;
    int price = 0;
};

// The recycler's energy and the arm on top of it that shoots it at a collector (docs/engine/people.md, "Recycler").
struct Arm {
    enum class State { kRest, kAim, kReturn, kCool };
    struct Door {
        bool moving = false;          // somebody has thrown something in: it opens and shuts once
        int position = 0, speed = 2;  // 0 to 63
    };
    static constexpr int kTurn = 2048 * 256;  // a full turn of the angles below
    std::array<Door, 4> doors;                // by work place: north, east, south, west
    int pending = 0;                          // energy that waits for the next shot
    int shots = 0;                            // doors that have shut since the last ones
    State state = State::kRest;
    int count = 0;                                     // steps until it shoots, or has cooled down
    int glow = 0;                                      // of the muzzle, 0 to 255
    std::array<int, 3> angles{}, before{}, towards{};  // turn, lower and upper joint: now, a round ago, aimed at
    int collector = -1;                                // the room it shoots at, an index into World::rooms
    int fired = -1000;                                 // the round of the last shot
};

// The diagnosis droid that belongs to health charts (sickbay.cpp). It hovers above them until a Grey calls it.
struct Medidroid {
    enum class State { kHome, kCalled, kDiagnosis, kTreats, kReturns };
    static constexpr int kTreatRounds = 50;
    State state = State::kHome;
    int patient = -1;  // number of the peep it is there for
    int count = 0;     // rounds of that state
    // Along the ring, across and above the floor, in 256ths of a model unit: now, a round ago, where it flies to.
    std::array<int, 3> at{}, before{}, towards{};
};

// The droid that sorts a cargo hold into its shelves, and the barrier its scuzzers wait at (cargo.cpp; the exe,
// 0x5752D0 and 0x576460).
struct CargoDroid {
    enum class State { kRest, kReturns, kFetches, kStows };
    static constexpr int kBarrierOpen = 540, kBarrierStep = 40;  // 2048 per turn, BARRIER_MAX_OPEN_ANGLE
    static constexpr int kUnit = 256;                            // of the numbers below in a model unit
    State state = State::kRest;
    int slot = -1;    // of the crate it works on
    int handed = -1;  // of the crate a scuzzer has put down inside the barrier
    int cursor = 0;   // the slot it looks at next
    // In the frame of the hold's model: now, a round ago, where it flies to. It starts where the exe puts it
    // (0x575190).
    std::array<int, 3> at{46 * kUnit, -300 * kUnit, -10 * kUnit}, before = at, towards = at;
    int turn = 0, turn_before = 0, turn_towards = 0;  // 2048 * kUnit per turn
    int reach = 0, reach_before = 0;                  // how far the crate is out of the droid
    int barrier = 0, barrier_before = 0;              // 0: shut, kBarrierOpen: open
};

// Something beamed into the field of a cargo hold's window, until its time is up.
struct Auction {
    PortablePlacement crate;
    int ends = 0;  // the round
};

struct Room {
    RoomPlacement at;
    Footprint size;        // after its rotation
    int running_cost = 0;  // cells x RunningCostPerMapSquare; below zero the room supplies energy
    bool switched_on = true;
    int power = 255;                     // 0 to 255, moves by 8 a round; the room works above 127
    int priority = 0;                    // how close the energy sources are; a higher one is served first
    int next_second = 0, countdown = 0;  // energy node only: when it takes energy from the store
    int port_wait = 0;                   // rounds before the port can take another load
    int work = 0, work_needed = 0;       // what the scuzzers have built of it, and what that takes
    int wear = 0;                        // 0 to 65535, comes with use
    bool faulty = false;                 // worn enough to serve badly, drawn anew every few minutes
    int fault_wait = 0;                  // rounds until that is drawn again
    int uses = 0;                        // how often a peep or scuzzer has used it
    int price = -1;                      // what a visitor pays, set in its window; -1: the usual one of its type
    // Recycler and litter bin: the rubbish that waits in it, and the energy it is worth. Sick bay: treatments its
    // supplies last for.
    int units = 0, value = 0;
    Arm arm;  // recycler only
    // Motel only, its one door (the exe, 0x45FA70): 0 shut to World::kDoorSteps open, what the last round moved it, the
    // number of the guest that has it (0: nobody), the rounds it stays shut after closing, and whether it is closing.
    int door = 0, door_moved = 0, door_held = 0, door_wait = 0;
    bool closing = false;
    // Sick bay: one for each of the fittings, those of the health charts are used. Empty: all are at home.
    std::vector<Medidroid> medidroids;
    // Dine-o-mat: what it may stock itself with, a bit for each of the three foods, and the servings left of each.
    int feeds = 1;
    std::array<int, 3> food{};
    // Factory: what it has to make, the first one in work, and the labour that has gone into that.
    std::vector<Product> queue;
    int labour = 0;
    // Laboratory: what is on its analyser, "": nothing, and the round in which the last of it was found out.
    std::string studies;
    int found = -1000;
    // Laboratory, for the picture only and not saved: since and until which round the light over its analyser burns. It
    // takes kShineFade rounds to come and to go.
    static constexpr int kShineFade = 26;
    int shone = 0, shines = -1000;
    // Laboratory: the crate that lies on the analyser while studies names something; it comes out when the room goes.
    std::optional<PortablePlacement> sample;
    bool packed = false;  // planned from a crate: a building site of it goes back into one
    CargoDroid droid;     // cargo hold only
    int shutter = 0;      // viewing gallery only: how far its two shutters have slid, 0: shut (gallery.cpp)
    // Cocktail bar, for the picture only and not saved: whether its pianist droid plays, the round it began or stopped,
    // and how many rounds it has played, which is how far its flight has got (bar.cpp).
    bool playing = false;
    int switched = -1000, played = 0;
    // Rooms of free size: one for each of the fittings, those of the doors are used. Empty: all are shut.
    std::vector<RoomDoor> doors;
    DiscoShow disco;    // disco only
    HoloShow holo;      // HoloSuite only
    Orophux orophux;    // Orophux only
    Casino casino;      // casino only
    Fountain fountain;  // fountain only
    // Security Column: the number of the peep it has its eye on, 0: none, the round it came out or went back, the round
    // of its last shot.
    int watches = 0, roused = -1000, fired = -1000;
    // How many fighters of each side are to shoot at it (combat.cpp).
    std::array<int, 4> marked{};

    bool built() const { return work >= work_needed; }
    bool working() const { return built() && power > 127; }
};

// A ride in the lift: the deck, cell and heading it was taken from, and the round it was taken in.
struct Ride {
    Deck from = Deck::kSub;
    int x = 0, y = 0, heading = 0;
    int round = -1000;  // none yet
};

// Whoever walks from cell to cell of a deck, around rooms and crates.
struct Walker {
    Deck deck = Deck::kSub;
    int x = 0, y = 0;            // the cell it is in or walking into
    int from_x = 0, from_y = 0;  // the cell it comes from
    int walked = 0;              // rounds of that step behind it
    int heading = 0;             // 2048 per turn, 0 towards +y
    Ride lift;                   // the last one
};

// A droid.
struct Scuzzer : Walker {
    // The last four are those of the security scuzzers (security.cpp).
    enum class Job {
        kIdle,
        kCharge,
        kCarry,
        kBuild,
        kRepair,
        kDump,
        kClean,
        kStow,
        kPatrol,
        kArrest,
        kEscort,
        kDefuse,
        kEmpty,  // a litter bin
        kLock    // at a bulkhead, on its owner's LockOrder (war.cpp)
    };
    int number = -1;  // stays the same as long as it is on the station
    Job job = Job::kIdle;
    // Room (charge, build, repair, dump, empty), the cell of the rubbish, of the bomb or of the patrol, the number of
    // the carry order or of the peep. Stowing: the cell of the crate, once that is in its arms the cargo hold.
    int target = -1;
    int busy = 0;  // rounds spent at the job
    int battery = 0, condition = 0;
    std::optional<PortablePlacement> load;  // the crate it carries
    int junk = 0;                           // pieces of rubbish it has picked up
    // What they are worth. As in the original it is not reset when they are dumped: every load brings the sum of all.
    int junk_value = 0;
    bool police = false;  // a security scuzzer: it patrols and arrests, and does none of the other work
};
// What a crate of one holds, as the scripts number the scuzzers.
constexpr const char* kPoliceScutter = "4";

// What a peep needs, in the order of the columns of the moods files. All go from 0 (bad) to 10000, but drunkenness.
enum Need { kMind, kBody, kSoul, kLove, kNourishment, kSleep, kFun, kToilet, kDrunkness, kNeeds };
constexpr int kNeedMost = 10000;

// Whoever stops for a chat when it meets somebody and neither has anything to do (contagion.cpp).
struct Talker : Walker {
    int number = 0;   // stays the same as long as it is on the station; below 0: vermin
    int idle = 0;     // the round since which it has nothing to do, 0: it has
    int wait = 0;     // the round from which on it wants to talk again
    int partner = 0;  // the number of who it talks to, 0: nobody
    int chat = 0;     // the round in which that chat ends
};

// What comes out of rubbish that is left lying.
struct Vermin : Talker {
    // A memau is one too (mission 8): it eats litter lying around and neither tires nor chats.
    bool memau = false;
    int eaten = 0, eating = 0;  // memau: how much, and the rounds left of this meal
    int mind = 10000;           // it goes when that is used up
    int age = 0;                // in rounds
    int diving = 0;             // rounds of its way back under the floor
    int target = -1;            // the cell it runs to, -1: it rests
};
// Rounds it takes to climb out of the floor and to dive under again: the lengths of its takes.
constexpr int kClimbRounds = 6, kDiveRounds = 5;

// A visitor or, once hired, a resident.
struct Peep : Talker {
    enum class Job {
        kIdle,
        kGo,
        kUse,
        kLeave,
        kAttack,
        kPlant,
        kFlee,
        kPanic,
        kSmash,
        kGarden,
        kMuster,
        kThrough,
        kBuildTemple,
        kRomp  // a visit to the bio deck
    };
    // What somebody in a bar is at (bar.cpp), in act: it is at its seat or has yet to walk there.
    enum InBar { kBarSits, kBarOrders, kBarDrinks, kBarTalks, kBarAsleep, kBarLeaves };
    // What a guest of a disco is at (disco.cpp), in act.
    enum OnFloor { kDances, kGoesOff };
    // How far the visit to an Orophux has got (orophux.cpp), in act.
    enum WithOrophux { kWaitsBelow, kAboard, kHasRidden };
    // What a guest of the casino is at (casino.cpp), in act. kTriesAgain: on its way out, only to come back.
    enum AtRoulesse { kStepsUp, kPresses, kBets, kWins, kLoses, kTriesAgain };
    // What a guest of a fountain does one after the other (fountain.cpp), in act.
    enum AtFountain { kArrives, kSitsDown, kSits, kGetsUp, kLingers };
    // What somebody in the Star Temple is at (temple.cpp): a visitor, anybody on the way out, a monk, a penitent.
    enum Act { kVisits, kLeaves, kWanders, kComes, kBlesses, kFetches, kPuts, kPraises, kKneels };
    enum Spy { kNoSpy, kAssassin, kSaboteur };
    std::string race;  // as in the scripts: "salt_hog", "grey", "male_siren"
    bool resident = false;
    std::array<int, kNeeds> needs{};
    int money = 0;  // what a visitor can still pay with
    Job job = Job::kIdle;
    int target = -1;  // the room it walks to or is in; kAttack: the number of its victim; kFlee, kPanic, kGarden: a
                      // cell; kSmash: a room; kMuster: the number of the muster point; kThrough: the
                      // cell before a broken bulkhead; kRomp: its spot, -1: none yet
    // Rounds in the room, below 0: until it is out of the recycler. kPanic: the runs it has still in it.
    int busy = 0;
    int since = -1;  // the round it took its place in the room's queue, -1: not there yet
    // The piece it uses, an index into the room's fittings: its bunk, its couch, its cell, the health charts it is
    // examined or works at. At a recycler or the security control its work place. kRomp: the segment.
    int place = -1;
    std::array<int, 3> talent{-1, -1, -1};  // skill, dedication, loyalty, 0 to 5; -1: not drawn yet
    int disease = 0;                        // the script's "infected", 1 to 12; 0: healthy
    int transport = 1;                      // bit n: it counts in the script's "array curedsofar n"; bit 0 is everybody
    bool patient = false;                   // it goes to a sick bay, or is in one, to be cured and not to work there
    bool cured = false;                     // it has been counted as cured, which happens once
    // How much of a criminal it is, 0 to 127; 0: none. Below zero: a convict, with so much of its sentence left.
    int crime = 0;
    int spy = kNoSpy;       // an agent in disguise
    int acts = 0;           // the round of its next deed
    int halted = 0;         // the round up to which it stands still for a security scuzzer
    bool thieving = false;  // what it does now it does as a crime
    int rank = 0;           // what a resident has been promoted to, 0 to kRankMost
    int learns = 0;         // the round after which a resident gets better at something
    // The disease its skin shows and how strongly, 0 to 255: it comes with a weak body and fades after the cure.
    int skin = 0, strength = 0;
    int slapped = 0;       // the rounds it still smarts from being thrown out of bed: no bed keeps it so long
    bool wrapper = false;  // left of a meal or a shop: it goes into a litter bin or onto the floor
    int drops_after = 0;   // the round up to which it holds on to it
    // What it turns aside to, an index into rooms(): the litter bin it takes it to, or a work of art it admires.
    int detour = -1;
    // In a sick bay: the piece it walks from, -1: from outside, and the rounds of that walk behind it. With place -1 it
    // walks out.
    int came = -1, stride = 0;
    std::string own;  // a scientist with nothing on the analyser: what it improves
    // 0: it belongs to the station's administrator; else to another one and it is an intruder here (combat.cpp).
    int side = 0;
    std::array<int, 4> marked{};  // how many fighters of each side are to shoot at it, up to kMarkMost
    int noticed = -1;             // the segment in which an intruder has been marked by itself
    // In the Star Temple. place is then a visitor's step of prayer, or the stone of a monk or a penitent; stride counts
    // the rounds of the walk from the first spot to the second, 256 to a cell.
    int act = kVisits;
    int charge = 0;  // a monk: the number of the visitor it blesses
    std::array<int, 4> spot{};
};
// The content of a scuzzer crate that holds a memau: the script asks for "cargoexists scutter_crate 20".
constexpr const char* kMemauCrate = "20";

// The converted, in their penance suits.
constexpr const char* kPenitent = "penance_suit";
constexpr int kTempleStones = 12, kTempleVisitors = 4;
// A new temple's altar comes down from the sky within so many rounds (the exe, 0x47AB10 and 0x47B940).
constexpr int kTempleDescent = 128;
// The bars and the Slugpartment (bar.cpp). Where the model of a counter or a table stands, in cells; whether it is a
// table; how many seats a bar has; whether a need is so low that nobody stays.
std::array<float, 2> bar_point(const Fitting& piece);
bool bar_table(const std::string& type);
bool bar_pod(const std::string& type);  // a table for one, in the middle of it
int bar_seats(const Room& room);
bool in_a_hurry(const Peep& p);
// Where the walk inside a bar or a disco has started, in cells.
std::array<float, 2> walk_start(const Peep& p);
// The pianist droid: whether it plays is told to it every round; where it flies, in cells, and how it is turned.
struct Pianist {
    std::array<float, 2> at{};
    int heading = 0;  // 2048 per turn
};
void tell_pianist(Room& room, int round);
Pianist pianist(const Room& room, float fraction);
// Where the steam rises over the counter of a bar: x and y in cells, z in model units above the floor. None for the
// cocktail bar, for a bar that does not work and for a room that is no bar.
std::optional<Vec3> counter_steam(const Room& room);
// The places before the window of a Viewing Gallery, and where one is, in cells.
constexpr int kGalleryPlaces = 6;
std::array<float, 2> gallery_place(const Room& room, int place);
// The Star Temple's stones and where the ascension is. Stone n stands where the mesh "temple(n+1)" of the model is.
struct Temple {
    int stones = 0, removing = 0;             // bit n: stone n is there; it is on its way out
    std::array<int, kTempleStones> height{};  // above its place, 0: it stands
    int state = 0, progress = 0;              // 0 waiting, 1 the ritual, 2 the penitents rise, 3 they fade
    int descent = 0;                          // how high over its place the new temple's altar still is
    // The cloud of fire over the new temple: rounds it has stood there (0: none) and how high.
    int wrath = 0, wrath_height = 0;
    std::array<float, 2> wrath_at{};  // in cells
};
// A spot around the middle of the temple in 256ths of a cell, the angle in 1024 a turn from +x towards +y; the angle
// of a stone; where somebody in the temple is, in cells, and whether it is still walking there.
std::array<int, 2> temple_spot(const Room& temple, float angle, int radius);
float temple_stone_angle(int stone);
std::array<float, 2> temple_position(const Peep& p, float more = 0);
bool temple_walks(const Peep& p);
bool temple_works(const Peep& p);  // a monk that blesses and puts up stones
// What a convict has to serve, in steps of so many rounds in its cell each.
constexpr int kSentence = 50, kSentenceRounds = 8;
// Rounds in which the door of a cell opens or shuts.
constexpr int kCellDoorRounds = 6;
// The rounds between two shots of a race without an attack take, and of a Security Column's beam on screen.
constexpr int kShotRounds = 6;
// Rounds since the last shot of somebody of that race who has been shooting for busy rounds; 0: fires now, -1: none
// yet.
int since_shot(const std::string& race, int busy);
constexpr int kRankMost = 5;
// The scripts' numbers of the diseases, 1 to 12: as the moods files name them, and as the class data does.
constexpr int kDiseases = 12;
const char* disease_name(int disease);
std::string disease_class(int disease);
// The one whose patients burst.
constexpr int kExplodyHead = 1;
// The most fighters one target or muster point calls (the exe's ATTACK_SPRITES_MAX).
constexpr int kMarkMost = 10;
// Where a side gathers its fighters.
struct Muster {
    int number = 0, side = 0;
    Deck deck = Deck::kSub;
    int x = 0, y = 0;
    int marks = 0;  // how many fighters it calls, 0: none yet
};
// Salt Hogs, Greys, Kasvagorians and Targs fight; everybody else runs from it.
bool fights(const Peep& p);
// Whether the station's administrator may set its fighters on it: an intruder or an agent.
bool targetable(const Peep& p);
// The rank a peep holds itself worth: the mean of its talents, never less than what it has.
int expected_rank(const Peep& p);
// Its needs move by so much, within their limits.
void change(Peep& p, const std::vector<int>& by);

// A tree, bush or water plant of the bio deck (the exe: class TREE).
struct Plant {
    int number = 0;
    int type = 0;                // (humidity band x 3 + temperature band) x 2, a bush one more; 18 to 20 live in water
    int x = 0, y = 0;            // its cell, both even
    int heading = 0;             // 2048 per turn
    float size = 0, before = 0;  // 1: the middle of what plants grow to; before: a round ago
    float full = 1;              // what this one grows to
    float state = 0;             // to 1 growing up, 1 grown, to 2 withering
    bool harvest = false;        // the player wants it cut as soon as it is full
};
constexpr int kPlantTypes = 21;
const char* plant_name(int type);                  // as the scripts count them: "tree_mtlm"
std::array<const char*, 2> plant_yield(int type);  // the crates it gives; nullptr: no second one

// The exe's order of the races; the scripts' numbers of them begin with 5.
constexpr const char* kRaces[] = {"salt_hog",   "grey",     "gor",   "targ",       "karmarama",
                                  "zedem_monk", "turakken", "siren", "male_siren", "gem_slug"};

// Port::Update (0x4683C0): 55 rounds down, at least one to clear the slots, 51 back up.
constexpr int kPortWait = 55 + 1 + 51;

// Somebody the script's place_peep brings.
struct Guest {
    std::string race;
    bool resident = false;
    std::array<int, 3> talent{-1, -1, -1};                              // as Peep::talent
    std::array<int, kNeeds> needs{-1, -1, -1, -1, -1, -1, -1, -1, -1};  // -1: as everybody of the race
    int disease = 0, transport = 1;                                     // as in Peep
    int side = 0;                                                       // likewise
    bool criminal = false, convict = false;
    int spy = Peep::kNoSpy;
    std::optional<std::array<int, 2>> at;  // the cell it appears on; none: at the port
};

struct Litter {
    int number = 0;
    Deck deck = Deck::kSub;
    int x = 0, y = 0;
    int breeds = 0;  // as PortablePlacement::breeds
};

// A patient that has burst: its body flies apart.
struct Burst {
    std::string race;
    int disease = 0;
    std::array<float, 2> place{};  // cells
    int heading = 0;
    int round = 0;  // when
    Deck deck = Deck::kSub;
};
constexpr int kBurstRounds = 64;  // until the pieces have faded
// How long somebody takes to die; its body can be beamed up after that. The longest of the takes has 0.9 seconds.
constexpr int kDyingRounds = 6;

// A tree or bush that a meteor has taken: the light that goes with it stands where it stood.
struct Burnt {
    int x = 0, y = 0;  // its cell
    int round = 0;     // when
};
constexpr int kBurntRounds = 40;  // until the light is gone

// A meteor in the air, and where one has come to the ground. Model units, z below zero is above the floor.
struct Rock {
    Vec3 at;
    uint32_t seed = 0;  // tells it apart
};
struct Impact {
    int x = 0, y = 0;  // model units
    int round = 0;     // when
};
constexpr int kImpactRounds = 6;  // until what it threw up is gone

// A bomb that has gone off, or a meteor that has hit.
struct Blast {
    Deck deck = Deck::kSub;
    int x = 0, y = 0;
    int round = 0;  // when
    bool meteor = false;
};
constexpr int kBlastRounds = 12;

// What goes off over a worn out room that is torn down, over its middle and over each of its pieces.
struct Razing {
    Deck deck = Deck::kSub;
    float x = 0, y = 0;  // cells
    float size = 0;      // model units: how far out its streaks start
    int round = 0;       // when
};
constexpr int kRazingRounds = 12;

// A starquake: when, and where if not everywhere.
struct Quake {
    int round = -1;  // -1: there was none
    std::optional<int> segment;
    std::optional<Deck> deck;
};

struct Energy {
    int stored = 0;              // the money of the station
    int earned = 0, spent = 0;   // what came into the store and left it since the last full minute
    int available = 0;           // what is left of this round's supply, stored energy included
    int demand = 0, supply = 0;  // running costs of this round

    // Every payment goes through here, so that the income graph knows of it. Below zero: something comes in.
    void take(int amount) {
        stored -= amount;
        (amount < 0 ? earned : spent) += amount < 0 ? -amount : amount;
    }
};
// What came in and went out in each of the last ten minutes, the latest at the end.
struct Balance {
    static constexpr int kMinutes = 10;
    std::array<int, kMinutes> earned{}, spent{};
};

class Archive;
class World;
// The angles at which the recycler's arm points at the collector, as Arm::towards.
std::array<int, 3> arm_aim(const Room& recycler, const Room& collector);
// How high the head of a race is and how wide it is, in model units.
struct PeepSize {
    int height, radius;
};
PeepSize peep_size(const std::string& race);
// Where the droid of these health charts waits, as Medidroid::at.
std::array<int, 3> medidroid_home(const Fitting& charts);
// Whether it has gone into a room and is out of sight there: the lavotron, a bunk of the berth, a cell of the brig.
bool hidden(const World& world, const Peep& p);
// The door of a room of free size that is gone through from that cell, by its fitting; -1: none.
int door_behind(const Room& room, int x, int y);

class World {
public:
    static constexpr int kRoundsPerSecond = 6;
    static constexpr int kFramesPerRound = 30 / kRoundsPerSecond;  // of the takes of the models
    // ponytail: the scuzzers' speed is not measured in the original; a cell in two rounds looks like it.
    static constexpr int kRoundsPerCell = 2;
    // Stowing at a hold's barrier, Scuzzer::busy: 1 it waits for the barrier, from 2 on it drives in, at kStowDrop it
    // puts the crate down, then it drives out for kStowDrive rounds.
    static constexpr int kStowDrive = 3, kStowDrop = 2 + kStowDrive;
    // ponytail: the original waits for the end of each take at the machine.
    static constexpr int kVendorRounds = 24;
    // The dine-o-mat's foods, each a switch in its window (the exe, 0x47D660): made of energy, of a crate of food
    // supplies, of a crate of ore. The two from crates have a gauge.
    enum Food { kEnergyFood, kCargoFood, kOreFood, kFoods };
    // How long a customer stays in a shop (the exe, 0x476F60).
    static constexpr int kShopRounds = 80;
    // The lift (the exe, 0x423AB0): a passenger is on the other deck at once, takes this long to appear there (it does
    // nothing meanwhile), and this long to vanish where it was (CZSuckyPeep, 0x5CC0B0).
    static constexpr int kAppearRounds = 16, kVanishRounds = 32;
    // The motel's door (0x4600C0, 0x45FA70): HOTEL_DOOR_OPEN_RATE 0.05 times 4 a round, shut for HOTEL_DOOR_DELAY / 4
    // after closing. A guest takes one of the compartments, each of which has a window.
    static constexpr int kDoorSteps = 5, kDoorPause = 7;
    // As many as the hotel's model has windows "roomNN" (0x625450 and its two brothers).
    static int compartments(const std::string& type) { return hotel_stars(type) > 1 ? 4 : 9; }
    // The exe's defaults: a crate of medical supplies lasts for so many treatments, without one each costs its share.
    static constexpr int kCrateUses = 20, kCrateWorth = 1000;
    // What a piece of junk or litter is worth in the recycler, and how many of them a scuzzer carries (the exe's
    // JUNK_DEFAULT_VALUE and SCUTTER_MAX_JUNK).
    static constexpr int kJunkValue = 10, kMaxJunk = 10;

    // The mission's rooms, portables and energy, with the numbers from the game's files.
    // level_seed: the land of the bio deck is made of it, as the floor is.
    // player: whose part of the station this is, 1 the human, 2 and up a computer administrator. Cells and segments
    // count from that one's first segment (PLAYER_<n>_SEGMENT).
    World(const std::string& game_dir, int mission, const MissionStart& start, uint32_t level_seed = kOracleLevelSeed,
          int player = 1);

    void step();  // one round

    // A finished room that is switched on. Throws if its type has no class data or its cells are not free.
    void add_room(const RoomPlacement& at, Footprint size);

    // Whether the player may build there (docs/engine/simulation.md, "Building").
    bool can_place(const RoomPlacement& at) const;
    // A floor cell of the segment with no room, lift or crate on it: a crate can be put down there.
    bool free_cell(Deck deck, int x, int y) const;
    // The cells of a plan nothing can be built on: taken, at a wall or an end of a segment, or on the outline of
    // another room.
    std::vector<std::array<int, 2>> blocked_cells(const RoomPlacement& at) const;
    // The crate portables[portable] goes into the pattern buffer. false if that is full, or if it is somebody who is
    // still dying.
    bool beam_in(size_t portable);
    // Likewise a scuzzer, which gives up its job and leaves the crate it carries where it is, and a piece of furniture
    // of a finished room of free size that nobody uses (beam.cpp). Nothing of that costs energy. Peeps cannot be beamed
    // up, but their bodies are portables.
    bool beam_scuzzer(size_t scuzzer);
    bool beam_piece(size_t room, size_t piece);
    // A bench, lamp or litter bin standing free (room_is_furniture): the same, into the buffer as a piece of furniture
    // that comes down on any free cells again (can_stand). false while somebody is on the way to it.
    bool beam_free(size_t room);
    // What a visitor pays in that room.
    int visit_price(const Room& room) const;
    // An arrow of the room's window, -1 or 1: steps of 1, 2, 5 or 10 by the size of the price (the exe, 0x557BA0),
    // from 0 to ROOM_ENERGY_MAXIMUM_MULTIPLIER times the usual one (0x556E80). false: it is at that end already.
    bool step_price(size_t room, int direction);
    // Switches a dine-o-mat's food on or off. What is in stock stays, a food switched off is not served.
    void switch_food(size_t room, Food food);
    // How many servings a dine-o-mat holds of a food.
    int food_max(Food food) const;
    // The number of the guest that has this bunk of a berth (an index into its fittings) or this compartment of a
    // motel, 0: nobody.
    int sleeper(size_t room, int place) const;
    // Slaps a sleeper, as the portrait in the room's window does: it leaves its bed in the next round. false: it has
    // none.
    bool wake(int number);
    // How much a full shop or sick bay holds of what Room::units counts.
    int stock_max(const Room& room) const;
    // The power switch of a room's window; a collector has none.
    bool switch_room(size_t room);
    // Tears a room down (beam.cpp). One that shows no damage comes back as a crate with its plan, once it is built
    // every piece of furniture as a crate of its own; a building site from the build menu and a damaged room bring the
    // room's RecycleValue instead, and so does every door. Of a finished room that lies around as rubbish for the
    // scuzzers, a site pays it back at once. Whoever had to do with the room lets go of it.
    bool demolish(size_t room);
    // Whether such a piece fits on the cells of that placement: all of them free floor, nothing else asked.
    bool can_stand(const RoomPlacement& at) const;
    // The crate in buffer[slot] goes back onto the floor, whatever it is also into a recycler, medical supplies into a
    // sick bay and what keeps there into a cargo hold with a free place. A scuzzer goes on working, a piece of
    // furniture needs a room it belongs in and fits into with those quarter turns. false if there is no place for it.
    bool put_down(size_t slot, Deck deck, int x, int y, int quarter_turns = 0);
    // The hard plan crate in buffer[slot] becomes its room, at no cost, for the scuzzers to build. A scuzzer crate
    // becomes a scuzzer on the free cell, a technology crate its technology. false if the crate is none of these or
    // there is no place for it.
    bool unpack(size_t slot, int x, int y, Deck deck, int quarter_turns);
    // The same for the crate portables[portable], which stays on the floor until then: it needs no free slot. A scuzzer
    // steps out where its crate stands.
    bool unpack_standing(size_t portable, int x, int y, Deck deck, int quarter_turns);
    // Finished rooms of one type: the mission's port_count, berth_count, lavotron_count, vendor_count, charger_count.
    int count(const std::string& type) const;
    int standing(const std::string& type) const;  // those still being built as well
    int sites() const;                            // rooms the scuzzers have still to build: blueprint_count
    int room_count() const;                       // built rooms, furniture left out: the scripts' room_count
    // Portables of the type on the floor, in the pattern buffer, in the cargo holds and on a scuzzer. An empty content:
    // any. This is the script's cargoexists.
    int cargo(const std::string& type, const std::string& content = "") const;
    // What a crate is worth before a trader's percentage: a room's plans its CostToBuild, furniture its
    // CostToBuyFurniture, a scuzzer 1000, goods their CARGO_BASIC_RRP (the exe, 0x57F570). 0: nobody trades it.
    int list_price(const std::string& type, const std::string& content) const;
    // What a crate is worth in a recycler (the exe's virtual slot 0x74 of the crates).
    int recycle_value(const std::string& type, const std::string& content) const;
    int recycle_value(const PortablePlacement& crate) const {
        return crate.value ? crate.value : recycle_value(crate.type, crate.content);
    }
    // Whether a crate type is trade goods: it has no use on the station but to be sold.
    static bool goods(const std::string& type);
    // Whether a crate type can be stored in a cargo hold, and spoils outside of it: everything but rubbish.
    static bool storable(const std::string& type);
    // The working cargo hold of that deck with a free place, an index into rooms(), -1: none.
    int hold_for(Deck deck) const;
    int stow_hold(Deck from) const;  // where a scuzzer takes a crate from there: any open deck
    // The crate into the hold rooms()[room]. false if it does not keep there, or there is no place.
    bool store(size_t room, const PortablePlacement& crate);
    // The crate on that place of the hold into the pattern buffer. false if there is none or the buffer is full.
    bool take_out(size_t room, int slot);
    // One of the crates in the holds is gone. false if there is none of that kind.
    bool use_up(const std::string& type, const std::string& content);
    // buffer[slot] is beamed into the auction field. false if there is nothing on that slot.
    bool auction(size_t slot);
    const std::vector<Auction>& auctions() const { return auctions_; }
    // Auctions that have ended without a bid since the last call: MissionRun tells the player.
    int take_unsold() { return std::exchange(unsold_, 0); }
    // What a factory can make: goods, scuzzers and the plans of the rooms and furniture the player knows.
    // ponytail: assumption, the original's list is not read.
    std::vector<Product> products() const;
    // Orders one of products() at the factory rooms()[room] and pays for it. false if that is none that stands, its
    // queue of kFactoryQueue is full or the energy is not there.
    bool produce(size_t room, const std::string& type, const std::string& content);
    // The last order of its queue is taken back, for what was paid. false if the queue is empty.
    bool cancel_product(size_t room);
    // Whether merchant ships can trade: a working star dock and a Targ at a working comsensor (docs/mechanik.md).
    bool trading_port() const;
    // The lifts of the player's segments: the script's lift_count.
    int lifts() const { return segments() * static_cast<int>(std::size(kLifts)); }
    // The script's placeportable.
    void add_portable(const PortablePlacement& p);
    // The crate portables[portable] is gone, and nobody is to carry it.
    void remove_portable(size_t portable);
    // Technology the player knows: "@berths", "@vendor". discover, a technology crate unpacked, or research.
    bool knows(const std::string& tech) const { return level(tech) > 0; }
    // How much of the points to the next level of that technology have been done, 0 to 1; the name without '@'.
    float decoded(const std::string& tech) const;
    // 0: unknown, 1: discovered, above that improved, 10 at most: what the scripts read as "@vendor".
    int level(const std::string& tech) const;
    // Whether the research chart has a place for it: the tech files do not close it. What they leave out is open there
    // (the exe, 0x4C5050). The name without '@'.
    bool charted(const std::string& tech) const;
    void discover(const std::string& tech);
    // The teleporter's "everything": every room and piece of furniture is known and the collectors are full.
    void give_everything();
    // What the tree calls the thing in a crate, "": nothing to research.
    static std::string tech_in(const std::string& type, const std::string& content);
    // What the analyser would learn from that crate now, as the tree calls it; "": nothing.
    std::string lesson(const PortablePlacement& crate) const;
    // The crate onto the analyser of the laboratory rooms()[room], which keeps one thing at a time. false if there is
    // none, it is busy or there is nothing to learn: the crate is then still the caller's.
    bool analyse(size_t room, const PortablePlacement& crate);
    int discoveries() const { return discoveries_; }
    // Whether the build menu offers the room: its technology is known.
    bool can_order(const std::string& type) const;
    // A room from the build menu, without a crate: for CostToBuild and what is in it, for the scuzzers to build.
    bool order(const RoomPlacement& at, bool planned = true);  // planned: only what it has the plans of
    int order_price(const RoomPlacement& at) const;            // the room and what is in it
    // A tuning value of the mission; otherwise: the exe's own, where no file names it.
    float tuned_real(const char* name, float otherwise) const;
    int tuned(const char* name, int otherwise) const;
    int usual_price(const Room& room) const;
    float price_factor(const Room& room) const;  // the set price in usual ones
    float price_weight(const Room& room) const;  // of a visitor's score of the place
    // The script's place_peep queues a guest unless it gives a position.
    void add_peep(const Guest& guest);
    void admit(const Guest& guest, int cell = -1);  // on deck now, by default beside the first port
    int port_queue_standard() const;
    int port_queue_priority() const { return static_cast<int>(priority_.size()); }
    const Temple& temple() const { return temple_; }
    bool stones_moving() const;             // of the temple
    bool shutters_moving(Deck deck) const;  // of a Viewing Gallery
    int temple_room() const;                // an index into rooms(), -1: no temple
    int temple_monks() const;               // hired zedem monks
    int ascensions() const { return ascensions_; }
    int converted() const { return converted_; }  // visitors the temple has made penitents
    // How long a doctor of that skill treats at one of the pieces for the hard cases (dispenser, medi_bed,
    // x_ray_machine).
    static int piece_rounds(const std::string& type, int skill);
    // The script's arrays curedsofar, deathssofar, arrivalssofar and departuressofar: by transport, 0 counts everybody.
    int cured(int transport = 0) const { return cured_.at(static_cast<size_t>(transport)); }
    int deaths(int transport = 0) const { return deaths_.at(static_cast<size_t>(transport)); }
    int arrived(int transport = 0) const { return arrived_.at(static_cast<size_t>(transport)); }
    int departed(int transport = 0) const { return departed_.at(static_cast<size_t>(transport)); }
    // rehabssofar and escapessofar, likewise: who has served a sentence, and convicts that left before.
    int rehabilitated(int transport = 0) const { return rehabs_.at(static_cast<size_t>(transport)); }
    int escaped(int transport = 0) const { return escapes_.at(static_cast<size_t>(transport)); }
    // The mission's convict_count: those that have not served their sentence yet, in a cell or not.
    int convict_count() const;
    // Cells of the working brigs that nobody has been given.
    int free_cells() const;
    // Whether the prisoner is behind the door of its cell, and how far that is open, 0 to 1.
    bool locked_up(const Peep& p) const;
    float cell_door(const Peep& p, float fraction = 0) const;
    // How near a convict is to leaving, 0 to 1: the ball over its head goes from green to red.
    float restless(const Peep& p) const;
    // Guards at the working security controls.
    int guards() const;
    // How far a Security Column looks, in cells: the more skill at the security controls, the farther.
    int column_range() const;
    // And one without anybody there: what a column that is not built yet shows.
    int column_least() const;
    // Whether a shot from one cell of a deck reaches the other: no room and no shut bulkhead in between (combat.cpp).
    bool line_of_fire(Deck deck, int x0, int y0, int x1, int y1) const;
    // The strength with which that peep's laser hits at a cell of its deck (security.cpp).
    double laser_power(const Peep& p, int x, int y) const;
    // The script's "disallow decks" and "allow decks".
    void lock(Deck deck, bool locked);
    // Whether the player can put that piece of furniture up: those for the hard cases have to be known, by a plan
    // bought from a trader or from the script ("@dispenser").
    bool can_furnish(const std::string& type) const;
    int segment_decks() const;  // the decks of segments the player holds, usable or not (the exe, 0x4F4010)
    bool locked(Deck deck) const { return std::find(locked_.begin(), locked_.end(), deck) != locked_.end(); }
    // The mission's scutter_count and police_scutter_count. Assumption: the first is without the second, and those in
    // the pattern buffer still belong to the station.
    int scutter_count() const { return static_cast<int>(scuzzers_.size()) + cargo(kBeamedScuzzer) - police_count(); }
    int police_count() const;
    const std::vector<Scuzzer>& scuzzers() const { return scuzzers_; }

    const std::vector<Peep>& peeps() const { return peeps_; }
    // plants.cpp. The plants of the bio deck: what a spot gives a plant of that type each round, whether one can be put
    // on that cell, the planting itself, the player's mark for harvest, and the script's tree_*_count and bush_*_count.
    const std::vector<Plant>& plants() const { return plants_; }
    float plant_growth(int type, int x, int y) const;
    bool plantable(int x, int y) const;
    bool sow(int type, int x, int y, int heading = 0);
    bool mark_harvest(size_t plant);
    // Combat (combat.cpp). Calls one fighter of the side more (by 1) or less (-1) to a peep or room.
    // The segments an intruding side holds, a bit each by our numbers: its lasers are strong only near them. Side 0
    // holds the station.
    void hold(int side, int segments) { held_[static_cast<size_t>(side)] = segments; }
    void mark_peep(int number, int side, int by);
    void mark_room(size_t room, int side, int by);
    // The same for a muster point, which goes when the last call is taken back or it has none.
    void mark_muster(int number, int by);
    int called(int side) const;  // fighters of that side its targets and muster points ask for
    // A new muster point on a free cell, its number; 0: there is none to be had there.
    int place_muster(int side, Deck deck, int x, int y);
    const std::vector<Muster>& musters() const { return musters_; }
    int plant_count(const std::string& name) const;
    // The mission's vermin_count is their number.
    const std::vector<Vermin>& vermin() const { return vermin_; }
    const std::vector<Burst>& bursts() const { return bursts_; }
    const std::vector<Blast>& blasts() const { return blasts_; }
    const std::vector<Razing>& razings() const { return razings_; }
    // Trees of the bio deck that have just gone. Only for the picture, so it is not saved.
    const std::vector<Burnt>& burnt() const { return burnt_; }
    // The meteors over a deck, so far (0 to 1) into the round.
    std::vector<Rock> rocks(Deck deck, float into) const;
    // Where one has just come to the ground; not saved either.
    const std::vector<Impact>& impacts() const { return impacts_; }

    // disasters.cpp. Segments as ours, not as the scripts count them.
    // The script's meteor_shower: so many meteors hit that segment in the next rounds. Nothing happens to one that is
    // not the player's.
    void meteor_shower(Deck deck, int segment, int quantity);
    // The script's quake, strength in 16: at once, in all segments and decks unless one is named.
    void quake(int strength, std::optional<int> segment = std::nullopt, std::optional<Deck> deck = std::nullopt);
    const Quake& last_quake() const { return quake_; }
    // The script's evacuate: everybody leaves that deck of the segment and stays away for so long.
    void evacuate(Deck deck, int segment, int seconds);
    // Whether peeps flee from there: it is evacuated, or something was hit.
    bool scared(Deck deck, int segment) const;
    // The mission's <race>_count, with residents and visitors, and its resident_count.
    int peep_count(const std::string& race) const;
    void add_memau(Deck deck, int x, int y);
    int resident_count() const;
    // The script's <race>_every and <race>_max: visitors come through the port, one every so many seconds while there
    // are fewer of the race. 0: none.
    void set_arrivals(const std::string& race, int every, int most);
    // What hiring costs in energy.
    int hire_price(const Peep& p) const;
    // Where a peep that has gone into its room ends up, in cells, and the rounds it takes to walk there.
    std::array<float, 2> inside(const Peep& p) const;
    int walk_in(const Peep& p) const;
    // Whether it stands before a shut door for the next round.
    bool waits_at_door(const Peep& p) const;
    // Somebody in a bar that has reached its seat.
    bool seated(const Peep& p) const;
    // Somebody in a disco that has reached its spot on the floor.
    bool dancing(const Peep& p) const;
    // Somebody that has just come out of the lift.
    bool appearing(const Walker& w) const { return round_ - w.lift.round < kAppearRounds; }
    // Where a patient or a doctor is at that piece of the sick bay it is in, in cells; -1: outside.
    std::array<float, 2> bay_spot(const Peep& p, int place) const;
    int bay_way(const Peep& p) const;  // the rounds of its walk from Peep::came to Peep::place
    // What it lacks most, as the numbers of the mood pictures: 1 health, 2 food, 3 the lavotron, 4 love, 5 fun, 6
    // sleep, 7 faith; 10 if nothing is bad.
    int mood(const Peep& p) const;
    // How well those on the station are, 0 to 1: the means of what mood() numbers 1 to 7, and as the last one of the
    // lowest of mind, body and soul. 1 if nobody is there.
    std::array<float, 8> moods() const;
    const Balance& balance() const { return balance_; }
    // What the next rank of the peep costs.
    int promote_price(const Peep& p) const;
    // The visitor with that number becomes a resident for hire_price(). false if it is none or the energy is not there.
    bool hire(int number);
    // The resident gets the next rank for promote_price(). false if it is none, has the highest, or the energy is not
    // there.
    bool promote(int number);
    // The resident becomes a visitor again. false if it is none.
    bool fire(int number);
    // Whether it needs a sick bay: a disease, or a body below CUTOFF_ILLNESS (it is hurt).
    bool ill(const Peep& p) const;
    // Asked once a second of somebody at work: whether a need or a sick bay comes first.
    bool called_away(const Peep& p) const;
    // Who is at that piece of a sick bay, as its patient or as its doctor; nullptr if nobody is.
    const Peep* at_piece(int room, int place, bool patient) const;
    // nullptr if nobody with that number is on the station.
    Peep* peep(int number);

    // The energy that came and went lately, for the numbers over it.
    const std::vector<PriceTag>& price_tags() const { return price_tags_; }
    const std::vector<CrateShow>& crate_shows() const { return crate_shows_; }
    // The crate the player holds the plan of, nullptr: none. That one opens, any other closes again.
    void hold_open(const PortablePlacement* crate);
    void tag_price(int amount, float x, float y, Deck deck = Deck::kSub);

    // Somebody used the room: it wears, and a scuzzer repairs it from FURNITURE_DETERIORATION_FIXIT on.
    void use(size_t room);
    // Somebody dropped litter, for a scuzzer to clean up.
    void drop_litter(Deck deck, int x, int y);
    const std::vector<Litter>& litter() const { return litter_; }
    // A scuzzer is to take the crate portables[portable] to that cell. false if the cell is not free.
    bool carry(size_t portable, Deck deck, int x, int y);
    // Grows whenever rooms, crates or litter look different.
    int revision() const { return revision_; }
    // Pieces of furniture in all finished rooms: the mission's bunk_count, health_charts_count.
    int fitted(const std::string& type) const;

    // Rooms of free size. The energy their contents cost beyond what is in before; what goes brings its recycle value.
    int price(const RoomPlacement& plan, const std::vector<Fitting>& before = {}) const;
    // The hard plan crate in buffer[slot] becomes the room `plan`, for the price of its contents. false if the crate is
    // none for it, the room does not fit, is not furnished, or the energy is not there.
    bool build(size_t slot, const RoomPlacement& plan);
    bool build_standing(size_t portable, const RoomPlacement& plan);  // portables[portable] likewise
    // New contents for the standing room rooms()[room]. false under the same conditions.
    bool refit(size_t room, const std::vector<Fitting>& fittings);

    const std::vector<Room>& rooms() const { return rooms_; }  // in the order they were added
    // The player's segments, a range on each deck: every bulkhead is bought for its own deck (the exe,
    // Player::AddSegmentDeck 0x4DD190). Cells count from the start of the segment the mission began with, so they are
    // below 0 in the ones before it.
    const Span& span(Deck deck) const { return spans_[static_cast<size_t>(deck)]; }
    int segments() const;  // those the player holds on at least one deck
    // What the scripts call the first of them: they count around the whole ring, and not every mission starts at 0.
    int first_segment() const { return first_segment_; }
    // The script's number of a segment as ours, the short way round the ring.
    int segment_numbered(int script) const { return segment_on_ring(script - first_segment_); }
    // The script's "unlock n", for our segment n: it can be opened from its neighbour.
    void offer_segment(int n) { offered_ |= 1 << (n & 15); }
    // Whether that deck of it can be opened now: it is offered, lies beside the player's on that deck and nobody else
    // holds it. A sandbox's tuning offers them all (UNLOCK_ALL_SEGS, the exe, Segment::DoorState 0x4FAC80).
    bool can_open(Deck deck, int n) const {
        return beyond(deck, n) && (offered_ >> (n & 15) & 1 || tuned("UNLOCK_ALL_SEGS", 0)) &&
               !holder(deck, first_segment_ + n) && may_advance(deck, n);
    }
    // Segment n is the first behind the player's on that deck, at either end, as Span counts.
    bool beyond(Deck deck, int n) const {
        return span(deck).count > 0 && !span(deck).closed() && (n == span(deck).first - 1 || n == span(deck).end());
    }
    // With the tuning's SEGMENT_MUST_OWN_ALL nothing leads on from a segment while one of its other decks that the
    // player may use is not theirs (the exe, Segment::MayAdvance 0x4FAF20).
    bool may_advance(Deck deck, int n) const;
    // Who holds each segment of the ring, by the scripts' numbers: 1 the human, 2 and up the computer's, 0 nobody.
    // MissionRun sets it where there are computer administrators; else all are 0.
    void set_holders(const std::array<std::array<int, 16>, 3>& holders) { holders_ = holders; }
    int holder(Deck deck, int script) const {
        return holders_[static_cast<size_t>(deck)][static_cast<size_t>(script & 15)];
    }
    // The same for our segment n, also on the far side of the ring, and with the player's own where all are 0.
    int holder_of(Deck deck, int n) const { return span(deck).has(n) ? player_ + 1 : holder(deck, first_segment_ + n); }
    // What opening it costs: the mission's SEGMENT_FROM_SCRATCH_COST (exe 0x4FB3A0).
    int segment_price() const { return data_.number("SEGMENT_FROM_SCRATCH_COST"); }
    // The player's click on the bulkhead of that deck. false if it cannot be opened or the energy is short of the
    // price.
    bool open_segment(Deck deck, int n);
    // War (war.cpp). This world's administrator, 0 the human; MissionRun hands every world what there is between them.
    int player() const { return player_; }
    const War& war() const { return war_; }
    void set_war(const War& war);
    long long unlocked() const { return unlocked_; }
    // The bulkhead of that deck towards segment n is open onto another's part: broken, or unlocked by two friends.
    bool open_to(Deck deck, int n) const;
    // The worlds whose plans this one may build from while a bulkhead between them is open.
    void set_lenders(std::vector<const World*> lenders) { lenders_ = std::move(lenders); }
    // A visitor walks up to an open bulkhead towards segment n, and one that has got there goes through it.
    bool send_visitor(Deck deck, int n);
    bool let_through(int number, World& to, int n);
    void turn_back(Deck deck, int n);  // no visitor walks to that bulkhead any more: it is shut to them
    // What can be done at the bulkhead towards segment n, the first behind the player's at either end.
    std::vector<Lock> locks(Deck deck, int n) const;
    // The order for a security scuzzer to do that on the deck, or kCancel. kUnlock and kLock need none and are done at
    // once. false if locks(n) does not offer it; kBuy is open_segment().
    bool order_lock(int n, Deck deck, Lock what);
    const std::optional<LockOrder>& lock_order() const { return lock_; }
    bool lock_done() const;  // worked for SCUTTER_FIDDLE_SEG_LOCK_TIME; at once against one that is out
    void clear_lock_order() { lock_.reset(); }
    // The bulkhead of that deck towards segment n, as War::breached counts them, and who holds what is behind it, -1:
    // nobody.
    int bulkhead(Deck deck, int n) const {
        return 16 * static_cast<int>(deck) + ((first_segment_ + (n < span(deck).first ? n : n - 1)) & 15);
    }
    int neighbour(Deck deck, int n) const { return holder(deck, first_segment_ + n) - 1; }
    // Segment n at an end of this part, with all that is on it, goes to `to`, whose part it borders: rooms switched
    // off, the droids shut down, the residents neutral.
    void cede(Deck deck, int n, World& to);
    // What Peep::side and Muster::side call a player in this station: 0 its own administrator, else the player's
    // number, the human (player 0) under the number of the administrator whose station it is.
    int side_for(int player) const { return player == player_ ? 0 : player ? player : player_; }
    // A resident goes through the broken bulkhead towards n into the part behind it, as an intruder there, and whoever
    // came from `home` goes back.
    bool send_over(int number, World& to, int n);
    void send_back(World& home);
    // A fighter of `home` that stands at the broken bulkhead towards its segment goes back through it.
    void come_back(int number, World& home, int n);
    // Fighters that walk up to the broken bulkhead towards segment n, to go through it: of this station's own, or of
    // the intruders of a side. The nearest free one sets off; false: there is none.
    bool call_over(Deck deck, int n);
    bool call_back(int side, Deck deck, int n);
    // Whether a walking one has got there.
    bool at_door(const Peep& p) const;
    void stay(int side);  // nobody of that side walks to a door any more
    // The last energy collector has been taken or shot to pieces.
    bool collector_lost() const { return collector_lost_; }
    void shut_down();  // eliminated: the droids stop and the residents are nobody's

    // x counts along the whole ring and on across its seam, y across the tube; nullptr if the cell is free.
    const Room* room_at(Deck deck, int x, int y) const;
    int round() const { return round_; }
    // The bio deck's land: heights, water, humidity and temperature, shaped with the brushes of Land.
    Land& land() { return land_; }
    const Land& land() const { return land_; }

    // Everything that changes while the mission runs, for a saved game (save.cpp). Loading takes a World of the same
    // mission; after an exception it is of no use.
    void archive(Archive& a);

    Energy energy;
    std::vector<PortablePlacement> portables;  // the crates on the floor
    std::vector<PortablePlacement> buffer;     // and those in the pattern buffer

private:
    // A crate to be carried: where it stands and where it has to go.
    struct Order {
        int number = 0;
        Deck deck = Deck::kSub;
        int x = 0, y = 0, to_x = 0, to_y = 0;
    };
    struct Ways {
        std::vector<int> steps, previous;  // per cell; -1 where there is no way
    };  // from one cell to all others of its deck

    void run(Room& room);
    void draw_fault(Room& room);
    // choice.cpp
    struct Option {  // somewhere a peep may go
        double score;
        int room;     // an index into rooms_, -1: the bio deck
        int segment;  // of the bio deck
    };
    double expected_gain(const Peep& p, const std::vector<int>& mood, double uses,
                         const std::vector<int>* costs = nullptr, double off = 0) const;
    double expected_uses(const Peep& p, const Room& room, const std::vector<int>& mood) const;
    bool shuns(const Peep& p, const Room& room) const;
    int squares_to(const Peep& p, const Room& room) const;
    bool sees_places(const Peep& p, const Room& room) const;
    std::vector<Option> rooms_for(const Peep& p) const;
    bool wants(const Peep& p) const;  // something draws it, away from its work too
    std::optional<Option> draw(const Peep& p);
    // plants.cpp
    void grow();
    void harvest(const Plant& plant);
    void garden(Peep& p);
    // biodeck.cpp
    std::optional<Option> romp_for(const Peep& p) const;  // the segment of the bio deck that draws it
    bool reaches(const Peep& p, Deck deck) const;
    std::array<int, 2> romp_spot(const Peep& p, int segment);
    void romp(Peep& p);
    // recycler.cpp
    void feed(Room& room, const PortablePlacement& crate);  // it is gone, and waits there as units of a value
    void swing(Room& room);                                 // a round of its doors and its arm
    // cargo.cpp
    enum class Kept { kOpen, kHold, kStill };  // on the floor, in a hold, in the pattern buffer or in somebody's arms
    void sort_cargo(size_t room);              // a round of its droid and barrier
    bool barrier_wanted(size_t room) const;    // a scuzzer is passing it, or its crate still lies there
    void end_auctions();
    void spoil();                                    // a round of all crates
    bool spoil(PortablePlacement& crate, Kept how);  // true: it looks different now
    void ruin(PortablePlacement& crate) const;       // now it is damaged goods
    int gate(const Room& hold) const;                // the cell a scuzzer hands a crate over from
    bool afford(int cost);
    // gallery.cpp
    void slide_shutters();
    void take_place(Peep& p);
    bool watching(const Peep& p) const;  // stands before the window, and that is open
    void gaze(Peep& p);
    // holosuite.cpp
    void run_holosuite(size_t room);  // a round of its door and its show
    void watch_show(Peep& p);         // and of its guest
    // orophux.cpp
    void run_orophux(size_t room);  // a round of the creature
    void sway(Room& room) const;
    void enter_orophux(Peep& p);
    void ride_orophux(Peep& p);  // a round of a guest
    // casino.cpp
    void run_casino(Room& room);  // a round of the wheel
    void enter_casino(Peep& p);
    void gamble(Peep& p);  // a round of a guest
    void settle(Peep& p, const Room& room, int amount);
    void settle_bet(Peep& p, Room& room);
    // fountain.cpp
    void enter_fountain(Peep& p);
    void enjoy_fountain(Peep& p);  // a round of a guest
    // bar.cpp
    enum class Seat { kAny, kTable, kCounter };
    std::array<float, 2> bar_position(const Peep& p) const;  // its seat, or the door on the way out
    bool take_seat(Peep& p, Seat wanted);                    // false: none is free
    void set_off(Peep& p);                                   // a walk inside the bar starts
    void enter_bar(Peep& p);
    void leave_bar(Peep& p);
    void drink(Peep& p);  // a round of a guest of a bar
    // disco.cpp
    void play_disco(Room& room);  // a round of a disco: record, DJ and lights
    void open_disco(Room& room) const;
    void new_record(DiscoShow& show) const;
    void wander(Room& room, int which) const;                  // the DJ or a light flies on
    std::array<float, 2> floor_position(const Peep& p) const;  // its spot, or the door on the way out
    void enter_disco(Peep& p);
    void face_dancer(Peep& p);
    void dance(Peep& p);  // a round of a guest of a disco
    // The row of that name for a race, on its way to the row "_DAMAGED" as far as the room is worn.
    std::vector<int> worn_mood(const std::string& name, const Room& room, const std::string& race) const;
    void feel_dancing(Peep& p);
    // temple.cpp
    bool stones_ready() const;  // all twelve, and twelve penitents to kneel before them
    int temple_visitors() const;
    std::optional<std::array<int, 2>> temple_site() const;
    bool seek_temple(Peep& p);
    void raise_temple(Peep& p);
    void enter_temple(Peep& p);
    void leave_temple(Peep& p);
    void worship(Peep& p);
    std::array<int, 2> temple_somewhere(const Room& temple, int least, int wide);
    void pray(Peep& p, bool walking);
    void serve_temple(Peep& p);
    void find_temple_work(Peep& p);
    void bless(Peep& p, const Peep& monk);
    void tend_temple();
    Temple temple_;
    int ascensions_ = 0, converted_ = 0;
    static void tally(std::array<int, 32>& counts, const Peep& p);  // by the transports it belongs to
    // One step of a walk towards the nearest of the cells: 1 there, 0 under way, -1 no way.
    int approach(Walker& w, const std::vector<int>& goals);
    std::vector<int> lift_cells(Deck from, Deck to) const;  // in the segments the player holds on both
    int ride(Walker& w, Deck to);  // a step towards the lift; 1: it is on that deck now, -1: no way
    // Turns somebody beside the room towards it.
    static void face(Walker& w, const Room& room);
    // Free cells from which the room is used or worked on.
    std::vector<int> beside(const Room& room) const;

    // peeps.cpp
    void arrive();
    bool take_arrival(int cell);
    bool run(Peep& p);  // false: it has left the station
    void use_room(Peep& p);
    void use_service(Peep& p);
    void look_around(Peep& p);
    void fight_or_flight(Peep& p);
    void idle_about(Peep& p);
    bool leaves_station(Peep& p);
    void go_to_room(Peep& p);
    void queue_up(Peep& p, Room& room);
    void wait_in_bay(Peep& p);
    // A crate of that kind in the pattern buffer; take_buffered uses one up, false: there is none.
    bool buffered(const char* crate) const;
    bool take_buffered(const char* crate);
    bool can_restock(const Room& shop) const;  // with a crate of its goods or enough energy
    void restock(Room& shop);
    void settle_in(Peep& p, Room& room, const std::vector<bool>& taken);
    std::vector<int> queue(const Room& room, size_t length) const;
    void feel(Peep& p);
    void learn(Peep& p);
    int next_lesson();
    void choose(Peep& p);
    void pass_time(Peep& p);
    void seek_love_nest(Peep& p);
    void seek_comsensor(Peep& p);
    void seek_machine(Peep& p);
    // Recycler and factory: whether there is something to do, where a worker goes in to a place, and a round of
    // its work.
    bool recycles(const Room& room) const;
    bool makes(const Room& room) const;
    bool has_work(const Room& room) const { return recycles(room) || makes(room); }
    void manufacture(Peep& p);
    void deliver(Room& room);
    bool manned(int room) const;                                      // a Targ is at that comsensor
    bool staffed(int room) const;                                     // a Siren is in that love nest
    bool offers(int room) const;                                      // it works and has what it takes to serve a guest
    int way_to(const Ways& from, Deck deck, const Room& room) const;  // steps from a deck, -1: none
    std::vector<int> work_cells(const Room& room, int place) const;
    void recycle(Peep& p);
    bool tempted(const Peep& p);  // a criminal, now and then
    std::vector<int> entrances(const Room& room) const;
    std::vector<int> ports(Deck deck) const;
    int places_of(const Room& room) const;
    // The first place of so many in the peep's room that nobody uses, looked for from that one on.
    int free_place(const Peep& p, int first, int places) const;
    // An empty dine-o-mat fills the foods it is switched to, from the store and the pattern buffer.
    void stock(Room& room);
    int favourite_food(const Room& room, const std::string& race) const;  // of those in stock, -1: none
    const std::vector<int>& food_mood(int food, const std::string& race) const;
    // A serving of the best food in stock for the peep's race. false: there is none.
    bool eat(Peep& p, Room& room);
    void count_use(Deck deck, int cell);
    void reorder();
    // Whether a doctor is at one of its pieces: somebody else, a Grey does not treat itself.
    bool has_doctor(int room, const Peep& patient) const;
    // Sick bay: the best one for a patient or a doctor (-1: none), a free piece for it there (-1: none), and a
    // round in it.
    int bay_for(const Peep& p, bool patient) const;
    int bay_place(const Peep& p) const;
    // One for the hard cases without anybody at it, the first behind that place; -1: none.
    int free_piece(int room, int after) const;
    static void go_to(Peep& p, int place);
    bool arrived(const Peep& p) const { return p.stride >= bay_way(p); }
    void go_on(Peep& p);  // after a treatment
    void attend(Peep& p);
    void lodge(Peep& p);  // a round of a guest of the motel
    void get_over_slap(Peep& p);
    void swing(size_t room);  // and of its door
    // room_doors.cpp
    RoomDoor::Rules door_rules(const Room& room) const;
    void run_doors(Room& room);  // a round of them
    // The door somebody in a room of free size is about to go through, by its fitting; -1: none.
    struct Passage {
        int door = -1;
        bool outwards = false;
    };
    Passage passage(const Peep& p) const;
    bool stopped_by_door(const Peep& p);  // it asks for the door and has to wait
    // Out of a berth, a love nest or a laboratory, whose guests have no other way to say so: busy below 0.
    void go_out(Peep& p);
    bool goes_out(Peep& p);  // a round of that; false: it does not
    // sickbay.cpp
    void tend(size_t room);          // a round of the droids of a sick bay
    bool take_supplies(Room& room);  // for one treatment. false if there are none and no energy for them
    void discharge(Peep& p);         // after the treatment
    void pay(Peep& p, const Room& room, int price);  // a visitor, and what it adds if it is in a good mood
    void hand_over(Peep& p, int amount);             // to the station, below 0: from it
    bool unpack(const PortablePlacement& crate, int x, int y, Deck deck, int quarter_turns);
    void add_scuzzer(Deck deck, int x, int y, bool police);
    bool build(const PortablePlacement& crate, const RoomPlacement& plan);
    void tag_price(int amount, const Room& room);
    void add_site(const RoomPlacement& at, bool packed = false);

    // contagion.cpp
    // One of the numbered walkers; nullptr if it is gone.
    Talker* talker(int number);
    // Somebody with nothing to do looks for a chat. true: it is in one, and stays where it is.
    bool chats(Talker& t);
    void part(Talker& t);               // the end of a chat, when a disease passes on
    void infect(Peep& p, int disease);  // nothing happens to who has one
    int contagion(int disease) const;   // the chance in 256
    int vermin_disease();               // one they bring, 0: none in this mission
    void fade(Peep& p);                 // a round of what its skin shows
    void burst(const Peep& p);
    // beam.cpp
    void lay_out(const Peep& p);  // its body stays where it has died
    void clear_bodies();          // a round of them
    void breed();                 // a second of the rubbish
    // Whether a scuzzer may sweep it up: junk, and the dead once they have fallen.
    bool sweepable(const PortablePlacement& p) const;
    bool full(const Room& bin) const;  // a litter bin with enough in it for a scuzzer to come
    // peeps.cpp: what a look around finds, a litter bin or art, -1: none; and a round of going there.
    bool in_sight(const Peep& p, const Room& room) const;
    int bin_in_sight(const Peep& p) const;
    int admired_in_sight(const Peep& p);
    void bin(Peep& p);
    void admire(Peep& p);
    bool run(Vermin& v);    // false: it has gone
    bool graze(Vermin& v);  // a memau eating; false: nothing to eat now

    // security.cpp
    void police(Scuzzer& s);  // a round of a security scuzzer
    std::vector<int> free_around(Deck deck, int x, int y) const;
    void catch_peep(Scuzzer& s);
    void go_defuse(Scuzzer& s);
    // war.cpp
    bool work_lock(Scuzzer& s);  // false: there is no order for it
    // Takes peeps_[peep] out and puts it on the cell of `to`, with a number of that station.
    void hand_over(size_t peep, World& to, int x, int y);
    void lose_collector();  // if none that is intact is left
    int player_ = 0;
    War war_;
    std::optional<LockOrder> lock_;
    bool collector_lost_ = false;
    long long unlocked_ = 0;  // War::unlocked, this world's own
    std::vector<const World*> lenders_;
    bool lent(const std::string& tech) const;
    int behind_door(const World& to, Deck deck, int n) const;
    void seize(Scuzzer& s, Peep& victim);
    void search(Scuzzer& s);
    // The nearest security scuzzer without a job goes after the peep, if one is within so many cells of it.
    bool send_police(const Peep& p, int within);
    // Whether the guards see what it does; if they or a scuzzer nearby do, it is known as a criminal and hunted.
    void witness(Peep& p);
    void alarm_police(const Peep& p);  // only police droids hear of it
    // {room, piece} of a free cell the peep can walk to, one of them by chance; {-1, -1}: none.
    std::array<int, 2> find_cell(const Peep& p);
    bool cell_taken(int room, int place) const;
    void move_prisoners(int room, const std::vector<Fitting>& fittings);
    void serve(Peep& p);        // a round in the cell
    void plot(Peep& p);         // what convicts and spies do instead of choose()
    bool attack(Peep& p);       // a round of an assassin at work. false: nothing left to do
    bool plant(Peep& p);        // likewise a saboteur with its bomb
    bool stand_guard(Peep& p);  // a gor goes to the security control. false: there is no place for it
    void watch(size_t room);    // a round of a Security Column
    // It has been shot at: it fights (how: kAttack a peep, kSmash a room) or panics.
    void react(Peep& p, Peep::Job how, int target);
    void rally(const Peep& shooter);  // residents who fight and see somebody shoot go for it
    void panic(Peep& p);              // a round of it
    bool smash(Peep& p);              // a round of shooting at a room. false: nothing left to do
    // research.cpp
    bool seek_bench(Peep& p);  // a scientist goes to a laboratory. false: there is no piece for it
    void research(Peep& p);    // a round at its piece
    void study(Peep& p, Room& lab, const std::string& piece);
    int guard_place(const Peep& p, int room) const;
    void hurt(Peep& p, double power);  // by a laser or a blast
    // combat.cpp: a second of sending every side's fighters to its targets and muster points.
    void command();
    bool march(Peep& p);  // a round at or to its muster point. false: there is none any more
    void call(int& marked, int side, int by);
    void recall(int side, Peep::Job job, int target, int wanted, Deck deck, int x, int y);
    std::vector<Muster> musters_;
    int muster_numbers_ = 0;
    std::array<int, kStationSides> held_{};  // see hold()
    void tick_bombs();
    void blast(const PortablePlacement& bomb);

    // disasters.cpp
    struct Meteor {
        int x = 0, y = 0, distance = 0;  // the cell it is aimed at, and how far away it is, 256 a cell
    };
    struct Shower {
        Deck deck = Deck::kBio;
        int segment = 0, left = 0;  // left: meteors that have not started yet
        std::vector<Meteor> falling;
    };
    void tick_disasters();
    void strike(Deck deck, int x, int y);
    void hit(Room& room, double power);  // by a laser, a blast or a quake
    void hit(Scuzzer& s, double power);
    int& fright(Deck deck, int segment);
    void frighten(Deck deck, int segment, int rounds);
    bool flee(Peep& p);                             // true: it is on its way out
    bool flee_to(Peep& p, Deck deck, int segment);  // Peep::target: the cell there, Peep::place: its deck
    Room* room_on(Deck deck, int x, int y);
    void erase_room(size_t room);  // the rooms behind it move up: whoever has one of them in mind is told

    // scuzzers.cpp
    void run(Scuzzer& s);
    Deck deck_with_work(const Scuzzer& s) const;  // for one that has nothing to do on its own
    bool stow_on(Scuzzer& s);
    void set_down(Scuzzer& s);
    bool blocked(Deck deck, int x, int y) const;
    bool passes(Deck deck, int x, int to_x, int y) const;
    bool rubbish(Deck deck, int cell) const;
    Ways ways(Deck deck, int x, int y) const;
    std::vector<int> places(const Scuzzer& s) const;
    bool wanted(const Scuzzer& s) const;
    bool low(const Scuzzer& s) const;
    bool charger_ready(Deck deck) const;
    int charger_elsewhere(Deck here) const;
    void forget_orders(const PortablePlacement& crate);
    bool stowable(const PortablePlacement& p) const;
    bool lay_down(Scuzzer& s, int cell);  // what it carries, there or on the nearest free cell. false if there is none
    void choose(Scuzzer& s);
    void work(Scuzzer& s);

    ClassData data_;
    Land land_;
    std::vector<Deck> locked_;
    std::map<std::string, int> techs_;    // levels, by "@name"
    std::map<std::string, int> studied_;  // points done towards the next level
    int discoveries_ = 0;
    std::array<int, 32> cured_{}, deaths_{}, arrived_{}, departed_{}, rehabs_{}, escapes_{};
    std::vector<Room> rooms_;
    std::vector<Scuzzer> scuzzers_;
    int droid_numbers_ = 0;  // the next one's
    std::vector<Peep> peeps_;
    std::vector<Vermin> vermin_;
    int vermin_born_ = 0;  // counts down: their numbers are below 0 and leave those of the peeps alone
    std::vector<Burst> bursts_;
    std::vector<Blast> blasts_;
    std::vector<Razing> razings_;  // not saved: gone after two seconds
    std::vector<Burnt> burnt_;
    std::vector<Impact> impacts_;
    std::vector<Shower> showers_;
    Quake quake_;
    std::array<int, 48> fright_{};  // per deck and segment (our number & 15): rounds in which peeps flee from there
    struct Intake {
        std::string race;
        int every = 0, most = 0, wait = 0;  // wait: seconds until the next one
        int waiting = 0;                    // standard queue, by race
    };
    std::vector<Intake> intakes_;
    std::deque<Guest> priority_;
    std::vector<Litter> litter_;
    std::vector<Order> orders_;
    std::vector<PriceTag> price_tags_;
    std::vector<CrateShow> crate_shows_;
    std::vector<Auction> auctions_;
    int unsold_ = 0;
    int numbers_ = 0;                           // handed out to peeps, litter and orders
    LevelRandom dice_{kOracleLevelSeed};        // for the talents
    LevelRandom chance_{kOracleLevelSeed + 1};  // for chats and vermin: they leave the draws of dice_ alone
    LevelRandom watch_{kOracleLevelSeed + 2};   // for security, for the same reason
    LevelRandom decay_{kOracleLevelSeed + 3};   // for what spoils, likewise
    LevelRandom fall_{kOracleLevelSeed + 4};    // for meteors and who flees, likewise
    LevelRandom study_{kOracleLevelSeed + 5};   // for the laboratories, likewise
    LevelRandom shelve_{kOracleLevelSeed + 6};  // for the shelf a crate gets, likewise
    LevelRandom sow_{kOracleLevelSeed + 7};     // for the plants and visits to the bio deck, likewise
    LevelRandom fight_{kOracleLevelSeed + 8};   // for combat, likewise
    LevelRandom fault_{kOracleLevelSeed + 9};   // for faulty rooms, likewise
    std::vector<Plant> plants_;
    int revision_ = 0;
    std::vector<int> served_;  // indices into rooms_, in the order they get energy
    // One cell per deck, along the ring and across: the index into rooms_, -1 if free.
    std::array<std::vector<int>, 3> cells_;
    int round_ = 0;
    Balance balance_;
    std::array<Span, 3> spans_;
    int offered_ = 0;  // a bit a segment, by our number & 15
    std::array<std::array<int, 16>, 3> holders_{};
    int node_spend_ = 0, node_seconds_ = 0, first_segment_ = 0, collector_holds_ = 0, research_halves_ = 2;
};

// Where a crate stands in the shelves, seen from the origin of the hold's model (the exe, 0x576BE0).
Vec3 cargo_place(int slot);
// A round of a droid's flight towards a point, in 256ths of a model unit: four steps, each a sixteenth of the way left
// and never more than so many units (the exe, 0x49EE90). true if it has been there since the last round.
bool droid_flies(std::array<int, 3>& at, const std::array<int, 3>& towards, int fastest);

// A brig as the autopilot and the tests draw it: two rows of so many cells with a passage between them and its doors at
// both ends, on the first spot it fits; furnished. nothing: there is no place for it.
std::optional<RoomPlacement> brig_plan(const World& world, int cells_a_row);

}  // namespace startopia
